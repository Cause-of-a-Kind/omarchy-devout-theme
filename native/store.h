#pragma once
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QSize>
#include <QString>
#include <functional>
#include <stdexcept>
namespace Devout {
class StateDurabilityUncertain : public std::runtime_error {
public:
  QString committedId;
  StateDurabilityUncertain(QString id, const char *message)
      : std::runtime_error(message), committedId(std::move(id)) {}
};
class Store {
public:
  QString theme, state;
  QSize
      targetSize; // Unspecified means source size (deterministic CLI default).
  QJsonArray scenes, presets;
  Store(QString theme, QString state);
  QJsonObject read() const;
  static QString identifier(QJsonObject q);
  QJsonArray library(bool includeRemoved = false) const;
  QJsonObject quote(QString id) const;
  bool isPreset(QString id) const;
  void validateQuote(QJsonObject q) const;
  QString saveQuote(QString id, QJsonObject q);
  void removeQuote(QString id);
  QString footer() const;
  QStringList customFooters() const;
  void saveFooter(QString text);
  QPair<QJsonObject, QString> source(QString scene) const;
  QByteArray fingerprint(QString scene, QJsonObject quote,
                         QString footer) const;
  QImage renderDraft(QString scene, QJsonObject quote, QString footer) const;
  QString render(QString scene, QString quote, QString footer) const;
  QString apply(QString scene, QString quote, QString footer,
                QByteArray expected, QString executable = "omarchy",
                QString backgroundLink = QString(),
                std::function<bool()> targetCurrent = {});

private:
  void write(QJsonObject data) const;
};
} // namespace Devout
