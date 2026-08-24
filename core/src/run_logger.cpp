#include "flylab/core/run_logger.hpp"

#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "flylab/core/run_event.hpp"

namespace flylab {
namespace {

std::int64_t timestamp_ms() {
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

}  // namespace

RunLogger::RunLogger(std::filesystem::path run_directory)
    : run_directory_(std::move(run_directory)) {
  std::filesystem::create_directories(run_directory_);
}

void RunLogger::write_manifest(const std::string& json) const {
  std::ofstream file{run_directory_ / "manifest.json"};
  if (!file) {
    throw std::runtime_error{"Cannot write manifest"};
  }
  file << json;
}

void RunLogger::event(const std::string& type, const std::string& payload_json) const {
  std::ofstream file{run_directory_ / "events.jsonl", std::ios::app};
  if (!file) {
    throw std::runtime_error{"Cannot write event log"};
  }
  file << serialize_run_event({timestamp_ms(), type, nlohmann::json::parse(payload_json)}) << '\n';
}

}  // namespace flylab
