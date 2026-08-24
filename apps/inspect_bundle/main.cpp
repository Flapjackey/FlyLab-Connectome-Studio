#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

#include "flylab/core/bundle_analysis.hpp"

int main(int argc, char** argv) {
  if (argc != 2 && argc != 4) {
    std::cerr << "Usage: flylab-inspect-bundle <bundle_dir> [--steps <count>]\n";
    return 2;
  }
  try {
    std::size_t steps = 50;
    if (argc == 4) {
      if (std::string_view{argv[2]} != "--steps") {
        std::cerr << "Unknown option: " << argv[2] << '\n';
        return 2;
      }
      steps = std::stoull(argv[3]);
    }
    const auto report = flylab::analyze_subgraph_bundle(argv[1], steps);
    const nlohmann::json output{
        {"status", "valid"},
        {"dataset", {{"id", report.dataset_id}, {"version", report.dataset_version}}},
        {"checksum", report.checksum},
        {"layout",
         {{"available", report.has_layout},
          {"kind", report.layout_kind},
          {"coordinate_space", report.coordinate_space},
          {"units", report.coordinate_units}}},
        {"graph",
         {{"neurons", report.neuron_count},
          {"edges", report.edge_count},
          {"self_loops", report.self_loop_count},
          {"isolated_neurons", report.isolated_neuron_count},
          {"maximum_in_degree", report.maximum_in_degree},
          {"maximum_out_degree", report.maximum_out_degree},
          {"weights",
           {{"minimum", report.minimum_weight},
            {"maximum", report.maximum_weight},
            {"mean", report.mean_weight}}},
          {"cell_types", report.cell_types},
          {"roles", report.roles}}},
        {"storage", {{"bundle_file_bytes", report.bundle_file_bytes}}},
        {"memory_estimate",
         {{"trace_steps", report.trace_steps},
          {"trace_bytes", report.trace_bytes},
          {"cpu_bytes", report.estimated_cpu_bytes},
          {"cuda_device_bytes", report.estimated_cuda_device_bytes},
          {"note", "lower-bound estimate for the current reference engines"}}}};
    std::cout << output.dump(2) << '\n';
  } catch (const std::exception& error) {
    std::cerr << "Bundle inspection failed: " << error.what() << '\n';
    return 1;
  }
}
