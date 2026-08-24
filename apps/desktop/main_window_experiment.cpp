#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPushButton>
#include <QSpinBox>
#include <QUuid>
#include <QVBoxLayout>
#include <nlohmann/json.hpp>

#include "crash_diagnostics.hpp"
#include "main_window.hpp"
#include "server_monitor.hpp"

#ifndef FLYLAB_SOURCE_MODEL_CATALOG
#define FLYLAB_SOURCE_MODEL_CATALOG "profiles/model_catalog.json"
#endif

namespace flylab::desktop {

QWidget* MainWindow::create_experiment_page() {
  auto* page = new QWidget{this};
  page->setObjectName("experimentEditor");
  auto* layout = new QVBoxLayout{page};
  auto* hypothesis = new QGroupBox{tr("Гипотеза и происхождение данных"), page};
  auto* hypothesis_form = new QFormLayout{hypothesis};
  model_profile_combo_ = new QComboBox{hypothesis};
  model_profile_combo_->setObjectName("modelProfileCombo");
  model_profile_status_ = new QLabel{hypothesis};
  model_profile_status_->setObjectName("modelProfileStatus");
  model_profile_status_->setWordWrap(true);
  experiment_name_ = new QLineEdit{tr("Самостоятельный сигнал и внешнее воздействие"), hypothesis};
  experiment_name_->setObjectName("experimentName");
  dataset_id_ = new QLineEdit{"synthetic-minimal", hypothesis};
  dataset_version_ = new QLineEdit{"v0", hypothesis};
  bundle_path_ = new QLineEdit{"data/examples/minimal_leg_bundle", hypothesis};
  experiment_seed_ = new QSpinBox{hypothesis};
  experiment_seed_->setRange(0, 1'000'000'000);
  experiment_seed_->setValue(42);
  hypothesis_form->addRow(tr("Профиль модели:"), model_profile_combo_);
  hypothesis_form->addRow(QString{}, model_profile_status_);
  hypothesis_form->addRow(tr("Название:"), experiment_name_);
  hypothesis_form->addRow(tr("Идентификатор набора данных:"), dataset_id_);
  hypothesis_form->addRow(tr("Версия:"), dataset_version_);
  hypothesis_form->addRow(tr("Папка подготовленной модели:"), bundle_path_);
  hypothesis_form->addRow(tr("Начальное значение пары:"), experiment_seed_);

  auto* network_model = new QGroupBox{tr("Сеть и численная модель"), page};
  auto* network_model_form = new QFormLayout{network_model};
  network_neuron_count_ = new QSpinBox{network_model};
  network_neuron_count_->setObjectName("networkNeuronCount");
  network_neuron_count_->setRange(1, 5'000'000);
  network_neuron_count_->setValue(5);
  network_input_neuron_ = new QSpinBox{network_model};
  network_input_neuron_->setObjectName("networkInputNeuron");
  network_input_neuron_->setRange(0, 4);
  network_output_neuron_ = new QSpinBox{network_model};
  network_output_neuron_->setObjectName("networkOutputNeuron");
  network_output_neuron_->setRange(0, 4);
  network_output_neuron_->setValue(4);
  model_leak_ = new QDoubleSpinBox{network_model};
  model_leak_->setObjectName("modelLeak");
  model_leak_->setRange(0.0001, 1.0);
  model_leak_->setDecimals(4);
  model_leak_->setValue(0.2);
  model_gain_ = new QDoubleSpinBox{network_model};
  model_gain_->setObjectName("modelGain");
  model_gain_->setRange(0.0, 10.0);
  model_gain_->setDecimals(4);
  model_gain_->setValue(1.0);
  model_steps_ = new QSpinBox{network_model};
  model_steps_->setObjectName("modelSteps");
  model_steps_->setRange(1, 1'000'000);
  model_steps_->setValue(50);
  model_trace_stride_ = new QSpinBox{network_model};
  model_trace_stride_->setObjectName("modelTraceStride");
  model_trace_stride_->setRange(1, model_steps_->value());
  model_trace_stride_->setValue(1);
  network_model_form->addRow(tr("Количество нейронов:"), network_neuron_count_);
  network_model_form->addRow(tr("Входной нейрон (локальный индекс):"), network_input_neuron_);
  network_model_form->addRow(tr("Выходной нейрон (локальный индекс):"), network_output_neuron_);
  network_model_form->addRow(tr("Коэффициент утечки:"), model_leak_);
  network_model_form->addRow(tr("Коэффициент усиления:"), model_gain_);
  network_model_form->addRow(tr("Шаги модели:"), model_steps_);
  network_model_form->addRow(tr("Сохранять каждый N-й шаг:"), model_trace_stride_);
  connect(network_neuron_count_, &QSpinBox::valueChanged, this, [this](const int count) {
    network_input_neuron_->setMaximum(count - 1);
    network_output_neuron_->setMaximum(count - 1);
  });
  connect(model_steps_, &QSpinBox::valueChanged, this,
          [this](const int steps) { model_trace_stride_->setMaximum(steps); });

  auto make_angle = [page](const double value) {
    auto* spin = new QDoubleSpinBox{page};
    spin->setRange(-10.0, 10.0);
    spin->setDecimals(4);
    spin->setSingleStep(0.05);
    spin->setValue(value);
    return spin;
  };
  auto* conditions = new QGroupBox{tr("Условия пары"), page};
  conditions->setObjectName("conditionsEditor");
  auto* conditions_layout = new QGridLayout{conditions};
  conditions_layout->addWidget(new QLabel{tr("Условие"), conditions}, 0, 0);
  conditions_layout->addWidget(new QLabel{tr("Происхождение"), conditions}, 0, 1);
  conditions_layout->addWidget(new QLabel{tr("Ожидалось"), conditions}, 0, 2);
  conditions_layout->addWidget(new QLabel{tr("Наблюдалось"), conditions}, 0, 3);
  conditions_layout->addWidget(new QLabel{tr("Контроль"), conditions}, 1, 0);
  conditions_layout->addWidget(new QLabel{tr("Самостоятельное"), conditions}, 1, 1);
  control_expected_ = make_angle(0.4);
  control_observed_ = make_angle(0.38);
  conditions_layout->addWidget(control_expected_, 1, 2);
  conditions_layout->addWidget(control_observed_, 1, 3);
  conditions_layout->addWidget(new QLabel{tr("Возмущение"), conditions}, 2, 0);
  conditions_layout->addWidget(new QLabel{tr("Внешнее"), conditions}, 2, 1);
  perturbation_expected_ = make_angle(0.4);
  perturbation_observed_ = make_angle(0.1);
  conditions_layout->addWidget(perturbation_expected_, 2, 2);
  conditions_layout->addWidget(perturbation_observed_, 2, 3);

  auto* provenance = new QGroupBox{tr("Достоверность описания модели"), page};
  auto* provenance_form = new QFormLayout{provenance};
  auto make_provenance = [this, provenance](const int selected) {
    auto* combo = new QComboBox{provenance};
    combo->addItem(tr("Известно"), "known");
    combo->addItem(tr("Выведено из данных"), "inferred");
    combo->addItem(tr("Принято как допущение"), "assumed");
    combo->setCurrentIndex(selected);
    return combo;
  };
  structure_provenance_ = make_provenance(0);
  pathways_provenance_ = make_provenance(1);
  weights_provenance_ = make_provenance(2);
  structure_provenance_->setObjectName("structureProvenance");
  pathways_provenance_->setObjectName("pathwaysProvenance");
  weights_provenance_->setObjectName("weightsProvenance");
  provenance_form->addRow(tr("Структура:"), structure_provenance_);
  provenance_form->addRow(tr("Пути сигналов:"), pathways_provenance_);
  provenance_form->addRow(tr("Веса связей:"), weights_provenance_);

  connect(model_profile_combo_, &QComboBox::currentIndexChanged, this,
          &MainWindow::apply_model_profile);
  load_model_profiles();

  auto* actions = new QWidget{page};
  auto* actions_layout = new QHBoxLayout{actions};
  auto* validate = new QPushButton{tr("Проверить эксперимент"), actions};
  validate->setObjectName("validateExperimentButton");
  submit_experiment_button_ = new QPushButton{tr("Запустить контроль + возмущение"), actions};
  submit_experiment_button_->setObjectName("submitExperimentPairButton");
  actions_layout->addWidget(validate);
  actions_layout->addWidget(submit_experiment_button_);
  actions_layout->addStretch();
  experiment_validation_ = new QLabel{tr("Заполните параметры и проверьте эксперимент."), page};
  experiment_validation_->setObjectName("experimentValidation");
  experiment_status_ = new QLabel{tr("Пара ещё не запускалась."), page};
  experiment_status_->setObjectName("experimentPairStatus");
  comparison_summary_ = new QLabel{tr("Сравнение появится после завершения обоих запусков."), page};
  comparison_summary_->setObjectName("experimentComparison");
  comparison_summary_->setFrameShape(QFrame::StyledPanel);
  comparison_summary_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  comparison_summary_->setWordWrap(true);
  connect(validate, &QPushButton::clicked, this, [this] { validate_experiment(); });
  connect(submit_experiment_button_, &QPushButton::clicked, this,
          &MainWindow::submit_experiment_pair);
  layout->addWidget(hypothesis);
  layout->addWidget(network_model);
  layout->addWidget(conditions);
  layout->addWidget(provenance);
  layout->addWidget(actions);
  layout->addWidget(experiment_validation_);
  layout->addWidget(experiment_status_);
  layout->addWidget(comparison_summary_);
  layout->addStretch();
  return page;
}

void MainWindow::load_model_profiles() {
  const auto configured = qEnvironmentVariable("FLYLAB_MODEL_PROFILE_CATALOG");
  const auto installed = QCoreApplication::applicationDirPath() + "/profiles/model_catalog.json";
  const auto catalog =
      !configured.isEmpty()
          ? configured
          : (QFileInfo::exists(installed) ? installed
                                          : QString::fromUtf8(FLYLAB_SOURCE_MODEL_CATALOG));
  try {
    model_profiles_ = flylab::desktop::load_model_profiles(catalog.toStdString());
    model_profile_combo_->clear();
    for (const auto& profile : model_profiles_) {
      QString label = QString::fromStdString(profile.display_name);
      if (profile.id == "synthetic-minimal-v0")
        label = tr("Демонстрация FlyLab — 5 нейронов");
      else if (profile.id == "banc-v888-dnp32-h1-n2000-v2")
        label = tr("BANC v888 — DNp32, один переход");
      model_profile_combo_->addItem(label, QString::fromStdString(profile.id));
    }
    apply_model_profile(0);
  } catch (const std::exception& error) {
    model_profiles_.clear();
    model_profile_combo_->clear();
    model_profile_combo_->setEnabled(false);
    model_profile_status_->setText(
        tr("Каталог профилей недоступен: %1").arg(QString::fromUtf8(error.what())));
  }
}

void MainWindow::apply_model_profile(const int index) {
  if (index < 0 || static_cast<std::size_t>(index) >= model_profiles_.size()) return;
  const auto& profile = model_profiles_[static_cast<std::size_t>(index)];
  QString experiment_name = QString::fromStdString(profile.experiment_name);
  if (profile.id == "synthetic-minimal-v0")
    experiment_name = tr("Самостоятельный сигнал и внешнее воздействие");
  else if (profile.id == "banc-v888-dnp32-h1-n2000-v2")
    experiment_name = tr("Инженерный срез BANC v888 DNp32");
  experiment_name_->setText(experiment_name);
  dataset_id_->setText(QString::fromStdString(profile.dataset_id));
  dataset_version_->setText(QString::fromStdString(profile.dataset_version));
  bundle_path_->setText(QString::fromStdString(profile.bundle_path));
  network_neuron_count_->setValue(static_cast<int>(profile.neuron_count));
  network_input_neuron_->setValue(static_cast<int>(profile.input_neuron));
  network_output_neuron_->setValue(static_cast<int>(profile.output_neuron));
  model_leak_->setValue(profile.leak);
  model_gain_->setValue(profile.gain);
  model_steps_->setValue(static_cast<int>(profile.steps));
  model_trace_stride_->setValue(static_cast<int>(profile.trace_stride));
  const auto select_provenance = [](QComboBox* combo, const std::string& value) {
    const auto index = combo->findData(QString::fromStdString(value));
    if (index >= 0) combo->setCurrentIndex(index);
  };
  select_provenance(structure_provenance_, profile.structure_provenance);
  select_provenance(pathways_provenance_, profile.pathways_provenance);
  select_provenance(weights_provenance_, profile.weights_provenance);
  QString description = QString::fromStdString(profile.description);
  if (profile.id == "synthetic-minimal-v0")
    description = tr("Малая синтетическая сеть для проверки клиента и API.");
  else if (profile.id == "banc-v888-dnp32-h1-n2000-v2")
    description = tr("Реальный инженерный срез BANC: 173 нейрона и 662 направленные связи.");
  model_profile_status_->setText(
      tr("Профиль загружен: %1 Поля ниже можно изменить перед запуском.").arg(description));
}

bool MainWindow::validate_experiment() {
  QStringList errors;
  if (experiment_name_->text().trimmed().isEmpty()) errors.push_back(tr("нет названия"));
  if (dataset_id_->text().trimmed().isEmpty())
    errors.push_back(tr("нет идентификатора набора данных"));
  if (dataset_version_->text().trimmed().isEmpty())
    errors.push_back(tr("нет версии набора данных"));
  if (bundle_path_->text().trimmed().isEmpty())
    errors.push_back(tr("не указана папка подготовленной модели"));
  if (endpoint_.empty()) errors.push_back(tr("нет подключения к серверу"));
  if (monitor_ == nullptr) errors.push_back(tr("монитор сервера не запущен"));
  if (!errors.isEmpty()) {
    experiment_validation_->setText(tr("Проверка не пройдена: %1.").arg(errors.join(", ")));
    return false;
  }
  const auto device = gpu_combo_ == nullptr ? QString{} : gpu_combo_->currentData().toString();
  const auto executable =
      gpu_combo_ != nullptr && gpu_combo_->currentData(Qt::UserRole + 1).toBool();
  if (!device.isEmpty() && !executable) {
    experiment_validation_->setText(
        tr("Проверка не пройдена: выбранная GPU недоступна для вычислений."));
    return false;
  }
  experiment_validation_->setText(
      device.isEmpty() ? tr("Проверка пройдена. Расчёт будет выполнен на CPU.")
                       : tr("Проверка пройдена. Расчёт будет выполнен на GPU %1.").arg(device));
  return true;
}

void MainWindow::submit_experiment_pair() {
  if (!validate_experiment()) return;
  const auto group_id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  const auto preferred_device =
      gpu_combo_ == nullptr ? QString{} : gpu_combo_->currentData().toString();
  const auto backend = preferred_device.isEmpty() ? "cpu" : "cuda";
  const auto make_manifest = [&](const QString& role, const QString& origin, const double expected,
                                 const double observed) {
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
         {{"origin", origin.toStdString()},
          {"expected_joint_angle", expected},
          {"observed_joint_angle", observed}}},
        {"experiment",
         {{"group_id", group_id.toStdString()},
          {"role", role.toStdString()},
          {"provenance",
           {{"structure", structure_provenance_->currentData().toString().toStdString()},
            {"pathways", pathways_provenance_->currentData().toString().toStdString()},
            {"weights", weights_provenance_->currentData().toString().toStdString()}}}}},
        {"execution", {{"preferred_compute_device", preferred_device.toStdString()}}}};
    return QString::fromStdString(manifest.dump(2));
  };
  const auto control = make_manifest("control", "self_generated", control_expected_->value(),
                                     control_observed_->value());
  const auto perturbation = make_manifest(
      "perturbation", "external", perturbation_expected_->value(), perturbation_observed_->value());
  submit_experiment_button_->setEnabled(false);
  experiment_status_->setText(tr("Отправка группы %1…").arg(group_id));
  comparison_summary_->setText(tr("Ожидание результатов обоих запусков…"));
  QMetaObject::invokeMethod(monitor_, "submit_experiment_pair", Qt::QueuedConnection,
                            Q_ARG(QString, control), Q_ARG(QString, perturbation));
}

