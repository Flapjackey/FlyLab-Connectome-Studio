#include "desktop_api_client.hpp"

#include <grpcpp/grpcpp.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <thread>

#include "flylab.grpc.pb.h"

namespace flylab::desktop {
namespace {
void set_deadline(grpc::ClientContext& context) {
  context.set_deadline(std::chrono::system_clock::now() + std::chrono::milliseconds{750});
}
void set_artifact_deadline(grpc::ClientContext& context) {
  context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds{5});
}
void set_python_deadline(grpc::ClientContext& context) {
  context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds{10});
}
}  // namespace

class DesktopApiClient::Impl {
 public:
  explicit Impl(std::string endpoint)
      : stub(flylab::v1::ExperimentService::NewStub(
            grpc::CreateChannel(std::move(endpoint), grpc::InsecureChannelCredentials()))) {}

  std::unique_ptr<flylab::v1::ExperimentService::Stub> stub;
};

DesktopApiClient::DesktopApiClient(std::string endpoint)
    : impl_(std::make_unique<Impl>(std::move(endpoint))) {}

DesktopApiClient::~DesktopApiClient() = default;

bool DesktopApiClient::list_compute_devices(std::vector<ComputeDeviceInfo>& devices,
                                            std::string& error) const {
  grpc::ClientContext context;
  set_deadline(context);
  flylab::v1::ListComputeDevicesRequest request;
  flylab::v1::ListComputeDevicesResponse response;
  const auto status = impl_->stub->ListComputeDevices(&context, request, &response);
  if (!status.ok()) {
    error = status.error_message();
    return false;
  }
  devices.clear();
  devices.reserve(static_cast<std::size_t>(response.devices_size()));
  for (const auto& device : response.devices())
    devices.push_back({device.id(), device.name(), device.kind(), device.uuid(),
                       device.memory_total_bytes(), device.telemetry_available(),
                       device.execution_available(), device.execution_message()});
  return true;
}

bool DesktopApiClient::list_runs(std::vector<RunInfo>& runs, std::string& error) const {
  grpc::ClientContext context;
  set_deadline(context);
  flylab::v1::ListRunsRequest request;
  flylab::v1::ListRunsResponse response;
  const auto status = impl_->stub->ListRuns(&context, request, &response);
  if (!status.ok()) {
    error = status.error_message();
    return false;
  }
  runs.clear();
  runs.reserve(static_cast<std::size_t>(response.runs_size()));
  for (const auto& run : response.runs())
    runs.push_back({run.run_id(), run.status(), run.name(), run.created_at_ms(), run.group_id(),
                    run.experiment_role(), run.input_neuron(), run.expected_joint_angle(),
                    run.observed_joint_angle(), run.backend(), run.preferred_compute_device(),
                    run.dataset_id(), run.dataset_version()});
  std::ranges::sort(runs, std::greater{}, &RunInfo::created_at_ms);
  return true;
}

bool DesktopApiClient::list_run_events(const std::string& run_id, std::vector<RunEventInfo>& events,
                                       std::string& error) const {
  grpc::ClientContext context;
  set_deadline(context);
  flylab::v1::ListRunEventsRequest request;
  flylab::v1::ListRunEventsResponse response;
  request.set_run_id(run_id);
  const auto status = impl_->stub->ListRunEvents(&context, request, &response);
  if (!status.ok()) {
    error = status.error_message();
    return false;
  }
  events.clear();
  events.reserve(static_cast<std::size_t>(response.events_size()));
  for (const auto& event : response.events())
    events.push_back({event.timestamp_ms(), event.type(), event.payload_json()});
  return true;
}

std::optional<ExperimentPairSubmission> DesktopApiClient::submit_experiment_pair(
    const std::string& control_manifest, const std::string& perturbation_manifest,
    std::string& error) const {
  grpc::ClientContext context;
  set_deadline(context);
  flylab::v1::SubmitExperimentPairRequest request;
  flylab::v1::SubmitExperimentPairResponse response;
  request.set_control_manifest_json(control_manifest);
  request.set_perturbation_manifest_json(perturbation_manifest);
  const auto status = impl_->stub->SubmitExperimentPair(&context, request, &response);
  if (!status.ok()) {
    error = status.error_message();
    return std::nullopt;
  }
  return ExperimentPairSubmission{response.group_id(), response.control_run_id(),
                                  response.perturbation_run_id()};
}

