// SPDX-License-Identifier: MIT
// Developer-only capture of the production QML, not a replacement UI.
#include "../controller.h"
#include "../renderer.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonDocument>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>
#include <iostream>
#include <sys/stat.h>
using namespace Devout;
namespace {
void require(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}
QByteArray read(const QString &path) {
  QFile f(path);
  require(f.open(QIODevice::ReadOnly), "Cannot read capture input");
  return f.readAll();
}
QString sha(const QByteArray &bytes) {
  return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}
void write(const QString &path, const QByteArray &bytes) {
  QFile f(path);
  require(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "Cannot write capture output");
  require(f.write(bytes) == bytes.size(), "Short capture write");
}
QJsonObject saveImage(const QString &dir, const QString &name, const QImage &image) {
  require(!image.isNull(), "Empty screenshot");
  const auto path = dir + "/" + name;
  require(image.save(path, "PNG"), "PNG write failed");
  QImageReader reader(path);
  auto decoded = reader.read();
  require(!decoded.isNull() && decoded.size() == image.size(), "PNG decode failed");
  return {{"file", name}, {"width", image.width()}, {"height", image.height()},
          {"sha256", sha(read(path))}, {"bytes", double(QFileInfo(path).size())}};
}
}
int main(int argc, char **argv) {
  try {
    require(argc == 3, "Usage: devout-screenshots ABSOLUTE_THEME_ROOT ABSOLUTE_OUTPUT_DIR");
    umask(0077);
    const auto tmp = qEnvironmentVariable("TMPDIR");
    require(!tmp.isEmpty() && QDir(tmp).isAbsolute() && QDir(tmp).exists(), "An existing absolute private TMPDIR is required");
    QTemporaryDir privateRoot(tmp + "/devout-public-capture-XXXXXX");
    require(privateRoot.isValid(), "Cannot create private capture root");
    const QString theme = QFileInfo(QString::fromLocal8Bit(argv[1])).canonicalFilePath();
    const QString out = QString::fromLocal8Bit(argv[2]);
    require(!theme.isEmpty() && QDir(out).isAbsolute(), "Use absolute theme and output paths");
    require(QDir().mkpath(out), "Cannot create output directory");
    const QString home = privateRoot.path() + "/home";
    require(QDir().mkpath(home), "Cannot create capture HOME");
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + "/config").toUtf8());
    qputenv("XDG_DATA_HOME", (home + "/data").toUtf8());
    qputenv("XDG_CACHE_HOME", (home + "/cache").toUtf8());
    qputenv("XDG_RUNTIME_DIR", privateRoot.path().toUtf8());
    qunsetenv("DISPLAY"); qunsetenv("WAYLAND_DISPLAY");
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qputenv("QT_QUICK_BACKEND", "software");
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    qputenv("QT_SCALE_FACTOR", "1");
    QGuiApplication app(argc, argv);
    app.setApplicationName("Devout public screenshot capture");
    QuoteRenderer::initializeFonts();
    const QString stateDir = privateRoot.path() + "/state";
    require(QDir().mkpath(stateDir), "Cannot create fixture state");
    const QByteArray fixture = R"({"custom":[],"selection":{"scene":"clouds","quote":"John 8:12"},"footer":"TO GOD BE THE GLORY"})";
    write(stateDir + "/state.json", fixture);
    Store store(theme, stateDir);
    require(store.scenes.size() == 3 && store.presets.size() == 4, "Expected the public three-scene/four-preset manifests");
    QJsonObject sources;
    for (const auto &value : store.scenes) {
      auto scene = value.toObject();
      const auto relative = scene["file"].toString();
      sources[relative] = sha(read(theme + "/" + relative));
    }
    // A nonexistent executable in our owned temporary root prevents any desktop
    // command even if future capture code accidentally attempted Apply.
    Controller controller(store, nullptr, privateRoot.path() + "/NO-DESKTOP-BACKEND", privateRoot.path() + "/NO-BACKGROUND");
    QQmlApplicationEngine engine;
    auto provider = new PreviewProvider;
    controller.setProvider(provider);
    engine.addImageProvider("preview", provider);
    engine.rootContext()->setContextProperty("devout", &controller);
    engine.load(QUrl("qrc:/Main.qml"));
    require(!engine.rootObjects().isEmpty(), "Production embedded Main.qml failed to load");
    auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    require(window, "Production root is not a QQuickWindow");
    window->resize(1280, 1080);
    QElapsedTimer timer; timer.start();
    while ((controller.busy() || !controller.canApply()) && timer.elapsed() < 30000)
      QTest::qWait(30);
    require(!controller.busy() && controller.canApply() && !controller.previewUrl().isEmpty(), "Preview did not reach a valid settled state");
    require(controller.sceneId() == "clouds" && controller.quoteId() == "John 8:12" && !controller.dirty() && !controller.footerDirty(), "Fixture selection did not load unchanged");
    QSize previewSize;
    const auto preview = provider->requestImage("", &previewSize, {});
    require(previewSize == QSize(3840,2160), "Preview is not a full-resolution native render");
    require(preview == store.renderDraft("clouds", store.quote("John 8:12"), QuoteRenderer::defaultFooter()), "Preview does not match the real native renderer");
    QTest::qWait(350); // Allow the real QML image and layout to paint after publication.
    for (const auto *name : {"quoteText", "footerText", "applyWallpaper"}) {
      auto item = window->findChild<QQuickItem *>(QString::fromLatin1(name));
      require(item, "Expected production control missing");
      const auto top = item->mapToScene(QPointF()).y();
      require(top >= 0 && top + item->height() <= window->height(), "Capture clips a required control");
    }
    QJsonArray outputs;
    outputs.append(saveImage(out, "companion.png", window->grabWindow()));
    // Editorial contact sheet: actual native image-only renders at unchanged
    // aspect ratio, plus a larger native styled render. Only labels/margins are composed.
    QImage overview(1440, 1296, QImage::Format_RGB32);
    overview.fill(QColor("#0c1424"));
    QPainter painter(&overview);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setPen(QColor("#d9bc7f"));
    painter.setFont(QFont("Cinzel Decorative", 24));
    painter.drawText(QRect(36,24,1368,48), Qt::AlignLeft | Qt::AlignVCenter, "DEVOUT");
    painter.setFont(QFont("Liberation Sans", 12));
    painter.setPen(QColor("#a2afc2"));
    painter.drawText(QRect(36,78,1368,28), "Three scenes. Your words, or room for stillness.");
    int i = 0;
    for (const auto &value : store.scenes) {
      auto scene = value.toObject();
      const auto original = QImage(theme + "/" + scene["file"].toString());
      const auto rendered = store.renderDraft(scene["id"].toString(), {}, QuoteRenderer::defaultFooter());
      require(rendered == original, "Image-only render altered the approved scene");
      const auto styled = store.renderDraft(scene["id"].toString(), store.quote("John 8:12"), QuoteRenderer::defaultFooter());
      outputs.append(saveImage(out, scene["id"].toString() + "-quote.png", styled.scaled(1440,810,Qt::KeepAspectRatio,Qt::SmoothTransformation)));
      painter.drawImage(QRect(36 + i*464, 132, 440, 248), rendered);
      painter.setPen(QColor("#f0e8d8"));
      painter.drawText(QRect(36 + i*464,392,440,28), scene["title"].toString());
      ++i;
    }
    painter.setPen(QColor("#d9bc7f"));
    painter.setFont(QFont("Liberation Sans", 12));
    painter.drawText(QRect(36,446,1368,28), "ABOVE THE CLOUDS  /  JOHN 8:12 · KJV");
    painter.drawImage(QRect(36,490,1368, 770), preview);
    painter.end();
    outputs.append(saveImage(out, "theme-overview.png", overview));
    require(read(stateDir + "/state.json") == fixture, "Capture changed fixture state");
    for (auto it = sources.begin(); it != sources.end(); ++it)
      require(sha(read(theme + "/" + it.key())) == it.value().toString(), "Capture changed source artwork");
    require(!QFile::exists(stateDir + "/generated") && !QFile::exists(stateDir + "/.lock"), "Capture unexpectedly wrote runtime output");
    QJsonObject report{{"qt", qVersion()}, {"outputs", outputs}, {"source_sha256", sources},
      {"fixture_state_unchanged", true}, {"source_artwork_unchanged", true},
      {"preview_matches_native_renderer", true}, {"backend_calls", 0},
      {"capture", "QQuickWindow::grabWindow; embedded production Main.qml; offscreen software"}};
    write(out + "/capture-manifest.json", QJsonDocument(report).toJson());
    std::cout << QJsonDocument(report).toJson().constData();
    controller.setProvider(nullptr);
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "Capture failed: " << e.what() << '\n';
    return 1;
  }
}
