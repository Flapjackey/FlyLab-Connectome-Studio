#include "main_window.hpp"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QTreeView>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
#include <nlohmann/json.hpp>

#include "crash_diagnostics.hpp"
#include "i18n/source_translator.hpp"
#include "network_viewport.hpp"
#include "python_execution_worker.hpp"
#include "python_syntax_highlighter.hpp"
#include "server_monitor.hpp"

namespace flylab::desktop {

MainWindow::MainWindow(std::shared_ptr<DesktopLogger> logger, std::string endpoint, QWidget* parent)
    : QMainWindow(parent), logger_(std::move(logger)), endpoint_(std::move(endpoint)) {
  setWindowTitle(tr("FlyLab Connectome Studio — локальная исследовательская среда"));
  resize(1400, 900);
  tabs_ = new QTabWidget{this};
  tabs_->setObjectName("workspaceTabs");
  tabs_->addTab(create_model_page(), tr("Объект и сигналы"));
  tabs_->addTab(create_experiment_page(), tr("Эксперимент"));
  tabs_->addTab(create_code_page(), tr("Python-код"));
  tabs_->addTab(create_runs_page(), tr("Запуски и логи"));
  tabs_->addTab(create_data_page(), tr("Данные"));
  tabs_->addTab(create_settings_page(), tr("Настройки"));
  setCentralWidget(tabs_);
  connect(tabs_, &QTabWidget::currentChanged, this, [this](const int index) {
    set_crash_checkpoint("workspace_tab_changed:" + std::to_string(index));
    logger_->log(LogLevel::Debug, LogCategory::Ui, "workspace_tab_changed", {{"index", index}});
  });
  statusBar()->showMessage(tr("Интерфейс готов"));
  logger_->log(LogLevel::Info, LogCategory::Application, "main_window_created");
  if (!endpoint_.empty()) {
    start_server_monitor();
    start_python_worker();
  }
}

MainWindow::~MainWindow() {
  if (python_thread_ != nullptr && python_thread_->isRunning()) {
    python_worker_->request_cancel();
    python_thread_->quit();
    python_thread_->wait();
  }
  if (monitor_thread_ != nullptr && monitor_thread_->isRunning()) {
    QMetaObject::invokeMethod(monitor_, "stop", Qt::BlockingQueuedConnection);
    monitor_thread_->quit();
    monitor_thread_->wait();
  }
}

void MainWindow::start_python_worker() {
  python_thread_ = new QThread{this};
  python_worker_ = new PythonExecutionWorker{QString::fromStdString(endpoint_)};
  python_worker_->moveToThread(python_thread_);
  connect(python_thread_, &QThread::finished, python_worker_, &QObject::deleteLater);
  connect(python_worker_, &PythonExecutionWorker::event_received, this,
          &MainWindow::handle_python_event);
  connect(python_worker_, &PythonExecutionWorker::finished, this,
          &MainWindow::finish_python_execution);
  connect(python_worker_, &PythonExecutionWorker::failed, this, &MainWindow::fail_python_execution);
  python_thread_->start();
}

void MainWindow::select_tab(const int index) {
  if (index >= 0 && index < tabs_->count()) tabs_->setCurrentIndex(index);
}

QWidget* MainWindow::create_model_page() {
  auto* page = new QWidget{this};
  auto* layout = new QVBoxLayout{page};
  auto* toolbar = new QToolBar{page};
  auto* reset_view = toolbar->addAction(tr("Сбросить вид"));
  toolbar->addSeparator();
  model_mode_ = new QLabel{tr("Режим: демонстрационная сеть"), toolbar};
  model_mode_->setObjectName("modelDataMode");
  toolbar->addWidget(model_mode_);
  auto* timeline_toolbar = new QToolBar{page};
  timeline_toolbar->setObjectName("activityTimelineToolbar");
  timeline_previous_action_ = timeline_toolbar->addAction(tr("Предыдущий кадр"));
  timeline_play_action_ = timeline_toolbar->addAction(tr("Воспроизвести"));
  timeline_next_action_ = timeline_toolbar->addAction(tr("Следующий кадр"));
  timeline_play_action_->setCheckable(true);
  timeline_previous_action_->setObjectName("timelinePreviousAction");
  timeline_play_action_->setObjectName("timelinePlayAction");
  timeline_next_action_->setObjectName("timelineNextAction");
  timeline_previous_action_->setEnabled(false);
  timeline_play_action_->setEnabled(false);
  timeline_next_action_->setEnabled(false);
  timeline_slider_ = new QSlider{Qt::Horizontal, timeline_toolbar};
  timeline_slider_->setObjectName("activityTimeline");
  timeline_slider_->setMinimumWidth(220);
  timeline_slider_->setEnabled(false);
  timeline_position_ = new QLabel{tr("Шаг модели —"), timeline_toolbar};
  timeline_position_->setObjectName("activityTimelinePosition");
  timeline_position_->setContentsMargins(8, 0, 12, 0);
  timeline_speed_ = new QComboBox{timeline_toolbar};
  timeline_speed_->setObjectName("activityPlaybackSpeed");
  timeline_speed_->addItem("0.5×", 500);
  timeline_speed_->addItem("1×", 250);
  timeline_speed_->addItem("2×", 125);
  timeline_speed_->addItem("4×", 63);
  timeline_speed_->setCurrentIndex(1);
  timeline_speed_->setEnabled(false);
  timeline_toolbar->addWidget(timeline_slider_);
  timeline_toolbar->addWidget(timeline_position_);
  auto* speed_label = new QLabel{tr("Скорость:"), timeline_toolbar};
  speed_label->setContentsMargins(0, 0, 4, 0);
  timeline_toolbar->addWidget(speed_label);
  timeline_toolbar->addWidget(timeline_speed_);
  auto* splitter = new QSplitter{Qt::Horizontal, page};
  network_viewport_ = new NetworkViewport{splitter};
  request_history_ = new QListWidget{splitter};
  request_history_->setObjectName("requestHistory");
  request_history_->addItem(tr("Тестовый сигнал: сенсорный вход"));
  request_history_->addItem(tr("Тестовый сигнал: внутренняя петля"));
  request_history_->addItem(tr("Тестовый сигнал: возмущение"));
  request_history_->setCurrentRow(0);
  request_history_->setToolTip(tr("Выберите запись, чтобы показать её путь в сети"));
  connect(reset_view, &QAction::triggered, network_viewport_, &NetworkViewport::reset_view);
  connect(request_history_, &QListWidget::currentRowChanged, network_viewport_,
          &NetworkViewport::select_trace);
  connect(network_viewport_, &NetworkViewport::timeline_ready, this,
          &MainWindow::configure_timeline);
  connect(network_viewport_, &NetworkViewport::trace_changed, this,
          &MainWindow::update_timeline_position);
  connect(timeline_slider_, &QSlider::valueChanged, this, [this](const int value) {
    if (request_history_->currentRow() != value) request_history_->setCurrentRow(value);
  });
  connect(timeline_previous_action_, &QAction::triggered, this, [this] { step_timeline(-1); });
  connect(timeline_next_action_, &QAction::triggered, this, [this] { step_timeline(1); });
  connect(timeline_play_action_, &QAction::toggled, this, &MainWindow::set_timeline_playing);
  timeline_timer_ = new QTimer{this};
  timeline_timer_->setInterval(timeline_speed_->currentData().toInt());
  connect(timeline_timer_, &QTimer::timeout, this, [this] { step_timeline(1); });
  connect(timeline_speed_, &QComboBox::currentIndexChanged, this,
          [this] { timeline_timer_->setInterval(timeline_speed_->currentData().toInt()); });
  splitter->addWidget(network_viewport_);
  splitter->addWidget(request_history_);
  splitter->handle(1)->setCursor(Qt::SizeHorCursor);
  splitter->setStretchFactor(0, 4);
  splitter->setStretchFactor(1, 1);
  layout->addWidget(toolbar);
  layout->addWidget(timeline_toolbar);
  layout->addWidget(splitter);
  return page;
}

void MainWindow::configure_timeline(const int trace_count) {
  set_timeline_playing(false);
  const auto available = trace_count > 0;
  timeline_slider_->setEnabled(available);
  timeline_slider_->setRange(0, std::max(0, trace_count - 1));
  timeline_slider_->setValue(0);
  timeline_speed_->setEnabled(trace_count > 1);
  timeline_play_action_->setEnabled(trace_count > 1);
  timeline_previous_action_->setEnabled(false);
  timeline_next_action_->setEnabled(trace_count > 1);
}

void MainWindow::update_timeline_position(const int trace_index, const int model_step) {
  const QSignalBlocker slider_blocker{timeline_slider_};
  timeline_slider_->setValue(trace_index);
  if (request_history_->currentRow() != trace_index) request_history_->setCurrentRow(trace_index);
  timeline_position_->setText(tr("Шаг модели %1 • кадр %2/%3")
                                  .arg(model_step)
                                  .arg(trace_index + 1)
                                  .arg(timeline_slider_->maximum() + 1));
  timeline_previous_action_->setEnabled(trace_index > 0);
  timeline_next_action_->setEnabled(trace_index < timeline_slider_->maximum());
  if (trace_index >= timeline_slider_->maximum() && timeline_play_action_->isChecked())
    set_timeline_playing(false);
}

void MainWindow::set_timeline_playing(const bool playing) {
  const auto can_play = playing && timeline_slider_ != nullptr && timeline_slider_->isEnabled() &&
                        timeline_slider_->maximum() > 0;
  if (can_play) {
    if (timeline_slider_->value() >= timeline_slider_->maximum())
      request_history_->setCurrentRow(0);
    timeline_play_action_->setText(tr("Пауза"));
    timeline_timer_->start();
    return;
  }
  if (timeline_timer_ != nullptr) timeline_timer_->stop();
  if (timeline_play_action_ != nullptr) {
    timeline_play_action_->setText(tr("Воспроизвести"));
    if (timeline_play_action_->isChecked()) timeline_play_action_->setChecked(false);
  }
}

void MainWindow::step_timeline(const int delta) {
  if (timeline_slider_ == nullptr || !timeline_slider_->isEnabled()) return;
  const auto current = timeline_slider_->value();
  const auto target = std::clamp(current + delta, 0, timeline_slider_->maximum());
  if (target == current && delta > 0) {
    set_timeline_playing(false);
    return;
  }
  request_history_->setCurrentRow(target);
}

QWidget* MainWindow::create_data_page() {
  auto* page = new QWidget{this};
  auto* layout = new QVBoxLayout{page};
  auto* actions = new QToolBar{page};
  actions->addAction(tr("Импортировать CSV"));
  actions->addAction(tr("Проверить подготовленную модель"));
  auto* list = new QTableWidget{0, 5, page};
  list->setObjectName("datasetsTable");
  list->setHorizontalHeaderLabels(
      {tr("Набор"), tr("Версия"), tr("Нейроны"), tr("Связи"), tr("Контрольная сумма")});
  auto* datasets_header = list->horizontalHeader();
  datasets_header->setSectionResizeMode(QHeaderView::ResizeToContents);
  datasets_header->setSectionResizeMode(0, QHeaderView::Stretch);
  datasets_header->setSectionResizeMode(4, QHeaderView::Stretch);
  datasets_header->setSectionsMovable(false);
  layout->addWidget(actions);
  layout->addWidget(list);
  return page;
}

QWidget* MainWindow::create_settings_page() {
  auto* page = new QWidget{this};
  auto* layout = new QVBoxLayout{page};
  auto* execution = new QGroupBox{tr("Выполнение"), page};
  auto* execution_form = new QFormLayout{execution};
  gpu_combo_ = new QComboBox{execution};
  gpu_combo_->setObjectName("computeDeviceCombo");
  gpu_combo_->addItem(tr("Автоматически / CPU"), QString{});
  auto* parallel = new QSpinBox{execution};
  parallel->setRange(1, 64);
  auto* repetitions = new QSpinBox{execution};
  repetitions->setRange(1, 10000);
  execution_form->addRow(tr("Видеокарта для экспериментов:"), gpu_combo_);
  execution_form->addRow(tr("Параллельные модели:"), parallel);
  execution_form->addRow(tr("Количество повторов:"), repetitions);

  auto* appearance = new QGroupBox{tr("Интерфейс"), page};
  auto* appearance_form = new QFormLayout{appearance};
  auto* language = new QComboBox{appearance};
  language->setObjectName("languageCombo");
  language->addItem("Русский", "ru");
  language->addItem("English", "en");
  const auto application_language = QCoreApplication::instance()->property("uiLanguage").toString();
  const QSettings stored_settings;
  const auto stored_language = normalized_language_code(
      application_language.isEmpty() ? stored_settings.value("ui/language", "ru").toString()
                                     : application_language);
  language->setCurrentIndex(language->findData(stored_language));
  auto* language_status =
      new QLabel{tr("Текущий язык: %1").arg(language_display_name(stored_language)), appearance};
  language_status->setObjectName("languageStatus");
  language_status->setWordWrap(true);
  appearance_form->addRow(tr("Язык интерфейса:"), language);
  appearance_form->addRow(language_status);
  connect(language, &QComboBox::currentIndexChanged, this, [language, language_status] {
    QSettings{}.setValue("ui/language", language->currentData().toString());
    language_status->setText(QObject::tr("Язык будет применён после перезапуска программы."));
  });

  auto* logging = new QGroupBox{tr("Подробность логирования"), page};
  auto* logging_form = new QFormLayout{logging};
  auto* level = new QComboBox{logging};
  level->setObjectName("logLevelCombo");
  level->addItems({tr("Отладка"), tr("Информация"), tr("Предупреждение"), tr("Ошибка")});
  const auto current_log_settings = logger_->settings();
  level->setCurrentIndex(static_cast<int>(current_log_settings.minimum_level));
  auto* api = new QCheckBox{tr("Записывать API"), logging};
  api->setChecked(current_log_settings.record_api);
  auto* python = new QCheckBox{tr("Записывать вывод Python"), logging};
  python->setChecked(current_log_settings.record_python);
  auto* ui = new QCheckBox{tr("Записывать действия интерфейса"), logging};
  ui->setChecked(current_log_settings.record_ui);
  auto* rendering = new QCheckBox{tr("Подробности 3D-рендера"), logging};
  rendering->setChecked(current_log_settings.record_rendering);
  auto* apply = new QPushButton{tr("Применить логирование"), logging};
  logging_form->addRow(tr("Минимальный уровень:"), level);
  logging_form->addRow(api);
  logging_form->addRow(python);
  logging_form->addRow(ui);
  logging_form->addRow(rendering);
  logging_form->addRow(apply);

  connect(apply, &QPushButton::clicked, this, [this, level, api, python, ui, rendering] {
    auto settings = logger_->settings();
    settings.minimum_level = static_cast<LogLevel>(level->currentIndex());
    settings.record_api = api->isChecked();
    settings.record_python = python->isChecked();
    settings.record_ui = ui->isChecked();
    settings.record_rendering = rendering->isChecked();
    logger_->set_settings(settings);
    QSettings persisted;
    persisted.setValue("logging/minimum_level", level->currentIndex());
    persisted.setValue("logging/record_api", api->isChecked());
    persisted.setValue("logging/record_python", python->isChecked());
    persisted.setValue("logging/record_ui", ui->isChecked());
    persisted.setValue("logging/record_rendering", rendering->isChecked());
    logger_->log(LogLevel::Info, LogCategory::Application, "logging_settings_changed");
    statusBar()->showMessage(tr("Настройки логирования применены"), 3000);
  });
  connect(gpu_combo_, &QComboBox::currentIndexChanged, this,
          [this](const int) { select_compute_device(); });

  layout->addWidget(execution);
  layout->addWidget(appearance);
  layout->addWidget(logging);
  layout->addStretch();
  return page;
}

}  // namespace flylab::desktop
