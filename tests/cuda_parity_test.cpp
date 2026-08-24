#include <algorithm>
#include <cassert>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>

#include "flylab/core/run_manifest.hpp"
#include "flylab/core/simulation_engine.hpp"

namespace {
bool close_enough(const double left, const double right) {
  const auto scale = std::max({1.0, std::abs(left), std::abs(right)});
  return std::abs(left - right) <= 1e-9 * scale;
}
}  // namespace

int main() {
  std::ifstream input{"experiments/self_vs_external.json"};
  assert(input);
  const std::string raw{std::istreambuf_iterator<char>{input}, {}};
  auto cpu_manifest = flylab::parse_run_manifest(raw);
  auto cuda_manifest = cpu_manifest;
  cpu_manifest.backend_kind = "cpu";
  cpu_manifest.preferred_compute_device.clear();
  cuda_manifest.backend_kind = "cuda";
  cuda_manifest.preferred_compute_device = "cuda:0";
  cpu_manifest.rate_trace_stride = 7;
  cuda_manifest.rate_trace_stride = 7;

  const auto cpu = flylab::make_simulation_engine(cpu_manifest)->run(cpu_manifest);
  const auto gpu = flylab::make_simulation_engine(cuda_manifest)->run(cuda_manifest);
  assert(cpu.activity_trace.size() == gpu.activity_trace.size());
  assert(cpu.activity_steps == gpu.activity_steps);
  assert(cpu.activity_steps.back() == cpu_manifest.rate_steps - 1);
  for (std::size_t step = 0; step < cpu.activity_trace.size(); ++step) {
    assert(cpu.activity_trace[step].size() == gpu.activity_trace[step].size());
    for (std::size_t neuron = 0; neuron < cpu.activity_trace[step].size(); ++neuron)
      assert(close_enough(cpu.activity_trace[step][neuron], gpu.activity_trace[step][neuron]));
  }
  assert(close_enough(cpu.self_evidence, gpu.self_evidence));
  assert(cpu.layout_kind == gpu.layout_kind);
  assert(cpu.neurons.front().position_x == gpu.neurons.front().position_x);
  assert(gpu.compute_device_id == "cuda:0");
  assert(!gpu.compute_device_name.empty());
  assert(!gpu.compute_device_uuid.empty());
  assert(gpu.compute_major >= 7);
  assert(gpu.cuda_runtime_version >= 12000);
  assert(gpu.device_elapsed_ms >= 0.0);
}
