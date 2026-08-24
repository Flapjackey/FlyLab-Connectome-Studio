#include "desktop_logger.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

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
  } catch (...) {
    std::filesystem::remove_all(root);
    throw;
  }
  std::filesystem::remove_all(root);
}
