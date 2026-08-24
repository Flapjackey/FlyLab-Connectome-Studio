#include "server_monitor.hpp"

#include <QTimer>
#include <nlohmann/json.hpp>

#include "desktop_api_client.hpp"

namespace flylab::desktop {

ServerMonitor::ServerMonitor(QString endpoint, QObject* parent)
    : QObject(parent), endpoint_(std::move(endpoint)) {}

ServerMonitor::~ServerMonitor() = default;

void ServerMonitor::start() {
  client_ = std::make_unique<DesktopApiClient>(endpoint_.toStdString());
  timer_ = new QTimer{this};
  timer_->setInterval(1000);
  connect(timer_, &QTimer::timeout, this, &ServerMonitor::refresh);
  refresh();
  timer_->start();
}

void ServerMonitor::stop() {
  if (timer_ != nullptr) timer_->stop();
  client_.reset();
}

void ServerMonitor::set_device_id(const QString& device_id) {
  device_id_ = device_id;
  if (!device_id_.isEmpty()) refresh();
}

void ServerMonitor::set_run_id(const QString& run_id) {
  if (run_id_ != run_id) visualization_attempted_run_id_.clear();
  run_id_ = run_id;
  if (!run_id_.isEmpty()) refresh();
}

void ServerMonitor::submit_experiment_pair(const QString& control_manifest,
                                           const QString& perturbation_manifest) {
  if (!client_) {
    emit experiment_pair_failed(tr("Соединение с сервером ещё не готово"));
    return;
  }
  std::string error;
  const auto pair = client_->submit_experiment_pair(control_manifest.toStdString(),
                                                    perturbation_manifest.toStdString(), error);
  if (!pair) {
    emit experiment_pair_failed(QString::fromStdString(error));
    return;
  }
  pair_group_id_ = QString::fromStdString(pair->group_id);
  pair_control_run_id_ = QString::fromStdString(pair->control_run_id);
  pair_perturbation_run_id_ = QString::fromStdString(pair->perturbation_run_id);
  comparison_loaded_ = false;
  emit experiment_pair_submitted({{"group_id", pair_group_id_},
                                  {"control_run_id", pair_control_run_id_},
                                  {"perturbation_run_id", pair_perturbation_run_id_}});
  refresh();
}

void ServerMonitor::refresh() {
  if (!client_) return;
  std::string error;
  if (!devices_loaded_) {
    std::vector<ComputeDeviceInfo> devices;
    if (client_->list_compute_devices(devices, error)) {
      QVariantList values;
      for (const auto& device : devices) {
        QVariantMap value;
        value["id"] = QString::fromStdString(device.id);
        value["name"] = QString::fromStdString(device.name);
        value["kind"] = QString::fromStdString(device.kind);
        value["uuid"] = QString::fromStdString(device.uuid);
        value["memory_total_bytes"] = QVariant::fromValue<qulonglong>(device.memory_total_bytes);
        value["telemetry_available"] = device.telemetry_available;
        value["execution_available"] = device.execution_available;
        value["execution_message"] = QString::fromStdString(device.execution_message);
        values.push_back(value);
      }
      devices_loaded_ = true;
      emit devices_updated(values);
    } else {
      emit request_failed("list_compute_devices", QString::fromStdString(error));
    }
  }

  std::vector<RunInfo> runs;
  error.clear();
  if (client_->list_runs(runs, error)) {
    QVariantList values;
    for (const auto& run : runs) {
      QVariantMap value;
      value["id"] = QString::fromStdString(run.id);
      value["status"] = QString::fromStdString(run.status);
      value["name"] = QString::fromStdString(run.name);
      value["created_at_ms"] = run.created_at_ms;
      value["group_id"] = QString::fromStdString(run.group_id);
      value["experiment_role"] = QString::fromStdString(run.experiment_role);
      value["input_neuron"] = QVariant::fromValue<qulonglong>(run.input_neuron);
      value["expected_joint_angle"] = run.expected_joint_angle;
      value["observed_joint_angle"] = run.observed_joint_angle;
      value["backend"] = QString::fromStdString(run.backend);
      value["preferred_compute_device"] = QString::fromStdString(run.preferred_compute_device);
      value["dataset_id"] = QString::fromStdString(run.dataset_id);
      value["dataset_version"] = QString::fromStdString(run.dataset_version);
      values.push_back(value);
    }
    emit runs_updated(values);

    auto selected_run_completed = false;
    for (const auto& run : runs)
      if (QString::fromStdString(run.id) == run_id_ && run.status == "completed")
        selected_run_completed = true;
    if (selected_run_completed && visualization_attempted_run_id_ != run_id_) {
      visualization_attempted_run_id_ = run_id_;
      error.clear();
      const auto network = client_->artifact_text(run_id_.toStdString(), "network.json", error);
      if (!network) {
        emit request_failed("load_run_network", QString::fromStdString(error));
      } else {
        const auto activity = client_->artifact_text(run_id_.toStdString(), "activity.csv", error);
        if (!activity)
          emit request_failed("load_run_activity", QString::fromStdString(error));
        else
          emit run_visualization_ready(run_id_, QString::fromStdString(*network),
                                       QString::fromStdString(*activity));
      }
    }

    if (!pair_group_id_.isEmpty()) {
      QString control_status = tr("ожидание");
      QString perturbation_status = tr("ожидание");
      for (const auto& run : runs) {
        if (QString::fromStdString(run.id) == pair_control_run_id_)
          control_status = QString::fromStdString(run.status);
        if (QString::fromStdString(run.id) == pair_perturbation_run_id_)
          perturbation_status = QString::fromStdString(run.status);
      }
      emit experiment_pair_status_updated({{"group_id", pair_group_id_},
                                           {"control", control_status},
                                           {"perturbation", perturbation_status}});
      const auto failed = [](const QString& status) {
        return status == "failed" || status == "cancelled";
      };
      if (!comparison_loaded_ && (failed(control_status) || failed(perturbation_status))) {
        comparison_loaded_ = true;
        emit experiment_pair_failed(tr("Пара завершилась неуспешно: контроль=%1, возмущение=%2")
                                        .arg(control_status, perturbation_status));
      } else if (!comparison_loaded_ && control_status == "completed" &&
                 perturbation_status == "completed") {
        error.clear();
        const auto control =
            client_->artifact_text(pair_control_run_id_.toStdString(), "summary.json", error);
        if (!control) {
          emit experiment_pair_failed(QString::fromStdString(error));
        } else {
          const auto perturbation = client_->artifact_text(pair_perturbation_run_id_.toStdString(),
                                                           "summary.json", error);
          if (!perturbation) {
            emit experiment_pair_failed(QString::fromStdString(error));
          } else {
            try {
              const auto control_json = nlohmann::json::parse(*control);
              const auto perturbation_json = nlohmann::json::parse(*perturbation);
              QVariantMap comparison;
              comparison["group_id"] = pair_group_id_;
              for (const auto* key :
                   {"prediction_error", "self_evidence", "internal_state", "wall_time_ms"}) {
                const auto control_value = control_json.at(key).get<double>();
                const auto perturbation_value = perturbation_json.at(key).get<double>();
                comparison[QString{"control_%1"}.arg(key)] = control_value;
                comparison[QString{"perturbation_%1"}.arg(key)] = perturbation_value;
                comparison[QString{"delta_%1"}.arg(key)] = perturbation_value - control_value;
              }
              comparison["backend"] =
                  QString::fromStdString(control_json.value("backend", "unknown"));
              comparison_loaded_ = true;
              emit experiment_pair_comparison_ready(comparison);
            } catch (const std::exception& exception) {
              comparison_loaded_ = true;
              emit experiment_pair_failed(
                  tr("Некорректный summary.json: %1").arg(exception.what()));
            }
          }
        }
      }
    }
  } else {
    emit request_failed("list_runs", QString::fromStdString(error));
  }

  if (!device_id_.isEmpty()) {
    error.clear();
    const auto telemetry = client_->device_telemetry(device_id_.toStdString(), error);
    if (!telemetry) {
      emit request_failed("device_telemetry", QString::fromStdString(error));
    } else {
      QVariantMap value;
      value["device_id"] = QString::fromStdString(telemetry->device_id);
      value["timestamp_ms"] = telemetry->timestamp_ms;
      value["utilization_percent"] = telemetry->utilization_percent;
      value["memory_used_bytes"] = QVariant::fromValue<qulonglong>(telemetry->memory_used_bytes);
      value["memory_total_bytes"] = QVariant::fromValue<qulonglong>(telemetry->memory_total_bytes);
      value["temperature_celsius"] = telemetry->temperature_celsius;
      value["power_watts"] = telemetry->power_watts;
      emit telemetry_updated(value);
    }
  }

  if (run_id_.isEmpty()) return;
  std::vector<RunEventInfo> events;
  error.clear();
  if (!client_->list_run_events(run_id_.toStdString(), events, error)) {
    emit request_failed("list_run_events", QString::fromStdString(error));
    return;
  }
  QVariantList event_values;
  for (const auto& event : events) {
    QVariantMap event_value;
    event_value["timestamp_ms"] = event.timestamp_ms;
    event_value["type"] = QString::fromStdString(event.type);
    event_value["payload_json"] = QString::fromStdString(event.payload_json);
    event_values.push_back(event_value);
  }
  emit run_events_updated(run_id_, event_values);
}

}  // namespace flylab::desktop
