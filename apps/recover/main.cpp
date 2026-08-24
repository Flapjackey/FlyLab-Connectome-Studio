#include <iostream>

#include "flylab/core/run_store.hpp"
int main(int argc, char** argv) {
  const std::filesystem::path root = argc > 1 ? argv[1] : "runs";
  const std::int64_t stale_after_ms = argc > 2 ? std::stoll(argv[2]) : 30000;
  const auto interrupted = flylab::RunStore{root}.mark_stale_running(stale_after_ms);
  for (const auto& id : interrupted) std::cout << "interrupted=" << id << '\n';
}
