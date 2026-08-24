#include "desktop_logger.hpp"

#include <chrono>
#include <random>
#include <stdexcept>

namespace flylab::desktop {
namespace {
std::int64_t timestamp_ms() {
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}
}  // namespace

std::string to_string(const LogLevel level) {
  switch (level) {
    case LogLevel::Debug:
      return "debug";
    case LogLevel::Info:
      return "info";
    case LogLevel::Warning:
      return "warning";
    case LogLevel::Error:
      return "error";
  }
  throw std::invalid_argument{"unknown log level"};
}

std::string to_string(const LogCategory category) {
  switch (category) {
    case LogCategory::Application:
      return "application";
    case LogCategory::Api:
      return "api";
    case LogCategory::Python:
      return "python";
    case LogCategory::Ui:
      return "ui";
    case LogCategory::Rendering:
      return "rendering";
  }
  throw std::invalid_argument{"unknown log category"};
}

DesktopLogger::DesktopLogger(LogSettings settings) : settings_(std::move(settings)) {
  std::mt19937_64 generator{std::random_device{}()};
  session_directory_ = settings_.root / ("session-" + std::to_string(timestamp_ms()) + "-" +
                                         std::to_string(generator()));
  std::filesystem::create_directories(session_directory_);
  std::ofstream metadata{session_directory_ / "session.json"};
  if (!metadata) throw std::runtime_error{"cannot create desktop log session"};
  metadata << nlohmann::json{{"schema_version", 1}, {"started_at_ms", timestamp_ms()}}.dump(2)
           << '\n';
}

void DesktopLogger::set_settings(LogSettings settings) {
  std::scoped_lock lock{mutex_};
  settings.root = settings_.root;
  settings_ = std::move(settings);
}

LogSettings DesktopLogger::settings() const {
  std::scoped_lock lock{mutex_};
  return settings_;
}

const std::filesystem::path& DesktopLogger::session_directory() const { return session_directory_; }

bool DesktopLogger::enabled(const LogLevel level, const LogCategory category) const {
  if (level < settings_.minimum_level) return false;
  switch (category) {
    case LogCategory::Application:
      return true;
    case LogCategory::Api:
      return settings_.record_api;
    case LogCategory::Python:
      return settings_.record_python;
    case LogCategory::Ui:
      return settings_.record_ui;
    case LogCategory::Rendering:
      return settings_.record_rendering;
  }
  return false;
}

void DesktopLogger::rotate_if_needed(const std::size_t next_line_size) {
  const auto path =
      session_directory_ /
      (file_index_ == 0 ? "events.jsonl" : "events." + std::to_string(file_index_) + ".jsonl");
  if (std::filesystem::exists(path) &&
      std::filesystem::file_size(path) + next_line_size > settings_.max_file_bytes)
    ++file_index_;
}

void DesktopLogger::log(const LogLevel level, const LogCategory category, const std::string& event,
                        const nlohmann::json& payload) {
  std::scoped_lock lock{mutex_};
  if (!enabled(level, category)) return;
  const auto line = nlohmann::json{{"timestamp_ms", timestamp_ms()},
                                   {"level", to_string(level)},
                                   {"category", to_string(category)},
                                   {"event", event},
                                   {"payload", payload}}
                        .dump() +
                    '\n';
  rotate_if_needed(line.size());
  const auto path =
      session_directory_ /
      (file_index_ == 0 ? "events.jsonl" : "events." + std::to_string(file_index_) + ".jsonl");
  std::ofstream output{path, std::ios::app};
  if (!output) throw std::runtime_error{"cannot write desktop log"};
  output << line;
}

}  // namespace flylab::desktop
