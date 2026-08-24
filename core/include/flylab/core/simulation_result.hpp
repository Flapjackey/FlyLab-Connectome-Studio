#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "flylab/core/graph.hpp"

namespace flylab {

struct SimulationNeuronInfo {
  std::string source_neuron_id;
  std::string cell_type;
  std::string role;
  bool has_position{};
  double position_x{};
  double position_y{};
  double position_z{};
};

struct SimulationResult {
  double prediction_error{};
  double self_evidence{};
  double internal_state{};
  std::vector<std::vector<double>> activity_trace;
  std::vector<std::size_t> activity_steps;
  std::vector<SimulationNeuronInfo> neurons;
  std::vector<Edge> edges;
  std::string layout_kind;
  std::string coordinate_space;
  std::string coordinate_units;
  std::string bundle_checksum;
  std::string compute_device_id;
  std::string compute_device_name;
  std::string compute_device_uuid;
  int compute_major{};
  int compute_minor{};
  int cuda_runtime_version{};
  double device_elapsed_ms{};
};

}  // namespace flylab
