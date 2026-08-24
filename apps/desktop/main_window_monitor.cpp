#include <QAbstractItemView>
#include <QComboBox>
#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTableWidget>
#include <QThread>
#include <QVBoxLayout>

#include "crash_diagnostics.hpp"
#include "main_window.hpp"
#include "network_viewport.hpp"
#include "server_monitor.hpp"

namespace flylab::desktop {

QWidget* MainWindow::create_runs_page() {
  auto* page = new QWidget{this};
  auto* layout = new QVBoxLayout{page};
  runs_table_ = new QTableWidget{0, 9, page};
  runs_table_->setObjectName("runsTable");
  runs_table_->setHorizontalHeaderLabels({tr("Дата и время"), tr("Эксперимент"), tr("Роль"),
                                          tr("Вход"), tr("Сигнал"), tr("Статус"), tr("Вычислитель"),
                                          tr("Группа"), tr("Короткий ID")});
  runs_table_->setAlternatingRowColors(true);
  runs_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  auto* runs_header = runs_table_->horizontalHeader();
  runs_header->setSectionResizeMode(QHeaderView::ResizeToContents);
  runs_header->setSectionResizeMode(1, QHeaderView::Stretch);
  runs_header->setSectionsMovable(false);

  auto* telemetry = new QGroupBox{tr("Телеметрия вычислительного устройства"), page};
  telemetry->setObjectName("gpuTelemetryPanel");
  auto* telemetry_layout = new QGridLayout{telemetry};
  telemetry_device_ = new QLabel{tr("Устройство не выбрано"), telemetry};
  telemetry_device_->setObjectName("telemetryDevice");
  gpu_utilization_ = new QProgressBar{telemetry};
  gpu_utilization_->setObjectName("gpuUtilization");
  gpu_utilization_->setRange(0, 100);
  gpu_memory_ = new QProgressBar{telemetry};
  gpu_memory_->setObjectName("gpuMemory");
  gpu_memory_->setRange(0, 100);
  telemetry_memory_text_ = new QLabel{tr("VRAM: —"), telemetry};
  telemetry_details_ = new QLabel{tr("Температура: —  |  Мощность: —"), telemetry};
  telemetry_layout->addWidget(telemetry_device_, 0, 0, 1, 2);
  telemetry_layout->addWidget(new QLabel{tr("Загрузка GPU:"), telemetry}, 1, 0);
  telemetry_layout->addWidget(gpu_utilization_, 1, 1);
  telemetry_layout->addWidget(telemetry_memory_text_, 2, 0);
  telemetry_layout->addWidget(gpu_memory_, 2, 1);
  telemetry_layout->addWidget(telemetry_details_, 3, 0, 1, 2);
  run_log_view_ = new QPlainTextEdit{page};
  run_log_view_->setObjectName("runLogView");
  run_log_view_->setReadOnly(true);
  run_log_view_->setPlaceholderText(tr("Выберите запуск, чтобы увидеть подробные события и логи."));
  connect(runs_table_, &QTableWidget::currentCellChanged, this,
          [this](const int row, const int, const int, const int) {
            if (row < 0 || monitor_ == nullptr) return;
            const auto* item = runs_table_->item(row, 0);
            if (item == nullptr) return;
            const auto run_id = item->data(Qt::UserRole).toString();
            if (run_id.isEmpty()) return;
            run_log_view_->setPlainText(tr("Загрузка событий…"));
            QMetaObject::invokeMethod(monitor_, "set_run_id", Qt::QueuedConnection,
                                      Q_ARG(QString, run_id));
          });
  layout->addWidget(telemetry);
  layout->addWidget(runs_table_, 2);
  layout->addWidget(run_log_view_, 1);
  return page;
}

void MainWindow::start_server_monitor() {
  monitor_thread_ = new QThread{this};
  monitor_ = new ServerMonitor{QString::fromStdString(endpoint_)};
  monitor_->moveToThread(monitor_thread_);
  connect(monitor_thread_, &QThread::started, monitor_, &ServerMonitor::start);
  connect(monitor_thread_, &QThread::finished, monitor_, &QObject::deleteLater);
  connect(monitor_, &ServerMonitor::devices_updated, this, &MainWindow::update_devices);
  connect(monitor_, &ServerMonitor::runs_updated, this, &MainWindow::update_runs);
  connect(monitor_, &ServerMonitor::telemetry_updated, this, &MainWindow::update_telemetry);
  connect(monitor_, &ServerMonitor::run_events_updated, this, &MainWindow::update_run_events);
  connect(monitor_, &ServerMonitor::run_visualization_ready, this,
          &MainWindow::load_run_visualization);
  connect(monitor_, &ServerMonitor::experiment_pair_submitted, this,
          [this](const QVariantMap& pair) {
            experiment_status_->setText(
                tr("Группа %1 принята сервером.<br>Контроль: %2<br>Возмущение: %3")
                    .arg(pair.value("group_id").toString(), pair.value("control_run_id").toString(),
                         pair.value("perturbation_run_id").toString()));
            logger_->log(LogLevel::Info, LogCategory::Api, "experiment_pair_submitted",
                         {{"group_id", pair.value("group_id").toString().toStdString()}});
          });
  connect(monitor_, &ServerMonitor::experiment_pair_status_updated, this,
          &MainWindow::update_experiment_pair_status);
  connect(monitor_, &ServerMonitor::experiment_pair_comparison_ready, this,
          &MainWindow::show_experiment_comparison);
  connect(monitor_, &ServerMonitor::experiment_pair_failed, this, [this](const QString& message) {
    submit_experiment_button_->setEnabled(true);
    experiment_status_->setText(tr("Ошибка пары: %1").arg(message));
    logger_->log(LogLevel::Error, LogCategory::Api, "experiment_pair_failed",
                 {{"message", message.toStdString()}});
  });
  connect(monitor_, &ServerMonitor::request_failed, this, &MainWindow::handle_monitor_error);
  monitor_thread_->start();
}

void MainWindow::update_devices(const QVariantList& devices) {
  const QSettings settings;
  const auto saved_device = settings.value("execution/compute_device").toString();
  const QSignalBlocker blocker{gpu_combo_};
  gpu_combo_->clear();
  gpu_combo_->addItem(tr("Автоматически / CPU"), QString{});
  for (const auto& entry : devices) {
    const auto device = entry.toMap();
    const auto memory_mib = device.value("memory_total_bytes").toULongLong() / (1024ULL * 1024ULL);
    const auto executable = device.value("execution_available").toBool();
    const auto label = executable
                           ? tr("%1 — %2 MiB").arg(device.value("name").toString()).arg(memory_mib)
                           : tr("%1 — %2 MiB (только телеметрия)")
                                 .arg(device.value("name").toString())
                                 .arg(memory_mib);
    gpu_combo_->addItem(label, device.value("id"));
    const auto index = gpu_combo_->count() - 1;
    gpu_combo_->setItemData(index, executable, Qt::UserRole + 1);
    gpu_combo_->setItemData(index, device.value("execution_message"), Qt::ToolTipRole);
  }
  const auto saved_index = gpu_combo_->findData(saved_device);
  gpu_combo_->setCurrentIndex(saved_index >= 0 ? saved_index : 0);
  select_compute_device();
  statusBar()->showMessage(tr("Список вычислительных устройств обновлён"), 3000);
}

void MainWindow::update_runs(const QVariantList& runs) {
  QString selected_run;
  if (const auto* selected = runs_table_->item(runs_table_->currentRow(), 0); selected != nullptr)
    selected_run = selected->data(Qt::UserRole).toString();
  runs_table_->setRowCount(runs.size());
  for (int row = 0; row < runs.size(); ++row) {
    const auto run = runs[row].toMap();
    const auto id = run.value("id").toString();
    const auto status = run.value("status").toString();
    const auto name =
        run.value("name").toString().isEmpty() ? tr("Без названия") : run.value("name").toString();
    const auto role = run.value("experiment_role").toString();
    const auto role_text = role == "control"        ? tr("Контроль")
                           : role == "perturbation" ? tr("Возмущение")
                           : role == "standalone"   ? tr("Отдельный запуск")
                                                    : tr("Неизвестно");
    const auto created_at_ms = run.value("created_at_ms").toLongLong();
    const auto has_metadata = created_at_ms > 0 || !run.value("name").toString().isEmpty();
    const auto created = created_at_ms > 0 ? QDateTime::fromMSecsSinceEpoch(created_at_ms)
                                                 .toLocalTime()
                                                 .toString("dd.MM.yyyy HH:mm:ss")
                                           : tr("Время неизвестно");
    const auto expected = run.value("expected_joint_angle").toDouble();
    const auto observed = run.value("observed_joint_angle").toDouble();
    const auto signal = has_metadata ? tr("%1 → %2 (Δ %3)")
                                           .arg(expected, 0, 'g', 5)
                                           .arg(observed, 0, 'g', 5)
                                           .arg(observed - expected, 0, 'g', 5)
                                     : QString{"—"};
    const auto backend = run.value("backend").toString();
    const auto preferred_device = run.value("preferred_compute_device").toString();
    const auto compute = !preferred_device.isEmpty() ? preferred_device
                         : backend == "cuda"         ? QString{"CUDA"}
                         : backend == "cpu"          ? QString{"CPU"}
                                                     : QString{"—"};
    const auto group = run.value("group_id").toString();
    const auto short_group = group.isEmpty() ? QString{"—"} : group.left(8);
    const auto short_id = id.size() <= 18 ? id : id.left(8) + QString{"…"} + id.right(7);
    auto* created_item = new QTableWidgetItem{created};
    created_item->setData(Qt::UserRole, id);
    created_item->setData(Qt::UserRole + 1, name + QString{" — "} + role_text);
    const auto details =
        tr("Полный ID: %1\nГруппа: %2\nНабор данных: %3 %4")
            .arg(id, group.isEmpty() ? tr("нет") : group, run.value("dataset_id").toString(),
                 run.value("dataset_version").toString());
    created_item->setToolTip(details);
    runs_table_->setItem(row, 0, created_item);
    runs_table_->setItem(row, 1, new QTableWidgetItem{name});
    runs_table_->setItem(row, 2, new QTableWidgetItem{role_text});
    runs_table_->setItem(
        row, 3,
        new QTableWidgetItem{has_metadata
                                 ? tr("Нейрон %1").arg(run.value("input_neuron").toULongLong())
                                 : QString{"—"}});
    runs_table_->setItem(row, 4, new QTableWidgetItem{signal});
    runs_table_->setItem(row, 5, new QTableWidgetItem{localized_run_state(status)});
    runs_table_->setItem(row, 6, new QTableWidgetItem{compute});
    runs_table_->setItem(row, 7, new QTableWidgetItem{short_group});
    auto* id_item = new QTableWidgetItem{short_id};
    id_item->setToolTip(id);
    runs_table_->setItem(row, 8, id_item);
    if (!selected_run.isEmpty() && id == selected_run) runs_table_->setCurrentCell(row, 0);
  }
  if (selected_run.isEmpty() && !runs.isEmpty()) runs_table_->setCurrentCell(0, 0);
}

QString MainWindow::localized_run_state(const QString& state) const {
  if (state == "queued") return tr("В очереди");
  if (state == "running") return tr("Выполняется");
  if (state == "completed") return tr("Завершён");
  if (state == "failed") return tr("Ошибка");
  if (state == "cancelled") return tr("Отменён");
  if (state == "interrupted") return tr("Прерван");
  if (state == "cancellation_requested") return tr("Запрошена отмена");
  return state;
}

void MainWindow::update_telemetry(const QVariantMap& telemetry) {
  const auto utilization = telemetry.value("utilization_percent").toDouble();
  const auto used = telemetry.value("memory_used_bytes").toULongLong();
  const auto total = telemetry.value("memory_total_bytes").toULongLong();
  const auto memory_percent = total == 0 ? 0 : static_cast<int>(used * 100 / total);
  gpu_utilization_->setValue(static_cast<int>(utilization));
  gpu_utilization_->setFormat(tr("%1%").arg(utilization, 0, 'f', 0));
  gpu_memory_->setValue(memory_percent);
  gpu_memory_->setFormat(tr("%1%").arg(memory_percent));
  telemetry_memory_text_->setText(
      tr("VRAM: %1 / %2 MiB").arg(used / (1024ULL * 1024ULL)).arg(total / (1024ULL * 1024ULL)));
  telemetry_details_->setText(tr("Температура: %1 °C  |  Мощность: %2 W")
                                  .arg(telemetry.value("temperature_celsius").toDouble(), 0, 'f', 0)
                                  .arg(telemetry.value("power_watts").toDouble(), 0, 'f', 1));
  last_monitor_error_.clear();
}

void MainWindow::update_run_events(const QString& run_id, const QVariantList& events) {
  const auto* selected = runs_table_->item(runs_table_->currentRow(), 0);
  if (selected == nullptr || selected->data(Qt::UserRole).toString() != run_id) return;
  QStringList lines{
      tr("Журнал: %1\nПолный ID: %2").arg(selected->data(Qt::UserRole + 1).toString(), run_id)};
  for (const auto& entry : events) {
    const auto event = entry.toMap();
    const auto timestamp = QDateTime::fromMSecsSinceEpoch(event.value("timestamp_ms").toLongLong())
                               .toLocalTime()
                               .toString("dd.MM.yyyy HH:mm:ss.zzz");
    lines.push_back(
        tr("%1  %2  %3")
            .arg(timestamp)
            .arg(event.value("type").toString(), event.value("payload_json").toString()));
  }
  run_log_view_->setPlainText(lines.join("\n\n"));
}

void MainWindow::load_run_visualization(const QString& run_id, const QString& network_json,
                                        const QString& activity_csv) {
  set_crash_checkpoint("run_visualization_begin:" + run_id.toStdString());
  QString error;
  if (!network_viewport_->load_run_artifacts(network_json, activity_csv, error)) {
    statusBar()->showMessage(error, 7000);
    logger_->log(LogLevel::Warning, LogCategory::Rendering, "run_visualization_rejected",
                 {{"run_id", run_id.toStdString()}, {"message", error.toStdString()}});
    return;
  }
  request_history_->clear();
  for (int step = 0; step < network_viewport_->time_step_count(); ++step)
    request_history_->addItem(tr("Шаг активности %1").arg(network_viewport_->model_step_at(step)));
  request_history_->setCurrentRow(0);
  const auto layout =
      network_viewport_->has_coordinate_layout()
          ? tr("координаты: %1 (%2)")
                .arg(network_viewport_->layout_kind(), network_viewport_->coordinate_space())
          : tr("синтетическая сфера");
  const auto* selected = runs_table_->item(runs_table_->currentRow(), 0);
  const auto display_name = selected == nullptr || selected->data(Qt::UserRole).toString() != run_id
                                ? run_id
                                : selected->data(Qt::UserRole + 1).toString();
  model_mode_->setText(tr("%1 • %2 нейронов • %3 связей • %4")
                           .arg(display_name)
                           .arg(network_viewport_->node_count())
                           .arg(network_viewport_->edge_count())
                           .arg(layout));
  statusBar()->showMessage(tr("Визуализация запуска %1 загружена").arg(run_id), 5000);
  logger_->log(LogLevel::Info, LogCategory::Rendering, "run_visualization_loaded",
               {{"run_id", run_id.toStdString()},
                {"neurons", network_viewport_->node_count()},
                {"edges", network_viewport_->edge_count()},
                {"steps", network_viewport_->time_step_count()}});
  set_crash_checkpoint("run_visualization_end:" + run_id.toStdString());
}

void MainWindow::handle_monitor_error(const QString& operation, const QString& message) {
  const auto combined = operation + ": " + message;
  if (combined == last_monitor_error_) return;
  last_monitor_error_ = combined;
  logger_->log(LogLevel::Warning, LogCategory::Api, "server_monitor_failed",
               {{"operation", operation.toStdString()}, {"message", message.toStdString()}});
  statusBar()->showMessage(tr("Сервер: %1").arg(message), 5000);
  if (operation == "device_telemetry") clear_telemetry(tr("Телеметрия GPU недоступна"));
}

void MainWindow::select_compute_device() {
  if (gpu_combo_ == nullptr) return;
  const auto device_id = gpu_combo_->currentData().toString();
  QSettings settings;
  settings.setValue("execution/compute_device", device_id);
  telemetry_device_->setText(device_id.isEmpty() ? tr("Автоматический выбор / CPU")
                                                 : gpu_combo_->currentText());
  if (device_id.isEmpty()) clear_telemetry(tr("GPU не выбран"));
  if (monitor_ != nullptr)
    QMetaObject::invokeMethod(monitor_, "set_device_id", Qt::QueuedConnection,
                              Q_ARG(QString, device_id));
}

void MainWindow::clear_telemetry(const QString& message) {
  gpu_utilization_->setValue(0);
  gpu_utilization_->setFormat("—");
  gpu_memory_->setValue(0);
  gpu_memory_->setFormat("—");
  telemetry_memory_text_->setText(tr("VRAM: —"));
  telemetry_details_->setText(message);
}

}  // namespace flylab::desktop
