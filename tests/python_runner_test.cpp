#include "flylab/core/python_runner.hpp"

#include <cassert>
#include <chrono>
#include <iostream>
#include <nlohmann/json.hpp>

#ifndef FLYLAB_PYTHON_HOST_PATH
#error FLYLAB_PYTHON_HOST_PATH must be defined
#endif

int main() {
  const flylab::PythonRunner runner{{.host_path = FLYLAB_PYTHON_HOST_PATH,
                                     .wall_timeout = std::chrono::milliseconds{2000},
                                     .namespace_isolation = false}};
  std::string streamed_output;
  const auto valid = runner.execute(R"(def experiment(flylab):
    flylab.log("planning")
    flylab.set_parameter("model.gain", 1.25)
    print("ready")
    flylab.artifact("notes", {"purpose": "test"})
    flylab.run("gain-1.25")
)",
                                    [&](const std::string& text) { streamed_output += text; });
  assert(valid.completed);
  assert(!valid.timed_out);
  assert(valid.stdout_text == "ready\n");
  assert(streamed_output == valid.stdout_text);
  const auto plan = nlohmann::json::parse(valid.plan_json);
  assert(plan.at("runs").size() == 1);
  assert(plan.at("runs")[0].at("parameters").at("model.gain") == 1.25);
  assert(plan.at("artifacts").at("notes").at("purpose") == "test");

  const auto import_attempt = runner.execute(R"(def experiment(flylab):
    import os
    flylab.run("unsafe")
)");
  assert(!import_attempt.completed);
  assert(import_attempt.stderr_text.find("Import") != std::string::npos);

  const auto file_attempt = runner.execute(R"(def experiment(flylab):
    open("/etc/passwd")
    flylab.run("unsafe")
)");
  assert(!file_attempt.completed);
  assert(file_attempt.stderr_text.find("allow-list") != std::string::npos);

  const auto no_run = runner.execute(R"(def experiment(flylab):
    flylab.log("forgot run")
)");
  assert(!no_run.completed);
  assert(no_run.stderr_text.find("flylab.run") != std::string::npos);

  const auto default_expression = runner.execute(R"(def experiment(flylab=print("unsafe")):
    flylab.run("unsafe")
)");
  assert(!default_expression.completed);
  assert(default_expression.stderr_text.find("exactly") != std::string::npos);

  const flylab::PythonRunner short_runner{{.host_path = FLYLAB_PYTHON_HOST_PATH,
                                           .wall_timeout = std::chrono::milliseconds{100},
                                           .namespace_isolation = false}};
  const auto timed_out = short_runner.execute(R"(def experiment(flylab):
    for value in range(1000000000):
        pass
    flylab.run("too-late")
)");
  assert(!timed_out.completed);
  assert(timed_out.timed_out);

  const auto cancelled = runner.execute(R"(def experiment(flylab):
    for value in range(1000000000):
        pass
    flylab.run("too-late")
)",
                                        {}, [] { return true; });
  assert(!cancelled.completed);
  assert(!cancelled.timed_out);
  assert(cancelled.cancelled);

  const flylab::PythonRunner isolated_runner{
      {.host_path = FLYLAB_PYTHON_HOST_PATH, .wall_timeout = std::chrono::milliseconds{2000}}};
  const auto isolated = isolated_runner.execute(R"(def experiment(flylab):
    flylab.run("isolated")
)");
  if (!isolated.completed &&
      (isolated.stderr_text.find("unshare:") != std::string::npos ||
       isolated.stderr_text.find("Operation not permitted") != std::string::npos)) {
    std::cerr << "Namespace isolation is unavailable on this CI host; "
                 "functional runner checks completed without it.\n";
    return 77;
  }
  assert(isolated.completed);
}
