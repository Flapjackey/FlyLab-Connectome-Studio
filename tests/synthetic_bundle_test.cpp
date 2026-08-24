#include "flylab/core/synthetic_bundle.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <stdexcept>

#include "flylab/core/bundle_analysis.hpp"

int main() {
  const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto output = std::filesystem::temp_directory_path() /
                      ("flylab-synthetic-bundle-test-" + std::to_string(suffix));
  try {
    const auto generated = flylab::generate_synthetic_bundle({output, 100, 4, 17});
    assert(generated.dataset_version == "n100-f4-s17");
    assert(generated.neuron_count == 100);
    assert(generated.edge_count == 400);
    const auto report = flylab::analyze_subgraph_bundle(output.string(), 25);
    assert(report.dataset_id == "synthetic-scale");
    assert(report.dataset_version == generated.dataset_version);
    assert(report.neuron_count == 100);
    assert(report.edge_count == 400);
    assert(report.self_loop_count == 0);
    assert(report.isolated_neuron_count == 0);
    assert(report.maximum_in_degree == 4);
    assert(report.maximum_out_degree == 4);
    assert(report.trace_bytes == 100 * 25 * sizeof(double));
    bool overwrite_rejected = false;
    try {
      static_cast<void>(flylab::generate_synthetic_bundle({output, 100, 4, 17}));
    } catch (const std::invalid_argument&) {
      overwrite_rejected = true;
    }
    assert(overwrite_rejected);
  } catch (...) {
    std::filesystem::remove_all(output);
    throw;
  }
  std::filesystem::remove_all(output);
}
