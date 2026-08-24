#include "desktop_logger.hpp"

#include <QDebug>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "crash_diagnostics.hpp"

int main() {
  const auto root = std::filesystem::temp_directory_path() /
                    ("flylab-desktop-log-test-" +
                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  try {
    flylab::desktop::LogSettings settings;
    settings.root = root;
    settings.minimum_level = flylab::desktop::LogLevel::Info;
    settings.record_ui = false;
    flylab::desktop::DesktopLogger logger{settings};
    logger.log(flylab::desktop::LogLevel::Debug, flylab::desktop::LogCategory::Application,
               "filtered_debug");
    logger.log(flylab::desktop::LogLevel::Info, flylab::desktop::LogCategory::Ui, "filtered_ui");
    logger.log(flylab::desktop::LogLevel::Info, flylab::desktop::LogCategory::Application,
               "kept_event", {{"value", 42}});
    std::ifstream input{logger.session_directory() / "events.jsonl"};
    const std::string raw{std::istreambuf_iterator<char>{input}, {}};
    assert(raw.find("kept_event") != std::string::npos);
    assert(raw.find("filtered_debug") == std::string::npos);
    assert(raw.find("filtered_ui") == std::string::npos);
    flylab::desktop::install_crash_diagnostics(logger.session_directory());
    flylab::desktop::set_crash_checkpoint("logger_test_checkpoint");
    qWarning("flylab diagnostic test warning");
    flylab::desktop::uninstall_crash_diagnostics();
    std::ifstream qt_messages{logger.session_directory() / "qt-messages.log"};
    const std::string qt_raw{std::istreambuf_iterator<char>{qt_messages}, {}};
    assert(qt_raw.find("flylab diagnostic test warning") != std::string::npos);
    std::ifstream breadcrumbs{logger.session_directory() / "breadcrumbs.log"};
    const std::string breadcrumb_raw{std::istreambuf_iterator<char>{breadcrumbs}, {}};
    assert(breadcrumb_raw.find("logger_test_checkpoint") != std::string::npos);
  } catch (...) {
    std::filesystem::remove_all(root);
    throw;
  }
  std::filesystem::remove_all(root);
}
