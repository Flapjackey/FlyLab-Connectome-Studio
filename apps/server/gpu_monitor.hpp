#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace flylab::server {

struct GpuSample {
  std::string id;
  std::string name;
  std::string uuid;
  double utilization_percent{};
  std::uint64_t memory_used_bytes{};
  std::uint64_t memory_total_bytes{};
  double temperature_celsius{};
  double power_watts{};
};

[[nodiscard]] std::vector<GpuSample> parse_nvidia_smi_csv(const std::string& text);

class GpuMonitor {
 public:
  [[nodiscard]] std::vector<GpuSample> samples() const;
  [[nodiscard]] std::optional<GpuSample> sample(const std::string& device_id) const;
};

}  // namespace flylab::server
