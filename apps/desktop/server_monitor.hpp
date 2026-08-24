#pragma once

#include <QObject>
#include <QString>
#include <QVariant>
#include <memory>

class QTimer;

namespace flylab::desktop {

class DesktopApiClient;

class ServerMonitor final : public QObject {
  Q_OBJECT

 public:
  explicit ServerMonitor(QString endpoint, QObject* parent = nullptr);
  ~ServerMonitor() override;

 public slots:
  void start();
  void stop();
  void set_device_id(const QString& device_id);
  void set_run_id(const QString& run_id);
  void submit_experiment_pair(const QString& control_manifest,
                              const QString& perturbation_manifest);
  void refresh();

 signals:
  void devices_updated(const QVariantList& devices);
  void runs_updated(const QVariantList& runs);
  void telemetry_updated(const QVariantMap& telemetry);
  void run_events_updated(const QString& run_id, const QVariantList& events);
  void run_visualization_ready(const QString& run_id, const QString& network_json,
                               const QString& activity_csv);
  void experiment_pair_submitted(const QVariantMap& pair);
  void experiment_pair_status_updated(const QVariantMap& status);
  void experiment_pair_comparison_ready(const QVariantMap& comparison);
  void experiment_pair_failed(const QString& message);
  void request_failed(const QString& operation, const QString& message);

 private:
  QString endpoint_;
  QString device_id_;
  QString run_id_;
  QString visualization_attempted_run_id_;
  std::unique_ptr<DesktopApiClient> client_;
  QTimer* timer_{};
  bool devices_loaded_{};
  QString pair_group_id_;
  QString pair_control_run_id_;
  QString pair_perturbation_run_id_;
  bool comparison_loaded_{};
};

}  // namespace flylab::desktop
