#include <chrono>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <thread>

#include "flylab/core/run_manifest.hpp"
#include "flylab/core/run_store.hpp"
#include "flylab/core/simulation_engine.hpp"
namespace {
void execute(flylab::RunStore& store, const std::string& id) {
  try {
    store.transition(id, flylab::RunState::Running, "run_started", "{\"worker\":\"process_v0\"}");
    store.heartbeat(id, "worker-process-v0");
    if (store.cancellation_requested(id)) {
      store.transition(id, flylab::RunState::Cancelled, "run_cancelled",
                       "{\"phase\":\"before_simulation\"}");
      return;
    }
    const auto input = flylab::parse_run_manifest(store.manifest(id));
    const auto engine = flylab::make_simulation_engine(input);
    const auto started_at = std::chrono::steady_clock::now();
    std::size_t last_progress_percent = 0;
    const auto result =
        engine->run(input, [&](const std::size_t completed, const std::size_t total) {
          store.heartbeat(id, "worker-process-v0");
          if (store.cancellation_requested(id)) throw flylab::SimulationCancelled{};
          const auto percent = total == 0 ? 100 : completed * 100 / total;
          if (percent >= last_progress_percent + 10 || completed == total) {
            last_progress_percent = percent;
            store.transition(
                id, flylab::RunState::Running, "simulation_progress",
                nlohmann::json{{"completed", completed}, {"total", total}, {"percent", percent}}
                    .dump());
          }
        });
    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - started_at)
                                .count();
    const nlohmann::json summary{{"backend", engine->backend_name()},
                                 {"prediction_error", result.prediction_error},
                                 {"self_evidence", result.self_evidence},
                                 {"internal_state", result.internal_state},
                                 {"steps", input.rate_steps},
                                 {"captured_steps", result.activity_trace.size()},
                                 {"trace_stride", input.rate_trace_stride},
                                 {"neurons", input.neuron_count},
                                 {"bundle_checksum", result.bundle_checksum},
                                 {"wall_time_ms", elapsed_ms},
                                 {"group_id", input.group_id},
                                 {"experiment_role", flylab::to_string(input.experiment_role)},
                                 {"preferred_compute_device", input.preferred_compute_device},
                                 {"execution",
                                  {{"preferred_compute_device", input.preferred_compute_device},
                                   {"actual_compute_device", result.compute_device_id},
                                   {"device_name", result.compute_device_name},
                                   {"device_uuid", result.compute_device_uuid},
                                   {"compute_major", result.compute_major},
                                   {"compute_minor", result.compute_minor},
                                   {"cuda_runtime_version", result.cuda_runtime_version},
                                   {"device_elapsed_ms", result.device_elapsed_ms}}},
                                 {"provenance",
                                  {{"structure", input.structure_provenance},
                                   {"pathways", input.pathways_provenance},
                                   {"weights", input.weights_provenance}}}};
    store.write_artifact(id, "summary.json", summary.dump(2) + '\n');
    std::ostringstream activity;
    activity << "step,neuron,value\n";
    for (std::size_t trace_index = 0; trace_index < result.activity_trace.size(); ++trace_index)
      for (std::size_t neuron = 0; neuron < result.activity_trace[trace_index].size(); ++neuron)
        activity << result.activity_steps.at(trace_index) << ',' << neuron << ','
                 << result.activity_trace[trace_index][neuron] << '\n';
    store.write_artifact(id, "activity.csv", activity.str());
    std::ostringstream mapping;
    mapping << "local_index,source_neuron_id\n";
    for (std::size_t index = 0; index < result.neurons.size(); ++index)
      mapping << index << ',' << result.neurons[index].source_neuron_id << '\n';
    store.write_artifact(id, "neuron_mapping.csv", mapping.str());
    nlohmann::json network{{"schema_version", 1},
                           {"dataset_id", input.dataset_id},
                           {"dataset_version", input.dataset_version},
                           {"bundle_checksum", result.bundle_checksum},
                           {"neurons", nlohmann::json::array()},
                           {"edges", nlohmann::json::array()}};
    if (!result.layout_kind.empty())
      network["layout"] = {{"kind", result.layout_kind},
                           {"coordinate_space", result.coordinate_space},
                           {"units", result.coordinate_units}};
    for (std::size_t index = 0; index < result.neurons.size(); ++index) {
      const auto& neuron = result.neurons[index];
      nlohmann::json value{{"local_index", index},
                           {"source_neuron_id", neuron.source_neuron_id},
                           {"cell_type", neuron.cell_type},
                           {"role", neuron.role}};
      if (neuron.has_position)
        value["position"] = {
            {"x", neuron.position_x}, {"y", neuron.position_y}, {"z", neuron.position_z}};
      network["neurons"].push_back(std::move(value));
    }
    for (const auto& edge : result.edges)
      network["edges"].push_back(
          {{"source", edge.source}, {"target", edge.target}, {"weight", edge.weight}});
    store.write_artifact(id, "network.json", network.dump(2) + '\n');
    store.heartbeat(id, "worker-process-v0");
    if (store.cancellation_requested(id)) {
      store.transition(id, flylab::RunState::Cancelled, "run_cancelled",
                       "{\"phase\":\"after_simulation\"}");
      return;
    }
    store.transition(id, flylab::RunState::Running, "simulation_finished", summary.dump());
    store.transition(id, flylab::RunState::Completed, "run_completed",
                     "{\"status\":\"completed\"}");
  } catch (const flylab::SimulationCancelled&) {
    try {
      store.transition(id, flylab::RunState::Cancelled, "run_cancelled",
                       nlohmann::json{{"phase", "simulation"}}.dump());
    } catch (...) {
    }
  } catch (const std::exception& error) {
    try {
      store.transition(id, flylab::RunState::Failed, "run_failed",
                       nlohmann::json{{"message", error.what()}}.dump());
    } catch (...) {
    }
  }
}
}  // namespace
int main(int argc, char** argv) {
  const bool watch = argc > 1 && std::string_view{argv[1]} == "--watch";
  const std::filesystem::path root = argc > 2 ? argv[2] : "runs";
  flylab::RunStore store{root};
  if (!watch) {
    if (argc < 2) {
      std::cerr << "Usage: flylab-worker <run_id> [run_root] | --watch [run_root]\n";
      return 2;
    }
    if (store.try_claim(argv[1])) execute(store, argv[1]);
    return 0;
  }
  std::cout << "FlyLab worker watching " << root << '\n';
  while (true) {
    for (const auto& id : store.queued_run_ids())
      if (store.try_claim(id)) execute(store, id);
    std::this_thread::sleep_for(std::chrono::milliseconds{250});
  }
}
