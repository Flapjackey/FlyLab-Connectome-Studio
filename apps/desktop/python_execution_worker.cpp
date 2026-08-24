#include "python_execution_worker.hpp"

#include "desktop_api_client.hpp"

namespace flylab::desktop {

PythonExecutionWorker::PythonExecutionWorker(QString endpoint, QObject* parent)
    : QObject(parent), endpoint_(std::move(endpoint)) {}

void PythonExecutionWorker::request_cancel() noexcept {
  cancellation_requested_.store(true, std::memory_order_relaxed);
}

void PythonExecutionWorker::execute(const QString& source, const QString& base_manifest) {
  if (running_.exchange(true, std::memory_order_acq_rel)) {
    emit failed(tr("Python-сценарий уже выполняется"));
    return;
  }
  cancellation_requested_.store(false, std::memory_order_relaxed);
  DesktopApiClient client{endpoint_.toStdString()};
  std::string error;
  const auto result = client.stream_python_script(
      source.toStdString(), base_manifest.toStdString(),
      [this](const std::string& type, const std::string& text) {
        emit event_received(QString::fromStdString(type), QString::fromStdString(text));
      },
      cancellation_requested_, error);
  running_.store(false, std::memory_order_release);
  if (!result) {
    emit failed(QString::fromStdString(error));
    return;
  }
  QVariantList run_ids;
  for (const auto& id : result->run_ids) run_ids.push_back(QString::fromStdString(id));
  emit finished({{"status", QString::fromStdString(result->status)},
                 {"stdout", QString::fromStdString(result->stdout_text)},
                 {"stderr", QString::fromStdString(result->stderr_text)},
                 {"plan", QString::fromStdString(result->plan_json)},
                 {"run_ids", run_ids}});
}

}  // namespace flylab::desktop
