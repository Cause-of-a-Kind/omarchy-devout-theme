#include "../update.h"
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <memory>
using namespace Devout::Update;
namespace {
const QString base = "https://github.com/Cause-of-a-Kind/omarchy-devout-theme/"
                     "releases/download/";
QJsonObject asset(QString name, QString tag = "v0.2.2",
                  QByteArray bytes = "package") {
  return {{"name", name},
          {"browser_download_url", base + tag + "/" + name},
          {"size", bytes.size()},
          {"digest", "sha256:" + QString(QCryptographicHash::hash(
                                             bytes, QCryptographicHash::Sha256)
                                             .toHex())}};
}
QJsonObject release(QString version = "0.2.2", int rel = 1) {
  QString tag = "v" + version;
  QString name =
      "devout-" + version + "-" + QString::number(rel) + "-x86_64.pkg.tar.zst";
  QByteArray sums =
      QCryptographicHash::hash("package", QCryptographicHash::Sha256).toHex() +
      "  " + name.toUtf8() + "\n";
  return {
      {"tag_name", tag},
      {"draft", false},
      {"prerelease", false},
      {"assets", QJsonArray{asset(name, tag), asset("SHA256SUMS", tag, sums)}}};
}
class FixtureReply : public QNetworkReply {
  QByteArray data;
  qint64 offset = 0;

public:
  FixtureReply(QNetworkRequest request, int status, QByteArray bytes,
               QString redirect, bool stalled,
               QNetworkReply::NetworkError error, QObject *parent)
      : QNetworkReply(parent), data(bytes) {
    setRequest(request);
    setUrl(request.url());
    setOperation(QNetworkAccessManager::GetOperation);
    setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
    if (error != QNetworkReply::NoError)
      setError(error, "generated failure");
    if (!redirect.isEmpty())
      setAttribute(QNetworkRequest::RedirectionTargetAttribute, QUrl(redirect));
    open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    if (!stalled)
      QTimer::singleShot(0, this, [this] {
        emit readyRead();
        if (!isFinished()) {
          setFinished(true);
          emit finished();
        }
      });
  }
  void abort() override {
    if (!isFinished()) {
      setError(OperationCanceledError, "aborted");
      setFinished(true);
      emit finished();
    }
  }
  qint64 bytesAvailable() const override {
    return data.size() - offset + QIODevice::bytesAvailable();
  }
  qint64 readData(char *out, qint64 max) override {
    auto n = qMin(max, data.size() - offset);
    if (n <= 0)
      return -1;
    memcpy(out, data.constData() + offset, n);
    offset += n;
    return n;
  }
};
class FixtureNetwork : public QNetworkAccessManager {
public:
  int calls = 0, status = 200;
  QByteArray bytes = "fixture";
  QString redirect;
  bool stalled = false;
  QNetworkReply::NetworkError error = QNetworkReply::NoError;

protected:
  QNetworkReply *createRequest(Operation op, const QNetworkRequest &request,
                               QIODevice *outgoing) override {
    Q_UNUSED(op);
    Q_UNUSED(outgoing);
    ++calls;
    return new FixtureReply(request, status, bytes, redirect, stalled, error,
                            this);
  }
};
struct Fixture {
  Services s;
  QJsonObject remote = release();
  QString installed = "0.2.1-1";
  int fetched = 0, downloads = 0, installs = 0, prompts = 0;
  bool terminal = true, yes = false;
  int installerCode = 0;
  QString postVersion = "0.2.2-1";
  QByteArray sums;
  QString packagePath;
  QByteArray package = "package";
  Fixture() {
    s.architecture = "x86_64";
    s.fetch = [this](const QUrl &u, qint64) {
      ++fetched;
      if (u.host() == "api.github.com")
        return Response{200, QJsonDocument(remote).toJson(), {}};
      ++downloads;
      return Response{
          200, u.fileName() == "SHA256SUMS" ? checksums() : package, {}};
    };
    s.run = [this](const QString &program, const QStringList &args, bool) {
      if (program == "/usr/bin/pacman" && args == QStringList{"-Q", "devout"})
        return Process{
            0,
            ("devout " + (installs ? postVersion : installed) + "\n").toUtf8(),
            {}};
      if (program == "/usr/bin/pacman" && args.size() == 2 &&
          args[0] == "-Qip") {
        packagePath = args[1];
        if (!QFileInfo::exists(packagePath))
          return Process{1, {}, "missing fixture package"};
        return Process{0,
                       "Name            : devout\nVersion         : "
                       "0.2.2-1\nArchitecture    : x86_64\n",
                       {}};
      }
      if (program == "/usr/bin/sudo" && args.size() == 3 &&
          args[0] == "/usr/bin/pacman" && args[1] == "-U") {
        ++installs;
        packagePath = args[2];
        return Process{installerCode, {}, {}};
      }
      return Process{99, {}, "unexpected process"};
    };
    s.tty = [this] { return terminal; };
    s.confirm = [this](const QString &) {
      ++prompts;
      return yes;
    };
  }
  QByteArray checksums() {
    if (!sums.isNull())
      return sums;
    QString name = remote["assets"].toArray()[0].toObject()["name"].toString();
    return QCryptographicHash::hash(package, QCryptographicHash::Sha256)
               .toHex() +
           "  " + name.toUtf8() + "\n";
  }
};
} // namespace
class UpdateTest : public QObject {
  Q_OBJECT
private slots:
  void armPackageArchitecture_data() {
    QTest::addColumn<QString>("architecture");
    QTest::newRow("qt-arm64") << QString("arm64");
    QTest::newRow("arch-aarch64") << QString("aarch64");
  }
  void armPackageArchitecture() {
    QFETCH(QString, architecture);
    Fixture f;
    f.s.architecture = architecture;
    f.yes = true;
    const QString name = "devout-0.2.2-1-aarch64.pkg.tar.zst";
    const QByteArray sums = QCryptographicHash::hash(
        f.package, QCryptographicHash::Sha256).toHex() +
        "  " + name.toUtf8() + "\n";
    f.remote["assets"] = QJsonArray{asset(name), asset("SHA256SUMS", "v0.2.2", sums)};
    const auto originalRunner = f.s.run;
    f.s.run = [originalRunner](const QString &program,
                              const QStringList &args, bool interactive) {
      auto result = originalRunner(program, args, interactive);
      if (program == "/usr/bin/pacman" && args.size() == 2 && args[0] == "-Qip")
        result.out.replace("Architecture    : x86_64", "Architecture    : aarch64");
      return result;
    };
    const auto result = execute(false, false, f.s);
    QVERIFY2(result.code == 0, qPrintable(result.message));
    QCOMPARE(f.installs, 1);
    QVERIFY(f.packagePath.endsWith(name));
    QVERIFY(!QFileInfo::exists(f.packagePath));
  }
  void malformedDuplicateChecksum() {
    Fixture f;
    f.yes = true;
    f.sums =
        f.checksums() + "not-a-digest  devout-0.2.2-1-x86_64.pkg.tar.zst\n";
    auto assets = f.remote["assets"].toArray();
    assets[1] = asset("SHA256SUMS", "v0.2.2", f.sums);
    f.remote["assets"] = assets;
    auto r = execute(false, false, f.s);
    QVERIFY(r.code != 0);
    QCOMPARE(f.installs, 0);
  }
  void incomplete404IsFailure() {
    FixtureNetwork n;
    n.status = 404;
    n.error = QNetworkReply::RemoteHostClosedError;
    auto r = fetchHttps(n, QUrl(base + "v0.2.2/SHA256SUMS"), 1024, 1000);
    QVERIFY(!r.error.isEmpty());
    n.error = QNetworkReply::ContentNotFoundError;
    r = fetchHttps(n, QUrl(base + "v0.2.2/SHA256SUMS"), 1024, 1000);
    QCOMPARE(r.status, 404);
    QVERIFY(r.error.isEmpty());
  }
  void headlessEntry() {
    auto binary = qEnvironmentVariable("DEVOUT_UPDATE_BINARY");
    if (binary.isEmpty())
      QSKIP("Set DEVOUT_UPDATE_BINARY to qualify the actual application "
            "entrypoint");
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QProcess p;
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove("DISPLAY");
    env.remove("WAYLAND_DISPLAY");
    env.insert("QT_QPA_PLATFORM", "deliberately-unavailable");
    env.insert("HOME", root.path());
    env.insert("XDG_DATA_HOME", root.path() + "/data");
    env.insert("XDG_CONFIG_HOME", root.path() + "/config");
    p.setProcessEnvironment(env);
    p.start(binary, {"update", "--help"});
    QVERIFY(p.waitForFinished(10000));
    QCOMPARE(p.exitStatus(), QProcess::NormalExit);
    QCOMPARE(p.exitCode(), 0);
    QVERIFY(p.readAllStandardOutput().contains("devout update"));
    QVERIFY(QDir(root.path())
                .entryList(QDir::AllEntries | QDir::NoDotAndDotDot)
                .isEmpty());
  }
  void networkSuccess() {
    FixtureNetwork n;
    auto r = fetchHttps(n, QUrl(base + "v0.2.2/SHA256SUMS"), 1024, 1000);
    QCOMPARE(r.status, 200);
    QCOMPARE(r.body, QByteArray("fixture"));
    QVERIFY(r.error.isEmpty());
    QCOMPARE(n.calls, 1);
  }
  void networkBounds_data() {
    QTest::addColumn<QString>("fault");
    for (auto f : {"http", "foreign", "userinfo", "port", "redirect-http",
                   "redirect-foreign", "redirect-loop", "size", "deadline"})
      QTest::newRow(f) << QString(f);
  }
  void networkBounds() {
    QFETCH(QString, fault);
    FixtureNetwork n;
    QUrl url(base + "v0.2.2/SHA256SUMS");
    qint64 limit = 1024;
    if (fault == "http")
      url.setScheme("http");
    if (fault == "foreign")
      url.setHost("evil.invalid");
    if (fault == "userinfo")
      url.setUserName("foo");
    if (fault == "port")
      url.setPort(8443);
    if (fault.startsWith("redirect")) {
      n.status = 302;
      n.redirect = fault == "redirect-http"      ? "http://github.com/file"
                   : fault == "redirect-foreign" ? "https://evil.invalid/file"
                                                 : url.toString();
    }
    if (fault == "size") {
      n.bytes = QByteArray(1025, 'x');
    }
    if (fault == "deadline")
      n.stalled = true;
    QElapsedTimer t;
    t.start();
    auto r = fetchHttps(n, url, limit, 25);
    QVERIFY2(!r.error.isEmpty(), qPrintable(fault));
    QVERIFY(t.elapsed() < 1000);
    QVERIFY(r.body.size() <= limit);
    QVERIFY(n.calls <= 6);
    if (fault == "http" || fault == "foreign" || fault == "userinfo" ||
        fault == "port")
      QCOMPARE(n.calls, 0);
  }
  void realPackageMetadataAndInertInstaller() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QFile info(root.filePath(".PKGINFO"));
    QVERIFY(info.open(QIODevice::WriteOnly));
    info.write(
        "pkgname = devout\npkgbase = devout\npkgver = 0.2.2-1\npkgdesc = "
        "generated inert update test\nurl = https://example.invalid\nbuilddate "
        "= 1\npackager = fixture\nsize = 0\narch = x86_64\nlicense = MIT\n");
    info.close();
    auto archive = root.filePath("fixture.pkg.tar.zst");
    auto tar = runProcess(
        "/usr/bin/bsdtar",
        {"--zstd", "-cf", archive, "-C", root.path(), ".PKGINFO"}, false);
    QCOMPARE(tar.code, 0);
    QFile package(archive);
    QVERIFY(package.open(QIODevice::ReadOnly));
    Fixture f;
    f.yes = true;
    f.package = package.readAll();
    auto assets = f.remote["assets"].toArray();
    auto name = assets[0].toObject()["name"].toString();
    assets[0] = asset(name, "v0.2.2", f.package);
    assets[1] = asset("SHA256SUMS", "v0.2.2", f.checksums());
    f.remote["assets"] = assets;
    QFile installer(root.filePath("inert-installer"));
    QVERIFY(installer.open(QIODevice::WriteOnly));
    installer.write("#!/bin/sh\n[ \"$#\" = 3 ] && [ \"$1\" = /usr/bin/pacman ] "
                    "&& [ \"$2\" = -U ] && [ -f \"$3\" ] || exit 97\nprintf "
                    "'%s\\n' \"$@\" > \"$0.argv\"\n");
    installer.close();
    QVERIFY(installer.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                                     QFile::ExeOwner));
    auto previous = f.s.run;
    bool privatePackage = false;
    f.s.run = [&](const QString &p, const QStringList &args, bool interactive) {
      if (p == "/usr/bin/pacman" && args.value(0) == "-Qip") {
        f.packagePath = args[1];
        auto perms = QFileInfo(args[1]).permissions();
        privatePackage =
            !(perms & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther |
                       QFile::WriteOther)) &&
            !(QFileInfo(QFileInfo(args[1]).absolutePath()).permissions() &
              (QFile::ReadGroup | QFile::ReadOther | QFile::ExeGroup |
               QFile::ExeOther));
        return runProcess(p, args, false);
      }
      if (p == "/usr/bin/sudo") {
        ++f.installs;
        return runProcess(installer.fileName(), args, false);
      }
      return previous(p, args, interactive);
    };
    auto r = execute(false, false, f.s);
    QVERIFY2(r.code == 0, qPrintable(r.message));
    QCOMPARE(f.installs, 1);
    QVERIFY(privatePackage);
    QVERIFY(!QFileInfo::exists(f.packagePath));
    QFile argv(installer.fileName() + ".argv");
    QVERIFY(argv.open(QIODevice::ReadOnly));
    QCOMPARE(argv.readAll(), QByteArray("/usr/bin/pacman\n-U\n") +
                                 f.packagePath.toUtf8() + "\n");
  }
  void actualRunner() {
    auto r = runProcess("/usr/bin/printf", {"%s", "inert fixture"}, false);
    QCOMPARE(r.code, 0);
    QCOMPARE(r.out, QByteArray("inert fixture"));
  }
  void helpAndInvalidArguments() {
    QCOMPARE(command({"--help"}), 0);
    QCOMPARE(command({"--endpoint", "http://localhost"}), 1);
    QCOMPARE(command({"--check", "--check"}), 1);
  }
  void declined() {
    Fixture f;
    auto r = execute(false, false, f.s);
    QCOMPARE(r.code, 0);
    QVERIFY(r.message.contains("Cancelled"));
    QCOMPARE(f.installs, 0);
    QCOMPARE(f.prompts, 1);
    QCOMPARE(f.downloads, 0);
  }
  void missingTty() {
    Fixture f;
    f.terminal = false;
    f.yes = true;
    auto r = execute(false, false, f.s);
    QVERIFY(r.code != 0);
    QVERIFY(r.message.contains("terminal"));
    QCOMPARE(f.installs, 0);
    QCOMPARE(f.prompts, 0);
    QCOMPARE(f.downloads, 0);
  }
  void success() {
    Fixture f;
    f.yes = true;
    auto r = execute(false, false, f.s);
    QCOMPARE(r.code, 0);
    QVERIFY2(r.message.contains("Verified installed Devout 0.2.2-1"),
             qPrintable(r.message));
    QCOMPARE(f.installs, 1);
    QCOMPARE(f.downloads, 2);
    QVERIFY(!QFileInfo::exists(f.packagePath));
  }
  void installationFailures_data() {
    QTest::addColumn<int>("exitCode");
    QTest::addColumn<QString>("post");
    QTest::addColumn<QString>("expected");
    QTest::newRow("installer-failed") << 1 << "0.2.2-1" << "installer failed";
    QTest::newRow("post-mismatch") << 0 << "0.2.1-1" << "verification failed";
  }
  void installationFailures() {
    QFETCH(int, exitCode);
    QFETCH(QString, post);
    QFETCH(QString, expected);
    Fixture f;
    f.yes = true;
    f.installerCode = exitCode;
    f.postVersion = post;
    auto r = execute(false, false, f.s);
    QVERIFY(r.code != 0);
    QVERIFY2(r.message.contains(expected), qPrintable(r.message));
    QCOMPARE(f.installs, 1);
    QVERIFY(!QFileInfo::exists(f.packagePath));
  }
  void corrupt_data() {
    QTest::addColumn<QString>("fault");
    for (auto fault :
         {"package", "digest", "duplicate-checksum", "missing-checksum",
          "wrong-checksum", "metadata", "changed-installed"})
      QTest::newRow(fault) << QString(fault);
  }
  void corrupt() {
    QFETCH(QString, fault);
    Fixture f;
    f.yes = true;
    auto assets = f.remote["assets"].toArray();
    auto a = assets[0].toObject();
    if (fault == "package") {
      f.sums = f.checksums();
      f.package = "broken";
    }
    if (fault == "digest") {
      a["digest"] = "sha256:" + QString(64, '0');
      assets[0] = a;
      f.remote["assets"] = assets;
    }
    if (fault.contains("checksum")) {
      auto original = f.checksums();
      f.sums = fault == "duplicate-checksum" ? original + original
               : fault == "missing-checksum"
                   ? QByteArray(64, '0') + "  unrelated.pkg.tar.zst\n"
                   : QByteArray(64, '0') + original.mid(64);
      assets[1] = asset("SHA256SUMS", "v0.2.2", f.sums);
      f.remote["assets"] = assets;
    }
    auto run = f.s.run;
    if (fault == "metadata")
      f.s.run = [run](auto p, auto args, bool i) {
        if (args.value(0) == "-Qip")
          return Process{
              0,
              "Name : other\nVersion : 0.2.2-1\nArchitecture : x86_64\n",
              {}};
        return run(p, args, i);
      };
    if (fault == "changed-installed") {
      int *n = new int(0);
      std::shared_ptr<int> count(n);
      f.s.run = [run, count](auto p, auto args, bool i) {
        if (args == QStringList{"-Q", "devout"} && ++*count > 1)
          return Process{0, "devout 0.2.3-1\n", {}};
        return run(p, args, i);
      };
    }
    auto r = execute(false, false, f.s);
    QVERIFY2(r.code != 0, qPrintable(r.message));
    const QMap<QString, QString> expected{
        {"package", "Asset size mismatch"},
        {"digest", "Asset digest mismatch"},
        {"duplicate-checksum", "Duplicate checksum"},
        {"missing-checksum", "checksum entry is missing"},
        {"wrong-checksum", "Package checksum mismatch"},
        {"metadata", "Package metadata"},
        {"changed-installed", "changed during update"}};
    QVERIFY2(r.message.contains(expected.value(fault)), qPrintable(r.message));
    QCOMPARE(f.installs, 0);
    if (!f.packagePath.isEmpty())
      QVERIFY(!QFileInfo::exists(f.packagePath));
  }
  void assetRefusal_data() {
    QTest::addColumn<QString>("fault");
    for (auto f : {"architecture", "missing-package", "missing-sums",
                   "duplicate", "url", "oversized"})
      QTest::newRow(f) << QString(f);
  }
  void assetRefusal() {
    QFETCH(QString, fault);
    Fixture f;
    auto assets = f.remote["assets"].toArray();
    auto a = assets[0].toObject();
    if (fault == "architecture")
      f.s.architecture = "riscv64";
    if (fault == "missing-package")
      assets.removeAt(0);
    if (fault == "missing-sums")
      assets.removeAt(1);
    if (fault == "duplicate")
      assets.append(a);
    if (fault == "url") {
      a["browser_download_url"] = "https://evil.invalid/package";
      assets[0] = a;
    }
    if (fault == "oversized") {
      a["size"] = 1024 * 1024 * 1024;
      assets[0] = a;
    }
    f.remote["assets"] = assets;
    QVERIFY(execute(true, false, f.s).code != 0);
    QCOMPARE(f.downloads, 0);
    QCOMPARE(f.installs, 0);
  }
  void checkAvailable() {
    Fixture f;
    auto r = execute(true, false, f.s);
    QCOMPARE(r.code, 0);
    QVERIFY(r.message.contains("0.2.2-1"));
    QVERIFY(r.message.contains("available"));
    QCOMPARE(f.downloads, 0);
    QCOMPARE(f.installs, 0);
    QCOMPARE(f.prompts, 0);
  }
  void currentPublishedVersionFixture() {
    Fixture f;
    f.remote = release("0.2.1");
    f.installed = "0.2.1-1";
    f.remote["prerelease"] = true;
    f.s.fetch = [&](const QUrl &url, qint64) {
      ++f.fetched;
      if (url.host() != "api.github.com") {
        ++f.downloads;
        return Response{500, {}, {}};
      }
      return Response{200, QJsonDocument(QJsonArray{f.remote}).toJson(), {}};
    };
    auto r = execute(true, true, f.s);
    QCOMPARE(r.code, 0);
    QVERIFY(r.message.contains("0.2.1-1 is up to date"));
    QCOMPARE(f.installs, 0);
    QCOMPARE(f.downloads, 0);
    QCOMPARE(f.prompts, 0);
  }
  void upToDate() {
    Fixture f;
    f.installed = "0.2.2-1";
    auto r = execute(false, false, f.s);
    QCOMPARE(r.code, 0);
    QVERIFY(r.message.contains("up to date"));
    QCOMPARE(f.downloads, 0);
    QCOMPARE(f.prompts, 0);
  }
  void pkgrel() {
    Fixture f;
    f.installed = "0.2.2-1";
    f.remote = release("0.2.2", 2);
    auto r = execute(true, false, f.s);
    QCOMPARE(r.code, 0);
    QVERIFY(r.message.contains("available"));
    QVERIFY(r.message.contains("0.2.2-2"));
    f.installed = "0.2.2-10";
    r = execute(true, false, f.s);
    QCOMPARE(r.code, 0);
    QVERIFY(r.message.contains("newer"));
    QCOMPARE(f.downloads, 0);
  }
  void prereleaseSelection() {
    Fixture f;
    auto old = release("0.2.1"), newest = release("0.2.3");
    newest["prerelease"] = true;
    f.s.fetch = [&](const QUrl &u, qint64) {
      if (u.toString() != "https://api.github.com/repos/Cause-of-a-Kind/"
                          "omarchy-devout-theme/releases?per_page=100")
        return Response{500, {}, {}};
      return Response{
          200, QJsonDocument(QJsonArray{old, newest, f.remote}).toJson(), {}};
    };
    auto r = execute(true, true, f.s);
    QCOMPARE(r.code, 0);
    QVERIFY(r.message.contains("0.2.3-1"));
  }
  void malformed_data() {
    QTest::addColumn<QByteArray>("body");
    QTest::newRow("not-json") << QByteArray("oops");
    QTest::newRow("empty-object") << QByteArray("{}");
    auto bad = release();
    bad["tag_name"] = "../../bad";
    QTest::newRow("bad-tag") << QJsonDocument(bad).toJson();
    bad = release();
    bad["prerelease"] = true;
    QTest::newRow("unexpected-prerelease") << QJsonDocument(bad).toJson();
    bad = release();
    bad.remove("draft");
    QTest::newRow("missing-flag") << QJsonDocument(bad).toJson();
  }
  void malformed() {
    QFETCH(QByteArray, body);
    Fixture f;
    f.s.fetch = [&](auto, auto) { return Response{200, body, {}}; };
    QVERIFY(execute(true, false, f.s).code != 0);
    QCOMPARE(f.installs, 0);
  }
  void lookupFailures_data() {
    QTest::addColumn<int>("status");
    QTest::addColumn<QString>("error");
    QTest::newRow("rate") << 403 << QString();
    QTest::newRow("auth") << 401 << QString();
    QTest::newRow("timeout") << 0 << QString("deadline");
    QTest::newRow("false404") << 404 << QString("TLS error");
  }
  void lookupFailures() {
    QFETCH(int, status);
    QFETCH(QString, error);
    Fixture f;
    f.s.fetch = [&](auto, auto) { return Response{status, {}, error}; };
    auto r = execute(true, false, f.s);
    QVERIFY(r.code != 0);
    QVERIFY(!r.message.contains("up to date"));
  }
  void noStable() {
    Services s;
    int fetches = 0, runs = 0;
    s.fetch = [&](const QUrl &url, qint64 limit) {
      ++fetches;
      if (url.toString() != "https://api.github.com/repos/Cause-of-a-Kind/"
                            "omarchy-devout-theme/releases/latest" ||
          limit > 4 * 1024 * 1024)
        return Response{500, {}, "unexpected URL/limit"};
      return Response{404, "{}", {}};
    };
    s.run = [&](auto, auto, auto) {
      ++runs;
      return Process{};
    };
    const auto r = execute(true, false, s);
    QCOMPARE(r.code, 0);
    QVERIFY(r.message.contains("No stable release"));
    QCOMPARE(fetches, 1);
    QCOMPARE(runs, 0);
  }
};
QTEST_GUILESS_MAIN(UpdateTest)
#include "test_update.moc"