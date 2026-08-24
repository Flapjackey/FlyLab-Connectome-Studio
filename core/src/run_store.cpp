#include "flylab/core/run_store.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "flylab/core/experiment.hpp"
#include "flylab/core/run_logger.hpp"
namespace flylab {
RunStore::RunStore(std::filesystem::path root) : root_(std::move(root)) {
  std::filesystem::create_directories(root_);
}
std::filesystem::path RunStore::run_directory(const std::string& id) const { return root_ / id; }
std::filesystem::path RunStore::events_path(const std::string& id) const {
  return run_directory(id) / "events.jsonl";
}
void RunStore::write_status(const std::string& id, const RunState value) const {
  const auto directory = run_directory(id);
  const auto temporary = directory / "status.json.tmp";
  const auto target = directory / "status.json";
  std::ofstream output{temporary};
  if (!output) throw std::runtime_error{"Cannot write run status"};
  output << nlohmann::json{{"status", to_string(value)}} << '\n';
  output.close();
  std::filesystem::rename(temporary, target);
}
std::string RunStore::enqueue(const std::string& manifest_json) const {
  if (manifest_json.empty()) throw std::invalid_argument{"manifest_json must not be empty"};
  const auto id = make_experiment_id();
  RunLogger logger{run_directory(id)};
  logger.write_manifest(manifest_json);
  write_status(id, RunState::Queued);
  logger.event("run_queued", "{\"source\":\"grpc\"}");
  return id;
}
bool RunStore::try_claim(const std::string& id) const {
  const auto directory = run_directory(id);
  if (status(id) != "queued") return false;
  // Directory creation is atomic on the local filesystems supported by this
  // prototype. A winning worker leaves an auditable claim marker behind.
  if (!std::filesystem::create_directory(directory / "claim")) return false;
  try {
    transition(id, RunState::Running, "run_claimed", "{\"queue\":\"filesystem_v0\"}");
    return true;
  } catch (...) {
    // Preserve the marker: silent re-queuing after a failed claim could run an
    // experiment twice. Recovery must be an explicit, audited operation.
    throw;
  }
}
void RunStore::transition(const std::string& id, const RunState value, const std::string& event,
                          const std::string& payload) const {
  if (!std::filesystem::is_directory(run_directory(id)))
    throw std::invalid_argument{"Unknown run_id"};
  if (!can_transition(parse_run_state(status(id)), value))
    throw std::logic_error{"invalid run state transition"};
  RunLogger logger{run_directory(id)};
  if (is_final(value)) {
    // A final status must never become visible before its audit event exists.
    logger.event(event, payload);
    write_status(id, value);
  } else {
    write_status(id, value);
    logger.event(event, payload);
  }
}
std::string RunStore::status(const std::string& id) const {
  std::ifstream input{run_directory(id) / "status.json"};
  if (!input) return {};
  try {
    nlohmann::json value;
    input >> value;
    return value.at("status").get<std::string>();
  } catch (const nlohmann::json::exception&) {
    return {};
  }
}
std::vector<std::string> RunStore::queued_run_ids() const {
  std::vector<std::string> ids;
  for (const auto& entry : std::filesystem::directory_iterator{root_})
    if (entry.is_directory() && status(entry.path().filename().string()) == "queued")
      ids.push_back(entry.path().filename().string());
  return ids;
}
std::vector<std::pair<std::string, std::string>> RunStore::all_runs() const {
  std::vector<std::pair<std::string, std::string>> result;
  for (const auto& entry : std::filesystem::directory_iterator{root_}) {
    if (!entry.is_directory()) continue;
    const auto id = entry.path().filename().string();
    const auto value = status(id);
    if (!value.empty()) result.emplace_back(id, value);
  }
  std::sort(result.begin(), result.end());
  return result;
}
void RunStore::heartbeat(const std::string& id, const std::string& worker_id) const {
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  std::ofstream output{run_directory(id) / "heartbeat.json.tmp"};
  if (!output) throw std::runtime_error{"Cannot write heartbeat"};
  output << nlohmann::json{{"timestamp_ms",
                            std::chrono::duration_cast<std::chrono::milliseconds>(now).count()},
                           {"worker_id", worker_id}}
         << '\n';
  output.close();
  std::filesystem::rename(run_directory(id) / "heartbeat.json.tmp",
                          run_directory(id) / "heartbeat.json");
}
void RunStore::request_cancel(const std::string& id) const {
  const auto current = status(id);
  if (current.empty()) throw std::invalid_argument{"Unknown run_id"};
  if (is_final(parse_run_state(current)))
    throw std::logic_error{"cannot cancel a run in a final state"};
  if (cancellation_requested(id)) return;
  std::ofstream output{run_directory(id) / "cancel.request"};
  if (!output) throw std::runtime_error{"Cannot request cancellation"};
  output << "requested\n";
  output.close();
  RunLogger{run_directory(id)}.event("cancel_requested", "{\"source\":\"grpc\"}");
}
bool RunStore::cancellation_requested(const std::string& id) const {
  return std::filesystem::exists(run_directory(id) / "cancel.request");
}
std::vector<std::string> RunStore::mark_stale_running(const std::int64_t stale_after_ms) const {
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  const auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
  std::vector<std::string> result;
  for (const auto& entry : std::filesystem::directory_iterator{root_}) {
    const auto id = entry.path().filename().string();
    if (!entry.is_directory() || status(id) != "running") continue;
    std::ifstream input{entry.path() / "heartbeat.json"};
    std::int64_t timestamp = 0;
    try {
      nlohmann::json heartbeat;
      input >> heartbeat;
      timestamp = heartbeat.at("timestamp_ms").get<std::int64_t>();
    } catch (const nlohmann::json::exception&) {
      timestamp = 0;
    }
    if (now_ms - timestamp > stale_after_ms) {
      transition(id, RunState::Interrupted, "run_interrupted", "{\"reason\":\"stale_heartbeat\"}");
      result.push_back(id);
    }
  }
  return result;
}
std::string RunStore::manifest(const std::string& id) const {
  std::ifstream input{run_directory(id) / "manifest.json"};
  if (!input) throw std::invalid_argument{"Cannot read manifest for run_id"};
  return {std::istreambuf_iterator<char>{input}, {}};
}
void RunStore::write_artifact(const std::string& id, const std::string& name,
                              const std::string& contents) const {
  validate_artifact_name(name);
  const auto artifact_directory = run_directory(id) / "artifacts";
  std::filesystem::create_directories(artifact_directory);
  std::ofstream output{artifact_directory / name};
  if (!output) throw std::runtime_error{"cannot write artifact"};
  output << contents;
}
void RunStore::validate_artifact_name(const std::string& name) {
  if (name.empty() || name.find("..") != std::string::npos || name.find('/') != std::string::npos ||
      name.find('\\') != std::string::npos)
    throw std::invalid_argument{"invalid artifact name"};
}
std::filesystem::path RunStore::artifact_path(const std::string& id,
                                              const std::string& name) const {
  validate_artifact_name(name);
  const auto path = run_directory(id) / "artifacts" / name;
  if (!std::filesystem::is_regular_file(path)) throw std::invalid_argument{"unknown artifact"};
  return path;
}
std::vector<std::pair<std::string, std::uintmax_t>> RunStore::artifacts(
    const std::string& id) const {
  std::vector<std::pair<std::string, std::uintmax_t>> result;
  const auto directory = run_directory(id) / "artifacts";
  if (!std::filesystem::is_directory(directory)) return result;
  for (const auto& entry : std::filesystem::directory_iterator{directory})
    if (entry.is_regular_file())
      result.emplace_back(entry.path().filename().string(), entry.file_size());
  std::sort(result.begin(), result.end());
  return result;
}
}  // namespace flylab
