#pragma once

#include <QMainWindow>
#include <QString>
#include <QVariant>
#include <memory>
#include <string>

#include "desktop_logger.hpp"
#include "model_profile.hpp"

class QTabWidget;
class QAction;
class QComboBox;
class QDoubleSpinBox;
class QFileSystemModel;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPlainTextEdit;
class QSpinBox;
class QSlider;
class QTableWidget;
class QThread;
class QTimer;
class QPushButton;
class QTreeView;
class QWidget;
class QModelIndex;

namespace flylab::desktop {

class ServerMonitor;
class NetworkViewport;
class PythonExecutionWorker;

class MainWindow final : public QMainWindow {
  Q_OBJECT

 public:
  explicit MainWindow(std::shared_ptr<DesktopLogger> logger, std::string endpoint = {},
                      QWidget* parent = nullptr);
  ~MainWindow() override;
  void select_tab(int index);

 private:
  QWidget* create_model_page();
  QWidget* create_experiment_page();
  QWidget* create_code_page();
  QWidget* create_runs_page();
  QWidget* create_data_page();
  QWidget* create_settings_page();
  void start_server_monitor();
  void start_python_worker();
  void update_devices(const QVariantList& devices);
  void update_runs(const QVariantList& runs);
  void update_telemetry(const QVariantMap& telemetry);
  void update_run_events(const QString& run_id, const QVariantList& events);
  void load_run_visualization(const QString& run_id, const QString& network_json,
                              const QString& activity_csv);
  void handle_monitor_error(const QString& operation, const QString& message);
  void select_compute_device();
  void clear_telemetry(const QString& message);
  bool validate_experiment();
  void submit_experiment_pair();
  void load_model_profiles();
  void apply_model_profile(int index);
  void update_experiment_pair_status(const QVariantMap& status);
  void show_experiment_comparison(const QVariantMap& comparison);
  [[nodiscard]] QString localized_run_state(const QString& state) const;
  void choose_python_project();
  void open_python_file(const QModelIndex& index);
  void save_python_file();
  void validate_python_code();
  void run_python_on_server();
  void cancel_python_execution();
  void handle_python_event(const QString& type, const QString& text);
  void finish_python_execution(const QVariantMap& result);
  void fail_python_execution(const QString& message);
  void configure_timeline(int trace_count);
  void update_timeline_position(int trace_index, int model_step);
  void set_timeline_playing(bool playing);
  void step_timeline(int delta);

  std::shared_ptr<DesktopLogger> logger_;
  std::string endpoint_;
  QTabWidget* tabs_{};
  NetworkViewport* network_viewport_{};
  QListWidget* request_history_{};
  QLabel* model_mode_{};
  QAction* timeline_play_action_{};
  QAction* timeline_previous_action_{};
  QAction* timeline_next_action_{};
  QSlider* timeline_slider_{};
  QLabel* timeline_position_{};
  QComboBox* timeline_speed_{};
  QTimer* timeline_timer_{};
  QTableWidget* runs_table_{};
  QPlainTextEdit* run_log_view_{};
  QComboBox* gpu_combo_{};
  QLabel* telemetry_device_{};
  QLabel* telemetry_memory_text_{};
  QLabel* telemetry_details_{};
  QProgressBar* gpu_utilization_{};
  QProgressBar* gpu_memory_{};
  QLineEdit* experiment_name_{};
  QComboBox* model_profile_combo_{};
  QLabel* model_profile_status_{};
  QLineEdit* bundle_path_{};
  QLineEdit* dataset_id_{};
  QLineEdit* dataset_version_{};
  QDoubleSpinBox* control_expected_{};
  QDoubleSpinBox* control_observed_{};
  QDoubleSpinBox* perturbation_expected_{};
  QDoubleSpinBox* perturbation_observed_{};
  QSpinBox* experiment_seed_{};
  QSpinBox* network_neuron_count_{};
  QSpinBox* network_input_neuron_{};
  QSpinBox* network_output_neuron_{};
  QDoubleSpinBox* model_leak_{};
  QDoubleSpinBox* model_gain_{};
  QSpinBox* model_steps_{};
  QSpinBox* model_trace_stride_{};
  QComboBox* structure_provenance_{};
  QComboBox* pathways_provenance_{};
  QComboBox* weights_provenance_{};
  QPushButton* submit_experiment_button_{};
  QLabel* experiment_validation_{};
  QLabel* experiment_status_{};
  QLabel* comparison_summary_{};
  QFileSystemModel* project_model_{};
  QTreeView* project_tree_{};
  QPlainTextEdit* python_editor_{};
  QPlainTextEdit* python_output_{};
  QLabel* current_python_file_{};
  QLabel* python_validation_{};
  QAction* run_python_action_{};
  QAction* cancel_python_action_{};
  QString current_python_path_;
  QThread* python_thread_{};
  PythonExecutionWorker* python_worker_{};
  QThread* monitor_thread_{};
  ServerMonitor* monitor_{};
  QString last_monitor_error_;
  std::vector<ModelProfile> model_profiles_;
};

}  // namespace flylab::desktop
