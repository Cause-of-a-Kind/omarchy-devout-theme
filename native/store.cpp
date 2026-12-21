#include "store.h"
#include "renderer.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QImageReader>
#include <QProcess>
#include <QSaveFile>
#include <QUuid>
#include <cerrno>
#include <fcntl.h>
#include <stdexcept>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
namespace {
void fail(const char *s) { throw std::runtime_error(s); }
struct Lock {
  int fd;
  Lock(QString state) {
    if (!QDir().mkpath(state))
      fail("Cannot create state directory");
    fd = ::open(QFile::encodeName(state + "/.lock").constData(),
                O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0)
      fail("Cannot open state lock");
    if (flock(fd, LOCK_EX)) {
      close(fd);
      fail("Cannot lock state");
    }
  }
  ~Lock() {
    flock(fd, LOCK_UN);
    close(fd);
  }
};
} // namespace

namespace Devout {
static QByteArray bytes(const QString &p) {
  QFile f(p);
  if (!f.open(QIODevice::ReadOnly))
    throw std::runtime_error("Cannot read input file");
  return f.readAll();
}
Store::Store(QString t, QString s)
    : theme(QFileInfo(t).canonicalFilePath()), state(s) {
  if (theme.isEmpty() || !QFileInfo(theme).isDir())
    fail("Theme input directory does not exist");
  auto array = [](const QByteArray &raw) {
    QJsonParseError error;
    auto document = QJsonDocument::fromJson(raw, &error);
    if (error.error != QJsonParseError::NoError || !document.isArray())
      fail("Invalid theme manifest JSON");
    for (auto item : document.array())
      if (!item.isObject())
        fail("Theme manifest entries must be objects");
    return document.array();
  };
  const QFileInfo sceneManifest(theme + "/scenes.json");
  const QFileInfo presetManifest(theme + "/verses.json");
  // Marketplace checkouts retain backgrounds, not companion manifests. Use
  // compiled public defaults only when BOTH manifests are absent. Explicit
  // full-repository/custom data remains authoritative, including read errors.
  if (!sceneManifest.exists() && !sceneManifest.isSymLink() &&
      !presetManifest.exists() && !presetManifest.isSymLink()) {
    scenes = array(R"json([
      {"id":"clouds","title":"Above the Clouds",
       "file":"backgrounds/03-in-stillness.png","text_color":"#FFF5DD",
       "quote_position":"left","quote_style":"devout-gold"},
      {"id":"redeemer","title":"Majesty in the Storm",
       "file":"backgrounds/05-stillness-and-majesty.png","text_color":"#F4F4F4",
       "quote_position":"left","quote_style":"devout-storm"},
      {"id":"thorns","title":"Crown of Thorns",
       "file":"backgrounds/06-crown-of-thorns.png","text_color":"#F4F4F4",
       "quote_position":"left","quote_style":"devout-monochrome"}
    ])json");
    presets = array(R"json([
      {"reference":"John 8:12","text":"Then spake Jesus again unto them, saying, I am the light of the world: he that followeth me shall not walk in darkness, but shall have the light of life.","translation":"KJV"},
      {"reference":"Psalms 23:1","text":"The LORD is my shepherd; I shall not want.","translation":"KJV"},
      {"reference":"Psalms 119:105","text":"Thy word is a lamp unto my feet, and a light unto my path.","translation":"KJV"},
      {"reference":"Romans 15:13","text":"Now the God of hope fill you with all joy and peace in believing, that ye may abound in hope, through the power of the Holy Ghost.","translation":"KJV"}
    ])json");
  } else {
    scenes = array(bytes(sceneManifest.filePath()));
    presets = array(bytes(presetManifest.filePath()));
  }
}
QJsonObject Store::read() const {
  if (!QFile::exists(state + "/state.json"))
    return {{"custom", QJsonArray{}}, {"selection", QJsonValue::Null}};
  QJsonParseError e;
  auto d = QJsonDocument::fromJson(bytes(state + "/state.json"), &e);
  if (e.error != QJsonParseError::NoError || !d.isObject())
    throw std::runtime_error("Invalid state JSON");
  const auto data = d.object();
  if (!data.value("custom").isArray() || (!data.value("selection").isNull() &&
                                          !data.value("selection").isObject()))
    fail("Invalid state schema; original data was not changed");
  for (const auto key : {"removed_quotes", "custom_footers"})
    if (data.contains(key) && !data.value(key).isArray())
      fail("Invalid state collection; original data was not changed");
  if (data.contains("preset_overrides")) {
    if (!data.value("preset_overrides").isObject())
      fail("Invalid private preset overrides");
    const auto overrides = data.value("preset_overrides").toObject();
    for (auto entry = overrides.begin(); entry != overrides.end(); ++entry)
      if (!entry.value().isObject())
        fail("Invalid private preset override entry; original data was not "
             "changed");
  }
  if (data.contains("footer") && !data.value("footer").isString())
    fail("Invalid saved footer");
  for (auto item : data.value("custom").toArray())
    if (!item.isObject() || identifier(item.toObject()).isEmpty())
      fail("Invalid saved quote collection");
  return data;
}

