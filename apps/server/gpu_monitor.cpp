#include "gpu_monitor.hpp"

#include <array>
#include <charconv>
#include <cstdio>
#include <sstream>
#include <string_view>

namespace flylab::server {
namespace {
constexpr std::uint64_t mib = 1024ULL * 1024ULL;

std::string trim(std::string value) {
  const auto first = value.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return {};
  const auto last = value.find_last_not_of(" \t\r\n");
  return value.substr(first, last - first + 1);
}

std::vector<std::string> split_csv_line(const std::string& line) {
  std::vector<std::string> values;
  std::stringstream stream{line};
  for (std::string value; std::getline(stream, value, ',');) values.push_back(trim(value));
  return values;
}

std::optional<double> parse_double(const std::string& value) {
  if (value.empty() || value == "N/A" || value == "[N/A]") return std::nullopt;
  double parsed{};
  const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
  if (result.ec != std::errc{}) return std::nullopt;
  return parsed;
}

std::string run_nvidia_smi() {
  constexpr auto command =
      "nvidia-smi --query-gpu=index,name,uuid,utilization.gpu,memory.used,memory.total,"
      "temperature.gpu,power.draw --format=csv,noheader,nounits 2>/dev/null";
  std::array<char, 4096> buffer{};
  std::string output;
  FILE* pipe = popen(command, "r");
  if (pipe == nullptr) return {};
  while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr)
    output.append(buffer.data());
  const auto status = pclose(pipe);
  return status == 0 ? output : std::string{};
}
}  // namespace

std::vector<GpuSample> parse_nvidia_smi_csv(const std::string& text) {
  std::vector<GpuSample> samples;
  std::stringstream lines{text};
  for (std::string line; std::getline(lines, line);) {
    const auto values = split_csv_line(line);
    if (values.size() != 8) continue;
    const auto index = parse_double(values[0]);
    const auto utilization = parse_double(values[3]);
    const auto used_mib = parse_double(values[4]);
    const auto total_mib = parse_double(values[5]);
    if (!index || !utilization || !used_mib || !total_mib) continue;
    GpuSample sample;
    sample.id = "cuda:" + std::to_string(static_cast<int>(*index));
    sample.name = values[1];
    sample.uuid = values[2];
    sample.utilization_percent = *utilization;
    sample.memory_used_bytes = static_cast<std::uint64_t>(*used_mib * static_cast<double>(mib));
    sample.memory_total_bytes = static_cast<std::uint64_t>(*total_mib * static_cast<double>(mib));
    sample.temperature_celsius = parse_double(values[6]).value_or(0.0);
    sample.power_watts = parse_double(values[7]).value_or(0.0);
    samples.push_back(std::move(sample));
  }
  return samples;
}

std::vector<GpuSample> GpuMonitor::samples() const {
  return parse_nvidia_smi_csv(run_nvidia_smi());
}

std::optional<GpuSample> GpuMonitor::sample(const std::string& device_id) const {
  for (auto&& current : samples())
    if (current.id == device_id) return current;
  return std::nullopt;
}

}  // namespace flylab::server
