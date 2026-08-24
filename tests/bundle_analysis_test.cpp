#include "flylab/core/bundle_analysis.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "flylab/core/graph.hpp"

int main() {
  const auto report = flylab::analyze_subgraph_bundle("data/examples/minimal_leg_bundle", 50);
  assert(report.dataset_id == "synthetic-minimal");
  assert(report.dataset_version == "v0");
  assert(report.neuron_count == 5);
  assert(report.edge_count == 5);
  assert(report.self_loop_count == 0);
  assert(report.isolated_neuron_count == 0);
  assert(report.maximum_in_degree == 2);
  assert(report.maximum_out_degree == 2);
  assert(std::abs(report.minimum_weight - 0.3) < 1e-12);
  assert(std::abs(report.maximum_weight - 1.1) < 1e-12);
  assert(std::abs(report.mean_weight - 0.82) < 1e-12);
  assert(report.cell_types.size() == 5);
  assert(report.roles.at("interneuron") == 2);
  assert(report.has_layout);
  assert(report.layout_kind == "synthetic_layout");
  assert(report.coordinate_space == "flylab_demo");
  assert(report.trace_bytes == 5 * 50 * sizeof(double));
  assert(report.estimated_cuda_device_bytes == 5 * 3 * sizeof(double) + 5 * 16);
  assert(!report.checksum.empty());

  const auto invalid = std::filesystem::temp_directory_path() / "flylab-invalid-edge.csv";
  {
    std::ofstream output{invalid};
    output << "0,1,nan\n";
  }
  bool rejected = false;
  try {
    static_cast<void>(flylab::load_edge_csv(invalid.string(), 2));
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  std::filesystem::remove(invalid);
  assert(rejected);
}
