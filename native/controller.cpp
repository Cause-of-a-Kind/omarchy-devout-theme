#include "controller.h"
#include "renderer.h"
#include <QCoreApplication>
#include <QEvent>
#include <QEventLoop>
#include <QMutexLocker>
#include <QUrl>
#include <QtConcurrent>
namespace Devout {
void PreviewProvider::publish(QImage im) {
  QMutexLocker lock(&mutex);
  image = std::move(im);
}
QImage PreviewProvider::requestImage(const QString &, QSize *size,
                                     const QSize &requested) {
  QMutexLocker lock(&mutex);
  if (size)
    *size = image.size();
  return requested.isValid() ? image.scaled(requested, Qt::KeepAspectRatio,
                                            Qt::SmoothTransformation)
                             : image;
}
Controller::Controller(Store s, QObject *parent, QString backend,
                       QString backgroundLink)
    : QObject(parent), store(std::move(s)), backend_(backend),
      backgroundLink_(backgroundLink) {
  pool.setMaxThreadCount(1);
  debounce.setSingleShot(true);
  debounce.setInterval(180);
  connect(&debounce, &QTimer::timeout, this, &Controller::schedule);
  connect(&watcher, &QFutureWatcher<Result>::finished, this, [this] {
    auto r = watcher.result();
    running_ = false;
    if (closing_)
      return;
    if (r.generation == generation) {
      if (r.error.isEmpty()) {
        if (provider_)
          provider_->publish(r.image);
        url_ = "image://preview/" + QString::number(generation);
        readyFingerprint = r.fingerprint;
        valid_ = true;
        status_ = (dirty_ || footerDirty_)
                      ? "Live draft preview — save before Apply."
                      : "Preview only. Apply when you are ready.";
      } else {
        if (provider_)
          provider_->publish({});
        url_.clear();
        valid_ = false;
        status_ = "Preview unavailable: " + r.error;
      }
    }
    if (pending) {
      auto j = *pending;
      pending.reset();
      launch(j);
    }
    notify();
  });
  if (store.scenes.isEmpty())
    throw std::runtime_error("Theme has no scenes");
  scene_ = store.scenes.first().toObject()["id"].toString();
  auto selection = store.read()["selection"].toObject();
  for (auto v : store.scenes)
    if (v.toObject()["id"] == selection["scene"])
      scene_ = selection["scene"].toString();
  footer_ = savedFooter_ = store.footer();
  QString id = selection.value("quote").toString("none");
  try {
    store.quote(id);
  } catch (...) {
    id = "none";
  }
  choose(id);
}
Controller::~Controller() {
  closing_ = true;
  debounce.stop();
  pending.reset();
  watcher.disconnect(this);
  watcher.waitForFinished();
  pool.waitForDone();
}
QVariantList Controller::sceneList() const {
  QVariantList scenes;
  for (auto entry : store.scenes) {
    auto scene = entry.toObject();
    try {
      scene["thumbnail"] =
          QUrl::fromLocalFile(store.source(scene["id"].toString()).second)
              .toString();
    } catch (const std::exception &) {
      scene["thumbnail"] = "";
    }
    scenes.append(scene.toVariantMap());
  }
  return scenes;
}
QVariantList Controller::quoteList() const {
  auto none = QJsonObject{{"id", "none"},
                          {"reference", "No quote · image only"},
                          {"text", ""}}
                 .toVariantMap();
  try {
    QVariantList out{none};
    for (auto v : store.library()) {
      auto q = v.toObject();
      q["id"] = Store::identifier(q);
      if (q["reference"].toString().isEmpty())
        q["reference"] = q["text"].toString().left(36);
      out.append(q.toVariantMap());
    }
    cachedQuotes_ = out;
    return cachedQuotes_;
  } catch (const std::exception &e) {
    stateError_ = QString::fromUtf8(e.what());
    return cachedQuotes_.isEmpty() ? QVariantList{none} : cachedQuotes_;
  }
}
QStringList Controller::footers() const {
  try {
    QStringList out{""};
    out.append(QuoteRenderer::footerPresets());
    out.append(store.customFooters());
    out.append(store.footer());
    out.removeDuplicates();
    cachedFooters_ = out;
    return cachedFooters_;
  } catch (const std::exception &e) {
    stateError_ = QString::fromUtf8(e.what());
    return cachedFooters_.isEmpty() ? QStringList{QString()} : cachedFooters_;
  }
}
bool Controller::stateHealthy() const {
  try {
    store.read();
    stateError_.clear();
    return true;
  } catch (const std::exception &e) {
    stateError_ = QString::fromUtf8(e.what());
    return false;
  }
}
QString Controller::status() const {
  if (!stateError_.isEmpty())
    return stateError_;
  if (uncertain_)
    return uncertainMessage_;
  return status_;
}
bool Controller::canApply() const {
  return !applying_ && targetCurrent() && stateHealthy() && !uncertain_ &&
         valid_ && !dirty_ && !footerDirty_ && !busy();
}
void Controller::noteUncertainty(const StateDurabilityUncertain &e) {
  uncertain_ = true;
  uncertainMessage_ = QString::fromUtf8(e.what());
  status_ = uncertainMessage_;
}
void Controller::notify() {
  stateHealthy();
  emit changed();
}
QJsonObject Controller::draft() const {
  if (!dirty_)
    return savedQuote_;
  return {{"text", text_},
          {"reference", reference_},
          {"translation", translation_},
          {"dropcap", dropcap_}};
}
void Controller::invalidate() {
  ++generation;
  valid_ = false;
  readyFingerprint.clear();
  pending.reset();
  debounce.start();
  status_ = "Updating live preview… Wallpaper unchanged.";
  notify();
}
void Controller::schedule() {
  Job j{generation, scene_, footer_, draft(), store.targetSize};
  if (running_)
    pending = j;
  else
    launch(j);
  notify();
}
void Controller::launch(Job j) {
  running_ = true;
  auto s = store;
  s.targetSize = j.target;
  watcher.setFuture(QtConcurrent::run(&pool, [s, j] {
    Result r;
    r.generation = j.generation;
    try {
      r.fingerprint = s.fingerprint(j.scene, j.quote, j.footer);
      r.image = s.renderDraft(j.scene, j.quote, j.footer);
      if (s.fingerprint(j.scene, j.quote, j.footer) != r.fingerprint)
        throw std::runtime_error("Scene changed while rendering");
    } catch (const std::exception &e) {
      r.error = QString::fromUtf8(e.what());
    }
    return r;
  }));
}
void Controller::setTargetSize(QSize size) {
  if (store.targetSize == size)
    return;
  store.targetSize = size;
  invalidate();
}
QSize Controller::detectedTarget() const {
  if (!window_ || !window_->screen())
    return {0, 0};
  // Full monitor geometry, not availableGeometry (which excludes desktop bars).
  const auto size = window_->screen()->geometry().size();
  const auto ratio = window_->devicePixelRatio();
  return {qRound(size.width() * ratio), qRound(size.height() * ratio)};
}
bool Controller::targetCurrent() const {
  return !windowBound_ ||
         (window_ && targetScreen_ && window_->screen() == targetScreen_ &&
          detectedTarget() == store.targetSize);
}
QString Controller::targetDescription() const {
  if (store.targetSize == QSize())
    return "Source-size composition";
  return QString("Monitor composition · %1 × %2 px")
      .arg(store.targetSize.width())
      .arg(store.targetSize.height());
}
void Controller::refreshTarget() {
  for (const auto &connection : screenConnections_)
    disconnect(connection);
  screenConnections_.clear();
  targetScreen_ = window_ ? window_->screen() : nullptr;
  if (targetScreen_) {
    screenConnections_ << connect(targetScreen_, &QScreen::geometryChanged,
                                  this, &Controller::refreshTarget)
                       << connect(targetScreen_,
                                  &QScreen::logicalDotsPerInchChanged, this,
                                  &Controller::refreshTarget)
                       << connect(targetScreen_,
                                  &QScreen::physicalDotsPerInchChanged, this,
                                  &Controller::refreshTarget);
  }
  store.targetSize = detectedTarget();
  // Even an equal-sized replacement monitor retires old request ownership.
  invalidate();
}
bool Controller::eventFilter(QObject *object, QEvent *event) {
  if (object == window_ && event->type() == QEvent::DevicePixelRatioChange)
    refreshTarget();
  return QObject::eventFilter(object, event);
}
void Controller::attachWindow(QWindow *window) {
  if (window_)
    window_->removeEventFilter(this);
  for (const auto &connection : windowConnections_)
    disconnect(connection);
  windowConnections_.clear();
  windowBound_ = true;
  window_ = window;
  if (window_) {
    window_->installEventFilter(this);
    windowConnections_ << connect(window_, &QWindow::screenChanged, this,
                                  &Controller::refreshTarget)
                       << connect(window_, &QObject::destroyed, this,
                                  &Controller::refreshTarget);
  }
  refreshTarget();
}
void Controller::choose(QString id) {
  auto q = store.quote(id);
  savedQuote_ = q;
  id_ = id;
  text_ = q["text"].toString();
  reference_ = q["reference"].toString();
  translation_ = q["translation"].toString();
  dropcap_ = q.value("dropcap").toBool(true);
  dirty_ = false;
  invalidate();
}
void Controller::setText(QString v) {
  if (v == text_)
    return;
  text_ = v;
  dirty_ = true;
  invalidate();
}
void Controller::setReference(QString v) {
  if (v == reference_)
    return;
  reference_ = v;
  dirty_ = true;
  invalidate();
}
void Controller::setTranslation(QString v) {
  if (v == translation_)
    return;
  translation_ = v;
  dirty_ = true;
  invalidate();
}
void Controller::setDropcap(bool v) {
  if (v == dropcap_)
    return;
  dropcap_ = v;
  dirty_ = true;
  invalidate();
}
void Controller::setFooter(QString v) {
  if (v == footer_)
    return;
  footer_ = v;
  footerDirty_ = v != savedFooter_;
  invalidate();
}
void Controller::chooseScene(QString id) {
  try {
    store.source(id);
    scene_ = id;
    invalidate();
  } catch (const std::exception &e) {
    status_ = e.what();
    notify();
  }
}
bool Controller::guard(QString action, QString quote) {
  if (dirty_ || footerDirty_ || action == "remove") {
    pendingAction_ = action;
    pendingQuote_ = quote;
    confirmation_ =
        action == "remove"
            ? "Remove this quote? Unsaved edits will be discarded. Saved words "
              "remain private; wallpaper stays unchanged."
            : "Discard unsaved quote and footer changes?";
    notify();
    return false;
  }
  execute(action, quote);
  return true;
}
void Controller::execute(QString action, QString id) {
  try {
    if (action == "close") {
      emit closeAccepted();
      return;
    }
    if (action == "remove") {
      store.removeQuote(id_);
      uncertain_ = false;
      uncertainMessage_.clear();
      footer_ = savedFooter_;
      footerDirty_ = false;
      choose("none");
    } else if (action == "new") {
      footer_ = savedFooter_;
      footerDirty_ = false;
      choose("none");
      dirty_ = true;
      invalidate();
    } else {
      footer_ = savedFooter_;
      footerDirty_ = false;
      choose(id);
    }
  } catch (const StateDurabilityUncertain &e) {
    noteUncertainty(e);
    try {
      store.quote(id_);
    } catch (const std::exception &) {
      id_ = "none";
      text_.clear();
      reference_.clear();
      translation_.clear();
      savedQuote_ = {};
      dirty_ = false;
      noteUncertainty(e);
    }
    notify();
  } catch (const std::exception &e) {
    status_ = e.what();
    notify();
  }
}
bool Controller::requestQuote(QString id) {
  if (id == id_)
    return true;
  return guard("quote", id);
}
bool Controller::requestNew() { return guard("new"); }
bool Controller::requestRemove() {
  if (id_ == "none")
    return false;
  return guard("remove");
}
bool Controller::requestClose() { return guard("close"); }
void Controller::acceptConfirmation() {
  auto a = pendingAction_, q = pendingQuote_;
  confirmation_.clear();
  pendingAction_.clear();
  execute(a, q);
  notify();
}
void Controller::cancelConfirmation() {
  confirmation_.clear();
  pendingAction_.clear();
  pendingQuote_.clear();
  notify();
}
void Controller::save() {
  auto q = QJsonObject{{"text", text_},
                       {"reference", reference_},
                       {"translation", translation_},
                       {"dropcap", dropcap_}};
  if (!stateHealthy()) {
    status_ = stateError_;
    notify();
    return;
  }
  try {
    auto id = store.saveQuote(id_ == "none" ? QString() : id_, q);
    uncertain_ = false;
    uncertainMessage_.clear();
    choose(id);
  } catch (const StateDurabilityUncertain &e) {
    if (!e.committedId.isEmpty()) {
      try {
        choose(e.committedId);
      } catch (const std::exception &) {
        id_ = e.committedId;
        q["id"] = e.committedId;
        savedQuote_ = q;
        dirty_ = false;
      }
    }
    noteUncertainty(e);
    notify();
  } catch (const std::exception &e) {
    status_ = e.what();
    notify();
  }
}
void Controller::saveFooter() {
  if (!stateHealthy()) {
    status_ = stateError_;
    notify();
    return;
  }
  try {
    store.saveFooter(footer_);
    uncertain_ = false;
    uncertainMessage_.clear();
    savedFooter_ = footer_;
    footerDirty_ = false;
    invalidate();
  } catch (const StateDurabilityUncertain &e) {
    try {
      if (store.customFooters().contains(footer_)) {
        savedFooter_ = footer_;
        footerDirty_ = false;
      }
    } catch (const std::exception &) {
    }
    noteUncertainty(e);
    notify();
  } catch (const std::exception &e) {
    status_ = e.what();
    notify();
  }
}
void Controller::apply() {
  if (!targetCurrent()) {
    refreshTarget();
    return;
  }
  if (!canApply())
    return;
  const auto applyingGeneration = generation;
  const auto expected = readyFingerprint;
  applying_ = true;
  try {
    valid_ = false;
    notify();
    store.apply(scene_, id_, footer_, expected, backend_, backgroundLink_,
                [this, applyingGeneration] {
                  // Consume display changes queued during bounded backend
                  // waits.
                  QCoreApplication::processEvents(
                      QEventLoop::ExcludeUserInputEvents);
                  return generation == applyingGeneration && targetCurrent();
                });
    uncertain_ = false;
    uncertainMessage_.clear();
    status_ = "Applied and verified. Your choice is saved.";
    valid_ = true;
  } catch (const StateDurabilityUncertain &e) {
    noteUncertainty(e);
    valid_ = false;
  } catch (const std::exception &e) {
    status_ = e.what();
    valid_ = false;
  }
  applying_ = false;
  notify();
}
} // namespace Devout
