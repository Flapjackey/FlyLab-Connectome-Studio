#pragma once
#include <filesystem>
#include <string>
#include <vector>

#include "flylab/core/run_state.hpp"
namespace flylab {
class RunStore {
 public:
  explicit RunStore(std::filesystem::path root);
  [[nodiscard]] std::string enqueue(const std::string& manifest_json) const;
  // Atomically acquires a queued run. Returns false when another worker has won.
  [[nodiscard]] bool try_claim(const std::string& run_id) const;
  void heartbeat(const std::string& run_id, const std::string& worker_id) const;
  void request_cancel(const std::string& run_id) const;
  [[nodiscard]] bool cancellation_requested(const std::string& run_id) const;
  [[nodiscard]] std::vector<std::string> mark_stale_running(std::int64_t stale_after_ms) const;
  void transition(const std::string& run_id, RunState status, const std::string& event_type,
                  const std::string& payload_json) const;
  [[nodiscard]] std::string status(const std::string& run_id) const;
  [[nodiscard]] std::vector<std::string> queued_run_ids() const;
  [[nodiscard]] std::vector<std::pair<std::string, std::string>> all_runs() const;
  [[nodiscard]] std::filesystem::path events_path(const std::string& run_id) const;
  [[nodiscard]] std::string manifest(const std::string& run_id) const;
  void write_artifact(const std::string& run_id, const std::string& name,
                      const std::string& contents) const;
  [[nodiscard]] std::vector<std::pair<std::string, std::uintmax_t>> artifacts(
      const std::string& run_id) const;
  [[nodiscard]] std::filesystem::path artifact_path(const std::string& run_id,
                                                    const std::string& name) const;

 private:
  [[nodiscard]] std::filesystem::path run_directory(const std::string& run_id) const;
  void write_status(const std::string& run_id, RunState status) const;
  static void validate_artifact_name(const std::string& name);
  std::filesystem::path root_;
};
}  // namespace flylab
