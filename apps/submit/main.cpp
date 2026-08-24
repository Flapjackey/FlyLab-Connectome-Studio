#include <grpcpp/grpcpp.h>

#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>

#include "flylab.grpc.pb.h"

int main(int argc, char** argv) {
  if (argc >= 4 && std::string_view{argv[1]} == "--python") {
    const std::string endpoint = argc > 4 ? argv[4] : "localhost:50051";
    std::ifstream script_input{argv[2]};
    std::ifstream manifest_input{argv[3]};
    if (!script_input || !manifest_input) {
      std::cerr << "Cannot read Python script or base manifest\n";
      return 2;
    }
    flylab::v1::ExecutePythonScriptRequest request;
    request.set_source({std::istreambuf_iterator<char>{script_input}, {}});
    request.set_base_manifest_json({std::istreambuf_iterator<char>{manifest_input}, {}});
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds{10});
    flylab::v1::ExecutePythonScriptResponse response;
    auto reader = client->StreamPythonScript(&context, request);
    flylab::v1::PythonScriptEvent event;
    bool result_received = false;
    while (reader->Read(&event)) {
      if (event.type() == "stdout")
        std::cout << event.text() << std::flush;
      else if (event.type() == "stderr")
        std::cerr << event.text() << '\n';
      else if (event.type() == "result" && event.has_result()) {
        response = event.result();
        result_received = true;
      }
    }
    const auto status = reader->Finish();
    if (!status.ok()) {
      std::cerr << "Python execution failed: " << status.error_message() << '\n';
      return 1;
    }
    if (!result_received) {
      std::cerr << "Python stream ended without a result\n";
      return 1;
    }
    std::cout << "status=" << response.status() << " run_count=" << response.run_ids_size() << '\n';
    for (const auto& id : response.run_ids()) std::cout << "run_id=" << id << '\n';
    return response.status() == "completed" ? 0 : 1;
  }
  if (argc >= 4 && std::string_view{argv[1]} == "--pair") {
    const std::string endpoint = argc > 4 ? argv[4] : "localhost:50051";
    std::ifstream control_input{argv[2]};
    std::ifstream perturbation_input{argv[3]};
    if (!control_input || !perturbation_input) {
      std::cerr << "Cannot read one or both pair manifests\n";
      return 2;
    }
    flylab::v1::SubmitExperimentPairRequest request;
    request.set_control_manifest_json({std::istreambuf_iterator<char>{control_input}, {}});
    request.set_perturbation_manifest_json(
        {std::istreambuf_iterator<char>{perturbation_input}, {}});
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    flylab::v1::SubmitExperimentPairResponse response;
    const auto status = client->SubmitExperimentPair(&context, request, &response);
    if (!status.ok()) {
      std::cerr << "Pair submit failed: " << status.error_message() << '\n';
      return 1;
    }
    std::cout << "group_id=" << response.group_id()
              << " control_run_id=" << response.control_run_id()
              << " perturbation_run_id=" << response.perturbation_run_id() << '\n';
    return 0;
  }
  if (argc >= 2 && std::string_view{argv[1]} == "--devices") {
    const std::string endpoint = argc > 2 ? argv[2] : "localhost:50051";
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    flylab::v1::ListComputeDevicesRequest request;
    flylab::v1::ListComputeDevicesResponse response;
    const auto status = client->ListComputeDevices(&context, request, &response);
    if (!status.ok()) {
      std::cerr << "Device list failed: " << status.error_message() << '\n';
      return 1;
    }
    for (const auto& device : response.devices())
      std::cout << device.id() << ' ' << device.name()
                << " memory_bytes=" << device.memory_total_bytes()
                << " telemetry=" << device.telemetry_available()
                << " execution=" << device.execution_available()
                << " message=" << device.execution_message() << '\n';
    return 0;
  }
  if (argc >= 3 && std::string_view{argv[1]} == "--telemetry") {
    const std::string endpoint = argc > 3 ? argv[3] : "localhost:50051";
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    flylab::v1::DeviceTelemetryRequest request;
    flylab::v1::DeviceTelemetry response;
    request.set_device_id(argv[2]);
    const auto status = client->GetDeviceTelemetry(&context, request, &response);
    if (!status.ok()) {
      std::cerr << "Telemetry failed: " << status.error_message() << '\n';
      return 1;
    }
    std::cout << "device=" << response.device_id()
              << " utilization_percent=" << response.utilization_percent()
              << " memory_used_bytes=" << response.memory_used_bytes()
              << " memory_total_bytes=" << response.memory_total_bytes()
              << " temperature_celsius=" << response.temperature_celsius()
              << " power_watts=" << response.power_watts() << '\n';
    return 0;
  }
  if (argc >= 2 && std::string_view{argv[1]} == "--handshake") {
    const std::string endpoint = argc > 2 ? argv[2] : "localhost:50051";
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds{2});
    flylab::v1::HandshakeRequest request;
    flylab::v1::HandshakeResponse response;
    request.set_api_version(1);
    request.set_client_name("flylab-submit");
    request.set_client_version("0.1.0");
    const auto status = client->Handshake(&context, request, &response);
    if (!status.ok()) {
      std::cerr << "Handshake failed: " << status.error_message() << '\n';
      return 1;
    }
    std::cout << "status=" << response.status() << " api=" << response.api_version()
              << " server=" << response.server_version();
    for (const auto& capability : response.capabilities())
      std::cout << " capability=" << capability;
    std::cout << '\n';
    return 0;
  }
  if (argc >= 3 && std::string_view{argv[1]} == "--artifacts") {
    const std::string endpoint = argc > 3 ? argv[3] : "localhost:50051";
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    flylab::v1::ListArtifactsRequest request;
    flylab::v1::ListArtifactsResponse response;
    request.set_run_id(argv[2]);
    const auto status = client->ListArtifacts(&context, request, &response);
    if (!status.ok()) {
      std::cerr << "Artifacts failed: " << status.error_message() << '\n';
      return 1;
    }
    for (const auto& artifact : response.artifacts())
      std::cout << artifact.name() << ' ' << artifact.size_bytes() << '\n';
    return 0;
  }
  if (argc >= 5 && std::string_view{argv[1]} == "--download") {
    const std::string endpoint = argc > 5 ? argv[5] : "localhost:50051";
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    flylab::v1::DownloadArtifactRequest request;
    request.set_run_id(argv[2]);
    request.set_name(argv[3]);
    auto reader = client->DownloadArtifact(&context, request);
    std::ofstream output{argv[4], std::ios::binary};
    if (!output) {
      std::cerr << "Cannot write output file\n";
      return 2;
    }
    flylab::v1::ArtifactChunk chunk;
    while (reader->Read(&chunk))
      output.write(chunk.data().data(), static_cast<std::streamsize>(chunk.data().size()));
    const auto status = reader->Finish();
    if (!status.ok()) {
      std::cerr << "Download failed: " << status.error_message() << '\n';
      return 1;
    }
    return 0;
  }
  if (argc >= 2 && std::string_view{argv[1]} == "--list") {
    const std::string endpoint = argc > 2 ? argv[2] : "localhost:50051";
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    flylab::v1::ListRunsRequest request;
    flylab::v1::ListRunsResponse response;
    const auto status = client->ListRuns(&context, request, &response);
    if (!status.ok()) {
      std::cerr << "List failed: " << status.error_message() << '\n';
      return 1;
    }
    for (const auto& run : response.runs())
      std::cout << run.run_id() << ' ' << run.status() << '\n';
    return 0;
  }
  if (argc >= 3 && std::string_view{argv[1]} == "--status") {
    const std::string endpoint = argc > 3 ? argv[3] : "localhost:50051";
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    flylab::v1::GetRunRequest request;
    flylab::v1::Run response;
    request.set_run_id(argv[2]);
    const auto status = client->GetRun(&context, request, &response);
    if (!status.ok()) {
      std::cerr << "Status failed: " << status.error_message() << '\n';
      return 1;
    }
    std::cout << "run_id=" << response.run_id() << " status=" << response.status() << '\n';
    return 0;
  }
  if (argc >= 3 && std::string_view{argv[1]} == "--cancel") {
    const std::string endpoint = argc > 3 ? argv[3] : "localhost:50051";
    auto client = flylab::v1::ExperimentService::NewStub(
        grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
    grpc::ClientContext context;
    flylab::v1::CancelRunRequest request;
    flylab::v1::Run response;
    request.set_run_id(argv[2]);
    const auto status = client->CancelRun(&context, request, &response);
    if (!status.ok()) {
      std::cerr << "Cancel failed: " << status.error_message() << '\n';
      return 1;
    }
    std::cout << "run_id=" << response.run_id() << " status=" << response.status() << '\n';
    return 0;
  }
  if (argc < 2) {
    std::cerr << "Usage: flylab-submit <manifest.json> [host:port] | --handshake [host:port] "
                 "| --python <script.py> <base-manifest.json> [host:port] "
                 "| --pair <control.json> <perturbation.json> [host:port] "
                 "| --devices [host:port] | --telemetry <device_id> [host:port] "
                 "| --cancel <run_id> [host:port] "
                 "| --status <run_id> [host:port] | --list [host:port] | --artifacts <run_id> "
                 "[host:port] | --download <run_id> <name> <output> [host:port]\n";
    return 2;
  }
  const std::string endpoint = argc > 2 ? argv[2] : "localhost:50051";
  std::ifstream input{argv[1]};
  if (!input) {
    std::cerr << "Cannot read manifest: " << argv[1] << '\n';
    return 2;
  }

  flylab::v1::SubmitExperimentRequest request;
  request.set_manifest_json({std::istreambuf_iterator<char>{input}, {}});
  auto channel = grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials());
  auto client = flylab::v1::ExperimentService::NewStub(channel);
  grpc::ClientContext submit_context;
  flylab::v1::SubmitExperimentResponse submitted;
  const auto status = client->SubmitExperiment(&submit_context, request, &submitted);
  if (!status.ok()) {
    std::cerr << "Submit failed: " << status.error_message() << '\n';
    return 1;
  }
  std::cout << "run_id=" << submitted.run_id() << '\n';

  grpc::ClientContext events_context;
  flylab::v1::StreamRunEventsRequest events_request;
  events_request.set_run_id(submitted.run_id());
  auto reader = client->StreamRunEvents(&events_context, events_request);
  flylab::v1::RunEvent event;
  while (reader->Read(&event)) {
    std::cout << event.timestamp_ms() << ' ' << event.type() << ' ' << event.payload_json() << '\n';
  }
  const auto events_status = reader->Finish();
  return events_status.ok() ? 0 : 1;
}