void MainWindow::update_experiment_pair_status(const QVariantMap& status) {
  experiment_status_->setText(
      tr("Группа %1 — контроль: %2 | возмущение: %3")
          .arg(status.value("group_id").toString(),
               localized_run_state(status.value("control").toString()),
               localized_run_state(status.value("perturbation").toString())));
}

void MainWindow::show_experiment_comparison(const QVariantMap& comparison) {
  const auto group_id = comparison.value("group_id").toString();
  set_crash_checkpoint("experiment_comparison_begin:" + group_id.toStdString());
  const auto row = [&comparison](const QString& title, const QString& key, const int precision) {
    return tr("%1: контроль %2 | возмущение %3 | Δ %4")
        .arg(title)
        .arg(comparison.value("control_" + key).toDouble(), 0, 'f', precision)
        .arg(comparison.value("perturbation_" + key).toDouble(), 0, 'f', precision)
        .arg(comparison.value("delta_" + key).toDouble(), 0, 'f', precision);
  };
  comparison_summary_->setText(
      tr("<b>Сравнение завершено</b> (%1)<br>%2<br>%3<br>%4<br>%5<br>Вычислитель: %6")
          .arg(comparison.value("group_id").toString(),
               row(tr("Ошибка предсказания"), "prediction_error", 6),
               row(tr("Самосогласованность"), "self_evidence", 6),
               row(tr("Внутреннее состояние"), "internal_state", 6),
               row(tr("Время, мс"), "wall_time_ms", 1), comparison.value("backend").toString()));
  submit_experiment_button_->setEnabled(true);
  logger_->log(LogLevel::Info, LogCategory::Api, "experiment_pair_compared",
               {{"group_id", comparison.value("group_id").toString().toStdString()}});
  set_crash_checkpoint("experiment_comparison_end:" + group_id.toStdString());
}

}  // namespace flylab::desktop
