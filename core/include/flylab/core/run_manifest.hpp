#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#include "flylab/core/experiment.hpp"
namespace flylab {
enum class ExperimentRole { Standalone, Control, Perturbation };

struct RunManifest {
  std::uint32_t schema_version{};
  std::string name, dataset_id, dataset_version, model_kind, backend_kind;
  std::uint64_t seed{};
  PerturbationOrigin origin{PerturbationOrigin::SelfGenerated};
  double expected_joint_angle{}, observed_joint_angle{};
  std::string bundle_path;
  std::size_t neuron_count{}, input_neuron{}, output_neuron{};
  double rate_leak{0.2}, rate_gain{1.0};
  std::size_t rate_steps{50};
  std::size_t rate_trace_stride{1};
  std::string group_id;
  ExperimentRole experiment_role{ExperimentRole::Standalone};
  std::string preferred_compute_device;
  std::string structure_provenance{"known"};
  std::string pathways_provenance{"inferred"};
  std::string weights_provenance{"assumed"};
};
[[nodiscard]] std::string to_string(ExperimentRole role);
[[nodiscard]] RunManifest parse_run_manifest(const std::string& json);
[[nodiscard]] std::string run_manifest_to_json(const RunManifest& manifest);
}  // namespace flylab
