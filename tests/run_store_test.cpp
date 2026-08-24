#include "flylab/core/run_store.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <stdexcept>

#include "flylab/core/run_state.hpp"

int main() {
  const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root =
      std::filesystem::temp_directory_path() / ("flylab-run-store-test-" + std::to_string(suffix));
  try {
    flylab::RunStore store{root};
    const auto id = store.enqueue("{}");
    store.request_cancel(id);
    store.request_cancel(id);
    assert(store.cancellation_requested(id));

    const auto final_id = store.enqueue("{}");
    if (!store.try_claim(final_id)) throw std::runtime_error{"queued run was not claimed"};
    store.transition(final_id, flylab::RunState::Completed, "completed", "{}");
    bool rejected = false;
    try {
      store.request_cancel(final_id);
    } catch (const std::logic_error&) {
      rejected = true;
    }
    assert(rejected);
  } catch (...) {
    std::filesystem::remove_all(root);
    throw;
  }
  std::filesystem::remove_all(root);
}
