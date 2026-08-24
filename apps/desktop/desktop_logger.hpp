#pragma once

#include <filesystem>
#include <fstream>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>

namespace flylab::desktop {

enum class LogLevel { Debug = 0, Info = 1, Warning = 2, Error = 3 };
enum class LogCategory { Application, Api, Python, Ui, Rendering };

struct LogSettings {
  std::filesystem::path root = "logs/desktop";
  LogLevel minimum_level = LogLevel::Info;
  bool record_api = true;
  bool record_python = true;
  bool record_ui = false;
  bool record_rendering = false;
  std::uintmax_t max_file_bytes = 10 * 1024 * 1024;
};

class DesktopLogger {
 public:
  explicit DesktopLogger(LogSettings settings = {});

  void set_settings(LogSettings settings);
  [[nodiscard]] LogSettings settings() const;
  [[nodiscard]] const std::filesystem::path& session_directory() const;
  void log(LogLevel level, LogCategory category, const std::string& event,
           const nlohmann::json& payload = nlohmann::json::object());

 private:
  [[nodiscard]] bool enabled(LogLevel level, LogCategory category) const;
  void rotate_if_needed(std::size_t next_line_size);

  mutable std::mutex mutex_;
  LogSettings settings_;
  std::filesystem::path session_directory_;
  std::size_t file_index_{};
};

std::string to_string(LogLevel level);
std::string to_string(LogCategory category);

}  // namespace flylab::desktop
