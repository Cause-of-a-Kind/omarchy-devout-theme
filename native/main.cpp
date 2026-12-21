#include "controller.h"
#include "integration.h"
#include "renderer.h"
#include "store.h"
#include "update.h"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QRegularExpression>
#include <QWindow>
#include <QTextStream>
using namespace Devout;
int main(int argc, char **argv) {
  // Updating must not initialize QPA/QML, theme assets or private quote state.
  if (argc > 1 && QByteArray(argv[1]) == "update") {
    QCoreApplication app(argc, argv);
    return Update::command(app.arguments().mid(2));
  }
  bool cli = false;
  for (int i = 1; i < argc; ++i) {
    QString a = QString::fromLocal8Bit(argv[i]);
    if (QStringList{"--list", "--status", "--render", "--install-integration", "--install-shortcuts",
                    "--uninstall-integration", "--allow-config-symlinks",
                    "--help", "-h", "--version", "-v"}
            .contains(a))
      cli = true;
  }
  if (cli)
    qputenv("QT_QPA_PLATFORM", "offscreen");
  if (cli || qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen") {
    // Desktop GTK platform themes may try to connect to a display even with
    // the offscreen QPA plugin. CLI modes do not need a desktop theme.
    qunsetenv("QT_QPA_PLATFORMTHEME");
  }
  qputenv("QML_DISABLE_DISK_CACHE", "1");
  QGuiApplication app(argc, argv);
  app.setApplicationName("Devout");
  app.setOrganizationName("coak");
  app.setDesktopFileName("org.coak.Devout");
  app.setApplicationVersion("0.2.3");
  QQuickStyle::setStyle("Basic");
  QCommandLineParser p;
  p.setApplicationDescription(
      "Devout wallpaper & words. Opening and rendering never apply wallpaper.\n"
      "For explicit native companion updates: devout update --help");
  p.addHelpOption();
  p.addVersionOption();
  p.addOption({"theme", "Read-only theme input root", "directory",
               QDir::homePath() + "/.config/omarchy/themes/devout"});
  p.addOption({"state", "Legacy-compatible private state root", "directory",
               QDir::homePath() + "/.local/share/devout"});
  p.addOption({"scene", "Scene identifier", "id"});
  p.addOption({"quote", "Quote ID or none", "id"});
  p.addOption({"target-size",
               "Quote render canvas in physical pixels (render only)",
               "WIDTHxHEIGHT"});
  for (auto name : {"list", "status", "render", "install-integration", "install-shortcuts",
                    "uninstall-integration"})
    p.addOption({name, QString("Explicit ") + name + " mode"});
  p.addOption({"allow-config-symlinks", "Explicitly authorize safe config-leaf "
                                        "symlinks on integration install"});
  try {
    if (!p.parse(app.arguments()))
      throw std::runtime_error(p.errorText().toStdString());
    if (p.isSet("help")) {
      QTextStream(stdout) << p.helpText();
      return 0;
    }
    if (p.isSet("version")) {
      QTextStream(stdout) << "Devout 0.2.3\n";
      return 0;
    }
    int modes = 0;
    for (auto n : {"list", "status", "render", "install-integration", "install-shortcuts",
                   "uninstall-integration"})
      if (p.isSet(n))
        ++modes;
    if (modes > 1 || !p.positionalArguments().isEmpty())
      throw std::runtime_error(
          "Choose one mode; positional arguments are not accepted");
    if (p.isSet("allow-config-symlinks") && !p.isSet("install-integration") && !p.isSet("install-shortcuts"))
      throw std::runtime_error(
          "--allow-config-symlinks requires --install-integration or --install-shortcuts");
    QSize targetSize;
    if (p.isSet("target-size")) {
      const auto match =
          QRegularExpression("^([1-9][0-9]{0,4})x([1-9][0-9]{0,4})$")
              .match(p.value("target-size"));
      if (!p.isSet("render") || !match.hasMatch() ||
          match.captured(1).toInt() > 16384 ||
          match.captured(2).toInt() > 16384)
        throw std::runtime_error("--target-size requires --render and "
                                 "WIDTHxHEIGHT (1-16384 per side)");
      targetSize = QSize(match.captured(1).toInt(), match.captured(2).toInt());
    }
    if (p.isSet("install-shortcuts")) {
      DesktopIntegration::installShortcuts(QDir::homePath(),
                                           p.isSet("allow-config-symlinks"));
      QTextStream(stdout) << "Devout shortcuts installed\n";
      return 0;
    }
    if (p.isSet("install-integration")) {
      DesktopIntegration::install(QDir::homePath(),
                                  p.isSet("allow-config-symlinks"));
      QTextStream(stdout) << "Devout integration installed\n";
      return 0;
    }
    if (p.isSet("uninstall-integration")) {
      DesktopIntegration::uninstall(QDir::homePath());
      QTextStream(stdout) << "Devout integration uninstalled\n";
      return 0;
    }
    QuoteRenderer::initializeFonts();
    Store store(p.value("theme"), p.value("state"));
    store.targetSize = targetSize;
    if (p.isSet("status")) {
      QTextStream(stdout) << QJsonDocument(store.read()).toJson();
      return 0;
    }
    if (p.isSet("list")) {
      QJsonArray quotes{QJsonObject{{"id", "none"}, {"reference", "No quote"}}};
      for (auto v : store.library()) {
        auto q = v.toObject();
        q["id"] = Store::identifier(q);
        quotes.append(q);
      }
      QTextStream(stdout) << QJsonDocument(QJsonObject{{"scenes", store.scenes},
                                                       {"quotes", quotes}})
                                 .toJson();
      return 0;
    }
    auto selected = store.read()["selection"].toObject();
    QString scene =
        p.isSet("scene")
            ? p.value("scene")
            : selected.value("scene").toString(
                  store.scenes.isEmpty()
                      ? QString()
                      : store.scenes.first().toObject()["id"].toString());
    QString quote = p.isSet("quote") ? p.value("quote")
                                     : selected.value("quote").toString("none");
    if (!p.isSet("quote")) {
      try {
        store.quote(quote);
      } catch (...) {
        quote = "none";
      }
    }
    if (p.isSet("render")) {
      QTextStream(stdout) << store.render(scene, quote, store.footer()) << "\n";
      return 0;
    }
    Controller controller(store);
    if (p.isSet("scene")) {
      store.source(scene);
      controller.chooseScene(scene);
    }
    if (p.isSet("quote")) {
      store.quote(quote);
      controller.requestQuote(quote);
    }
    QQmlApplicationEngine engine;
    auto provider = new PreviewProvider;
    controller.setProvider(provider);
    engine.addImageProvider("preview", provider);
    engine.rootContext()->setContextProperty("devout", &controller);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
      throw std::runtime_error("Cannot initialize embedded Devout interface");
    auto window = qobject_cast<QWindow *>(engine.rootObjects().first());
    if (!window)
      throw std::runtime_error("Cannot detect Devout window monitor");
    controller.attachWindow(window);
    auto result = app.exec();
    controller.setProvider(nullptr);
    return result;
  } catch (const std::exception &e) {
    QTextStream(stderr) << "Devout: " << e.what() << "\n";
    return 1;
  }
}
