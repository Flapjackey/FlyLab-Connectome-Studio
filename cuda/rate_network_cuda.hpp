#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "flylab/core/graph.hpp"
#include "flylab/core/rate_network.hpp"

namespace flylab::cuda {

struct CudaRateResult {
  std::vector<std::vector<double>> trace;
  std::vector<std::size_t> trace_steps;
  int device_index{};
  std::string device_name;
  std::string device_uuid;
  int compute_major{};
  int compute_minor{};
  int runtime_version{};
  double cuda_elapsed_ms{};
};

[[nodiscard]] CudaRateResult run_rate_network(const DirectedGraph& graph,
                                              const RateNetworkConfig& config,
                                              const std::vector<double>& input, int device_index,
                                              const RateProgressCallback& progress = {});

}  // namespace flylab::cuda
