#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace flylab {

struct BundleAnalysis {
  std::string dataset_id;
  std::string dataset_version;
  std::string checksum;
  bool has_layout{};
  std::string layout_kind;
  std::string coordinate_space;
  std::string coordinate_units;
  std::size_t neuron_count{};
  std::size_t edge_count{};
  std::size_t self_loop_count{};
  std::size_t isolated_neuron_count{};
  std::size_t maximum_in_degree{};
  std::size_t maximum_out_degree{};
  double minimum_weight{};
  double maximum_weight{};
  double mean_weight{};
  std::map<std::string, std::size_t> cell_types;
  std::map<std::string, std::size_t> roles;
  std::uint64_t bundle_file_bytes{};
  std::uint64_t trace_bytes{};
  std::uint64_t estimated_cpu_bytes{};
  std::uint64_t estimated_cuda_device_bytes{};
  std::size_t trace_steps{};
};

[[nodiscard]] BundleAnalysis analyze_subgraph_bundle(const std::string& path,
                                                     std::size_t trace_steps);

}  // namespace flylab
