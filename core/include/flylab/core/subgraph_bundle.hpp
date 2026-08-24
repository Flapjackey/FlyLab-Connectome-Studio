#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "flylab/core/graph.hpp"

namespace flylab {
struct NeuronRecord {
  std::size_t local_index{};
  std::string source_neuron_id;
  std::string cell_type;
  std::string role;
};
struct NeuronPosition {
  double x{};
  double y{};
  double z{};
};
struct SubgraphBundle {
  DirectedGraph graph;
  std::vector<NeuronRecord> neurons;
  std::vector<NeuronPosition> positions;
  std::string layout_kind;
  std::string coordinate_space;
  std::string coordinate_units;
  std::string checksum;
};
[[nodiscard]] SubgraphBundle load_subgraph_bundle(const std::string& path,
                                                  const std::string& expected_dataset_id,
                                                  const std::string& expected_dataset_version,
                                                  std::size_t expected_neuron_count);
}  // namespace flylab
