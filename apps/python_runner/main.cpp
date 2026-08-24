#include <fstream>
#include <iostream>
#include <iterator>
#include <nlohmann/json.hpp>

#include "flylab/core/python_runner.hpp"

#ifndef FLYLAB_PYTHON_HOST_PATH
#define FLYLAB_PYTHON_HOST_PATH "python_runner/host.py"
#endif

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: flylab-python-runner <script.py>\n";
    return 2;
  }
  try {
    std::ifstream input{argv[1]};
    if (!input) throw std::runtime_error{"cannot read Python script"};
    const std::string source{std::istreambuf_iterator<char>{input}, {}};
    const flylab::PythonRunner runner{{.host_path = FLYLAB_PYTHON_HOST_PATH}};
    const auto result = runner.execute(source);
    const nlohmann::json output{
        {"status", result.completed ? "completed" : "rejected"},
        {"timed_out", result.timed_out},
        {"stdout", result.stdout_text},
        {"stderr", result.stderr_text},
        {"plan", result.plan_json.empty() ? nlohmann::json::object()
                                          : nlohmann::json::parse(result.plan_json)}};
    std::cout << output.dump(2) << '\n';
    return result.completed ? 0 : 1;
  } catch (const std::exception& error) {
    std::cerr << "Python runner failed: " << error.what() << '\n';
    return 1;
  }
}
