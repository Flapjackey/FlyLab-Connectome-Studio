#include "flylab/core/run_state.hpp"

#include <cassert>
int main() {
  using flylab::RunState;
  assert(flylab::can_transition(RunState::Queued, RunState::Running));
  assert(flylab::can_transition(RunState::Running, RunState::Completed));
  assert(!flylab::can_transition(RunState::Completed, RunState::Cancelled));
  assert(flylab::is_final(RunState::Interrupted));
}
