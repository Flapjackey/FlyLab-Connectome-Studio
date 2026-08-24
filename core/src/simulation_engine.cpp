#include "flylab/core/simulation_engine.hpp"

#include <charconv>
#include <cmath>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

#include "flylab/core/rate_network.hpp"
#include "flylab/core/subgraph_bundle.hpp"
#ifdef FLYLAB_HAS_CUDA
#include "rate_network_cuda.hpp"
#endif
namespace flylab {
namespace {
struct PreparedInput {
  std::vector<double> input;
  double prediction_error{};
};

PreparedInput prepare_input(const RunManifest& input) {
  std::vector<double> network_input(input.neuron_count);
  const auto prediction_error = input.observed_joint_angle - input.expected_joint_angle;
  network_input[input.input_neuron] =
      std::abs(prediction_error) +
      (input.origin == PerturbationOrigin::SelfGenerated ? input.expected_joint_angle : 0.0);
  return {std::move(network_input), prediction_error};
}

class BundleCache {
 public:
  [[nodiscard]] std::shared_ptr<const SubgraphBundle> get(const RunManifest& input) const {
    const auto key = input.bundle_path + '\n' + input.dataset_id + '\n' + input.dataset_version +
                     '\n' + std::to_string(input.neuron_count);
    const std::scoped_lock lock{mutex_};
    if (const auto existing = bundles_.find(key); existing != bundles_.end())
      return existing->second;
    auto bundle = std::make_shared<const SubgraphBundle>(load_subgraph_bundle(
        input.bundle_path, input.dataset_id, input.dataset_version, input.neuron_count));
    bundles_.emplace(key, bundle);
    return bundle;
  }

 private:
  mutable std::mutex mutex_;
  mutable std::unordered_map<std::string, std::shared_ptr<const SubgraphBundle>> bundles_;
};

BundleCache& shared_bundle_cache() {
  static BundleCache cache;
  return cache;
}

std::vector<std::size_t> captured_steps(const RateNetworkConfig& config) {
  std::vector<std::size_t> result;
  result.reserve(config.steps / config.trace_stride + 1);
  for (std::size_t step = 0; step < config.steps; ++step)
    if (should_capture_rate_step(step, config)) result.push_back(step);
  return result;
}

std::vector<SimulationNeuronInfo> neuron_info(const SubgraphBundle& bundle) {
  std::vector<SimulationNeuronInfo> result;
  result.reserve(bundle.neurons.size());
  for (std::size_t index = 0; index < bundle.neurons.size(); ++index) {
    const auto& neuron = bundle.neurons[index];
    if (bundle.positions.empty())
      result.push_back({neuron.source_neuron_id, neuron.cell_type, neuron.role});
    else {
      const auto& position = bundle.positions[index];
      result.push_back({neuron.source_neuron_id, neuron.cell_type, neuron.role, true, position.x,
                        position.y, position.z});
    }
  }
  return result;
}

class CpuRateEngine final : public SimulationEngine {
 public:
  [[nodiscard]] SimulationResult run(const RunManifest& input,
                                     const SimulationProgressCallback& progress) const override {
    const auto prepared = prepare_input(input);
    const auto bundle = shared_bundle_cache().get(input);
    const auto edges = bundle->graph.edges();
    const RateNetworkConfig config{.leak = input.rate_leak,
                                   .gain = input.rate_gain,
                                   .steps = input.rate_steps,
                                   .trace_stride = input.rate_trace_stride};
    RateNetwork network{bundle->graph, config};
    auto trace = network.run_trace(prepared.input, progress);
    const auto output = trace.back().at(input.output_neuron);
    return {.prediction_error = prepared.prediction_error,
            .self_evidence = output,
            .internal_state = output,
            .activity_trace = std::move(trace),
            .activity_steps = captured_steps(config),
            .neurons = neuron_info(*bundle),
            .edges = edges,
            .layout_kind = bundle->layout_kind,
            .coordinate_space = bundle->coordinate_space,
            .coordinate_units = bundle->coordinate_units,
            .bundle_checksum = bundle->checksum,
            .compute_device_id = "cpu",
            .compute_device_name = "CPU",
            .compute_device_uuid = {},
            .compute_major = 0,
            .compute_minor = 0,
            .cuda_runtime_version = 0,
            .device_elapsed_ms = 0.0};
  }
  [[nodiscard]] const char* backend_name() const override { return "cpu"; }
};

#ifdef FLYLAB_HAS_CUDA
int cuda_device_index(const std::string& id) {
  if (id.empty()) return 0;
  constexpr std::string_view prefix{"cuda:"};
  if (!std::string_view{id}.starts_with(prefix))
    throw std::invalid_argument{"CUDA device id must have the form cuda:N"};
  int index{};
  const auto value = std::string_view{id}.substr(prefix.size());
  const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), index);
  if (error != std::errc{} || end != value.data() + value.size() || index < 0)
    throw std::invalid_argument{"CUDA device id must have the form cuda:N"};
  return index;
}

class CudaRateEngine final : public SimulationEngine {
 public:
  [[nodiscard]] SimulationResult run(const RunManifest& input,
                                     const SimulationProgressCallback& progress) const override {
    const auto prepared = prepare_input(input);
    const auto bundle = shared_bundle_cache().get(input);
    const auto edges = bundle->graph.edges();
    auto result = cuda::run_rate_network(
        bundle->graph,
        {.leak = input.rate_leak,
         .gain = input.rate_gain,
         .steps = input.rate_steps,
         .trace_stride = input.rate_trace_stride},
        prepared.input, cuda_device_index(input.preferred_compute_device), progress);
    const auto output = result.trace.back().at(input.output_neuron);
    return {.prediction_error = prepared.prediction_error,
            .self_evidence = output,
            .internal_state = output,
            .activity_trace = std::move(result.trace),
            .activity_steps = std::move(result.trace_steps),
            .neurons = neuron_info(*bundle),
            .edges = edges,
            .layout_kind = bundle->layout_kind,
            .coordinate_space = bundle->coordinate_space,
            .coordinate_units = bundle->coordinate_units,
            .bundle_checksum = bundle->checksum,
            .compute_device_id = "cuda:" + std::to_string(result.device_index),
            .compute_device_name = std::move(result.device_name),
            .compute_device_uuid = std::move(result.device_uuid),
            .compute_major = result.compute_major,
            .compute_minor = result.compute_minor,
            .cuda_runtime_version = result.runtime_version,
            .device_elapsed_ms = result.cuda_elapsed_ms};
  }
  [[nodiscard]] const char* backend_name() const override { return "cuda"; }
};
#endif
}  // namespace
std::unique_ptr<SimulationEngine> make_simulation_engine(const RunManifest& manifest) {
  if (manifest.model_kind != "rate")
    throw std::invalid_argument{"unsupported model.kind: " + manifest.model_kind};
  if (manifest.backend_kind == "cpu") return std::make_unique<CpuRateEngine>();
  if (manifest.backend_kind == "cuda") {
#ifdef FLYLAB_HAS_CUDA
    return std::make_unique<CudaRateEngine>();
#else
    throw std::invalid_argument{"CUDA backend is not built; configure FLYLAB_BUILD_CUDA=ON"};
#endif
  }
  throw std::invalid_argument{"unsupported model.backend: " + manifest.backend_kind};
}
}  // namespace flylab
