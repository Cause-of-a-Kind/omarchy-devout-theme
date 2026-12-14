#pragma once
#include <QByteArray>
#include <QStringList>
#include <QUrl>
#include <functional>

class QNetworkAccessManager;
namespace Devout::Update {
// Internal dependency boundary, never selected by CLI flags or environment.
struct Response {
  int status = 0;
  QByteArray body;
  QString error;
};
struct Process {
  int code = -1;
  QByteArray out, err;
};
struct Services {
  std::function<Response(const QUrl &, qint64)> fetch;
  std::function<Process(const QString &, const QStringList &, bool)> run;
  std::function<bool()> tty;
  std::function<bool(const QString &)> confirm;
  QString architecture;
  bool pacmanAvailable = true;
};
struct Result {
  int code;
  QString message;
};
Result execute(bool check, bool prerelease, Services &services);
Response fetchHttps(QNetworkAccessManager &manager, QUrl url, qint64 limit,
                    int deadlineMs = 60000);
Process runProcess(const QString &program, const QStringList &arguments,
                   bool interactive);
int command(const QStringList &arguments);
} // namespace Devout::Update