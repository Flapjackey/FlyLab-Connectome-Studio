#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QEventLoop>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QTreeView>
#include <QWindow>
#include <cassert>
#include <cmath>
#include <memory>
#include <set>

#include "desktop_logger.hpp"
#include "i18n/source_translator.hpp"
#include "main_window.hpp"
#include "network_viewport.hpp"

int main(int argc, char** argv) {
  QApplication application{argc, argv};
  flylab::desktop::LogSettings settings;
  settings.root = std::filesystem::temp_directory_path();
  std::filesystem::path session_directory;
  {
    auto logger = std::make_shared<flylab::desktop::DesktopLogger>(settings);
    session_directory = logger->session_directory();
    flylab::desktop::MainWindow window{logger};
    const auto* tabs = window.findChild<QTabWidget*>("workspaceTabs");
    assert(tabs != nullptr);
    assert(tabs->count() == 6);
    auto* viewport = window.findChild<flylab::desktop::NetworkViewport*>("modelViewport");
    assert(viewport != nullptr);
    viewport->select_trace(2);
    viewport->reset_view();
    assert(window.findChild<QWidget*>("modelDataMode") != nullptr);
    const QString network = R"({
      "schema_version": 1,
      "layout": {"kind": "source_coordinates", "coordinate_space": "test-space", "units": "nm"},
      "neurons": [
        {"local_index": 0, "source_neuron_id": "A", "cell_type": "sensory", "role": "input", "position": {"x": 10, "y": 20, "z": 30}},
        {"local_index": 1, "source_neuron_id": "B", "cell_type": "interneuron", "role": "internal", "position": {"x": 20, "y": 25, "z": 32}},
        {"local_index": 2, "source_neuron_id": "C", "cell_type": "motor", "role": "output", "position": {"x": 35, "y": 40, "z": 45}}
      ],
      "edges": [
        {"source": 0, "target": 1, "weight": 1.0},
        {"source": 1, "target": 2, "weight": 0.8}
      ]
    })";
    const QString activity =
        "step,neuron,value\n9,0,1.0\n9,1,0.2\n9,2,0.0\n"
        "49,0,0.4\n49,1,0.9\n49,2,0.5\n";
    QString visualization_error;
    assert(viewport->load_run_artifacts(network, activity, visualization_error));
    assert(visualization_error.isEmpty());
    assert(!viewport->is_demo());
    assert(viewport->node_count() == 3);
    assert(viewport->edge_count() == 2);
    assert(viewport->has_coordinate_layout());
    assert(viewport->layout_kind() == "source_coordinates");
    assert(viewport->coordinate_space() == "test-space");
    assert(viewport->time_step_count() == 2);
    assert(std::abs(viewport->activity_peak() - 1.0F) < 0.0001F);
    assert(viewport->model_step_at(0) == 9);
    assert(viewport->model_step_at(1) == 49);
    auto* timeline = window.findChild<QSlider*>("activityTimeline");
    auto* timeline_position = window.findChild<QLabel*>("activityTimelinePosition");
    auto* timeline_play = window.findChild<QAction*>("timelinePlayAction");
    auto* timeline_previous = window.findChild<QAction*>("timelinePreviousAction");
    auto* timeline_next = window.findChild<QAction*>("timelineNextAction");
    assert(timeline != nullptr);
    assert(timeline_position != nullptr);
    assert(timeline_play != nullptr);
    assert(timeline_previous != nullptr);
    assert(timeline_next != nullptr);
    assert(timeline->isEnabled());
    assert(timeline->maximum() == 1);
    assert(timeline_play->isEnabled());
    viewport->resize(800, 600);
    viewport->select_trace(0);
    QImage first_frame{viewport->size(), QImage::Format_ARGB32};
    first_frame.fill(Qt::transparent);
    viewport->render(&first_frame);
    timeline->setValue(1);
    assert(viewport->current_trace_index() == 1);
    QImage second_frame{viewport->size(), QImage::Format_ARGB32};
    second_frame.fill(Qt::transparent);
    viewport->render(&second_frame);
    assert(first_frame != second_frame);
    assert(timeline_position->text().contains("49"));
    timeline_previous->trigger();
    assert(viewport->current_trace_index() == 0);
    assert(!timeline_previous->isEnabled());
    assert(timeline_next->isEnabled());
    auto* timeline_speed = window.findChild<QComboBox*>("activityPlaybackSpeed");
    assert(timeline_speed != nullptr);
    timeline_speed->setCurrentIndex(3);
    timeline_play->setChecked(true);
    QEventLoop playback_wait;
    QTimer::singleShot(120, &playback_wait, &QEventLoop::quit);
    playback_wait.exec();
    assert(viewport->current_trace_index() == 1);
    assert(!timeline_play->isChecked());
    assert(!viewport->load_run_artifacts("{}", activity, visualization_error));
    assert(!visualization_error.isEmpty());
    assert(viewport->node_count() == 3);
    bool tab_index_ok = false;
    const auto screenshot_tab =
        qEnvironmentVariableIntValue("FLYLAB_TEST_TAB_INDEX", &tab_index_ok);
    if (tab_index_ok) window.select_tab(screenshot_tab);
    auto* model_profile = window.findChild<QComboBox*>("modelProfileCombo");
    assert(model_profile != nullptr);
    assert(model_profile->count() >= 2);
    bool profile_index_ok = false;
    const auto profile_index =
        qEnvironmentVariableIntValue("FLYLAB_TEST_MODEL_PROFILE_INDEX", &profile_index_ok);
    if (profile_index_ok) model_profile->setCurrentIndex(profile_index);
    window.show();
    application.processEvents();
    const auto window_screenshot_path = qEnvironmentVariable("FLYLAB_TEST_WINDOW_SCREENSHOT");
    if (!window_screenshot_path.isEmpty()) {
      QImage window_image{window.size(), QImage::Format_ARGB32};
      window_image.fill(Qt::transparent);
      window.render(&window_image);
      if (!window_image.save(window_screenshot_path)) return 2;
    }
    QImage viewport_image{viewport->size(), QImage::Format_ARGB32};
    viewport_image.fill(Qt::transparent);
    viewport->render(&viewport_image);
    const auto screenshot_path = qEnvironmentVariable("FLYLAB_TEST_SCREENSHOT");
    if (!screenshot_path.isEmpty() && !viewport_image.save(screenshot_path)) return 2;
    std::set<QRgb> viewport_colors;
    for (int y = 0; y < viewport_image.height(); ++y)
      for (int x = 0; x < viewport_image.width(); ++x)
        viewport_colors.insert(viewport_image.pixel(x, y));
    assert(viewport_colors.size() > 12);
    assert(window.findChild<QWidget*>("experimentEditor") != nullptr);
    model_profile->setCurrentIndex(1);
    assert(model_profile->currentData().toString() == "banc-v888-dnp32-h1-n2000-v2");
    assert(window.findChild<QSpinBox*>("networkNeuronCount")->value() == 173);
    assert(window.findChild<QSpinBox*>("networkOutputNeuron")->value() == 152);
    assert(window.findChild<QSpinBox*>("modelTraceStride")->value() == 5);
    assert(window.findChild<QLabel*>("modelProfileStatus")->text().contains("173"));
    assert(window.findChild<QComboBox*>("structureProvenance")->currentData().toString() ==
           "known");
    assert(window.findChild<QComboBox*>("pathwaysProvenance")->currentData().toString() ==
           "inferred");
    assert(window.findChild<QComboBox*>("weightsProvenance")->currentData().toString() ==
           "inferred");
    assert(window.findChild<QWidget*>("networkNeuronCount") != nullptr);
    assert(window.findChild<QWidget*>("networkInputNeuron") != nullptr);
    assert(window.findChild<QWidget*>("networkOutputNeuron") != nullptr);
    assert(window.findChild<QWidget*>("modelLeak") != nullptr);
    assert(window.findChild<QWidget*>("modelGain") != nullptr);
    assert(window.findChild<QWidget*>("modelSteps") != nullptr);
    assert(window.findChild<QWidget*>("modelTraceStride") != nullptr);
    assert(window.findChild<QWidget*>("pythonEditor") != nullptr);
    auto* runs_table = window.findChild<QTableWidget*>("runsTable");
    assert(runs_table != nullptr);
    assert(runs_table->columnCount() == 9);
    const auto* runs_header = runs_table->horizontalHeader();
    for (int section = 0; section < runs_header->count(); ++section)
      assert(runs_header->sectionResizeMode(section) != QHeaderView::Interactive);
    auto* datasets_table = window.findChild<QTableWidget*>("datasetsTable");
    assert(datasets_table != nullptr);
    const auto* datasets_header = datasets_table->horizontalHeader();
    for (int section = 0; section < datasets_header->count(); ++section)
      assert(datasets_header->sectionResizeMode(section) != QHeaderView::Interactive);
    const auto* project_tree = window.findChild<QTreeView*>("projectTree");
    assert(project_tree != nullptr);
    assert(project_tree->header()->sectionResizeMode(0) != QHeaderView::Interactive);
    const auto splitters = window.findChildren<QSplitter*>();
    assert(splitters.size() == 2);
    for (const auto* splitter : splitters) {
      assert(splitter->count() == 2);
      assert(splitter->handle(1)->cursor().shape() == Qt::SizeHorCursor);
      assert(window.windowHandle() != nullptr);
      window.windowHandle()->setCursor(splitter->handle(1)->cursor());
    }
    window.windowHandle()->unsetCursor();
    assert(window.findChild<QWidget*>("logLevelCombo") != nullptr);
    assert(window.findChild<QWidget*>("computeDeviceCombo") != nullptr);
    assert(window.findChild<QWidget*>("gpuTelemetryPanel") != nullptr);
    assert(window.findChild<QWidget*>("validateExperimentButton") != nullptr);
    assert(window.findChild<QWidget*>("submitExperimentPairButton") != nullptr);
    assert(window.findChild<QWidget*>("experimentPairStatus") != nullptr);
    assert(window.findChild<QWidget*>("experimentComparison") != nullptr);
    auto* editor = window.findChild<QPlainTextEdit*>("pythonEditor");
    auto* validation = window.findChild<QLabel*>("pythonValidation");
    auto* validate_action = window.findChild<QAction*>("validatePythonAction");
    assert(editor != nullptr);
    assert(validation != nullptr);
    assert(validate_action != nullptr);
    assert(window.findChild<QAction*>("runPythonOnServerAction") != nullptr);
    auto* cancel_python = window.findChild<QAction*>("cancelPythonExecutionAction");
    assert(cancel_python != nullptr);
    assert(!cancel_python->isEnabled());
    assert(window.findChild<QPlainTextEdit*>("pythonOutput") != nullptr);
    assert(window.findChild<QWidget*>("languageCombo") != nullptr);
    editor->setPlainText("def experiment():\n    return 42\n");
    validate_action->trigger();
    assert(validation->text().contains("ast.parse"));
    editor->setPlainText("def broken(:\n    pass\n");
    validate_action->trigger();
    assert(validation->text().contains(QString::fromUtf8("Строка 1")));
  }
  std::filesystem::remove_all(session_directory);
  flylab::desktop::SourceTranslator english;
  QString translation_error;
  assert(english.load_language("en", translation_error));
  assert(translation_error.isEmpty());
  assert(english.translate(nullptr, "Настройки") == "Settings");
  application.installTranslator(&english);
  {
    auto logger = std::make_shared<flylab::desktop::DesktopLogger>(settings);
    session_directory = logger->session_directory();
    flylab::desktop::MainWindow window{logger};
    const auto* tabs = window.findChild<QTabWidget*>("workspaceTabs");
    assert(tabs != nullptr);
    assert(tabs->tabText(5) == "Settings");
    assert(window.windowTitle() == "FlyLab Connectome Studio — local research environment");
    const auto* provenance = window.findChild<QComboBox*>("structureProvenance");
    assert(provenance != nullptr);
    assert(provenance->currentText() == "Known");
    assert(provenance->currentData().toString() == "known");
    const auto english_screenshot_path =
        qEnvironmentVariable("FLYLAB_TEST_ENGLISH_WINDOW_SCREENSHOT");
    if (!english_screenshot_path.isEmpty()) {
      window.select_tab(1);
      window.show();
      application.processEvents();
      QImage image{window.size(), QImage::Format_ARGB32};
      image.fill(Qt::transparent);
      window.render(&image);
      if (!image.save(english_screenshot_path)) return 2;
    }
  }
  application.removeTranslator(&english);
  std::filesystem::remove_all(session_directory);
}
