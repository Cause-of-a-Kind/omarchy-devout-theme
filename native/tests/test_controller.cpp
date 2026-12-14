#include "../controller.h"
#include "../renderer.h"
#include <QProcess>
#include <QProcessEnvironment>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QTemporaryDir>
#include <QtTest>
using namespace Devout;
class ControllerTest : public QObject {
  Q_OBJECT
private slots:
  void initTestCase() { QuoteRenderer::initializeFonts(); }
  void monitorChangesFencePreviewAndApply() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") +
                    "/devout-monitor-controller-XXXXXX");
    if (!qEnvironmentVariableIsSet("DEVOUT_MONITOR_CHILD")) {
      QFile config(d.path() + "/screen.json");
      QVERIFY(config.open(QIODevice::WriteOnly));
      config.write(
          R"({"screens":[{"name":"fixture","width":1920,"height":1200},{"name":"fixture-secondary","x":1920,"width":1920,"height":1200}]})");
      config.close();
      for (auto scale : {"1", "1.25", "2"}) {
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("DEVOUT_MONITOR_CHILD", "1");
        env.insert("QT_SCALE_FACTOR", scale);
        env.insert("QT_QPA_PLATFORM",
                   "offscreen:configfile=" + config.fileName());
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(),
                    {"monitorChangesFencePreviewAndApply"});
        QVERIFY(child.waitForFinished(60000));
        QVERIFY2(child.exitStatus() == QProcess::NormalExit &&
                     child.exitCode() == 0,
                 (child.readAllStandardOutput() + child.readAllStandardError())
                     .constData());
      }
      return;
    }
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
    QFile backend(d.path() + "/backend");
    QVERIFY(backend.open(QIODevice::WriteOnly));
    backend.write(("#!/bin/sh\nif [ \"$2\" = current ]; then printf devout; "
                   "else ln -sfn -- \"$4\" '" +
                   d.path() + "/background'; fi\n")
                      .toUtf8());
    backend.close();
    QVERIFY(backend.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                                   QFile::ExeOwner));
    Store s(d.path(), d.path() + "/state");
    auto id = s.saveQuote("", {{"text", "Be still"},
                               {"reference", ""},
                               {"translation", ""},
                               {"dropcap", true}});
    Controller c(s, nullptr, backend.fileName(), d.path() + "/background");
    PreviewProvider provider;
    c.setProvider(&provider);
    c.requestQuote(id);
    QSet<QByteArray> stamps;
    for (auto size : {QSize(1920, 1200), QSize(3840, 2400), QSize(3840, 2160),
                      QSize(1920, 1080)}) {
      c.setTargetSize(size);
      QVERIFY(!c.canApply());
      QVERIFY(c.previewFingerprint().isEmpty());
      auto before = s.read();
      c.apply();
      QCOMPARE(s.read(), before);
      QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
      QSize actual;
      auto preview = provider.requestImage("", &actual, {});
      QCOMPARE(actual, size);
      s.targetSize = size;
      QCOMPARE(preview, s.renderDraft("s", s.quote(id), c.footer()));
      QCOMPARE(c.previewFingerprint(),
               s.fingerprint("s", s.quote(id), c.footer()));
      stamps.insert(c.previewFingerprint());
      c.apply();
      QCOMPARE(QImage(d.path() + "/background"), preview);
    }
    QCOMPARE(stamps.size(), 4);
    // A display event queued while the synchronous backend is waiting must be
    // consumed and fence dispatch. No selection preference may be committed.
    auto beforeTargetChange = s.read();
    QVERIFY(backend.open(QIODevice::WriteOnly | QIODevice::Truncate));
    backend.write(("#!/bin/sh\nif [ \"$2\" = current ]; then sleep 0.1; printf "
                   "devout; else ln -sfn -- \"$4\" '" +
                   d.path() + "/background'; fi\n")
                      .toUtf8());
    backend.close();
    auto oldBackground = QFileInfo(d.path() + "/background").symLinkTarget();
    QTimer::singleShot(20, &c, [&c] { c.setTargetSize({3840, 2400}); });
    c.apply();
    QCOMPARE(s.read(), beforeTargetChange);
    QCOMPARE(QFileInfo(d.path() + "/background").symLinkTarget(),
             oldBackground);
    QVERIFY(c.status().contains("target changed"));
    QVERIFY(!c.canApply());
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    // Replace an in-flight render; only the newest target may publish or Apply.
    c.setTargetSize({1920, 1200});
    QTest::qWait(185);
    c.setTargetSize({3840, 2400});
    c.setTargetSize({1920, 1200});
    c.setTargetSize({3840, 2400});
    QVERIFY(!c.canApply());
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    QSize actual;
    provider.requestImage("", &actual, {});
    QCOMPARE(actual, QSize(3840, 2400));
    c.setTargetSize({0, 0});
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    QVERIFY(!c.canApply());
    QVERIFY(c.previewUrl().isEmpty());
    QQmlApplicationEngine engine;
    auto monitorProvider = new PreviewProvider;
    c.setProvider(monitorProvider);
    engine.addImageProvider("preview", monitorProvider);
    engine.rootContext()->setContextProperty("devout", &c);
    engine.load(QUrl("qrc:/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    c.attachWindow(window);
    QVERIFY(!c.canApply());
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    QVERIFY2(c.canApply(), qPrintable(c.status()));
    auto screen = window->screen();
    QVERIFY(screen);
    const auto logical = screen->geometry().size();
    const auto dpr = screen->devicePixelRatio();
    const QSize physical(qRound(logical.width() * dpr),
                         qRound(logical.height() * dpr));
    QCOMPARE(physical, QSize(1920, 1200));
    monitorProvider->requestImage("", &actual, {});
    QCOMPARE(actual, physical);
    auto stamp = c.previewFingerprint();
    window->resize(900, 600); // Editor size is NOT the wallpaper target.
    QTest::qWait(20);
    QCOMPARE(c.previewFingerprint(), stamp);
    QVERIFY(QMetaObject::invokeMethod(screen, "geometryChanged",
                                      Qt::DirectConnection,
                                      Q_ARG(QRect, screen->geometry())));
    QVERIFY(!c.canApply());
    QVERIFY(c.previewFingerprint().isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    monitorProvider->requestImage("", &actual, {});
    QCOMPARE(actual, physical);
    QCOMPARE(QGuiApplication::screens().size(), 2);
    auto secondScreen = QGuiApplication::screens().at(1);
    QVERIFY(window->screen() != secondScreen);
    window->setScreen(secondScreen);
    QVERIFY(!c.canApply());
    QVERIFY(c.previewFingerprint().isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    monitorProvider->requestImage("", &actual, {});
    QCOMPARE(actual, physical);
    auto targetLabel = window->findChild<QQuickItem *>("targetComposition");
    QVERIFY(targetLabel);
    QCOMPARE(targetLabel->property("text").toString(), c.targetDescription());
    QTest::qWait(100);
    QVERIFY(window->grabWindow().save(
        qEnvironmentVariable("TMPDIR") + "/devout-monitor-dpr" +
        qEnvironmentVariable("QT_SCALE_FACTOR") + ".png"));
    c.setProvider(nullptr);
  }
  void qmlStarts() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-qml-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(
        R"([{"id":"s","title":"Above the Clouds","file":"art.png","quote_style":"devout-gold"},{"id":"storm","title":"Majesty in the Storm","file":"art.png","quote_style":"devout-storm"},{"id":"thorns","title":"Crown of Thorns","file":"art.png","quote_style":"devout-monochrome"}])");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    QImage im(3840, 2160, QImage::Format_RGB32);
    im.fill(Qt::darkBlue);
    QVERIFY(im.save(d.path() + "/art.png"));
    Store s(d.path(), d.path() + "/state");
    Controller c(s);
    QVERIFY(c.sceneList()
                .first()
                .toMap()
                .value("thumbnail")
                .toString()
                .startsWith("file:"));
    QQmlApplicationEngine engine;
    auto provider = new PreviewProvider;
    c.setProvider(provider);
    engine.addImageProvider("preview", provider);
    engine.rootContext()->setContextProperty("devout", &c);
    engine.load(QUrl("qrc:/Main.qml"));
    QVERIFY2(!engine.rootObjects().isEmpty(), "Embedded QML must instantiate");
    auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    auto targetLabel=window->findChild<QQuickItem *>("targetComposition");
    QVERIFY(targetLabel);
    QCOMPARE(targetLabel->property("text").toString(),c.targetDescription());
    window->resize(1024, 680);
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    QVERIFY(!QFile::exists(s.state));
    c.requestNew();
    c.setText("<img src=\"https://invalid/track\">Be still");
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    auto before = c.previewUrl();
    auto checkbox = window->findChild<QQuickItem *>("dropcap");
    QVERIFY(checkbox);
    auto point =
        checkbox
            ->mapToScene(QPointF(checkbox->width() / 2, checkbox->height() / 2))
            .toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
    QVERIFY(!c.dropcap());
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    QVERIFY(c.previewUrl() != before);
    QVERIFY(!c.canApply());
    QVERIFY(!QFile::exists(s.state));
    auto apply = window->findChild<QQuickItem *>("applyWallpaper");
    QVERIFY(apply);
    QVERIFY(apply->mapToScene(QPointF()).y() + apply->height() <=
            window->height());
    auto add = window->findChild<QQuickItem *>("addQuote"),
         remove = window->findChild<QQuickItem *>("removeQuote");
    QVERIFY(add && remove);
    QVERIFY(remove->mapToScene(QPointF()).y() >=
            add->mapToScene(QPointF()).y() + add->height());
    QCOMPARE(add->width(), remove->width());
    QTest::qWait(100);
    auto shot = window->grabWindow();
    QVERIFY(!shot.isNull());
    QVERIFY(shot.save(qEnvironmentVariable("TMPDIR") +
                      "/devout-native-qml-680.png"));
    auto scroll = window->findChild<QObject *>("editorScroll");
    QVERIFY(scroll);
    auto content = scroll->property("contentItem").value<QObject *>();
    QVERIFY(content);
    auto maximum = content->property("contentHeight").toDouble() -
                   content->property("height").toDouble();
    QVERIFY(maximum > 0);
    QVERIFY(content->setProperty("contentY", maximum));
    QTest::qWait(100);
    auto footerField = window->findChild<QQuickItem *>("footerText");
    QVERIFY(footerField);
    auto fy = footerField->mapToScene(QPointF()).y();
    QVERIFY(fy >= 0 && fy + footerField->height() < window->height());
    QVERIFY(window->grabWindow().save(qEnvironmentVariable("TMPDIR") +
                                      "/devout-native-qml-680-footer.png"));
    auto preset = window->findChild<QQuickItem *>("footerPreset");
    QVERIFY(preset);
    auto presetPoint =
        preset->mapToScene(QPointF(preset->width() / 2, preset->height() / 2))
            .toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, presetPoint);
    QTest::qWait(100);
    QVERIFY(window->grabWindow().save(qEnvironmentVariable("TMPDIR") +
                                      "/devout-native-qml-footer-menu.png"));
    QTest::keyClick(window, Qt::Key_Escape);
    window->close();
    QVERIFY(window->isVisible());
    QVERIFY(!c.confirmation().isEmpty());
    c.cancelConfirmation();
    QVERIFY(window->isVisible());
    c.save();
    c.requestQuote("none");
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    window->close();
    QTRY_VERIFY(!window->isVisible());
    c.setProvider(nullptr);
  }
  void explicitApplyUsesFreshSavedSnapshot() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") +
                    "/devout-controller-apply-XXXXXX");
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
    image.fill(Qt::darkBlue);
    QVERIFY(image.save(d.path() + "/art.png"));
    QFile executable(d.path() + "/backend");
    QVERIFY(executable.open(QIODevice::WriteOnly));
    executable.write(("#!/bin/sh\nif [ \"$2\" = current ]; then printf devout; "
                      "else ln -sfn -- \"$4\" '" +
                      d.path() + "/background'; fi\n")
                         .toUtf8());
    executable.close();
    QVERIFY(executable.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                                      QFile::ExeOwner));
    Store s(d.path(), d.path() + "/state");
    Controller c(s, nullptr, executable.fileName(), d.path() + "/background");
    c.requestNew();
    c.setText("Be still");
    c.setFooter("A private closing line");
    c.apply();
    QVERIFY(!QFile::exists(s.state));
    c.save();
    c.saveFooter();
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    c.apply();
    QCOMPARE(s.read()["selection"].toObject()["quote"].toString(), c.quoteId());
    QCOMPARE(s.footer(), QString("A private closing line"));
    Controller reopened(s);
    QCOMPARE(reopened.quoteId(), c.quoteId());
    QCOMPARE(reopened.text(), c.text());
    QCOMPARE(reopened.footer(), c.footer());
    auto before = s.read();
    image.fill(Qt::red);
    QVERIFY(image.save(d.path() + "/art.png"));
    c.apply();
    QVERIFY(c.status().contains("changed"));
    QCOMPARE(s.read(), before);
    QVERIFY(!c.canApply());
    c.chooseScene("s");
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    auto changed = s.quote(c.quoteId());
    changed["text"] = "Externally changed saved words";
    s.saveQuote(c.quoteId(), changed);
    auto externallyChanged = s.read();
    c.apply();
    QVERIFY(c.status().contains("changed"));
    QCOMPARE(s.read(), externallyChanged);
    QVERIFY(!c.canApply());
  }
  void unknownSavedSelectionIsReadOnlyFallback() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-fallback-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"s\",\"file\":\"art.png\",\"quote_style\":\"devout-"
            "gold\"}]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    QDir(d.path()).mkdir("state");
    f.setFileName(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray original =
        "{\"custom\":[],\"selection\":{\"scene\":\"missing\",\"quote\":"
        "\"missing\"},\"schema\":42,\"future\":[1,2]}";
    f.write(original);
    f.close();
    Store s(d.path(), d.path() + "/state");
    {
      Controller c(s);
      QCOMPARE(c.sceneId(), QString("s"));
      QCOMPARE(c.quoteId(), QString("none"));
      QVERIFY(!c.dirty());
    }
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), original);
  }
  void newestPreviewWinsAndWorkerClosesSafely() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-worker-XXXXXX");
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
    image.fill(Qt::darkBlue);
    QVERIFY(image.save(d.path() + "/art.png"));
    Store s(d.path(), d.path() + "/state");
    PreviewProvider provider;
    {
      Controller c(s);
      c.setProvider(&provider);
      c.requestNew();
      c.setText("First pending text");
      QTest::qWait(185);
      for (int i = 0; i < 30; ++i) {
        c.setText("Newest words " + QString::number(i));
        QTest::qWait(12);
      }
      QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
      QVERIFY(!c.previewUrl().isEmpty());
      QVERIFY(!c.canApply());
      QSize actual;
      auto rendered = provider.requestImage("", &actual, {});
      QCOMPARE(actual, QSize(3840, 2160));
      QCOMPARE(rendered, s.renderDraft("s",
                                       {{"text", c.text()},
                                        {"reference", ""},
                                        {"translation", ""},
                                        {"dropcap", true}},
                                       c.footer()));
      QVERIFY(!QFile::exists(s.state));
      c.setText("Closing while renderer is active");
      QTest::qWait(185);
    }
    QVERIFY(!QFile::exists(s.state));
  }
  void draftSurvivesSceneAndNeedsSave() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") +
                    "/devout-controller-XXXXXX");
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(
        "[{\"id\":\"a\",\"file\":\"art.png\",\"quote_style\":\"devout-gold\"},{"
        "\"id\":\"b\",\"file\":\"art.png\",\"quote_style\":\"devout-storm\"}]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    QImage im(3840, 2160, QImage::Format_RGB32);
    im.fill(Qt::darkBlue);
    QVERIFY(im.save(d.path() + "/art.png"));
    Store s(d.path(), d.path() + "/state");
    QuoteRenderer::initializeFonts();
    Controller c(s);
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    QVERIFY(!QFile::exists(s.state));
    c.setText("<img src=\"https://invalid/track\">Be still");
    c.setReference("Optional reference");
    c.setTranslation("WEB");
    c.setFooter("A draft closing line");
    c.chooseScene("b");
    QCOMPARE(c.reference(), QString("Optional reference"));
    QCOMPARE(c.translation(), QString("WEB"));
    QCOMPARE(c.footer(), QString("A draft closing line"));
    QCOMPARE(c.text(), QString("<img src=\"https://invalid/track\">Be still"));
    QVERIFY(c.dirty());
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    QVERIFY(!c.canApply());
    c.save();
    QVERIFY(!c.dirty());
    auto id = c.quoteId();
    QVERIFY(id.startsWith("custom-"));
    QVERIFY(c.footerDirty());
    c.saveFooter();
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    QCOMPARE(c.previewFingerprint(),
             s.fingerprint(c.sceneId(), s.quote(id), c.footer()));
    Controller reopened(s);
    reopened.requestQuote(id);
    QCOMPARE(reopened.quoteId(), id);
    QCOMPARE(reopened.reference(), c.reference());
    QCOMPARE(reopened.translation(), c.translation());
    QCOMPARE(s.quote(id)["text"].toString(), c.text());
    c.setDropcap(false);
    QVERIFY(c.dirty());
    QVERIFY(!c.requestQuote("none"));
    QVERIFY(c.confirmation().contains("Discard"));
    c.cancelConfirmation();
    QCOMPARE(c.quoteId(), id);
    c.setText("");
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    QVERIFY(!c.canApply());
    QVERIFY(c.previewUrl().isEmpty());
    auto previous = s.read();
    c.setText("Recovered words");
    c.setFooter(QString(81, 'X'));
    c.saveFooter();
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    QVERIFY(c.previewUrl().isEmpty());
    QVERIFY(!c.canApply());
    QCOMPARE(s.read(), previous);
  }
  void malformedStateDoesNotAbortOpenQml() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") + "/devout-qml-state-XXXXXX");
    QVERIFY(d.isValid());
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"s\",\"file\":\"art.png\",\"quote_style\":\"devout-gold\"}]");
    f.close();
    f.setFileName(d.path() + "/verses.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[]");
    f.close();
    QImage image(3840, 2160, QImage::Format_RGB32);
    image.fill(Qt::darkBlue);
    QVERIFY(image.save(d.path() + "/art.png"));
    QDir(d.path()).mkdir("state");
    f.setFileName(d.path() + "/state/state.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray original = "{\"custom\":[],\"selection\":null,\"future\":7}";
    f.write(original);
    f.close();
    Store s(d.path(), d.path() + "/state");
    Controller c(s);
    QQmlApplicationEngine engine;
    auto provider = new PreviewProvider;
    c.setProvider(provider);
    engine.addImageProvider("preview", provider);
    engine.rootContext()->setContextProperty("devout", &c);
    engine.load(QUrl("qrc:/Main.qml"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("{");
    f.close();
    QCOMPARE(c.quoteList().size(), 1);
    QCOMPARE(c.footers().first(), QString(""));
    QVERIFY(!c.canApply());
    c.setText("Unsaved draft");
    QTest::qWait(50);
    QCOMPARE(c.text(), QString("Unsaved draft"));
    QVERIFY(c.status().contains("Invalid state"));
    QVERIFY(!c.canApply());
    auto apply = window->findChild<QQuickItem *>("applyWallpaper");
    QVERIFY(apply);
    QCOMPARE(apply->property("enabled").toBool(), false);
    QString visible;
    for (auto *item : window->findChildren<QQuickItem *>()) {
      auto text = item->property("text").toString();
      if (text.contains("Invalid state"))
        visible = text;
    }
    QVERIFY2(!visible.isEmpty(), qPrintable(c.status()));
    c.save();
    c.apply();
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), QByteArray("{"));
    f.close();
    QCOMPARE(c.text(), QString("Unsaved draft"));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(original);
    f.close();
    c.setReference("Psalm");
    QCOMPARE(c.text(), QString("Unsaved draft"));
    QCOMPARE(c.reference(), QString("Psalm"));
    QVERIFY(!c.status().contains("Invalid state"));
    c.save();
    QVERIFY(c.quoteId().startsWith("custom-"));
    QCOMPARE(c.text(), QString("Unsaved draft"));
    QCOMPARE(s.quote(c.quoteId())["text"].toString(), QString("Unsaved draft"));
    QCOMPARE(s.quote(c.quoteId())["reference"].toString(), QString("Psalm"));
    QCOMPARE(s.read()["future"].toInt(), 7);
    c.setProvider(nullptr);
  }
  void directorySyncUncertaintyKeepsEditorIdentity() {
    QTemporaryDir d(qEnvironmentVariable("TMPDIR") +
                    "/devout-controller-dirsync-XXXXXX");
    QVERIFY(d.isValid());
    if (!qEnvironmentVariableIsSet("DEVOUT_CTRL_DIRSYNC_CHILD")) {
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
      env.insert("DEVOUT_CTRL_DIRSYNC_CHILD", "1");
      env.insert("LD_PRELOAD", d.path() + "/probe.so");
      env.insert("QT_QPA_PLATFORM", "offscreen");
      env.insert("QT_FATAL_WARNINGS", "1");
      child.setProcessEnvironment(env);
      child.start(QCoreApplication::applicationFilePath(),
                  {"directorySyncUncertaintyKeepsEditorIdentity"});
      QVERIFY(child.waitForFinished(60000));
      QVERIFY2(child.exitCode() == 0,
               (child.readAllStandardOutput() + child.readAllStandardError())
                   .constData());
      return;
    }
    QFile f(d.path() + "/scenes.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"id\":\"s\",\"file\":\"art.png\",\"quote_style\":\"devout-gold\"}]");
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
    f.write("{\"custom\":[],\"selection\":null}");
    f.close();
    Store s(d.path(), d.path() + "/state");
    Controller c(s);
    c.requestNew();
    c.setText("Committed draft");
    c.setReference("Exact");
    qputenv("DEVOUT_SYNC_SCOPE", QFile::encodeName(s.state));
    qputenv("DEVOUT_FAIL_DIRSYNC", "1");
    c.save();
    QVERIFY(c.status().contains("uncertain"));
    QVERIFY(c.quoteId().startsWith("custom-"));
    QCOMPARE(s.library().size(), 1);
    QCOMPARE(Store::identifier(s.library().at(0).toObject()), c.quoteId());
    QCOMPARE(c.text(), QString("Committed draft"));
    QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 10000);
    QVERIFY(!c.canApply());
    qunsetenv("DEVOUT_FAIL_DIRSYNC");
    c.setText("Retried same editor");
    c.save();
    QCOMPARE(c.quoteId(), Store::identifier(s.library().at(0).toObject()));
    QCOMPARE(s.library().size(), 1);
    QCOMPARE(s.quote(c.quoteId())["text"].toString(),
             QString("Retried same editor"));
    QCOMPARE(s.quote(c.quoteId())["reference"].toString(), QString("Exact"));
    QVERIFY(!c.status().contains("uncertain"));
    QTRY_VERIFY_WITH_TIMEOUT(c.canApply(), 10000);
    qputenv("DEVOUT_FAIL_DIRSYNC", "1");
    c.setFooter("Uncertain closing line");
    c.saveFooter();
    QVERIFY(c.status().contains("uncertain"));
    QVERIFY(s.customFooters().contains("Uncertain closing line"));
    QVERIFY(!c.canApply());
    qunsetenv("DEVOUT_FAIL_DIRSYNC");
    c.saveFooter();
    QCOMPARE(s.customFooters().count("Uncertain closing line"), 1);
    QVERIFY(!c.status().contains("uncertain"));
  }
};
QTEST_MAIN(ControllerTest)
#include "test_controller.moc"
