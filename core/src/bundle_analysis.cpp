#include "flylab/core/bundle_analysis.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>
#include <vector>

#include "flylab/core/graph.hpp"
#include "flylab/core/subgraph_bundle.hpp"

namespace flylab {
namespace {
std::uint64_t checked_product(const std::uint64_t left, const std::uint64_t right) {
  if (left != 0 && right > std::numeric_limits<std::uint64_t>::max() / left)
    throw std::overflow_error{"bundle memory estimate overflow"};
  return left * right;
}

nlohmann::json read_json(const std::filesystem::path& path) {
  std::ifstream input{path};
  if (!input) throw std::runtime_error{"cannot read bundle metadata: " + path.string()};
  return nlohmann::json::parse(input);
}
}  // namespace

BundleAnalysis analyze_subgraph_bundle(const std::string& path, const std::size_t trace_steps) {
  if (trace_steps == 0) throw std::invalid_argument{"trace steps must be positive"};
  const std::filesystem::path root{path};
  const auto metadata = read_json(root / "metadata.json");
  const auto dataset_id = metadata.at("dataset_id").get<std::string>();
  const auto dataset_version = metadata.at("dataset_version").get<std::string>();
  const auto neuron_count = metadata.at("neuron_count").get<std::size_t>();
  auto bundle = load_subgraph_bundle(path, dataset_id, dataset_version, neuron_count);

  std::vector<std::size_t> in_degree(neuron_count), out_degree(neuron_count);
  std::size_t self_loops{};
  double weight_sum{};
  double minimum_weight{};
  double maximum_weight{};
  if (!bundle.graph.edges().empty()) {
    minimum_weight = bundle.graph.edges().front().weight;
    maximum_weight = minimum_weight;
  }
  for (const auto& edge : bundle.graph.edges()) {
    ++out_degree[edge.source];
    ++in_degree[edge.target];
    if (edge.source == edge.target) ++self_loops;
    weight_sum += edge.weight;
    minimum_weight = std::min(minimum_weight, edge.weight);
    maximum_weight = std::max(maximum_weight, edge.weight);
  }
  std::size_t isolated{};
  for (std::size_t index = 0; index < neuron_count; ++index)
    if (in_degree[index] == 0 && out_degree[index] == 0) ++isolated;

  std::map<std::string, std::size_t> cell_types;
  std::map<std::string, std::size_t> roles;
  for (const auto& neuron : bundle.neurons) {
    ++cell_types[neuron.cell_type.empty() ? "<unknown>" : neuron.cell_type];
    ++roles[neuron.role.empty() ? "<unknown>" : neuron.role];
  }

  std::uint64_t file_bytes{};
  for (const auto* name : {"metadata.json", "neurons.csv", "edges.csv"})
    file_bytes += std::filesystem::file_size(root / name);
  if (!bundle.positions.empty()) file_bytes += std::filesystem::file_size(root / "layout.csv");
  const auto neuron_bytes = checked_product(neuron_count, sizeof(double));
  const auto edge_bytes = checked_product(bundle.graph.edges().size(), sizeof(Edge));
  const auto trace_bytes = checked_product(neuron_bytes, trace_steps);
  const auto cpu_bytes = trace_bytes + checked_product(neuron_bytes, 3) + edge_bytes;
  const auto cuda_edge_bytes = checked_product(bundle.graph.edges().size(), 16);
  const auto cuda_bytes = checked_product(neuron_bytes, 3) + cuda_edge_bytes;

  return {.dataset_id = dataset_id,
          .dataset_version = dataset_version,
          .checksum = std::move(bundle.checksum),
          .has_layout = !bundle.positions.empty(),
          .layout_kind = std::move(bundle.layout_kind),
          .coordinate_space = std::move(bundle.coordinate_space),
          .coordinate_units = std::move(bundle.coordinate_units),
          .neuron_count = neuron_count,
          .edge_count = bundle.graph.edges().size(),
          .self_loop_count = self_loops,
          .isolated_neuron_count = isolated,
          .maximum_in_degree =
              in_degree.empty() ? 0 : *std::max_element(in_degree.begin(), in_degree.end()),
          .maximum_out_degree =
              out_degree.empty() ? 0 : *std::max_element(out_degree.begin(), out_degree.end()),
          .minimum_weight = minimum_weight,
          .maximum_weight = maximum_weight,
          .mean_weight = bundle.graph.edges().empty()
                             ? 0.0
                             : weight_sum / static_cast<double>(bundle.graph.edges().size()),
          .cell_types = std::move(cell_types),
          .roles = std::move(roles),
          .bundle_file_bytes = file_bytes,
          .trace_bytes = trace_bytes,
          .estimated_cpu_bytes = cpu_bytes,
          .estimated_cuda_device_bytes = cuda_bytes,
          .trace_steps = trace_steps};
}

}  // namespace flylab
