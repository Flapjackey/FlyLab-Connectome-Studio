#include <grpcpp/grpcpp.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <thread>

#include "flylab.grpc.pb.h"
#include "flylab/core/python_runner.hpp"
#include "flylab/core/run_event.hpp"
#include "flylab/core/run_manifest.hpp"
#include "flylab/core/run_state.hpp"
#include "flylab/core/run_store.hpp"
#include "gpu_monitor.hpp"

namespace {
flylab::RunManifest apply_python_parameters(const flylab::RunManifest& base,
                                            const nlohmann::json& run) {
  auto document = nlohmann::json::parse(flylab::run_manifest_to_json(base));
  document["name"] = base.name + " / " + run.at("label").get<std::string>();
  for (const auto& [name, value] : run.at("parameters").items()) {
    if (name == "model.leak")
      document["model"]["leak"] = value;
    else if (name == "model.gain")
      document["model"]["gain"] = value;
    else if (name == "model.steps")
      document["model"]["steps"] = value;
    else if (name == "model.trace_stride")
      document["model"]["trace_stride"] = value;
    else if (name == "scenario.expected_joint_angle")
      document["scenario"]["expected_joint_angle"] = value;
    else if (name == "scenario.observed_joint_angle")
      document["scenario"]["observed_joint_angle"] = value;
    else
      throw std::invalid_argument{"Python plan contains an unsupported parameter"};
  }
  return flylab::parse_run_manifest(document.dump());
}

class ExperimentService final : public flylab::v1::ExperimentService::Service {
 public:
  ExperimentService(std::filesystem::path root, std::filesystem::path python_host)
      : store_(std::move(root)), python_runner_({.host_path = std::move(python_host)}) {}
  grpc::Status Handshake(grpc::ServerContext*, const flylab::v1::HandshakeRequest* request,
                         flylab::v1::HandshakeResponse* response) override {
    constexpr std::uint32_t api_version = 1;
    if (request->api_version() != api_version)
      return {grpc::StatusCode::FAILED_PRECONDITION, "incompatible API version"};
    response->set_api_version(api_version);
    response->set_server_version("0.1.0");
    response->set_status("ready");
    response->add_capabilities("rate/cpu");
#ifdef FLYLAB_HAS_CUDA
    response->add_capabilities("rate/cuda");
#endif
    response->add_capabilities("run-events-v1");
    response->add_capabilities("artifact-stream-v1");
    response->add_capabilities("gpu-telemetry-v1");
    response->add_capabilities("experiment-pair-v1");
    response->add_capabilities("run-metadata-v1");
    response->add_capabilities("bounded-python-v1");
    response->add_capabilities("bounded-python-stream-v1");
    return grpc::Status::OK;
  }
  grpc::Status SubmitExperiment(grpc::ServerContext*,
                                const flylab::v1::SubmitExperimentRequest* request,
                                flylab::v1::SubmitExperimentResponse* response) override {
    try {
      response->set_run_id(store_.enqueue(
          flylab::run_manifest_to_json(flylab::parse_run_manifest(request->manifest_json()))));
      return grpc::Status::OK;
    } catch (const std::exception& exception) {
      return {grpc::StatusCode::INVALID_ARGUMENT, exception.what()};
    }
  }
  grpc::Status SubmitExperimentPair(grpc::ServerContext*,
                                    const flylab::v1::SubmitExperimentPairRequest* request,
                                    flylab::v1::SubmitExperimentPairResponse* response) override {
    try {
      const auto control = flylab::parse_run_manifest(request->control_manifest_json());
      const auto perturbation = flylab::parse_run_manifest(request->perturbation_manifest_json());
      if (control.group_id.empty() || control.group_id != perturbation.group_id)
        return {grpc::StatusCode::INVALID_ARGUMENT, "pair must share a non-empty group_id"};
      if (control.experiment_role != flylab::ExperimentRole::Control ||
          perturbation.experiment_role != flylab::ExperimentRole::Perturbation)
        return {grpc::StatusCode::INVALID_ARGUMENT, "pair roles must be control and perturbation"};
      if (control.dataset_id != perturbation.dataset_id ||
          control.dataset_version != perturbation.dataset_version ||
          control.bundle_path != perturbation.bundle_path)
        return {grpc::StatusCode::INVALID_ARGUMENT,
                "pair must use the same dataset and network bundle"};
      response->set_group_id(control.group_id);
      response->set_control_run_id(store_.enqueue(flylab::run_manifest_to_json(control)));
      response->set_perturbation_run_id(store_.enqueue(flylab::run_manifest_to_json(perturbation)));
      return grpc::Status::OK;
    } catch (const std::exception& exception) {
      return {grpc::StatusCode::INVALID_ARGUMENT, exception.what()};
    }
  }
  grpc::Status GetRun(grpc::ServerContext*, const flylab::v1::GetRunRequest* request,
                      flylab::v1::Run* response) override {
    const auto status = store_.status(request->run_id());
    if (status.empty()) return {grpc::StatusCode::NOT_FOUND, "unknown run_id"};
    response->set_run_id(request->run_id());
    response->set_status(status);
    return grpc::Status::OK;
  }
  grpc::Status StreamRunEvents(grpc::ServerContext* context,
                               const flylab::v1::StreamRunEventsRequest* request,
                               grpc::ServerWriter<flylab::v1::RunEvent>* writer) override {
    std::ifstream input{store_.events_path(request->run_id())};
    if (!input) return {grpc::StatusCode::NOT_FOUND, "unknown run_id"};
    while (!context->IsCancelled()) {
      bool emitted = false;
      for (std::string line; std::getline(input, line);) {
        flylab::RunEvent stored;
        try {
          stored = flylab::parse_run_event(line);
        } catch (const std::exception& error) {
          return {grpc::StatusCode::DATA_LOSS, error.what()};
        }
        flylab::v1::RunEvent event;
        event.set_run_id(request->run_id());
        event.set_timestamp_ms(stored.timestamp_ms);
        event.set_type(stored.type);
        event.set_payload_json(stored.payload.dump());
        if (!writer->Write(event)) return grpc::Status::OK;
        emitted = true;
      }
      input.clear();
      const auto current = store_.status(request->run_id());
      if (!current.empty() && flylab::is_final(flylab::parse_run_state(current)))
        return grpc::Status::OK;
      if (!emitted) std::this_thread::sleep_for(std::chrono::milliseconds{50});
    }
    return grpc::Status::OK;
  }
  grpc::Status ListRunEvents(grpc::ServerContext*, const flylab::v1::ListRunEventsRequest* request,
                             flylab::v1::ListRunEventsResponse* response) override {
    std::ifstream input{store_.events_path(request->run_id())};
    if (!input) return {grpc::StatusCode::NOT_FOUND, "unknown run_id"};
    for (std::string line; std::getline(input, line);) {
      try {
        const auto stored = flylab::parse_run_event(line);
        auto* event = response->add_events();
        event->set_run_id(request->run_id());
        event->set_timestamp_ms(stored.timestamp_ms);
        event->set_type(stored.type);
        event->set_payload_json(stored.payload.dump());
      } catch (const std::exception& error) {
        return {grpc::StatusCode::DATA_LOSS, error.what()};
      }
    }
    return grpc::Status::OK;
  }
  grpc::Status CancelRun(grpc::ServerContext*, const flylab::v1::CancelRunRequest* request,
                         flylab::v1::Run* response) override {
    try {
      store_.request_cancel(request->run_id());
      response->set_run_id(request->run_id());
      response->set_status(store_.status(request->run_id()));
      return grpc::Status::OK;
    } catch (const std::logic_error& error) {
      return {grpc::StatusCode::FAILED_PRECONDITION, error.what()};
    } catch (const std::exception& error) {
      return {grpc::StatusCode::NOT_FOUND, error.what()};
    }
  }
  grpc::Status ListRuns(grpc::ServerContext*, const flylab::v1::ListRunsRequest*,
                        flylab::v1::ListRunsResponse* response) override {
    for (const auto& [id, value] : store_.all_runs()) {
      auto* run = response->add_runs();
      run->set_run_id(id);
      run->set_status(value);
      try {
        const auto manifest = flylab::parse_run_manifest(store_.manifest(id));
        run->set_name(manifest.name);
        run->set_group_id(manifest.group_id);
        run->set_experiment_role(flylab::to_string(manifest.experiment_role));
        run->set_input_neuron(manifest.input_neuron);
        run->set_expected_joint_angle(manifest.expected_joint_angle);
        run->set_observed_joint_angle(manifest.observed_joint_angle);
        run->set_backend(manifest.backend_kind);
        run->set_preferred_compute_device(manifest.preferred_compute_device);
        run->set_dataset_id(manifest.dataset_id);
        run->set_dataset_version(manifest.dataset_version);
      } catch (const std::exception&) {
        // Keep damaged legacy runs visible with their id and status.
      }
      std::ifstream events{store_.events_path(id)};
      std::string first_event;
      if (std::getline(events, first_event)) {
        try {
          run->set_created_at_ms(flylab::parse_run_event(first_event).timestamp_ms);
        } catch (const std::exception&) {
        }
      }
    }
    return grpc::Status::OK;
  }
  grpc::Status ListArtifacts(grpc::ServerContext*, const flylab::v1::ListArtifactsRequest* request,
                             flylab::v1::ListArtifactsResponse* response) override {
    if (store_.status(request->run_id()).empty())
      return {grpc::StatusCode::NOT_FOUND, "unknown run_id"};
    for (const auto& [name, size] : store_.artifacts(request->run_id())) {
      auto* artifact = response->add_artifacts();
      artifact->set_name(name);
      artifact->set_size_bytes(size);
    }
    return grpc::Status::OK;
  }
  grpc::Status DownloadArtifact(grpc::ServerContext*,
                                const flylab::v1::DownloadArtifactRequest* request,
                                grpc::ServerWriter<flylab::v1::ArtifactChunk>* writer) override {
    try {
      std::ifstream input{store_.artifact_path(request->run_id(), request->name()),
                          std::ios::binary};
      std::array<char, 64 * 1024> buffer{};
      while (input) {
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        if (input.gcount() <= 0) break;
        flylab::v1::ArtifactChunk chunk;
        chunk.set_data(buffer.data(), static_cast<std::size_t>(input.gcount()));
        if (!writer->Write(chunk)) break;
      }
      return grpc::Status::OK;
    } catch (const std::exception& error) {
      return {grpc::StatusCode::NOT_FOUND, error.what()};
    }
  }
  grpc::Status ListComputeDevices(grpc::ServerContext*,
                                  const flylab::v1::ListComputeDevicesRequest*,
                                  flylab::v1::ListComputeDevicesResponse* response) override {
    for (const auto& sample : gpu_monitor_.samples()) {
      auto* device = response->add_devices();
      device->set_id(sample.id);
      device->set_name(sample.name);
      device->set_kind("cuda");
      device->set_uuid(sample.uuid);
      device->set_memory_total_bytes(sample.memory_total_bytes);
      device->set_telemetry_available(true);
#ifdef FLYLAB_HAS_CUDA
      device->set_execution_available(true);
      device->set_execution_message("CUDA rate backend is available");
#else
      device->set_execution_available(false);
      device->set_execution_message("CUDA backend is not built; device is telemetry-only");
#endif
    }
    return grpc::Status::OK;
  }
  grpc::Status GetDeviceTelemetry(grpc::ServerContext*,
                                  const flylab::v1::DeviceTelemetryRequest* request,
                                  flylab::v1::DeviceTelemetry* response) override {
    const auto sample = gpu_monitor_.sample(request->device_id());
    if (!sample) return {grpc::StatusCode::NOT_FOUND, "GPU is unavailable or telemetry failed"};
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    response->set_device_id(sample->id);
    response->set_timestamp_ms(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
    response->set_available(true);
    response->set_utilization_percent(sample->utilization_percent);
    response->set_memory_used_bytes(sample->memory_used_bytes);
    response->set_memory_total_bytes(sample->memory_total_bytes);
    response->set_temperature_celsius(sample->temperature_celsius);
    response->set_power_watts(sample->power_watts);
    return grpc::Status::OK;
  }
  grpc::Status ExecutePythonScript(grpc::ServerContext* context,
                                   const flylab::v1::ExecutePythonScriptRequest* request,
                                   flylab::v1::ExecutePythonScriptResponse* response) override {
    return execute_python_script(*request, *response, [context] { return context->IsCancelled(); },
                                 {});
  }
  grpc::Status StreamPythonScript(
      grpc::ServerContext* context, const flylab::v1::ExecutePythonScriptRequest* request,
      grpc::ServerWriter<flylab::v1::PythonScriptEvent>* writer) override {
    flylab::v1::ExecutePythonScriptResponse response;
    const auto emit = [writer](const std::string& type, const std::string& text) {
      flylab::v1::PythonScriptEvent event;
      event.set_type(type);
      event.set_text(text);
      static_cast<void>(writer->Write(event));
    };
    const auto status = execute_python_script(
        *request, response, [context] { return context->IsCancelled(); }, emit);
    if (context->IsCancelled()) return {grpc::StatusCode::CANCELLED, "Python execution cancelled"};
    if (!status.ok()) return status;
    flylab::v1::PythonScriptEvent final_event;
    final_event.set_type("result");
    *final_event.mutable_result() = response;
    static_cast<void>(writer->Write(final_event));
    return grpc::Status::OK;
  }

 private:
  using PythonEventEmitter = std::function<void(const std::string& type, const std::string& text)>;

  grpc::Status execute_python_script(
      const flylab::v1::ExecutePythonScriptRequest& request,
      flylab::v1::ExecutePythonScriptResponse& response,
      const flylab::PythonRunner::CancellationCheck& cancellation_requested,
      const PythonEventEmitter& emit) {
    try {
      if (emit) emit("status", "validating");
      const auto base = flylab::parse_run_manifest(request.base_manifest_json());
      if (base.experiment_role != flylab::ExperimentRole::Standalone)
        return {grpc::StatusCode::INVALID_ARGUMENT,
                "Python base manifest must use standalone experiment role"};
      if (emit) emit("status", "executing");
      const auto execution = python_runner_.execute(
          request.source(),
          [emit](const std::string& text) {
            if (emit) emit("stdout", text);
          },
          cancellation_requested);
      response.set_status(execution.cancelled ? "cancelled"
                                              : (execution.completed ? "completed" : "rejected"));
      response.set_stdout_text(execution.stdout_text);
      response.set_stderr_text(execution.stderr_text);
      response.set_plan_json(execution.plan_json);
      if (execution.cancelled) return grpc::Status::OK;
      if (!execution.stderr_text.empty() && emit) emit("stderr", execution.stderr_text);
      if (!execution.completed) return grpc::Status::OK;

      const auto plan = nlohmann::json::parse(execution.plan_json);
      std::vector<flylab::RunManifest> manifests;
      manifests.reserve(plan.at("runs").size());
      for (const auto& run : plan.at("runs"))
        manifests.push_back(apply_python_parameters(base, run));
      for (const auto& [name, value] : plan.at("artifacts").items()) {
        static_cast<void>(value);
        if (name.empty() || name.size() > 64 ||
            !std::ranges::all_of(name, [](const unsigned char character) {
              return std::isalnum(character) != 0 || character == '.' || character == '_' ||
                     character == '-';
            }))
          throw std::invalid_argument{"Python plan contains an invalid artifact name"};
      }

      const auto audit =
          nlohmann::json{{"schema_version", 1}, {"runner", "bounded-python-v1"}, {"plan", plan}}
              .dump(2) +
          '\n';
      for (const auto& manifest : manifests) {
        if (cancellation_requested && cancellation_requested()) {
          response.set_status("cancelled");
          return grpc::Status::OK;
        }
        const auto id = store_.enqueue(flylab::run_manifest_to_json(manifest));
        store_.write_artifact(id, "python_script.py", request.source());
        store_.write_artifact(id, "python_plan.json", audit);
        store_.write_artifact(id, "python_stdout.txt", execution.stdout_text);
        store_.write_artifact(id, "python_stderr.txt", execution.stderr_text);
        for (const auto& [name, value] : plan.at("artifacts").items()) {
          const auto artifact_name = "python_" + name + ".json";
          store_.write_artifact(id, artifact_name, value.dump(2) + '\n');
        }
        response.add_run_ids(id);
        if (emit) emit("run_id", id);
      }
      if (emit) emit("status", "submitted");
      return grpc::Status::OK;
    } catch (const std::invalid_argument& error) {
      return {grpc::StatusCode::INVALID_ARGUMENT, error.what()};
    } catch (const nlohmann::json::exception& error) {
      return {grpc::StatusCode::INVALID_ARGUMENT, error.what()};
    } catch (const std::exception& error) {
      return {grpc::StatusCode::INTERNAL, error.what()};
    }
  }

  flylab::RunStore store_;
  flylab::server::GpuMonitor gpu_monitor_;
  flylab::PythonRunner python_runner_;
};
}  // namespace

int main(int argc, char** argv) {
  const std::string endpoint = argc > 1 ? argv[1] : "0.0.0.0:50051";
  const std::filesystem::path root = argc > 2 ? argv[2] : "runs";
#ifndef FLYLAB_PYTHON_HOST_PATH
#define FLYLAB_PYTHON_HOST_PATH "python_runner/host.py"
#endif
  const std::filesystem::path python_host = argc > 3 ? argv[3] : FLYLAB_PYTHON_HOST_PATH;
  ExperimentService service{root, python_host};
  grpc::ServerBuilder builder;
  builder.AddListeningPort(endpoint, grpc::InsecureServerCredentials());
  builder.RegisterService(&service);
  auto server = builder.BuildAndStart();
  if (!server) {
    std::cerr << "Failed to bind FlyLab server to " << endpoint << '\n';
    return 1;
  }
  std::cout << "FlyLab control-plane listening on " << endpoint << '\n';
  server->Wait();
}
