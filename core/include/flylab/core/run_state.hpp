#pragma once

#include <stdexcept>
#include <string>

namespace flylab {

enum class RunState { Queued, Running, Completed, Failed, Cancelled, Interrupted };

[[nodiscard]] inline std::string to_string(const RunState state) {
  switch (state) {
    case RunState::Queued:
      return "queued";
    case RunState::Running:
      return "running";
    case RunState::Completed:
      return "completed";
    case RunState::Failed:
      return "failed";
    case RunState::Cancelled:
      return "cancelled";
    case RunState::Interrupted:
      return "interrupted";
  }
  throw std::logic_error{"unknown run state"};
}

[[nodiscard]] inline RunState parse_run_state(const std::string& value) {
  if (value == "queued") return RunState::Queued;
  if (value == "running") return RunState::Running;
  if (value == "completed") return RunState::Completed;
  if (value == "failed") return RunState::Failed;
  if (value == "cancelled") return RunState::Cancelled;
  if (value == "interrupted") return RunState::Interrupted;
  throw std::invalid_argument{"unknown run state: " + value};
}

[[nodiscard]] inline bool is_final(const RunState state) {
  return state == RunState::Completed || state == RunState::Failed ||
         state == RunState::Cancelled || state == RunState::Interrupted;
}

[[nodiscard]] inline bool can_transition(const RunState from, const RunState to) {
  if (from == to) return true;
  if (from == RunState::Queued) return to == RunState::Running || to == RunState::Cancelled;
  if (from == RunState::Running)
    return to == RunState::Completed || to == RunState::Failed || to == RunState::Cancelled ||
           to == RunState::Interrupted;
  return false;
}

}  // namespace flylab
