#include "gpu_monitor.hpp"

#include <cassert>

int main() {
  const auto samples = flylab::server::parse_nvidia_smi_csv(
      "0, NVIDIA Tesla V100-SXM2-16GB, GPU-example, 73, 4096, 16384, 61, 177.5\n"
      "1, NVIDIA Test, GPU-second, 0, 12, 8192, [N/A], [N/A]\n");
  assert(samples.size() == 2);
  assert(samples[0].id == "cuda:0");
  assert(samples[0].name == "NVIDIA Tesla V100-SXM2-16GB");
  assert(samples[0].utilization_percent == 73.0);
  assert(samples[0].memory_used_bytes == 4096ULL * 1024ULL * 1024ULL);
  assert(samples[0].memory_total_bytes == 16384ULL * 1024ULL * 1024ULL);
  assert(samples[0].temperature_celsius == 61.0);
  assert(samples[0].power_watts == 177.5);
  assert(samples[1].temperature_celsius == 0.0);
  assert(samples[1].power_watts == 0.0);
}
