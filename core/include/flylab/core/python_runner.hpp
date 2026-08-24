#pragma once

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>

namespace flylab {

struct PythonRunnerConfig {
  std::filesystem::path host_path;
  std::filesystem::path python_executable{"/usr/bin/python3"};
  std::chrono::milliseconds wall_timeout{3000};
  std::size_t max_source_bytes{64 * 1024};
  std::size_t max_response_bytes{1024 * 1024};
  std::size_t memory_limit_bytes{256 * 1024 * 1024};
  unsigned int cpu_limit_seconds{2};
  bool namespace_isolation{true};
};

struct PythonRunnerResult {
  bool completed{};
  bool timed_out{};
  bool cancelled{};
  std::string stdout_text;
  std::string stderr_text;
  std::string plan_json;
};

class PythonRunner {
 public:
  using OutputCallback = std::function<void(const std::string&)>;
  using CancellationCheck = std::function<bool()>;

  explicit PythonRunner(PythonRunnerConfig config);
  [[nodiscard]] PythonRunnerResult execute(const std::string& source, OutputCallback on_stdout = {},
                                           CancellationCheck cancellation_requested = {}) const;

 private:
  PythonRunnerConfig config_;
};

}  // namespace flylab
