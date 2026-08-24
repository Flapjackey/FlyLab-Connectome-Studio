#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QProcess>
#include <QSaveFile>
#include <QSpinBox>
#include <QSplitter>
#include <QTextCursor>
#include <QToolBar>
#include <QTreeView>
#include <QVBoxLayout>
#include <nlohmann/json.hpp>

#include "main_window.hpp"
#include "python_execution_worker.hpp"
#include "python_syntax_highlighter.hpp"

namespace flylab::desktop {

QWidget* MainWindow::create_code_page() {
  auto* page = new QWidget{this};
  auto* layout = new QVBoxLayout{page};
  auto* toolbar = new QToolBar{page};
  auto* open_project = toolbar->addAction(tr("Открыть проект"));
  auto* save = toolbar->addAction(tr("Сохранить"));
  auto* validate = toolbar->addAction(tr("Проверить синтаксис"));
  run_python_action_ = toolbar->addAction(tr("Запустить на сервере"));
  cancel_python_action_ = toolbar->addAction(tr("Отменить выполнение"));
  open_project->setObjectName("openPythonProjectAction");
  save->setObjectName("savePythonAction");
  validate->setObjectName("validatePythonAction");
  run_python_action_->setObjectName("runPythonOnServerAction");
  cancel_python_action_->setObjectName("cancelPythonExecutionAction");
  run_python_action_->setEnabled(!endpoint_.empty());
  cancel_python_action_->setEnabled(false);
  run_python_action_->setToolTip(endpoint_.empty()
                                     ? tr("Сначала подключитесь к серверу")
                                     : tr("Выполнить через ограниченный API сервера"));
  auto* splitter = new QSplitter{Qt::Horizontal, page};
  project_tree_ = new QTreeView{splitter};
  project_tree_->setObjectName("projectTree");
  project_model_ = new QFileSystemModel{project_tree_};
  project_model_->setNameFilters({"*.py"});
  project_model_->setNameFilterDisables(false);
  const auto initial_root = QDir::currentPath();
  project_model_->setRootPath(initial_root);
  project_tree_->setModel(project_model_);
  project_tree_->setRootIndex(project_model_->index(initial_root));
  project_tree_->setColumnHidden(1, true);
  project_tree_->setColumnHidden(2, true);
  project_tree_->setColumnHidden(3, true);
  project_tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  project_tree_->header()->setSectionsMovable(false);
  auto* editor_panel = new QWidget{splitter};
  auto* editor_layout = new QVBoxLayout{editor_panel};
  current_python_file_ = new QLabel{tr("Новый несохранённый сценарий"), editor_panel};
  current_python_file_->setObjectName("currentPythonFile");
  python_editor_ = new QPlainTextEdit{editor_panel};
  python_editor_->setObjectName("pythonEditor");
  python_editor_->setPlaceholderText(
      tr("# Python управляет экспериментом; состояние модели остаётся в C++\n"));
  python_editor_->setLineWrapMode(QPlainTextEdit::NoWrap);
  python_editor_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  new PythonSyntaxHighlighter{python_editor_->document()};
  python_validation_ = new QLabel{tr("Синтаксис ещё не проверен."), editor_panel};
  python_validation_->setObjectName("pythonValidation");
  python_output_ = new QPlainTextEdit{editor_panel};
  python_output_->setObjectName("pythonOutput");
  python_output_->setReadOnly(true);
  python_output_->setPlaceholderText(
      tr("Здесь появятся stdout, stderr и идентификаторы запусков."));
  editor_layout->addWidget(current_python_file_);
  editor_layout->addWidget(python_editor_);
  editor_layout->addWidget(python_validation_);
  editor_layout->addWidget(python_output_);
  splitter->addWidget(project_tree_);
  splitter->addWidget(editor_panel);
  splitter->handle(1)->setCursor(Qt::SizeHorCursor);
  splitter->setStretchFactor(1, 4);
  connect(open_project, &QAction::triggered, this, &MainWindow::choose_python_project);
  connect(save, &QAction::triggered, this, &MainWindow::save_python_file);
  connect(validate, &QAction::triggered, this, &MainWindow::validate_python_code);
  connect(run_python_action_, &QAction::triggered, this, &MainWindow::run_python_on_server);
  connect(cancel_python_action_, &QAction::triggered, this, &MainWindow::cancel_python_execution);
  connect(project_tree_, &QTreeView::doubleClicked, this, &MainWindow::open_python_file);
  connect(python_editor_, &QPlainTextEdit::textChanged, this, [this] {
    python_validation_->setText(tr("Изменено — требуется новая проверка синтаксиса."));
  });
  layout->addWidget(toolbar);
  layout->addWidget(splitter);
  return page;
}

void MainWindow::choose_python_project() {
  const auto directory = QFileDialog::getExistingDirectory(
      this, tr("Выберите папку Python-проекта"), project_model_->rootPath());
  if (directory.isEmpty()) return;
  project_model_->setRootPath(directory);
  project_tree_->setRootIndex(project_model_->index(directory));
  logger_->log(LogLevel::Info, LogCategory::Python, "python_project_opened",
               {{"path", directory.toStdString()}});
}

void MainWindow::open_python_file(const QModelIndex& index) {
  const auto path = project_model_->filePath(index);
  const QFileInfo info{path};
  if (!info.isFile() || info.suffix().compare("py", Qt::CaseInsensitive) != 0) return;
  QFile input{path};
  if (!input.open(QIODevice::ReadOnly | QIODevice::Text)) {
    python_validation_->setText(tr("Не удалось открыть %1").arg(path));
    return;
  }
  python_editor_->setPlainText(QString::fromUtf8(input.readAll()));
  current_python_path_ = path;
  current_python_file_->setText(path);
  python_validation_->setText(tr("Файл загружен — синтаксис ещё не проверен."));
  logger_->log(LogLevel::Info, LogCategory::Python, "python_file_opened",
               {{"path", path.toStdString()}});
}

void MainWindow::save_python_file() {
  auto path = current_python_path_;
  if (path.isEmpty())
    path = QFileDialog::getSaveFileName(this, tr("Сохранить Python-сценарий"),
                                        project_model_->rootPath(), tr("Python (*.py)"));
  if (path.isEmpty()) return;
  QSaveFile output{path};
  if (!output.open(QIODevice::WriteOnly | QIODevice::Text)) {
    python_validation_->setText(tr("Не удалось сохранить %1").arg(path));
    return;
  }
  output.write(python_editor_->toPlainText().toUtf8());
  if (!output.commit()) {
    python_validation_->setText(tr("Не удалось завершить сохранение %1").arg(path));
    return;
  }
  current_python_path_ = path;
  current_python_file_->setText(path);
  python_validation_->setText(tr("Файл сохранён — выполните проверку синтаксиса."));
  logger_->log(LogLevel::Info, LogCategory::Python, "python_file_saved",
               {{"path", path.toStdString()}});
}

void MainWindow::validate_python_code() {
  static const QString validator =
      "import ast,sys\n"
      "try:\n"
      " ast.parse(sys.stdin.read(), filename='<FlyLab editor>')\n"
      "except SyntaxError as e:\n"
      " print(f'{e.lineno or 0}\\t{e.offset or 0}\\t{e.msg}', file=sys.stderr)\n"
      " raise SystemExit(1)\n";
  QProcess process;
  process.start("python", {"-I", "-c", validator});
  if (!process.waitForStarted(2000)) {
    python_validation_->setText(tr("Python не найден в PATH; проверка невозможна."));
    return;
  }
  process.write(python_editor_->toPlainText().toUtf8());
  process.closeWriteChannel();
  if (!process.waitForFinished(3000)) {
    process.kill();
    process.waitForFinished();
    python_validation_->setText(tr("Проверка синтаксиса превысила лимит 3 секунды."));
    return;
  }
  if (process.exitCode() == 0) {
    python_validation_->setText(
        tr("Синтаксис корректен. Код не выполнялся — использован только ast.parse."));
    logger_->log(LogLevel::Info, LogCategory::Python, "python_syntax_valid");
    return;
  }
  const auto fields = QString::fromUtf8(process.readAllStandardError()).trimmed().split('\t');
  const auto detail = fields.size() >= 3
                          ? tr("Строка %1, позиция %2: %3").arg(fields[0], fields[1], fields[2])
                          : tr("Ошибка синтаксиса: %1").arg(fields.join(' '));
  python_validation_->setText(detail);
  logger_->log(LogLevel::Warning, LogCategory::Python, "python_syntax_invalid",
               {{"detail", detail.toStdString()}});
}

void MainWindow::run_python_on_server() {
  if (endpoint_.empty()) {
    python_validation_->setText(tr("Нет подключения к серверу."));
    return;
  }
  if (!validate_experiment()) return;
  const auto preferred_device =
      gpu_combo_ == nullptr ? QString{} : gpu_combo_->currentData().toString();
  const auto backend = preferred_device.isEmpty() ? "cpu" : "cuda";
  const nlohmann::json manifest{
      {"schema_version", 1},
      {"name", experiment_name_->text().trimmed().toStdString()},
      {"seed", experiment_seed_->value()},
      {"dataset",
       {{"id", dataset_id_->text().trimmed().toStdString()},
        {"version", dataset_version_->text().trimmed().toStdString()}}},
      {"model",
       {{"kind", "rate"},
        {"backend", backend},
        {"leak", model_leak_->value()},
        {"gain", model_gain_->value()},
        {"steps", model_steps_->value()},
        {"trace_stride", model_trace_stride_->value()}}},
      {"network",
       {{"bundle_path", bundle_path_->text().trimmed().toStdString()},
        {"neuron_count", network_neuron_count_->value()},
        {"input_neuron", network_input_neuron_->value()},
        {"output_neuron", network_output_neuron_->value()}}},
      {"scenario",
       {{"origin", "self_generated"},
        {"expected_joint_angle", control_expected_->value()},
        {"observed_joint_angle", control_observed_->value()}}},
      {"experiment",
       {{"group_id", ""},
        {"role", "standalone"},
        {"provenance",
         {{"structure", structure_provenance_->currentData().toString().toStdString()},
          {"pathways", pathways_provenance_->currentData().toString().toStdString()},
          {"weights", weights_provenance_->currentData().toString().toStdString()}}}}},
      {"execution", {{"preferred_compute_device", preferred_device.toStdString()}}}};

  if (python_worker_ == nullptr) {
    python_validation_->setText(tr("Фоновый обработчик Python недоступен."));
    return;
  }
  python_validation_->setText(tr("Сценарий отправляется на сервер…"));
  python_output_->clear();
  run_python_action_->setEnabled(false);
  cancel_python_action_->setEnabled(true);
  QMetaObject::invokeMethod(python_worker_, "execute", Qt::QueuedConnection,
                            Q_ARG(QString, python_editor_->toPlainText()),
                            Q_ARG(QString, QString::fromStdString(manifest.dump())));
}

void MainWindow::cancel_python_execution() {
  if (python_worker_ == nullptr || !cancel_python_action_->isEnabled()) return;
  python_worker_->request_cancel();
  cancel_python_action_->setEnabled(false);
  python_validation_->setText(tr("Запрошена отмена Python-сценария…"));
  logger_->log(LogLevel::Info, LogCategory::Python, "python_server_cancel_requested");
}

void MainWindow::handle_python_event(const QString& type, const QString& text) {
  if (type == "status") {
    if (text == "validating")
      python_validation_->setText(tr("Сервер проверяет сценарий…"));
    else if (text == "executing")
      python_validation_->setText(tr("Сценарий выполняется в изолированной среде…"));
    else if (text == "submitted")
      python_validation_->setText(tr("План проверен; запуски поставлены в очередь."));
    return;
  }
  auto cursor = python_output_->textCursor();
  cursor.movePosition(QTextCursor::End);
  if (type == "stdout")
    cursor.insertText(text);
  else if (type == "stderr")
    cursor.insertText("\nstderr: " + text + "\n");
  else if (type == "run_id")
    cursor.insertText("\n" + tr("Создан запуск: %1").arg(text) + "\n");
  python_output_->setTextCursor(cursor);
  python_output_->ensureCursorVisible();
}

void MainWindow::finish_python_execution(const QVariantMap& result) {
  run_python_action_->setEnabled(!endpoint_.empty());
  cancel_python_action_->setEnabled(false);
  const auto status = result.value("status").toString();
  const auto run_ids = result.value("run_ids").toList();
  if (status == "completed") {
    python_validation_->setText(tr("Сценарий принят: создано запусков — %1.").arg(run_ids.size()));
    logger_->log(LogLevel::Info, LogCategory::Python, "python_server_plan_submitted",
                 {{"run_count", run_ids.size()}});
  } else if (status == "cancelled") {
    python_validation_->setText(tr("Выполнение Python-сценария отменено."));
    logger_->log(LogLevel::Info, LogCategory::Python, "python_server_cancelled");
  } else {
    python_validation_->setText(tr("Сценарий отклонён политикой сервера."));
    logger_->log(LogLevel::Warning, LogCategory::Python, "python_server_plan_rejected");
  }
}

void MainWindow::fail_python_execution(const QString& message) {
  run_python_action_->setEnabled(!endpoint_.empty());
  cancel_python_action_->setEnabled(false);
  python_validation_->setText(tr("Ошибка API Python: %1").arg(message));
  logger_->log(LogLevel::Error, LogCategory::Python, "python_server_api_failed",
               {{"message", message.toStdString()}});
}

}  // namespace flylab::desktop