std::optional<PythonScriptSubmission> DesktopApiClient::execute_python_script(
    const std::string& source, const std::string& base_manifest, std::string& error) const {
  grpc::ClientContext context;
  set_python_deadline(context);
  flylab::v1::ExecutePythonScriptRequest request;
  flylab::v1::ExecutePythonScriptResponse response;
  request.set_source(source);
  request.set_base_manifest_json(base_manifest);
  const auto status = impl_->stub->ExecutePythonScript(&context, request, &response);
  if (!status.ok()) {
    error = status.error_message();
    return std::nullopt;
  }
  PythonScriptSubmission result{.status = response.status(),
                                .stdout_text = response.stdout_text(),
                                .stderr_text = response.stderr_text(),
                                .plan_json = response.plan_json()};
  result.run_ids.reserve(static_cast<std::size_t>(response.run_ids_size()));
  for (const auto& id : response.run_ids()) result.run_ids.push_back(id);
  return result;
}

std::optional<PythonScriptSubmission> DesktopApiClient::stream_python_script(
    const std::string& source, const std::string& base_manifest,
    const PythonEventCallback& on_event, const std::atomic_bool& cancellation_requested,
    std::string& error) const {
  grpc::ClientContext context;
  set_python_deadline(context);
  flylab::v1::ExecutePythonScriptRequest request;
  request.set_source(source);
  request.set_base_manifest_json(base_manifest);
  auto reader = impl_->stub->StreamPythonScript(&context, request);
  std::jthread cancellation_monitor{[&](const std::stop_token stop) {
    while (!stop.stop_requested()) {
      if (cancellation_requested.load(std::memory_order_relaxed)) {
        context.TryCancel();
        return;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{20});
    }
  }};

  PythonScriptSubmission result;
  bool result_received = false;
  flylab::v1::PythonScriptEvent event;
  while (reader->Read(&event)) {
    if (event.type() == "result" && event.has_result()) {
      const auto& response = event.result();
      result = {.status = response.status(),
                .stdout_text = response.stdout_text(),
                .stderr_text = response.stderr_text(),
                .plan_json = response.plan_json()};
      result.run_ids.reserve(static_cast<std::size_t>(response.run_ids_size()));
      for (const auto& id : response.run_ids()) result.run_ids.push_back(id);
      result_received = true;
    } else if (on_event) {
      on_event(event.type(), event.text());
    }
  }
  cancellation_monitor.request_stop();
  const auto status = reader->Finish();
  if (cancellation_requested.load(std::memory_order_relaxed) ||
      status.error_code() == grpc::StatusCode::CANCELLED) {
    return PythonScriptSubmission{.status = "cancelled"};
  }
  if (!status.ok()) {
    error = status.error_message();
    return std::nullopt;
  }
  if (!result_received) {
    error = "Python stream ended without a result";
    return std::nullopt;
  }
  return result;
}

std::optional<std::string> DesktopApiClient::artifact_text(const std::string& run_id,
                                                           const std::string& name,
                                                           std::string& error) const {
  grpc::ClientContext context;
  set_artifact_deadline(context);
  flylab::v1::DownloadArtifactRequest request;
  request.set_run_id(run_id);
  request.set_name(name);
  auto reader = impl_->stub->DownloadArtifact(&context, request);
  flylab::v1::ArtifactChunk chunk;
  std::string value;
  constexpr std::size_t max_artifact_bytes = 32ULL * 1024ULL * 1024ULL;
  while (reader->Read(&chunk)) {
    if (value.size() + chunk.data().size() > max_artifact_bytes) {
      error = "artifact exceeds desktop limit";
      context.TryCancel();
      reader->Finish();
      return std::nullopt;
    }
    value.append(chunk.data());
  }
  const auto status = reader->Finish();
  if (!status.ok()) {
    error = status.error_message();
    return std::nullopt;
  }
  return value;
}

std::optional<DeviceTelemetryInfo> DesktopApiClient::device_telemetry(const std::string& device_id,
                                                                      std::string& error) const {
  grpc::ClientContext context;
  set_deadline(context);
  flylab::v1::DeviceTelemetryRequest request;
  flylab::v1::DeviceTelemetry response;
  request.set_device_id(device_id);
  const auto status = impl_->stub->GetDeviceTelemetry(&context, request, &response);
  if (!status.ok()) {
    error = status.error_message();
    return std::nullopt;
  }
  return DeviceTelemetryInfo{response.device_id(),           response.timestamp_ms(),
                             response.utilization_percent(), response.memory_used_bytes(),
                             response.memory_total_bytes(),  response.temperature_celsius(),
                             response.power_watts()};
}

}  // namespace flylab::desktop
