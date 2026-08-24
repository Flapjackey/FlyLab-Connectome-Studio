#include "flylab/core/python_runner.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>

#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstring>
#endif

namespace flylab {
namespace {
#ifndef _WIN32
void close_fd(const int descriptor) {
  if (descriptor >= 0) static_cast<void>(close(descriptor));
}

void set_limit(const int resource, const rlim_t value) {
  const rlimit limit{value, value};
  if (setrlimit(resource, &limit) != 0) _exit(126);
}

void append_available(const int descriptor, std::string& destination, const std::size_t limit,
                      bool& open) {
  std::array<char, 8192> buffer{};
  while (true) {
    const auto count = read(descriptor, buffer.data(), buffer.size());
    if (count > 0) {
      if (destination.size() + static_cast<std::size_t>(count) > limit)
        throw std::runtime_error{"Python runner response exceeds configured limit"};
      destination.append(buffer.data(), static_cast<std::size_t>(count));
      continue;
    }
    if (count == 0) {
      close_fd(descriptor);
      open = false;
    } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
      throw std::runtime_error{"cannot read Python runner pipe"};
    }
    return;
  }
}

void process_events(const std::string& wire_output, std::size_t& consumed, std::string& stdout_text,
                    std::string& stderr_text, std::string& plan_json, bool& completed,
                    bool& result_received, const PythonRunner::OutputCallback& on_stdout) {
  while (true) {
    const auto end = wire_output.find('\n', consumed);
    if (end == std::string::npos) return;
    const auto line = wire_output.substr(consumed, end - consumed);
    consumed = end + 1;
    if (line.empty()) continue;
    const auto event = nlohmann::json::parse(line);
    const auto type = event.value("event", "");
    if (type == "stdout") {
      const auto text = event.value("text", "");
      stdout_text += text;
      if (on_stdout && !text.empty()) on_stdout(text);
    } else if (type == "result") {
      completed = event.value("status", "rejected") == "completed";
      stderr_text = event.value("stderr", "");
      plan_json = event.value("plan", nlohmann::json::object()).dump();
      result_received = true;
    } else {
      throw std::runtime_error{"invalid Python runner event"};
    }
  }
}
#endif
}  // namespace

PythonRunner::PythonRunner(PythonRunnerConfig config) : config_(std::move(config)) {
  if (config_.host_path.empty() || !std::filesystem::is_regular_file(config_.host_path))
    throw std::invalid_argument{"Python runner host file is unavailable"};
  if (config_.wall_timeout.count() <= 0 || config_.max_source_bytes == 0 ||
      config_.max_response_bytes == 0 || config_.memory_limit_bytes == 0 ||
      config_.cpu_limit_seconds == 0)
    throw std::invalid_argument{"invalid Python runner limits"};
  config_.host_path = std::filesystem::absolute(config_.host_path);
}

