#pragma once
#include "store.h"
#include <QFutureWatcher>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QQuickImageProvider>
#include <QScreen>
#include <QThreadPool>
#include <QTimer>
#include <QWindow>
#include <optional>
namespace Devout {
class PreviewProvider : public QQuickImageProvider {
  QMutex mutex;
  QImage image;

public:
  PreviewProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
  void publish(QImage im);
  QImage requestImage(const QString &, QSize *, const QSize &) override;
};
class Controller : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList scenes READ sceneList NOTIFY changed)
  Q_PROPERTY(QVariantList quotes READ quoteList NOTIFY changed)
  Q_PROPERTY(QStringList footers READ footers NOTIFY changed)
  Q_PROPERTY(QString sceneId READ sceneId NOTIFY changed)
  Q_PROPERTY(QString quoteId READ quoteId NOTIFY changed)
  Q_PROPERTY(QString text READ text WRITE setText NOTIFY changed)
  Q_PROPERTY(QString reference READ reference WRITE setReference NOTIFY changed)
  Q_PROPERTY(
      QString translation READ translation WRITE setTranslation NOTIFY changed)
  Q_PROPERTY(bool dropcap READ dropcap WRITE setDropcap NOTIFY changed)
  Q_PROPERTY(QString footer READ footer WRITE setFooter NOTIFY changed)
  Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
  Q_PROPERTY(bool footerDirty READ footerDirty NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(QString status READ status NOTIFY changed)
  Q_PROPERTY(QString previewUrl READ previewUrl NOTIFY changed)
  Q_PROPERTY(QString confirmation READ confirmation NOTIFY changed)
  Q_PROPERTY(QString targetDescription READ targetDescription NOTIFY changed)
  QJsonObject savedQuote_;
  Store store;
  QString backend_, backgroundLink_;
  QString scene_, id_ = "none", text_, reference_, translation_, footer_,
                  savedFooter_, status_, url_, confirmation_, pendingAction_,
                  pendingQuote_;
  bool dropcap_ = true, dirty_ = false, footerDirty_ = false, valid_ = false,
       closing_ = false, running_ = false, uncertain_ = false,
       applying_ = false;
  QString uncertainMessage_;
  mutable QString stateError_;
  mutable QVariantList cachedQuotes_;
  mutable QStringList cachedFooters_;
  quint64 generation = 0;
  QByteArray readyFingerprint;
  QTimer debounce;
  QThreadPool pool;
  struct Job {
    quint64 generation;
    QString scene, footer;
    QJsonObject quote;
    QSize target;
  };
  struct Result {
    quint64 generation;
    QImage image;
    QByteArray fingerprint;
    QString error;
  };
  std::optional<Job> pending;
  QFutureWatcher<Result> watcher;
  PreviewProvider *provider_ = nullptr;
  QPointer<QWindow> window_;
  QPointer<QScreen> targetScreen_;
  QList<QMetaObject::Connection> screenConnections_, windowConnections_;
  bool windowBound_ = false;
  QSize detectedTarget() const;
  bool targetCurrent() const;
  void refreshTarget();
  bool eventFilter(QObject *, QEvent *) override;
  void invalidate();
  void launch(Job);
  void schedule();
  void choose(QString);
  QJsonObject draft() const;
  bool guard(QString action, QString quote = QString());
  void execute(QString action, QString quote = QString());
  bool stateHealthy() const;
  void noteUncertainty(const StateDurabilityUncertain &);
  void notify();

public:
  explicit Controller(Store store, QObject *parent = nullptr,
                      QString backend = "omarchy",
                      QString backgroundLink = QString());
  ~Controller() override;
  void setTargetSize(QSize);
  void attachWindow(QWindow *);
  QString targetDescription() const;
  void setProvider(PreviewProvider *p) { provider_ = p; }
  QVariantList sceneList() const;
  QVariantList quoteList() const;
  QStringList footers() const;
  QString sceneId() const { return scene_; }
  QString quoteId() const { return id_; }
  QString text() const { return text_; }
  QString reference() const { return reference_; }
  QString translation() const { return translation_; }
  bool dropcap() const { return dropcap_; }
  QString footer() const { return footer_; }
  bool dirty() const { return dirty_; }
  bool footerDirty() const { return footerDirty_; }
  bool canApply() const;
  bool busy() const {
    return debounce.isActive() || running_ || pending.has_value();
  }
  QByteArray previewFingerprint() const { return readyFingerprint; }
  QString status() const;
  QString previewUrl() const { return url_; }
  QString confirmation() const { return confirmation_; }
  void setText(QString);
  void setReference(QString);
  void setTranslation(QString);
  void setDropcap(bool);
  void setFooter(QString);
  Q_INVOKABLE void chooseScene(QString);
  Q_INVOKABLE bool requestQuote(QString);
  Q_INVOKABLE bool requestNew();
  Q_INVOKABLE bool requestRemove();
  Q_INVOKABLE bool requestClose();
  Q_INVOKABLE void acceptConfirmation();
  Q_INVOKABLE void cancelConfirmation();
  Q_INVOKABLE void save();
  Q_INVOKABLE void saveFooter();
  Q_INVOKABLE void apply();
signals:
  void changed();
  void closeAccepted();
};
} // namespace Devout
