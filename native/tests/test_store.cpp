#include "../renderer.h"
#include "../store.h"
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QtTest>
#include <fcntl.h>
#include <future>
#include <sys/file.h>
#include <unistd.h>
class StoreTest : public QObject {
  Q_OBJECT
private slots:
  void initTestCase() { Devout::QuoteRenderer::initializeFonts(); }
  void marketplaceBuiltinsRenderWithoutRepositoryAssets() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-marketplace-builtins-XXXXXX");
    QVERIFY(d.isValid());
    QVERIFY(QDir().mkpath(d.path() + "/theme/backgrounds"));
    QImage image(3840, 2160, QImage::Format_RGB32);
    image.fill(Qt::darkBlue);
    for (const auto name : {"03-in-stillness.png", "05-stillness-and-majesty.png",
                            "06-crown-of-thorns.png"})
      QVERIFY(image.save(d.path() + "/theme/backgrounds/" + name));
    Devout::Store store(d.path() + "/theme", d.path() + "/state");
    QCOMPARE(store.scenes.size(), 3);
    QCOMPARE(store.presets.size(), 4);
    for (const auto value : store.scenes) {
      const auto id = value.toObject()["id"].toString();
      QCOMPARE(store.renderDraft(id, {}, ""), image);
      QVERIFY(!store.renderDraft(id, store.quote("Psalms 23:1"), "").isNull());
    }
    QVERIFY(!QFileInfo::exists(store.state));
    QVERIFY(!QFileInfo::exists(store.theme + "/scenes.json"));
    QVERIFY(!QFileInfo::exists(store.theme + "/verses.json"));
  }
  void marketplaceBackgroundsWorkWithoutRootManifests() {
    const auto repo = qEnvironmentVariable("DEVOUT_TEST_THEME");
    if (repo.isEmpty())
      QSKIP("Set DEVOUT_TEST_THEME for real approved marketplace artwork qualification.");
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-marketplace-XXXXXX");
    QVERIFY(d.isValid());
    QFile manifest(repo + "/scenes.json"), verses(repo + "/verses.json");
    QVERIFY(manifest.open(QIODevice::ReadOnly));
    QVERIFY(verses.open(QIODevice::ReadOnly));
    const auto expectedScenes = QJsonDocument::fromJson(manifest.readAll()).array();
    const auto expectedPresets = QJsonDocument::fromJson(verses.readAll()).array();
    const QStringList backgrounds{"03-in-stillness.png", "05-stillness-and-majesty.png",
                                  "06-crown-of-thorns.png"};
    const auto theme = d.path() + "/theme";
    QVERIFY(QDir().mkpath(theme + "/backgrounds"));
    for (const auto &name : backgrounds)
      QVERIFY(QFile::copy(repo + "/backgrounds/" + name, theme + "/backgrounds/" + name));
    QVERIFY(QFile::copy(repo + "/colors.toml", theme + "/colors.toml"));
    QVERIFY(QFile::copy(repo + "/README.md", theme + "/README.md"));
    QVERIFY(QFile::copy(repo + "/LICENSE", theme + "/LICENSE"));
    // This is the registry's installed-file shape: no root metadata or scenes/.
    Devout::Store store(theme, d.path() + "/private-state");
    QCOMPARE(store.presets, expectedPresets); // Exact public strings and legacy IDs.
    QCOMPARE(store.scenes.size(), expectedScenes.size());
    for (qsizetype i = 0; i < expectedScenes.size(); ++i) {
      auto expected = expectedScenes[i].toObject();
      const auto id = expected["id"].toString();
      QFile original(repo + "/" + expected["file"].toString());
      QVERIFY(original.open(QIODevice::ReadOnly));
      const auto raw = original.readAll();
      expected["file"] = "backgrounds/" + backgrounds[i];
      QCOMPARE(store.scenes[i].toObject(), expected);
      const auto source = store.source(id);
      QCOMPARE(source.second, theme + "/backgrounds/" + backgrounds[i]);
      QFile installed(source.second);
      QVERIFY(installed.open(QIODevice::ReadOnly));
      QCOMPARE(installed.readAll(), raw); // Verified artwork mapping, not name guessing.
      const auto quoteId = Devout::Store::identifier(expectedPresets[0].toObject());
      QVERIFY(!store.renderDraft(id, store.quote(quoteId), "").isNull());
      QVERIFY(!QFileInfo::exists(store.state)); // Opening/preview never materialize assets/state.
    }
    const auto result = store.render("clouds", "none", "");
    QVERIFY(result.startsWith(store.state + "/generated/"));
    QFile output(result), original(theme + "/backgrounds/" + backgrounds[0]);
    QVERIFY(output.open(QIODevice::ReadOnly));
    QVERIFY(original.open(QIODevice::ReadOnly));
    QCOMPARE(output.readAll(), original.readAll());
    QVERIFY(!QFileInfo::exists(theme + "/scenes.json"));
    QVERIFY(!QFileInfo::exists(theme + "/verses.json"));
    QVERIFY(!QFileInfo::exists(theme + "/scenes"));
    QCOMPARE(QDir(theme).entryList(QDir::Files, QDir::Name), QStringList({"LICENSE", "README.md", "colors.toml"}));
  }
  void explicitManifestProblemsDoNotUseDefaults_data() {
    QTest::addColumn<QString>("mode");
    for (const auto mode : {"missing-scenes", "missing-verses", "invalid-scenes",
                            "invalid-verses", "dangling-scenes", "dangling-verses"})
      QTest::newRow(mode) << QString(mode);
  }
  void explicitManifestProblemsDoNotUseDefaults() {
    QFETCH(QString, mode);
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-explicit-XXXXXX");
    QVERIFY(d.isValid());
    for (const auto &name : {QString("scenes"), QString("verses")}) {
      const auto path = d.path() + "/" + name + ".json";
      if (mode == "missing-" + name || mode.startsWith("dangling-"))
        continue;
      QFile manifest(path);
      QVERIFY(manifest.open(QIODevice::WriteOnly));
      manifest.write(mode == "invalid-" + name ? "not JSON" : "[]");
    }
    if (mode.startsWith("dangling-")) {
      const auto name = mode.mid(QString("dangling-").size());
      QVERIFY(QFile::link(d.path() + "/absent", d.path() + "/" + name + ".json"));
    }
    QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                             Devout::Store(d.path(), d.path() + "/state"));
    QVERIFY(!QFileInfo::exists(d.path() + "/state"));
  }
  void explicitSceneManifestNeverSubstitutesBackgrounds() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-custom-scene-XXXXXX");
    QVERIFY(d.isValid());
    QFile scenes(d.path() + "/scenes.json"), presets(d.path() + "/verses.json");
    QVERIFY(scenes.open(QIODevice::WriteOnly));
    scenes.write(R"([{"id":"clouds","file":"scenes/clouds.png","quote_style":"devout-gold","custom":"retained"}])");
    scenes.close();
    QVERIFY(presets.open(QIODevice::WriteOnly));
    presets.write("[]");
    presets.close();
    QVERIFY(QDir().mkpath(d.path() + "/backgrounds"));
    QImage image(32, 32, QImage::Format_RGB32);
    image.fill(Qt::blue);
    QVERIFY(image.save(d.path() + "/backgrounds/03-in-stillness.png"));
    Devout::Store store(d.path(), d.path() + "/state");
    QVERIFY(store.presets.isEmpty());
    QCOMPARE(store.scenes.size(), 1);
    QCOMPARE(store.scenes[0].toObject()["custom"].toString(), QString("retained"));
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, store.source("clouds"));
    QVERIFY(QDir().mkpath(d.path() + "/scenes"));
    image.fill(Qt::red);
    QVERIFY(image.save(d.path() + "/scenes/clouds.png"));
    QCOMPARE(store.source("clouds").second, d.path() + "/scenes/clouds.png");
    QCOMPARE(store.renderDraft("clouds", {}, ""), image);
    QVERIFY(!QFileInfo::exists(store.state));
  }
  void marketplaceScenesStillRequireContainedFiles() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-marketplace-source-XXXXXX");
    QVERIFY(d.isValid());
    QVERIFY(QDir().mkpath(d.path() + "/theme/backgrounds"));
    Devout::Store store(d.path() + "/theme", d.path() + "/state");
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, store.source("clouds"));
    QFile outside(d.path() + "/outside.png");
    QVERIFY(outside.open(QIODevice::WriteOnly));
    outside.write("outside");
    outside.close();
    QVERIFY(QFile::link(outside.fileName(), d.path() + "/theme/backgrounds/03-in-stillness.png"));
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, store.source("clouds"));
    QVERIFY(!QFileInfo::exists(store.state));
  }
  void monitorTargetBindsDraftRenderAndApply() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") +
                    "/devout-monitor-store-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(R"([{"id":"s","file":"art.png","quote_style":"devout-gold"}])");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    QImage source(3840, 2160, QImage::Format_RGB32);
    source.fill(Qt::darkBlue);
    QVERIFY(source.save(d.path() + "/art.png"));
    Devout::Store s(d.path(), d.path() + "/state");
    auto id = s.saveQuote("", {{"text", "Be still"},
                               {"reference", ""},
                               {"translation", ""},
                               {"dropcap", true}});
    auto q = s.quote(id);
    QFile backend(d.path() + "/backend");
    QVERIFY(backend.open(QIODevice::WriteOnly));
    backend.write(("#!/bin/sh\nif [ \"$2\" = current ]; then printf devout; "
                   "else ln -sfn -- \"$4\" '" +
                   d.path() + "/background'; fi\n")
                      .toUtf8());
    backend.close();
    QVERIFY(backend.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                                   QFile::ExeOwner));
    s.targetSize = QSize(1920, 1200);
    auto beforeGuard = s.read();
    int checks = 0;
    QVERIFY_THROWS_EXCEPTION(
        std::runtime_error,
        s.apply("s", id, "", s.fingerprint("s", q, ""), backend.fileName(),
                d.path() + "/background", [&] { return ++checks < 2; }));
    QCOMPARE(s.read(), beforeGuard);
    QVERIFY(!QFileInfo::exists(d.path() + "/background"));
    QCOMPARE(checks, 2);
    // If ownership changes during the dispatched backend command, never save
    // a successful selection receipt (the global wallpaper may already change).
    checks = 0;
    QVERIFY_THROWS_EXCEPTION(
        std::runtime_error,
        s.apply("s", id, "", s.fingerprint("s", q, ""), backend.fileName(),
                d.path() + "/background", [&] { return ++checks < 3; }));
    QCOMPARE(checks, 3);
    QCOMPARE(s.read(), beforeGuard);
    QVERIFY(QFileInfo(d.path() + "/background").isSymLink());
    QVERIFY(QFile::remove(d.path() + "/background"));
    QSet<QByteArray> identities;
    for (auto size : {QSize(1920, 1200), QSize(3840, 2400), QSize(3840, 2160),
                      QSize(1920, 1080)}) {
      s.targetSize = size;
      auto stamp = s.fingerprint("s", q, "");
      identities.insert(stamp);
      auto draft = s.renderDraft("s", q, "");
      QCOMPARE(draft.size(), size);
      auto path = s.render("s", id, "");
      QVERIFY(path.contains(QString(stamp)));
      QCOMPARE(QImage(path), draft);
      QCOMPARE(s.apply("s", id, "", stamp, backend.fileName(),
                       d.path() + "/background"),
               path);
      QCOMPARE(QImage(d.path() + "/background"), draft);
      auto before = s.read();
      s.targetSize = QSize(1600, 1000);
      QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                               s.apply("s", id, "", stamp, backend.fileName(),
                                       d.path() + "/background"));
      QCOMPARE(s.read(), before);
      s.targetSize = size;
      auto clean = s.render("s", "none", "");
      QFile original(d.path() + "/art.png"), copy(clean);
      QVERIFY(original.open(QIODevice::ReadOnly));
      QVERIFY(copy.open(QIODevice::ReadOnly));
      QCOMPARE(copy.readAll(), original.readAll());
    }
    QCOMPARE(identities.size(), 4);
  }
  void stableSavePreservesUnknown() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-save-XXXXXX");
    QDir(d.path()).mkdir("theme");
    for (auto n : {"scenes", "verses"}) {
      QFile f(d.path() + "/theme/" + n + ".json");
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("[]");
    }
    QDir(d.path()).mkdir("state");
    QFile f(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("{\"custom\":[],\"selection\":null,\"future\":{\"ok\":42}}");
    f.close();
    Devout::Store s(d.path() + "/theme", d.path() + "/state");
    QJsonObject q{{"text", "Be still"},
                  {"reference", ""},
                  {"translation", ""},
                  {"dropcap", true}};
    auto id = s.saveQuote("", q);
    q["text"] = "Be kind";
    q["id"] = "intruder";
    QCOMPARE(s.saveQuote(id, q), id);
    QCOMPARE(s.library().size(), 1);
    QCOMPARE(s.quote(id)["text"].toString(), QString("Be kind"));
    QCOMPARE(s.read()["future"].toObject()["ok"].toInt(), 42);
    QCOMPARE(QFile::permissions(f.fileName()) &
                 (QFile::ReadOther | QFile::WriteOther | QFile::ReadGroup |
                  QFile::WriteGroup),
             QFile::Permissions{});
  }
  void presetsArePrivateAndRemovable() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-preset-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"p\",\"text\":\"Original\",\"reference\":\"\","
            "\"translation\":\"\",\"dropcap\":true}]");
    f.close();
    Devout::Store s(d.path(), d.path() + "/state");
    auto original = f.size();
    auto q = s.quote("p");
    q["text"] = "Private";
    s.saveQuote("p", q);
    QCOMPARE(f.size(), original);
    QCOMPARE(s.quote("p")["text"].toString(), QString("Private"));
    s.removeQuote("p");
    QVERIFY(s.library().isEmpty());
    QCOMPARE(s.library(true).size(), 1);
    s.saveFooter("A closing line");
    QCOMPARE(s.customFooters(), QStringList{"A closing line"});
  }
  void renderIsRawAndDraftMemoryOnly() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-render-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"s\",\"file\":\"art.png\",\"quote_style\":\"devout-"
            "gold\"}]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    QImage art(3840, 2160, QImage::Format_RGB32);
    art.fill(Qt::darkBlue);
    QVERIFY(art.save(d.path() + "/art.png"));
    Devout::Store s(d.path(), d.path() + "/state");
    QVERIFY(!s.renderDraft("s", {}, "").isNull());
    QVERIFY(!QFile::exists(s.state));
    auto target = s.render("s", "none", "");
    QFile source(d.path() + "/art.png"), output(target);
    QVERIFY(source.open(QIODevice::ReadOnly));
    QVERIFY(output.open(QIODevice::ReadOnly));
    QCOMPARE(source.readAll(), output.readAll());
    QVERIFY(!QFile::exists(s.state + "/state.json"));
  }
  void applyVerifiesBackendAndFreshness() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-apply-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"s\",\"file\":\"art.png\",\"quote_style\":\"devout-"
            "gold\"}]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    QImage im(3840, 2160, QImage::Format_RGB32);
    im.fill(Qt::blue);
    QVERIFY(im.save(d.path() + "/art.png"));
    Devout::Store s(d.path(), d.path() + "/state");
    QFile backend(d.path() + "/backend");
    QVERIFY(backend.open(QIODevice::WriteOnly));
    backend.write(("#!/bin/sh\nif [ \"$2\" = current ]; then printf devout; "
                   "else ln -sfn -- \"$4\" '" +
                   d.path() + "/background'; fi\n")
                      .toUtf8());
    backend.close();
    QVERIFY(backend.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                                   QFile::ExeOwner));
    auto fp = s.fingerprint("s", {}, "");
    auto path = s.apply("s", "none", "", fp, backend.fileName(),
                        d.path() + "/background");
    QCOMPARE(QFileInfo(d.path() + "/background").symLinkTarget(), path);
    QCOMPARE(s.read()["selection"].toObject()["scene"].toString(),
             QString("s"));
    im.fill(Qt::red);
    QVERIFY(im.save(d.path() + "/art.png"));
    QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                             s.apply("s", "none", "", fp, backend.fileName(),
                                     d.path() + "/background"));
    QCOMPARE(s.read()["selection"].toObject()["path"].toString(), path);
  }
  void legacyPresetWithoutDropcapRenders() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-legacy-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"s\",\"file\":\"art.png\",\"quote_style\":\"devout-"
            "gold\"}]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"reference\":\"John\",\"text\":\"Be still\"}]");
    f.close();
    QImage im(3840, 2160, QImage::Format_RGB32);
    im.fill(Qt::blue);
    QVERIFY(im.save(d.path() + "/art.png"));
    Devout::Store s(d.path(), d.path() + "/state");
    QVERIFY(!s.renderDraft("s", s.quote("John"), "").isNull());
    QVERIFY(!QFile::exists(s.state));
  }
  void malformedStateCannotBeOverwritten() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-schema-XXXXXX");
    for (auto n : {"scenes", "verses"}) {
      QFile f(d.path() + "/" + n + ".json");
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("[]");
    }
    QDir(d.path()).mkdir("state");
    QFile f(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray raw = "{\"custom\":\"future-format\",\"selection\":null}";
    f.write(raw);
    f.close();
    Devout::Store s(d.path(), d.path() + "/state");
    QJsonObject q{{"text", "Still"},
                  {"reference", ""},
                  {"translation", ""},
                  {"dropcap", true}};
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, s.saveQuote("", q));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), raw);
  }
  void saveUsesLegacyPosixFlock() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-flock-XXXXXX");
    for (auto n : {"scenes", "verses"}) {
      QFile f(d.path() + "/" + n + ".json");
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("[]");
    }
    QDir(d.path()).mkdir("state");
    auto state = d.path() + "/state";
    int fd = ::open(QFile::encodeName(state + "/.lock").constData(),
                    O_CREAT | O_WRONLY, 0600);
    QVERIFY(fd >= 0);
    QCOMPARE(::flock(fd, LOCK_EX), 0);
    Devout::Store s(d.path(), state);
    auto future = std::async(std::launch::async, [s]() mutable {
      return s.saveQuote("", {{"text", "Wait"},
                              {"reference", ""},
                              {"translation", ""},
                              {"dropcap", true}});
    });
    bool blocked = future.wait_for(std::chrono::milliseconds(150)) ==
                   std::future_status::timeout;
    ::flock(fd, LOCK_UN);
    ::close(fd);
    auto id = future.get();
    QVERIFY(blocked);
    QCOMPARE(s.quote(id)["text"].toString(), QString("Wait"));
  }
  void invalidFieldsNeverWrite_data() {
    QTest::addColumn<QJsonObject>("q");
    QJsonObject good{{"text", "Be still"},
                     {"reference", ""},
                     {"translation", ""},
                     {"dropcap", true}};
    auto add = [&](const char *name, QString key, QJsonValue value) {
      auto q = good;
      q[key] = value;
      QTest::newRow(name) << q;
    };
    add("empty", "text", "");
    add("long", "text", QString(1801, 'a'));
    add("reference", "reference", QString(121, 'r'));
    add("version", "translation", QString(41, 'v'));
    add("multiline-version", "translation", "A\nB");
    add("strict-boolean", "dropcap", 1);
    add("strict-text", "text", 42);
  }
  void invalidFieldsNeverWrite() {
    QFETCH(QJsonObject, q);
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-invalid-XXXXXX");
    for (auto n : {"scenes", "verses"}) {
      QFile f(d.path() + "/" + n + ".json");
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("[]");
    }
    Devout::Store s(d.path(), d.path() + "/state");
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, s.saveQuote("", q));
    QVERIFY(!QFile::exists(s.state));
  }
  void backendRefusalPreservesSelection_data() {
    QTest::addColumn<QString>("mode");
    for (auto mode : {"wrong-theme", "command-error", "regular-file",
                      "copied-target", "mutated-target", "missing-link"})
      QTest::newRow(mode) << QString(mode);
  }
  void backendRefusalPreservesSelection() {
    QFETCH(QString, mode);
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-backend-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"s\",\"file\":\"art.png\",\"quote_style\":\"devout-"
            "gold\"}]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    QImage image(3840, 2160, QImage::Format_RGB32);
    image.fill(Qt::blue);
    QVERIFY(image.save(d.path() + "/art.png"));
    QDir(d.path()).mkdir("state");
    f.setFileName(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray previous =
        "{\"custom\":[],\"selection\":{\"scene\":\"old\",\"quote\":\"none\","
        "\"path\":\"previous\"},\"future\":true}";
    f.write(previous);
    f.close();
    QString body = "#!/bin/sh\nif [ \"$2\" = current ]; then printf " +
                   QString(mode == "wrong-theme" ? "other" : "devout") +
                   "; exit 0; fi\n";
    auto link = d.path() + "/background";
    if (mode == "command-error")
      body += "exit 1\n";
    else if (mode == "regular-file")
      body += "cp -- \"$4\" '" + link + "'\n";
    else if (mode == "copied-target")
      body += "cp -- \"$4\" '" + d.path() + "/copy'; ln -s -- '" + d.path() +
              "/copy' '" + link + "'\n";
    else if (mode == "mutated-target")
      body += "printf corrupted > \"$4\"; ln -s -- \"$4\" '" + link + "'\n";
    else
      body += "exit 0\n";
    QFile backend(d.path() + "/backend");
    QVERIFY(backend.open(QIODevice::WriteOnly));
    backend.write(body.toUtf8());
    backend.close();
    QVERIFY(backend.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                                   QFile::ExeOwner));
    Devout::Store s(d.path(), d.path() + "/state");
    auto fp = s.fingerprint("s", {}, "");
    QVERIFY_THROWS_EXCEPTION(
        std::runtime_error,
        s.apply("s", "none", "", fp, backend.fileName(), link));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), previous);
  }
  void malformedManifestIsNotAnEmptyLibrary() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-manifest-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("{\"future\":[]}");
    f.close();
    QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                             Devout::Store(d.path(), d.path() + "/state"));
    QVERIFY(!QFile::exists(d.path() + "/state"));
  }
  void unknownCustomAndOverrideKeysSurviveSave() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-unknown-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"p\",\"text\":\"Preset\",\"reference\":\"\"}]");
    f.close();
    QDir(d.path()).mkdir("state");
    f.setFileName(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(
        "{\"schema\":{\"future\":99},\"selection\":null,\"custom\":[{\"id\":"
        "\"c\",\"text\":\"Old\",\"reference\":\"\",\"future\":{\"keep\":true}}]"
        ",\"preset_overrides\":{\"p\":{\"future\":[1,2,3]}}}");
    f.close();
    Devout::Store s(d.path(), d.path() + "/state");
    QJsonObject q{{"text", "New"},
                  {"reference", ""},
                  {"translation", ""},
                  {"dropcap", false}};
    s.saveQuote("c", q);
    s.saveQuote("p", q);
    auto data = s.read();
    QCOMPARE(data["schema"].toObject()["future"].toInt(), 99);
    QCOMPARE(s.quote("c")["future"].toObject()["keep"].toBool(), true);
    QCOMPARE(
        data["preset_overrides"].toObject()["p"].toObject()["future"].toArray(),
        QJsonArray({1, 2, 3}));
    s.removeQuote("c");
    QCOMPARE(s.library().size(), 1);
    QCOMPARE(s.library(true).size(), 2);
  }
  void atomicStateSyncFailurePreservesJson() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") +
                    "/devout-sync-error-XXXXXX");
    QVERIFY(d.isValid());
    if (!qEnvironmentVariableIsSet("DEVOUT_SYNC_CHILD")) {
      QFile code(d.path() + "/probe.c");
      QVERIFY(code.open(QIODevice::WriteOnly));
      code.write(R"C(#define _GNU_SOURCE
#include <dlfcn.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
int fsync(int fd) {
 static int (*real_sync)(int);if(!real_sync)real_sync=dlsym(RTLD_NEXT,"fsync");
 char name[64],path[4096];snprintf(name,sizeof(name),"/proc/self/fd/%d",fd);ssize_t n=readlink(name,path,sizeof(path)-1);if(n<0)return real_sync(fd);path[n]=0;
 const char *scope=getenv("DEVOUT_SYNC_SCOPE");struct stat st;
 if(scope&&strstr(path,scope)==path&&fstat(fd,&st)==0&&!S_ISDIR(st.st_mode)&&getenv("DEVOUT_FAIL_FILE_SYNC")) {
   int out=open(getenv("DEVOUT_SYNC_LOG"),O_WRONLY|O_CREAT|O_TRUNC,0600);if(out>=0){char size[64];int len=snprintf(size,sizeof(size),"%lld",(long long)st.st_size);write(out,size,len);close(out);}errno=EIO;return -1;
 }
 return real_sync(fd);
}
)C");
      code.close();
      QProcess compiler;
      compiler.start("gcc", {"-shared", "-fPIC", "-o", d.path() + "/probe.so",
                             code.fileName(), "-ldl"});
      QVERIFY(compiler.waitForFinished(20000));
      QCOMPARE(compiler.exitCode(), 0);
      QProcess child;
      auto env = QProcessEnvironment::systemEnvironment();
      env.insert("DEVOUT_SYNC_CHILD", "1");
      env.insert("LD_PRELOAD", d.path() + "/probe.so");
      child.setProcessEnvironment(env);
      child.start(QCoreApplication::applicationFilePath(),
                  {"atomicStateSyncFailurePreservesJson"});
      QVERIFY(child.waitForFinished(20000));
      QVERIFY2(child.exitCode() == 0,
               child.readAllStandardOutput().constData());
      return;
    }
    for (auto n : {"scenes", "verses"}) {
      QFile f(d.path() + "/" + n + ".json");
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("[]");
    }
    QDir(d.path()).mkdir("state");
    QFile f(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray original = "{\"custom\":[],\"selection\":null,\"future\":42}";
    f.write(original);
    f.close();
    QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner));
    Devout::Store s(d.path(), d.path() + "/state");
    qputenv("DEVOUT_SYNC_SCOPE", QFile::encodeName(s.state));
    qputenv("DEVOUT_SYNC_LOG", QFile::encodeName(d.path() + "/sync.log"));
    qputenv("DEVOUT_FAIL_FILE_SYNC", "1");
    QVERIFY_THROWS_EXCEPTION(
        std::runtime_error,
        s.saveQuote("", {{"text", "Do not lose existing data"},
                         {"reference", ""},
                         {"translation", ""},
                         {"dropcap", true}}));
    qunsetenv("DEVOUT_FAIL_FILE_SYNC");
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), original);
    QFile log(d.path() + "/sync.log");
    QVERIFY(log.open(QIODevice::ReadOnly));
    QVERIFY(log.readAll().toLongLong() > original.size());
  }
  void leafStateSymlinkIsNotFollowed() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-symlink-XXXXXX");
    QVERIFY(d.isValid());
    for (auto n : {"scenes", "verses"}) {
      QFile f(d.path() + "/" + n + ".json");
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("[]");
    }
    QDir(d.path()).mkdir("state");
    QFile notes(d.path() + "/state/app-data.txt");
    QVERIFY(notes.open(QIODevice::WriteOnly));
    notes.write("original-app-data");
    notes.close();
    QByteArray original =
        "{\"custom\":[{\"id\":\"kept\",\"text\":\"Original\",\"reference\":\"\","
        "\"translation\":\"\",\"dropcap\":true}],\"selection\":null,\"future\":42}";
    QFile outside(d.path() + "/outside.json");
    QVERIFY(outside.open(QIODevice::WriteOnly));
    outside.write(original);
    outside.close();
    auto link = d.path() + "/state/state.json";
    QCOMPARE(::symlink(QFile::encodeName(outside.fileName()).constData(),
                       QFile::encodeName(link).constData()),
             0);
    Devout::Store s(d.path(), d.path() + "/state");
    bool refused = false;
    try {
      s.saveQuote("", {{"text", "Edited"},
                       {"reference", ""},
                       {"translation", ""},
                       {"dropcap", true}});
    } catch (const std::exception &) {
      refused = true;
    }
    QVERIFY2(refused, "state.json leaf symlink must not be followed");
    QVERIFY(outside.open(QIODevice::ReadOnly));
    QCOMPARE(outside.readAll(), original);
    QVERIFY(QFileInfo(link).isSymLink());
    QCOMPARE(QFileInfo(link).symLinkTarget(), outside.fileName());
    QVERIFY(notes.open(QIODevice::ReadOnly));
    QCOMPARE(notes.readAll(), QByteArray("original-app-data"));
  }
  void scalarPresetOverrideIsNotErased() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-nested-XXXXXX");
    QVERIFY(d.isValid());
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"p\",\"text\":\"Original\",\"reference\":\"\"},{\"id\":"
            "\"q\",\"reference\":\"Legacy\",\"text\":\"Default\"}]");
    f.close();
    QDir(d.path()).mkdir("state");
    f.setFileName(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray original =
        "{\"custom\":[],\"selection\":null,\"future\":42,\"preset_overrides\":{"
        "\"p\":\"PRIVATE_SENTINEL\",\"q\":{\"future\":[1,2],\"text\":\"Kept\"}}}";
    f.write(original);
    f.close();
    Devout::Store s(d.path(), d.path() + "/state");
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, s.library());
    QVERIFY_THROWS_EXCEPTION(
        std::runtime_error,
        s.saveQuote("p", {{"text", "Edited"},
                          {"reference", ""},
                          {"translation", ""},
                          {"dropcap", true}}));
    QVERIFY_THROWS_EXCEPTION(
        std::runtime_error,
        s.saveQuote("", {{"text", "Other"},
                         {"reference", ""},
                         {"translation", ""},
                         {"dropcap", true}}));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), original);
    QCOMPARE(f.size(), qint64(original.size()));
  }
  void directorySyncUncertaintyRetainsCommittedId() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-dirsync-XXXXXX");
    QVERIFY(d.isValid());
    if (!qEnvironmentVariableIsSet("DEVOUT_DIRSYNC_CHILD")) {
      QFile code(d.path() + "/probe.c");
      QVERIFY(code.open(QIODevice::WriteOnly));
      code.write(R"C(#define _GNU_SOURCE
#include <dlfcn.h>
#include <unistd.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
int fsync(int fd) {
 static int (*real_sync)(int); if(!real_sync) real_sync=dlsym(RTLD_NEXT,"fsync");
 char name[64], path[4096]; snprintf(name,sizeof(name),"/proc/self/fd/%d",fd);
 ssize_t n=readlink(name,path,sizeof(path)-1); if(n<0) return real_sync(fd); path[n]=0;
 const char *scope=getenv("DEVOUT_SYNC_SCOPE"); struct stat st;
 if(scope && getenv("DEVOUT_FAIL_DIRSYNC") && fstat(fd,&st)==0 && S_ISDIR(st.st_mode)) {
  char resolved[4096], wanted[4096];
  if(realpath(path,resolved) && realpath(scope,wanted) && strcmp(resolved,wanted)==0) {
   errno=EIO; return -1;
  }
 }
 return real_sync(fd);
}
)C");
      code.close();
      QProcess compiler;
      compiler.start("gcc", {"-shared", "-fPIC", "-o", d.path() + "/probe.so",
                             code.fileName(), "-ldl"});
      QVERIFY(compiler.waitForFinished(20000));
      QCOMPARE(compiler.exitCode(), 0);
      QProcess child;
      auto env = QProcessEnvironment::systemEnvironment();
      env.insert("DEVOUT_DIRSYNC_CHILD", "1");
      env.insert("LD_PRELOAD", d.path() + "/probe.so");
      child.setProcessEnvironment(env);
      child.start(QCoreApplication::applicationFilePath(),
                  {"directorySyncUncertaintyRetainsCommittedId"});
      QVERIFY(child.waitForFinished(60000));
      QVERIFY2(child.exitCode() == 0,
               (child.readAllStandardOutput() + child.readAllStandardError())
                   .constData());
      return;
    }
    for (auto n : {"scenes", "verses"}) {
      QFile f(d.path() + "/" + n + ".json");
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("[]");
    }
    QDir(d.path()).mkdir("state");
    QFile f(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray original = "{\"custom\":[],\"selection\":null,\"future\":42}";
    f.write(original);
    f.close();
    Devout::Store s(d.path(), d.path() + "/state");
    qputenv("DEVOUT_SYNC_SCOPE", QFile::encodeName(s.state));
    qputenv("DEVOUT_FAIL_DIRSYNC", "1");
    bool structured = false;
    QString returned, message;
    try {
      s.saveQuote("", {{"text", "Committed once"},
                       {"reference", ""},
                       {"translation", ""},
                       {"dropcap", true}});
    } catch (const Devout::StateDurabilityUncertain &e) {
      structured = true;
      returned = e.committedId;
      message = QString::fromUtf8(e.what());
    } catch (const std::exception &e) {
      message = QString::fromUtf8(e.what());
    }
    QVERIFY2(structured, qPrintable(message));
    QVERIFY(message.contains("uncertain"));
    QVERIFY(!message.contains("not changed", Qt::CaseInsensitive));
    QVERIFY(!message.contains("unchanged", Qt::CaseInsensitive));
    QCOMPARE(s.library().size(), 1);
    QCOMPARE(Devout::Store::identifier(s.library().at(0).toObject()), returned);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(f.readAll() != original);
    f.close();
    qunsetenv("DEVOUT_FAIL_DIRSYNC");
    QCOMPARE(s.saveQuote(returned, {{"text", "Retried exact id"},
                                    {"reference", ""},
                                    {"translation", ""},
                                    {"dropcap", true}}),
             returned);
    QCOMPARE(s.library().size(), 1);
    QCOMPARE(s.quote(returned)["text"].toString(), QString("Retried exact id"));
    QCOMPARE(s.read()["future"].toInt(), 42);
    qputenv("DEVOUT_FAIL_DIRSYNC", "1");
    bool footerUncertain = false;
    QString footerMessage;
    try {
      s.saveFooter("A closing line");
    } catch (const Devout::StateDurabilityUncertain &e) {
      footerUncertain = true;
      footerMessage = QString::fromUtf8(e.what());
    } catch (const std::exception &e) {
      footerMessage = QString::fromUtf8(e.what());
    }
    QVERIFY2(footerUncertain, qPrintable(footerMessage));
    QVERIFY(footerMessage.contains("uncertain"));
    QVERIFY(!footerMessage.contains("not changed", Qt::CaseInsensitive));
    QVERIFY(s.customFooters().contains("A closing line"));
    qunsetenv("DEVOUT_FAIL_DIRSYNC");
    s.saveFooter("A closing line");
    QCOMPARE(s.customFooters().count("A closing line"), 1);
    qputenv("DEVOUT_FAIL_DIRSYNC", "1");
    bool removalUncertain = false;
    try {
      s.removeQuote(returned);
    } catch (const Devout::StateDurabilityUncertain &) {
      removalUncertain = true;
    } catch (const std::exception &) {
    }
    QVERIFY(removalUncertain);
    QVERIFY(s.library().isEmpty());
    QCOMPARE(s.library(true).size(), 1);
    qunsetenv("DEVOUT_FAIL_DIRSYNC");
  }
  void directoryOpenFailureRetainsCommittedId() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-dir-open-XXXXXX");
    QVERIFY(d.isValid());
    for (auto n : {"scenes", "verses"}) {
      QFile f(d.path() + "/" + n + ".json");
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("[]");
    }
    auto state = d.path() + "/state";
    QVERIFY(QDir().mkdir(state));
    QFile f(state + "/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    const QByteArray original =
        "{\"custom\":[],\"selection\":null,\"future\":42}";
    QCOMPARE(f.write(original), qint64(original.size()));
    f.close();
    Devout::Store s(d.path(), state);
    // Owner write/search allows known-file reads and atomic replacement, but
    // genuinely denies the post-rename O_RDONLY directory open.
    QVERIFY(QFile::setPermissions(state, QFile::WriteOwner | QFile::ExeOwner));
    int fd = ::open(QFile::encodeName(state).constData(), O_RDONLY | O_DIRECTORY);
    if (fd >= 0)
      ::close(fd);
    bool structured = false;
    QString id, message;
    const QJsonObject q{{"text", "Committed exactly once"},
                        {"reference", ""},
                        {"translation", ""},
                        {"dropcap", true}};
    try {
      s.saveQuote("", q);
    } catch (const Devout::StateDurabilityUncertain &e) {
      structured = true;
      id = e.committedId;
      message = QString::fromUtf8(e.what());
    } catch (const std::exception &e) {
      message = QString::fromUtf8(e.what());
    }
    // Restore permissions before any assertion/fixture cleanup, even on RED.
    QVERIFY(QFile::setPermissions(
        state, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    QVERIFY2(fd < 0, "fixture must deny actual O_RDONLY directory open");
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(f.readAll() != original);
    f.close();
    QCOMPARE(s.library().size(), 1);
    QVERIFY2(structured, qPrintable(message));
    QVERIFY(id.startsWith("custom-"));
    QCOMPARE(Devout::Store::identifier(s.library().at(0).toObject()), id);
    QVERIFY(message.contains("Cannot open state directory"));
    QVERIFY(message.contains("committed"));
    QVERIFY(message.contains("uncertain"));
    QVERIFY(!message.contains("unchanged", Qt::CaseInsensitive));
    QVERIFY(!message.contains("not changed", Qt::CaseInsensitive));
    QCOMPARE(s.saveQuote(id, q), id);
    QCOMPARE(s.library().size(), 1);
    QCOMPARE(s.quote(id)["text"].toString(), q["text"].toString());
    QCOMPARE(s.read()["future"].toInt(), 42);
  }
  void openingIsReadOnly() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-store-XXXXXX");
    QVERIFY(d.isValid());
    QDir(d.path()).mkdir("theme");
    QFile s(d.path() + "/theme/scenes.json");
    QVERIFY(s.open(QIODevice::WriteOnly));
    s.write("[]");
    s.close();
    QFile v(d.path() + "/theme/verses.json");
    QVERIFY(v.open(QIODevice::WriteOnly));
    v.write("[]");
    v.close();
    Devout::Store store(d.path() + "/theme", d.path() + "/state");
    QCOMPARE(store.read().value("selection"), QJsonValue(QJsonValue::Null));
    QVERIFY(!QFile::exists(d.path() + "/state"));
  }
};
QTEST_MAIN(StoreTest)
#include "test_store.moc"
