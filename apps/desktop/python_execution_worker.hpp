#pragma once

#include <QObject>
#include <QString>
#include <QVariant>
#include <atomic>

namespace flylab::desktop {

class PythonExecutionWorker final : public QObject {
  Q_OBJECT

 public:
  explicit PythonExecutionWorker(QString endpoint, QObject* parent = nullptr);
  void request_cancel() noexcept;

 public slots:
  void execute(const QString& source, const QString& base_manifest);

 signals:
  void event_received(const QString& type, const QString& text);
  void finished(const QVariantMap& result);
  void failed(const QString& message);

 private:
  QString endpoint_;
  std::atomic_bool cancellation_requested_{false};
  std::atomic_bool running_{false};
};

}  // namespace flylab::desktop
