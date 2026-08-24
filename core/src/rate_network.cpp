#include "flylab/core/rate_network.hpp"

#include <algorithm>
#include <stdexcept>
namespace flylab {
RateNetwork::RateNetwork(DirectedGraph graph, RateNetworkConfig config)
    : graph_(std::move(graph)), config_(config) {
  if (config_.leak <= 0 || config_.leak > 1 || config_.steps == 0 || config_.trace_stride == 0)
    throw std::invalid_argument{"invalid rate-network configuration"};
}
std::vector<double> RateNetwork::run(const std::vector<double>& input) const {
  return run_trace(input).back();
}
std::vector<std::vector<double>> RateNetwork::run_trace(
    const std::vector<double>& input, const RateProgressCallback& progress) const {
  if (input.size() != graph_.neuron_count())
    throw std::invalid_argument{"input size differs from neuron count"};
  std::vector<double> state(graph_.neuron_count()), next(graph_.neuron_count());
  std::vector<std::vector<double>> trace;
  trace.reserve(config_.steps / config_.trace_stride + 1);
  for (std::size_t step = 0; step < config_.steps; ++step) {
    next = input;
    for (const auto& edge : graph_.edges())
      next[edge.target] += config_.gain * edge.weight * state[edge.source];
    for (std::size_t i = 0; i < state.size(); ++i)
      state[i] = (1 - config_.leak) * state[i] + config_.leak * std::max(0.0, next[i]);
    if (should_capture_rate_step(step, config_)) trace.push_back(state);
    if (progress) progress(step + 1, config_.steps);
  }
  return trace;
}
}  // namespace flylab
