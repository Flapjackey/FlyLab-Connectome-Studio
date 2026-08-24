#pragma once
#include <functional>
#include <vector>

#include "flylab/core/graph.hpp"
namespace flylab {
struct RateNetworkConfig {
  double leak{0.2};
  double gain{1.0};
  std::size_t steps{50};
  std::size_t trace_stride{1};
};
[[nodiscard]] inline bool should_capture_rate_step(const std::size_t zero_based_step,
                                                   const RateNetworkConfig& config) {
  return (zero_based_step + 1) % config.trace_stride == 0 || zero_based_step + 1 == config.steps;
}
using RateProgressCallback = std::function<void(std::size_t completed, std::size_t total)>;
class RateNetwork {
 public:
  RateNetwork(DirectedGraph graph, RateNetworkConfig config = {});
  [[nodiscard]] std::vector<double> run(const std::vector<double>& input) const;
  [[nodiscard]] std::vector<std::vector<double>> run_trace(
      const std::vector<double>& input, const RateProgressCallback& progress = {}) const;

 private:
  DirectedGraph graph_;
  RateNetworkConfig config_;
};
}  // namespace flylab
