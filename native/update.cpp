#include "update.h"
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <stdexcept>
#include <unistd.h>

namespace Devout::Update {
namespace {
const QString api = "https://api.github.com/repos/Cause-of-a-Kind/"
                    "omarchy-devout-theme/releases";
const QString download = "https://github.com/Cause-of-a-Kind/"
                         "omarchy-devout-theme/releases/download/";
constexpr qint64 metadataLimit = 4 * 1024 * 1024,
                 packageLimit = 128 * 1024 * 1024;
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
QList<quint64> version(const QString &v) {
  auto m = QRegularExpression("^(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\.(0|"
                              "[1-9][0-9]{0,8})(?:-([1-9][0-9]{0,8}|0))?$")
               .match(v);
  require(
      m.hasMatch(),
      "Unsupported version format; refusing an uncertain version comparison");
  return {m.captured(1).toULongLong(), m.captured(2).toULongLong(),
          m.captured(3).toULongLong(), m.captured(4).toULongLong()};
}
int compare(const QString &a, const QString &b) {
  auto x = version(a), y = version(b);
  for (int i = 0; i < x.size(); ++i) {
    if (x[i] < y[i])
      return -1;
    if (x[i] > y[i])
      return 1;
  }
  return 0;
}
Response fetch(Services &s, const QUrl &url, qint64 limit) {
  auto r = s.fetch(url, limit);
  require(r.body.size() <= limit, "Response exceeded size limit");
  require(r.error.isEmpty(), "Network failure (TLS, timeout, redirect or "
                             "response limit); try again later");
  return r;
}
QByteArray body(Services &s, const QUrl &url, qint64 limit) {
  auto r = fetch(s, url, limit);
  require(r.status == 200, "HTTP request failed (authentication, rate limit, "
                           "missing asset or server error)");
  return r.body;
}
struct Candidate {
  QString tag, v, name;
  QJsonObject package, sums;
};
Candidate candidate(const QJsonObject &r, const QString &arch,
                    bool prerelease) {
  require(r["draft"].isBool() && !r["draft"].toBool() &&
              r["prerelease"].isBool() &&
              (prerelease || !r["prerelease"].toBool()),
          "Malformed or unexpected release flags");
  Candidate c;
  c.tag = r["tag_name"].toString();
  require(c.tag.startsWith('v'), "Unsupported release tag");
  c.v = c.tag.mid(1);
  version(c.v);
  require(!c.v.contains('-'), "Release tag must be vMAJOR.MINOR.PATCH");
  require(r["assets"].isArray(), "Missing release assets");
  auto pattern = QRegularExpression(
      "^devout-" + QRegularExpression::escape(c.v) + "-([1-9][0-9]{0,8})-" +
      QRegularExpression::escape(arch) + "\\.pkg\\.tar\\.zst$");
  QSet<QString> names;
  quint64 rel = 0;
  for (auto value : r["assets"].toArray()) {
    require(value.isObject(), "Malformed release asset");
    auto a = value.toObject();
    QString name = a["name"].toString();
    require(!name.isEmpty() && !names.contains(name),
            "Missing or duplicate asset name");
    names.insert(name);
    auto m = pattern.match(name);
    if (name != "SHA256SUMS" && !m.hasMatch())
      continue;
    require(a["browser_download_url"].toString() ==
                download + c.tag + "/" + name,
            "Asset URL is outside the pinned release");
    double size = a["size"].toDouble(-1);
    require(size > 0 &&
                size <= (name == "SHA256SUMS" ? metadataLimit : packageLimit) &&
                size == qint64(size),
            "Invalid or oversized asset");
    if (name == "SHA256SUMS")
      c.sums = a;
    else if (m.captured(1).toULongLong() > rel) {
      rel = m.captured(1).toULongLong();
      c.package = a;
      c.name = name;
    }
  }
  require(!c.package.isEmpty(),
          "No exact Devout package for this architecture");
  require(!c.sums.isEmpty(), "Required SHA256SUMS asset is missing");
  c.v += "-" + QString::number(rel);
  return c;
}
QByteArray assetBytes(Services &s, const QJsonObject &a, qint64 limit) {
  auto bytes = body(s, QUrl(a["browser_download_url"].toString()), limit);
  require(bytes.size() == a["size"].toInteger(-1), "Asset size mismatch");
  auto d = a["digest"];
  if (!d.isUndefined() && !d.isNull()) {
    require(d.isString() && QRegularExpression("^sha256:[0-9a-fA-F]{64}$")
                                .match(d.toString())
                                .hasMatch(),
            "Unsupported asset digest");
    require(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() ==
            d.toString().mid(7).toLatin1().toLower(),
        "Asset digest mismatch");
  }
  return bytes;
}
void packageMetadata(Services &s, const QString &path, const Candidate &c,
                     const QString &architecture) {
  auto p = s.run("/usr/bin/pacman", {"-Qip", path}, false);
  require(p.code == 0, "Cannot read package metadata");
  QMap<QString, QString> fields;
  for (const auto &line : QString::fromUtf8(p.out).split('\n')) {
    auto m =
        QRegularExpression("^(Name|Version|Architecture)\\s*:\\s*(\\S+)\\s*$")
            .match(line);
    if (m.hasMatch()) {
      require(!fields.contains(m.captured(1)), "Duplicate package metadata");
      fields[m.captured(1)] = m.captured(2);
    }
  }
  require(
      fields.value("Name") == "devout" && fields.value("Version") == c.v &&
          fields.value("Architecture") == architecture,
      "Package metadata does not match release name, version and architecture");
}
QString installed(Services &s) {
  if (!s.pacmanAvailable)
    return "0.2.2-0";
  auto p = s.run("/usr/bin/pacman", {"-Q", "devout"}, false);
  if (p.code == 1 && p.out.isEmpty() &&
      p.err.trimmed() == "error: package 'devout' was not found")
    return "0.2.2-0";
  require(p.code == 0, "Cannot query installed Devout package version");
  auto m = QRegularExpression("^devout ([^\\s]+)\\n?$")
               .match(QString::fromUtf8(p.out));
  require(m.hasMatch(), "Malformed installed package version");
  version(m.captured(1));
  return m.captured(1);
}
} // namespace
Response fetchHttps(QNetworkAccessManager &manager, QUrl url, qint64 limit,
                    int deadlineMs) {
  QElapsedTimer elapsed;
  elapsed.start();
  for (int hop = 0; hop <= 5; ++hop) {
    const QStringList hosts{"api.github.com", "github.com",
                            "release-assets.githubusercontent.com",
                            "objects.githubusercontent.com"};
    if (url.scheme() != "https" || !hosts.contains(url.host()) ||
        !url.userInfo().isEmpty() || (url.port() != -1 && url.port() != 443) ||
        url.hasFragment())
      return {0, {}, "Unsafe HTTPS URL or redirect"};
    int remaining = deadlineMs - int(elapsed.elapsed());
    if (remaining <= 0)
      return {0, {}, "Network deadline exceeded"};
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,
                         QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,
                         QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    request.setRawHeader("User-Agent", "Devout-updater/0.2.2");
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setTransferTimeout(remaining);
    auto reply = manager.get(request);
    reply->setReadBufferSize(64 * 1024);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QByteArray bytes;
    QString failure;
    auto consume = [&] {
      auto length = reply->header(QNetworkRequest::ContentLengthHeader);
      if (length.isValid() && length.toLongLong() > limit)
        failure = "Response exceeded size limit";
      if (failure.isEmpty()) {
        auto chunk = reply->read(qMax<qint64>(0, limit - bytes.size()) + 1);
        if (chunk.size() > limit - bytes.size())
          failure = "Response exceeded size limit";
        else
          bytes += chunk;
      }
      if (!failure.isEmpty())
        reply->abort();
    };
    QObject::connect(reply, &QNetworkReply::readyRead, &loop, consume);
    QObject::connect(reply, &QNetworkReply::metaDataChanged, &loop, consume);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
      failure = "Network deadline exceeded";
      reply->abort();
      loop.quit();
    });
    timer.start(remaining);
    if (!reply->isFinished())
      loop.exec();
    timer.stop();
    consume();
    int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QUrl redirect =
        reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
    const auto networkError = reply->error();
    const bool httpError = status >= 400 &&
                           networkError >= QNetworkReply::ContentAccessDenied &&
                           networkError <= QNetworkReply::UnknownContentError;
    if (failure.isEmpty() && networkError != QNetworkReply::NoError &&
        !httpError)
      failure = "TLS or network request failed";
    delete reply;
    if (!failure.isEmpty())
      return {status, {}, failure};
    if (status >= 300 && status < 400 && !redirect.isEmpty()) {
      url = url.resolved(redirect);
      continue;
    }
    return {status, bytes, {}};
  }
  return {0, {}, "Redirect limit exceeded"};
}
Process runProcess(const QString &program, const QStringList &arguments,
                   bool interactive) {
  QProcess p;
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("LC_ALL", "C");
  p.setProcessEnvironment(env);
  if (interactive) {
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.setInputChannelMode(QProcess::ForwardedInputChannel);
  }
  p.start(program, arguments);
  if (!p.waitForStarted(5000))
    return {-1, {}, "Cannot start process"};
  if (interactive) {
    // Do not kill a package transaction while pacman or its operator is
    // working.
    p.waitForFinished(-1);
    return {p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1, {}, {}};
  }
  QElapsedTimer elapsed;
  elapsed.start();
  QByteArray out, err;
  while (true) {
    bool finished = p.waitForFinished(50);
    out += p.readAllStandardOutput();
    err += p.readAllStandardError();
    if (out.size() + err.size() > 64 * 1024 || elapsed.elapsed() > 15000) {
      p.kill();
      p.waitForFinished(5000);
      return {-1, {}, "Process output or deadline limit exceeded"};
    }
    if (finished || p.state() == QProcess::NotRunning)
      break;
  }
  return {p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1, out, err};
}
int command(const QStringList &arguments) {
  bool check = false, prerelease = false;
  for (const auto &a : arguments) {
    if (a == "--help" && arguments.size() == 1) {
      QTextStream(stdout)
          << "Usage: devout update [--check] [--prerelease]\nStable releases "
             "by default; --check never downloads or installs packages.\n";
      return 0;
    }
    if (a == "--check" && !check)
      check = true;
    else if (a == "--prerelease" && !prerelease)
      prerelease = true;
    else {
      QTextStream(stderr) << "Devout: unknown or repeated update option: " << a
                          << "\n";
      return 1;
    }
  }
  QNetworkAccessManager manager;
  Services s;
  s.fetch = [&](const QUrl &url, qint64 limit) {
    return fetchHttps(manager, url, limit);
  };
  s.run = runProcess;
  s.architecture = QSysInfo::currentCpuArchitecture();
  s.pacmanAvailable = QFileInfo("/usr/bin/pacman").isExecutable();
  s.tty = [] {
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO) &&
           isatty(STDERR_FILENO);
  };
  s.confirm = [](const QString &prompt) {
    QTextStream out(stdout);
    out << prompt;
    out.flush();
    char answer[16]{};
    return fgets(answer, sizeof answer, stdin) &&
           (QByteArray(answer).trimmed().toLower() == "y" ||
            QByteArray(answer).trimmed().toLower() == "yes");
  };
  auto result = execute(check, prerelease, s);
  QTextStream(result.code ? stderr : stdout)
      << "Devout: " << result.message << "\n";
  return result.code;
}
Result execute(bool check, bool prerelease, Services &s) {
  try {
    auto r = fetch(s, QUrl(api + (prerelease ? "?per_page=100" : "/latest")),
                   metadataLimit);
    if (r.status == 404 && !prerelease)
      return {0, "No stable release is published. Use --prerelease to opt in."};
    require(r.status == 200, "Release lookup failed (HTTP authentication, rate "
                             "limit or server error)");
    QJsonParseError error;
    auto doc = QJsonDocument::fromJson(r.body, &error);
    require(error.error == QJsonParseError::NoError, "Malformed release JSON");
    // Qt names this CPU arm64; Arch names its package architecture aarch64.
    const QString architecture = s.architecture == "arm64"
                                     ? QString("aarch64") : s.architecture;
    require(architecture == "x86_64" || architecture == "aarch64",
            "Unsupported architecture");
    Candidate c;
    if (prerelease) {
      require(doc.isArray(), "Malformed release list");
      auto list = doc.array();
      require(list.size() < 100,
              "Release list reached safety limit; check releases manually");
      for (auto item : list) {
        require(item.isObject(), "Malformed release list entry");
        auto o = item.toObject();
        if (o["draft"].isBool() && o["draft"].toBool())
          continue;
        auto next = candidate(o, architecture, true);
        if (c.v.isEmpty() || compare(next.v, c.v) > 0)
          c = next;
      }
      if (c.v.isEmpty())
        return {0, "No published release is available."};
    } else {
      require(doc.isObject(), "Malformed release object");
      c = candidate(doc.object(), architecture, false);
    }
    QString current = installed(s);
    int order = compare(c.v, current);
    if (order == 0)
      return {0, "Devout " + current + " is up to date."};
    if (order < 0)
      return {0, "Installed Devout " + current + " is newer than " + c.v +
                     "; no downgrade."};
    QString notice = "Devout " + current + " → " + c.v + " available";
    if (check)
      return {0, notice + ". Run devout update" +
                     (prerelease ? " --prerelease" : "") + " to install."};
    require(s.pacmanAvailable, "pacman is required to install updates");
    require(s.tty(), "A real interactive terminal is required; use --check for "
                     "unattended checks");
    if (!s.confirm(notice + ". Install with sudo pacman -U? [y/N] "))
      return {0, "Cancelled; nothing installed."};
    const auto sums = assetBytes(s, c.sums, metadataLimit);
    QByteArray expected;
    for (auto line : sums.split('\n')) {
      if (line.endsWith('\r'))
        line.chop(1);
      if (line.isEmpty())
        continue;
      auto m = QRegularExpression("^([0-9a-fA-F]{64}) [ *]([^\\r\\n]+)$")
                   .match(QString::fromUtf8(line));
      require(m.hasMatch(), "Malformed checksum entry");
      if (m.captured(2) == c.name) {
        require(expected.isEmpty(), "Duplicate checksum entry for package");
        expected = m.captured(1).toLatin1().toLower();
      }
    }
    require(!expected.isEmpty(), "Exact package checksum entry is missing");
    const auto bytes = assetBytes(s, c.package, packageLimit);
    require(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() ==
            expected,
        "Package checksum mismatch");
    QTemporaryDir temp(QDir::tempPath() + "/devout-update-XXXXXX");
    require(temp.isValid(), "Cannot create private update scratch directory");
    QFile file(temp.filePath(c.name));
    require(file.open(QIODevice::WriteOnly | QIODevice::NewOnly),
            "Cannot create update package");
    require(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner),
            "Cannot secure update package");
    require(file.write(bytes) == bytes.size() && file.flush(),
            "Cannot write update package");
    file.close();
    require(file.setPermissions(QFile::ReadOwner),
            "Cannot secure downloaded package");
    packageMetadata(s, file.fileName(), c, architecture);
    require(
        installed(s) == current,
        "Installed package changed during update; check again before retrying");
    auto p = s.run("/usr/bin/sudo", {"/usr/bin/pacman", "-U", file.fileName()},
                   true);
    require(p.code == 0,
            "Package installer failed; inspect pacman output before retrying");
    require(installed(s) == c.v, "Post-install verification failed; installed "
                                 "version does not match target");
    return {0, "Verified installed Devout " + c.v +
                   ". Theme checkout and private wallpaper/quote settings were "
                   "not updated."};
  } catch (const std::exception &e) {
    return {1, QString::fromUtf8(e.what())};
  }
}
} // namespace Devout::Update