QString Store::identifier(QJsonObject q) {
  return q.value("id").toString(q.value("reference").toString());
}
QJsonArray Store::library(bool all) const {
  auto d = read();
  auto overrides = d["preset_overrides"].toObject();
  auto removed = d["removed_quotes"].toArray();
  QJsonArray out;
  for (auto v : presets) {
    auto q = v.toObject();
    auto id = identifier(q);
    auto o = overrides[id].toObject();
    for (auto i = o.begin(); i != o.end(); ++i)
      q[i.key()] = i.value();
    q["id"] = id;
    if (all || !removed.contains(id))
      out.append(q);
  }
  for (auto q : d["custom"].toArray())
    if (all || !removed.contains(identifier(q.toObject())))
      out.append(q);
  return out;
}
QJsonObject Store::quote(QString id) const {
  if (id == "none")
    return {};
  for (auto q : library())
    if (identifier(q.toObject()) == id)
      return q.toObject();
  fail("Unknown quote");
  return {};
}
bool Store::isPreset(QString id) const {
  for (auto q : presets)
    if (identifier(q.toObject()) == id)
      return true;
  return false;
}
void Store::validateQuote(QJsonObject q) const {
  if (!q["text"].isString() || !q["reference"].isString() ||
      !q["translation"].isString() || !q["dropcap"].isBool())
    fail("Invalid quote field types");
  auto text = q["text"].toString(), ref = q["reference"].toString(),
       version = q["translation"].toString();
  if (text.trimmed().isEmpty() || text.size() > 1800 || ref.size() > 120 ||
      version.size() > 40)
    fail("Quote exceeds text limits");
  for (auto c : text + ref)
    if (c.unicode() < 32 && c != '\n' && c != '\t')
      fail("Unsupported control characters");
  for (auto c : version)
    if (!c.isPrint())
      fail("Version must be one printable line");
  for (auto s : scenes) {
    auto style = s.toObject()["quote_style"].toString();
    if (!style.isEmpty())
      QuoteRenderer::layout(QSize(3840, 2160), q, style);
  }
}
void Store::write(QJsonObject d) const {
  auto path = state + "/state.json";
  struct stat inspected;
  if (::lstat(QFile::encodeName(path).constData(), &inspected) == 0) {
    if (S_ISLNK(inspected.st_mode))
      fail("Refusing to follow state file symlink; original data was not "
           "changed");
  } else if (errno != ENOENT)
    fail("Cannot inspect state file");
  QSaveFile f(path);
  f.setDirectWriteFallback(false);
  if (!f.open(QIODevice::WriteOnly))
    fail("Cannot write state");
  if (!f.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
    fail("Cannot secure state");
  auto raw = QJsonDocument(d).toJson();
  if (f.write(raw) != raw.size() || !f.flush() || ::fsync(f.handle()) ||
      !f.commit())
    fail("Cannot commit state");
  int fd = ::open(QFile::encodeName(state).constData(),
                  O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (fd < 0)
    throw StateDurabilityUncertain(
        QString(), "Cannot open state directory; committed state durability is "
                   "uncertain");
  int r = ::fsync(fd);
  ::close(fd);
  if (r)
    throw StateDurabilityUncertain(
        QString(), "Cannot sync state directory; committed state durability is "
                   "uncertain");
}
QString Store::saveQuote(QString id, QJsonObject q) {
  validateQuote(q);
  q = QJsonObject{{"text", q["text"]},
                  {"reference", q["reference"]},
                  {"translation", q["translation"]},
                  {"dropcap", q["dropcap"]}};
  Lock lock(state);
  auto d = read();
  if (id.isEmpty()) {
    id = "custom-" + QUuid::createUuid().toString(QUuid::Id128);
    q["id"] = id;
    auto custom = d["custom"].toArray();
    custom.append(q);
    d["custom"] = custom;
  } else {
    quote(id);
    if (isPreset(id)) {
      auto overrides = d["preset_overrides"].toObject();
      auto o = overrides[id].toObject();
      for (auto i = q.begin(); i != q.end(); ++i)
        o[i.key()] = i.value();
      overrides[id] = o;
      d["preset_overrides"] = overrides;
    } else {
      auto custom = d["custom"].toArray();
      for (qsizetype i = 0; i < custom.size(); ++i)
        if (identifier(custom[i].toObject()) == id) {
          auto o = custom[i].toObject();
          for (auto j = q.begin(); j != q.end(); ++j)
            o[j.key()] = j.value();
          custom[i] = o;
          break;
        }
      d["custom"] = custom;
    }
  }
  try {
    write(d);
  } catch (const StateDurabilityUncertain &e) {
    throw StateDurabilityUncertain(id, e.what());
  }
  return id;
}

void Store::removeQuote(QString id) {
  Lock lock(state);
  quote(id);
  auto d = read();
  auto removed = d["removed_quotes"].toArray();
  if (!removed.contains(id))
    removed.append(id);
  d["removed_quotes"] = removed;
  try {
    write(d);
  } catch (const StateDurabilityUncertain &e) {
    throw StateDurabilityUncertain(id, e.what());
  }
}
QString Store::footer() const {
  auto text = read().value("footer").toString(QuoteRenderer::defaultFooter());
  QuoteRenderer::validateFooter(text);
  return text;
}
QStringList Store::customFooters() const {
  QStringList out;
  for (auto v : read()["custom_footers"].toArray())
    out.append(v.toString());
  return out;
}
void Store::saveFooter(QString text) {
  QuoteRenderer::validateFooter(text);
  Lock lock(state);
  auto d = read();
  auto lines = d["custom_footers"].toArray();
  if (!text.isEmpty() && !QuoteRenderer::footerPresets().contains(text) &&
      !lines.contains(text))
    lines.append(text);
  d["custom_footers"] = lines;
  write(d);
}

QPair<QJsonObject, QString> Store::source(QString id) const {
  for (auto v : scenes) {
    auto scene = v.toObject();
    if (scene["id"].toString() != id)
      continue;
    auto path =
        QFileInfo(theme + "/" + scene["file"].toString()).canonicalFilePath();
    if (!path.startsWith(theme + "/") || !QFileInfo(path).isFile())
      fail("Scene must be a file inside the theme");
    return {scene, path};
  }
  fail("Unknown scene");
  return {};
}
QByteArray Store::fingerprint(QString scene, QJsonObject q,
                              QString footer) const {
  auto src = source(scene);
  const auto dimensions =
      targetSize == QSize() ? QImageReader(src.second).size() : targetSize;
  return QCryptographicHash::hash(
             bytes(src.second) +
                 QJsonDocument(
                     QJsonArray{src.first, q,
                                q.isEmpty() ? QJsonValue() : QJsonValue(footer),
                                "devout-qt-native-v2-monitor",
                                q.isEmpty() ? QJsonValue()
                                            : QJsonValue(QJsonArray{
                                                  dimensions.width(),
                                                  dimensions.height()})})
                     .toJson(QJsonDocument::Compact),
             QCryptographicHash::Sha256)
      .toHex();
}
QImage Store::renderDraft(QString scene, QJsonObject q, QString footer) const {
  auto src = source(scene);
  QuoteRenderer::validateFooter(footer);
  if (!q.isEmpty()) {
    if (!q.contains("dropcap"))
      q["dropcap"] = true;
    if (!q.contains("translation"))
      q["translation"] = "";
    validateQuote(q);
  }
  QImage image(src.second);
  if (image.isNull())
    fail("Cannot decode scene image");
  return QuoteRenderer::render(image, q, src.first["quote_style"].toString(),
                               footer, targetSize);
}
QString Store::render(QString scene, QString id, QString footer) const {
  auto q = quote(id);
  QuoteRenderer::validateFooter(footer);
  auto src = source(scene);
  auto raw = bytes(src.second);
  auto stamp = fingerprint(scene, q, footer);
  auto folder = state + "/generated";
  if (!QDir().mkpath(folder))
    fail("Cannot create render directory");
  auto target =
      folder + "/" + QString(stamp) +
      (q.isEmpty() ? "." + QFileInfo(src.second).suffix().toLower() : ".png");
  QSaveFile out(target);
  if (!out.open(QIODevice::WriteOnly) ||
      !out.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
    fail("Cannot write rendered image");
  if (q.isEmpty()) {
    if (out.write(raw) != raw.size())
      fail("Cannot copy source image");
  } else if (!renderDraft(scene, q, footer).save(&out, "PNG"))
    fail("Cannot encode rendered image");
  if (!out.flush() || ::fsync(out.handle()) || !out.commit())
    fail("Cannot commit rendered image");
  int directory = ::open(QFile::encodeName(folder).constData(),
                         O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (directory < 0)
    fail("Cannot open generated directory");
  int syncResult = ::fsync(directory);
  ::close(directory);
  if (syncResult)
    fail("Cannot sync generated directory");
  return QFileInfo(target).absoluteFilePath();
}

QString Store::apply(QString scene, QString id, QString footer,
                     QByteArray expected, QString executable, QString link,
                     std::function<bool()> targetCurrent) {
  const auto checkTarget = [&] {
    if (targetCurrent && !targetCurrent())
      fail("Monitor target changed since preview; refresh before Apply");
  };
  checkTarget();
  Lock lock(state);
  auto q = quote(id);
  if (expected.isEmpty() || fingerprint(scene, q, footer) != expected)
    fail("Scene or saved words changed since preview; refresh first");
  auto target = render(scene, id, footer);
  auto targetBytes = bytes(target);
  auto run = [&](QStringList args) {
    QProcess p;
    p.start(executable, args);
    if (!p.waitForStarted(5000))
      fail("Cannot start Omarchy");
    if (!p.waitForFinished(30000)) {
      p.kill();
      p.waitForFinished();
      fail("Omarchy timed out; selection not saved");
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
      fail("Omarchy command failed; selection not saved");
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
  };
  if (run({"theme", "current"}).compare("devout", Qt::CaseInsensitive) != 0)
    fail("Apply is only available while the current theme is Devout");
  checkTarget();
  if (fingerprint(scene, quote(id), footer) != expected)
    fail("Scene changed before Apply");
  run({"theme", "bg", "set", target});
  if (link.isEmpty())
    link = QDir::homePath() + "/.local/state/omarchy/current/background";
  QFileInfo info(link);
  if (!info.isSymLink() ||
      QDir::cleanPath(info.symLinkTarget()) != QDir::cleanPath(target) ||
      bytes(link) != targetBytes || bytes(target) != targetBytes)
    fail("Omarchy did not select the exact rendered background; selection not "
         "saved");
  checkTarget();
  if (fingerprint(scene, quote(id), footer) != expected)
    fail("Scene changed during Apply; selection not saved");
  auto d = read();
  d["selection"] =
      QJsonObject{{"scene", scene}, {"quote", id}, {"path", target}};
  d["footer"] = footer;
  auto lines = d["custom_footers"].toArray();
  if (!footer.isEmpty() && !QuoteRenderer::footerPresets().contains(footer) &&
      !lines.contains(footer))
    lines.append(footer);
  d["custom_footers"] = lines;
  try {
    write(d);
  } catch (const StateDurabilityUncertain &e) {
    throw StateDurabilityUncertain(id, e.what());
  }
  return target;
}
} // namespace Devout
