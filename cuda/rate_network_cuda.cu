#include <cuda_runtime.h>

#include <algorithm>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <type_traits>

#include "rate_network_cuda.hpp"

namespace flylab::cuda {
namespace {
void check(const cudaError_t status, const char* operation) {
  if (status != cudaSuccess)
    throw std::runtime_error{std::string{operation} + ": " + cudaGetErrorString(status)};
}

template <typename T>
struct DeviceDeleter {
  void operator()(T* value) const {
    if (value != nullptr) cudaFree(value);
  }
};

template <typename T>
using DevicePointer = std::unique_ptr<T, DeviceDeleter<T>>;

template <typename T>
DevicePointer<T> allocate(const std::size_t count) {
  T* value{};
  check(cudaMalloc(reinterpret_cast<void**>(&value), count * sizeof(T)), "cudaMalloc");
  return DevicePointer<T>{value};
}

struct EventDeleter {
  void operator()(cudaEvent_t value) const {
    if (value != nullptr) cudaEventDestroy(value);
  }
};
using Event = std::unique_ptr<std::remove_pointer_t<cudaEvent_t>, EventDeleter>;

Event make_event() {
  cudaEvent_t value{};
  check(cudaEventCreate(&value), "cudaEventCreate");
  return Event{value};
}

__global__ void reset_next(const double* input, double* next, const std::size_t count) {
  const auto index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index < count) next[index] = input[index];
}

__global__ void accumulate_edges(const std::uint32_t* sources, const std::uint32_t* targets,
                                 const double* weights, const double* state, double* next,
                                 const std::size_t edge_count, const double gain) {
  const auto index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index < edge_count)
    atomicAdd(&next[targets[index]], gain * weights[index] * state[sources[index]]);
}

__global__ void update_state(double* state, const double* next, const std::size_t count,
                             const double leak) {
  const auto index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index < count) state[index] = (1.0 - leak) * state[index] + leak * fmax(0.0, next[index]);
}

std::string uuid_string(const cudaUUID_t& uuid) {
  std::ostringstream output;
  output << std::hex << std::setfill('0');
  for (int index = 0; index < 16; ++index) {
    if (index == 4 || index == 6 || index == 8 || index == 10) output << '-';
    output << std::setw(2)
           << static_cast<unsigned int>(static_cast<unsigned char>(uuid.bytes[index]));
  }
  return "GPU-" + output.str();
}
}  // namespace

CudaRateResult run_rate_network(const DirectedGraph& graph, const RateNetworkConfig& config,
                                const std::vector<double>& input, const int device_index,
                                const RateProgressCallback& progress) {
  if (input.size() != graph.neuron_count())
    throw std::invalid_argument{"input size differs from neuron count"};
  if (config.leak <= 0 || config.leak > 1 || config.steps == 0 || config.trace_stride == 0)
    throw std::invalid_argument{"invalid rate-network configuration"};

  int device_count{};
  check(cudaGetDeviceCount(&device_count), "cudaGetDeviceCount");
  if (device_index < 0 || device_index >= device_count)
    throw std::invalid_argument{"requested CUDA device is unavailable"};
  check(cudaSetDevice(device_index), "cudaSetDevice");
  cudaDeviceProp properties{};
  check(cudaGetDeviceProperties(&properties, device_index), "cudaGetDeviceProperties");
  int runtime_version{};
  check(cudaRuntimeGetVersion(&runtime_version), "cudaRuntimeGetVersion");

  const auto neuron_count = graph.neuron_count();
  const auto edge_count = graph.edges().size();
  auto device_input = allocate<double>(neuron_count);
  auto device_state = allocate<double>(neuron_count);
  auto device_next = allocate<double>(neuron_count);
  auto device_sources = allocate<std::uint32_t>(std::max<std::size_t>(1, edge_count));
  auto device_targets = allocate<std::uint32_t>(std::max<std::size_t>(1, edge_count));
  auto device_weights = allocate<double>(std::max<std::size_t>(1, edge_count));

  std::vector<std::uint32_t> sources(edge_count), targets(edge_count);
  std::vector<double> weights(edge_count);
  for (std::size_t index = 0; index < edge_count; ++index) {
    sources[index] = graph.edges()[index].source;
    targets[index] = graph.edges()[index].target;
    weights[index] = graph.edges()[index].weight;
  }
  check(cudaMemcpy(device_input.get(), input.data(), neuron_count * sizeof(double),
                   cudaMemcpyHostToDevice),
        "copy input");
  check(cudaMemset(device_state.get(), 0, neuron_count * sizeof(double)), "clear state");
  if (edge_count != 0) {
    check(cudaMemcpy(device_sources.get(), sources.data(), edge_count * sizeof(std::uint32_t),
                     cudaMemcpyHostToDevice),
          "copy edge sources");
    check(cudaMemcpy(device_targets.get(), targets.data(), edge_count * sizeof(std::uint32_t),
                     cudaMemcpyHostToDevice),
          "copy edge targets");
    check(cudaMemcpy(device_weights.get(), weights.data(), edge_count * sizeof(double),
                     cudaMemcpyHostToDevice),
          "copy edge weights");
  }

  constexpr int block_size = 256;
  const auto neuron_blocks = static_cast<int>((neuron_count + block_size - 1) / block_size);
  const auto edge_blocks = static_cast<int>((edge_count + block_size - 1) / block_size);
  auto started = make_event();
  auto finished = make_event();
  check(cudaEventRecord(started.get()), "record CUDA start event");
  std::vector<std::vector<double>> trace;
  std::vector<std::size_t> trace_steps;
  trace.reserve(config.steps / config.trace_stride + 1);
  trace_steps.reserve(config.steps / config.trace_stride + 1);
  for (std::size_t step = 0; step < config.steps; ++step) {
    reset_next<<<neuron_blocks, block_size>>>(device_input.get(), device_next.get(), neuron_count);
    if (edge_count != 0)
      accumulate_edges<<<edge_blocks, block_size>>>(device_sources.get(), device_targets.get(),
                                                    device_weights.get(), device_state.get(),
                                                    device_next.get(), edge_count, config.gain);
    update_state<<<neuron_blocks, block_size>>>(device_state.get(), device_next.get(), neuron_count,
                                                config.leak);
    check(cudaGetLastError(), "launch rate-network kernels");
    if (should_capture_rate_step(step, config)) {
      trace.emplace_back(neuron_count);
      check(cudaMemcpy(trace.back().data(), device_state.get(), neuron_count * sizeof(double),
                       cudaMemcpyDeviceToHost),
            "copy activity step");
      trace_steps.push_back(step);
    }
    if (progress) progress(step + 1, config.steps);
  }
  check(cudaEventRecord(finished.get()), "record CUDA finish event");
  check(cudaEventSynchronize(finished.get()), "synchronize CUDA finish event");
  float cuda_elapsed_ms{};
  check(cudaEventElapsedTime(&cuda_elapsed_ms, started.get(), finished.get()),
        "measure CUDA kernel time");
  return {.trace = std::move(trace),
          .trace_steps = std::move(trace_steps),
          .device_index = device_index,
          .device_name = properties.name,
          .device_uuid = uuid_string(properties.uuid),
          .compute_major = properties.major,
          .compute_minor = properties.minor,
          .runtime_version = runtime_version,
          .cuda_elapsed_ms = cuda_elapsed_ms};
}

}  // namespace flylab::cuda
