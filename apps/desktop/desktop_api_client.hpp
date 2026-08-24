#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace flylab::v1 {
class ExperimentService;
}

namespace flylab::desktop {

struct ComputeDeviceInfo {
  std::string id;
  std::string name;
  std::string kind;
  std::string uuid;
  std::uint64_t memory_total_bytes{};
  bool telemetry_available{};
  bool execution_available{};
  std::string execution_message;
};

struct DeviceTelemetryInfo {
  std::string device_id;
  std::int64_t timestamp_ms{};
  double utilization_percent{};
  std::uint64_t memory_used_bytes{};
  std::uint64_t memory_total_bytes{};
  double temperature_celsius{};
  double power_watts{};
};

struct RunInfo {
  std::string id;
  std::string status;
  std::string name;
  std::int64_t created_at_ms{};
  std::string group_id;
  std::string experiment_role;
  std::uint64_t input_neuron{};
  double expected_joint_angle{};
  double observed_joint_angle{};
  std::string backend;
  std::string preferred_compute_device;
  std::string dataset_id;
  std::string dataset_version;
};

struct RunEventInfo {
  std::int64_t timestamp_ms{};
  std::string type;
  std::string payload_json;
};

struct ExperimentPairSubmission {
  std::string group_id;
  std::string control_run_id;
  std::string perturbation_run_id;
};

struct PythonScriptSubmission {
  std::string status;
  std::string stdout_text;
  std::string stderr_text;
  std::string plan_json;
  std::vector<std::string> run_ids;
};

class DesktopApiClient {
 public:
  using PythonEventCallback = std::function<void(const std::string& type, const std::string& text)>;
  explicit DesktopApiClient(std::string endpoint);
  ~DesktopApiClient();

  DesktopApiClient(const DesktopApiClient&) = delete;
  DesktopApiClient& operator=(const DesktopApiClient&) = delete;

  bool list_compute_devices(std::vector<ComputeDeviceInfo>& devices, std::string& error) const;
  bool list_runs(std::vector<RunInfo>& runs, std::string& error) const;
  bool list_run_events(const std::string& run_id, std::vector<RunEventInfo>& events,
                       std::string& error) const;
  [[nodiscard]] std::optional<ExperimentPairSubmission> submit_experiment_pair(
      const std::string& control_manifest, const std::string& perturbation_manifest,
      std::string& error) const;
  [[nodiscard]] std::optional<PythonScriptSubmission> execute_python_script(
      const std::string& source, const std::string& base_manifest, std::string& error) const;
  [[nodiscard]] std::optional<PythonScriptSubmission> stream_python_script(
      const std::string& source, const std::string& base_manifest,
      const PythonEventCallback& on_event, const std::atomic_bool& cancellation_requested,
      std::string& error) const;
  [[nodiscard]] std::optional<std::string> artifact_text(const std::string& run_id,
                                                         const std::string& name,
                                                         std::string& error) const;
  [[nodiscard]] std::optional<DeviceTelemetryInfo> device_telemetry(const std::string& device_id,
                                                                    std::string& error) const;

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace flylab::desktop