PythonRunnerResult PythonRunner::execute(const std::string& source, OutputCallback on_stdout,
                                         CancellationCheck cancellation_requested) const {
#ifdef _WIN32
  static_cast<void>(source);
  static_cast<void>(on_stdout);
  static_cast<void>(cancellation_requested);
  throw std::runtime_error{"Python runner is Linux-only"};
#else
  if (source.empty() || source.size() > config_.max_source_bytes)
    throw std::invalid_argument{"Python source must contain 1..65536 bytes"};

  int input_pipe[2]{-1, -1};
  int output_pipe[2]{-1, -1};
  int error_pipe[2]{-1, -1};
  if (pipe(input_pipe) != 0 || pipe(output_pipe) != 0 || pipe(error_pipe) != 0)
    throw std::runtime_error{"cannot create Python runner pipes"};

  const auto child = fork();
  if (child < 0) throw std::runtime_error{"cannot fork Python runner"};
  if (child == 0) {
    static_cast<void>(setpgid(0, 0));
    if (dup2(input_pipe[0], STDIN_FILENO) < 0 || dup2(output_pipe[1], STDOUT_FILENO) < 0 ||
        dup2(error_pipe[1], STDERR_FILENO) < 0)
      _exit(126);
    close_fd(input_pipe[0]);
    close_fd(input_pipe[1]);
    close_fd(output_pipe[0]);
    close_fd(output_pipe[1]);
    close_fd(error_pipe[0]);
    close_fd(error_pipe[1]);
    set_limit(RLIMIT_CPU, config_.cpu_limit_seconds);
    set_limit(RLIMIT_AS, config_.memory_limit_bytes);
    set_limit(RLIMIT_FSIZE, config_.max_response_bytes);
    set_limit(RLIMIT_NOFILE, 32);
    set_limit(RLIMIT_NPROC, 1);
    if (chdir("/tmp") != 0) _exit(126);
    const auto python = config_.python_executable.string();
    const auto host = config_.host_path.string();
    if (config_.namespace_isolation)
      execlp("unshare", "unshare", "-Urn", python.c_str(), "-I", "-S", host.c_str(),
             static_cast<char*>(nullptr));
    else
      execl(python.c_str(), python.c_str(), "-I", "-S", host.c_str(), static_cast<char*>(nullptr));
    _exit(127);
  }

  close_fd(input_pipe[0]);
  close_fd(output_pipe[1]);
  close_fd(error_pipe[1]);
  const auto request = nlohmann::json{{"source", source}}.dump();
  std::size_t written{};
  while (written < request.size()) {
    const auto count = write(input_pipe[1], request.data() + written, request.size() - written);
    if (count < 0 && errno == EINTR) continue;
    if (count <= 0) {
      static_cast<void>(kill(-child, SIGKILL));
      close_fd(input_pipe[1]);
      throw std::runtime_error{"cannot send request to Python runner"};
    }
    written += static_cast<std::size_t>(count);
  }
  close_fd(input_pipe[1]);
  static_cast<void>(fcntl(output_pipe[0], F_SETFL, O_NONBLOCK));
  static_cast<void>(fcntl(error_pipe[0], F_SETFL, O_NONBLOCK));

  std::string output;
  std::string errors;
  bool output_open = true;
  bool error_open = true;
  bool child_finished = false;
  bool timed_out = false;
  bool cancelled = false;
  int child_status{};
  std::size_t consumed{};
  std::string stdout_text;
  std::string stderr_text;
  std::string plan_json;
  bool completed = false;
  bool result_received = false;
  const auto deadline = std::chrono::steady_clock::now() + config_.wall_timeout;
  try {
    while (!child_finished || output_open || error_open) {
      if (!child_finished) {
        const auto waited = waitpid(child, &child_status, WNOHANG);
        child_finished = waited == child;
      }
      if (!child_finished && ((cancellation_requested && cancellation_requested()) ||
                              std::chrono::steady_clock::now() >= deadline)) {
        cancelled = cancellation_requested && cancellation_requested();
        timed_out = !cancelled;
        static_cast<void>(kill(-child, SIGKILL));
        static_cast<void>(waitpid(child, &child_status, 0));
        child_finished = true;
      }
      pollfd descriptors[2]{{output_pipe[0], POLLIN | POLLHUP, 0},
                            {error_pipe[0], POLLIN | POLLHUP, 0}};
      static_cast<void>(poll(descriptors, 2, 20));
      if (output_open)
        append_available(output_pipe[0], output, config_.max_response_bytes, output_open);
      process_events(output, consumed, stdout_text, stderr_text, plan_json, completed,
                     result_received, on_stdout);
      if (error_open)
        append_available(error_pipe[0], errors, config_.max_response_bytes, error_open);
    }
  } catch (...) {
    static_cast<void>(kill(-child, SIGKILL));
    static_cast<void>(waitpid(child, &child_status, 0));
    close_fd(output_open ? output_pipe[0] : -1);
    close_fd(error_open ? error_pipe[0] : -1);
    throw;
  }

  if (cancelled)
    return {.completed = false,
            .timed_out = false,
            .cancelled = true,
            .stdout_text = std::move(stdout_text),
            .stderr_text = "Python execution cancelled",
            .plan_json = {}};
  if (timed_out)
    return {.completed = false,
            .timed_out = true,
            .cancelled = false,
            .stdout_text = {},
            .stderr_text = "Python execution exceeded wall-time limit",
            .plan_json = {}};
  if (!WIFEXITED(child_status) || WEXITSTATUS(child_status) != 0)
    return {.completed = false,
            .timed_out = false,
            .cancelled = false,
            .stdout_text = {},
            .stderr_text = errors.empty() ? "Python runner process failed" : errors,
            .plan_json = {}};
  if (!result_received) throw std::runtime_error{"Python runner did not return a result event"};
  if (stderr_text.empty()) stderr_text = errors;
  return {.completed = completed,
          .timed_out = false,
          .cancelled = false,
          .stdout_text = std::move(stdout_text),
          .stderr_text = std::move(stderr_text),
          .plan_json = std::move(plan_json)};
#endif
}

}  // namespace flylab
