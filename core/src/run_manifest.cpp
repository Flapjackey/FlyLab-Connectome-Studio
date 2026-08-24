#include "flylab/core/run_manifest.hpp"

#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
namespace flylab {
namespace {
using json = nlohmann::json;
PerturbationOrigin origin(const std::string& value) {
  if (value == "self_generated") return PerturbationOrigin::SelfGenerated;
  if (value == "external") return PerturbationOrigin::External;
  throw std::invalid_argument{"scenario.origin must be self_generated or external"};
}
ExperimentRole role(const std::string& value) {
  if (value == "standalone") return ExperimentRole::Standalone;
  if (value == "control") return ExperimentRole::Control;
  if (value == "perturbation") return ExperimentRole::Perturbation;
  throw std::invalid_argument{"experiment.role must be standalone, control or perturbation"};
}
void validate_provenance(const std::string& value, const std::string& field) {
  if (value != "known" && value != "inferred" && value != "assumed")
    throw std::invalid_argument{field + " must be known, inferred or assumed"};
}
}  // namespace
std::string to_string(const ExperimentRole value) {
  switch (value) {
    case ExperimentRole::Standalone:
      return "standalone";
    case ExperimentRole::Control:
      return "control";
    case ExperimentRole::Perturbation:
      return "perturbation";
  }
  throw std::invalid_argument{"unknown experiment role"};
}
RunManifest parse_run_manifest(const std::string& raw) {
  try {
    const auto root = json::parse(raw);
    if (!root.is_object()) throw std::invalid_argument{"manifest root must be an object"};
    const auto schema = root.at("schema_version").get<std::uint32_t>();
    if (schema != 1) throw std::invalid_argument{"unsupported schema_version"};
    const auto& d = root.at("dataset");
    const auto& m = root.at("model");
    const auto& s = root.at("scenario");
    const auto& network = root.at("network");
    RunManifest result{.schema_version = schema,
                       .name = root.at("name").get<std::string>(),
                       .dataset_id = d.at("id").get<std::string>(),
                       .dataset_version = d.at("version").get<std::string>(),
                       .model_kind = m.at("kind").get<std::string>(),
                       .backend_kind = m.at("backend").get<std::string>(),
                       .seed = root.at("seed").get<std::uint64_t>(),
                       .origin = origin(s.at("origin").get<std::string>()),
                       .expected_joint_angle = s.at("expected_joint_angle").get<double>(),
                       .observed_joint_angle = s.at("observed_joint_angle").get<double>(),
                       .bundle_path = network.at("bundle_path").get<std::string>(),
                       .neuron_count = network.at("neuron_count").get<std::size_t>(),
                       .input_neuron = network.at("input_neuron").get<std::size_t>(),
                       .output_neuron = network.at("output_neuron").get<std::size_t>(),
                       .rate_leak = m.at("leak").get<double>(),
                       .rate_gain = m.at("gain").get<double>(),
                       .rate_steps = m.at("steps").get<std::size_t>(),
                       .rate_trace_stride = m.value("trace_stride", std::size_t{1}),
                       .group_id = {},
                       .experiment_role = ExperimentRole::Standalone,
                       .preferred_compute_device = {},
                       .structure_provenance = "known",
                       .pathways_provenance = "inferred",
                       .weights_provenance = "assumed"};
    if (const auto experiment = root.find("experiment"); experiment != root.end()) {
      result.group_id = experiment->value("group_id", "");
      result.experiment_role = role(experiment->value("role", "standalone"));
      if (const auto provenance = experiment->find("provenance"); provenance != experiment->end()) {
        result.structure_provenance = provenance->value("structure", "known");
        result.pathways_provenance = provenance->value("pathways", "inferred");
        result.weights_provenance = provenance->value("weights", "assumed");
      }
    }
    if (const auto execution = root.find("execution"); execution != root.end())
      result.preferred_compute_device = execution->value("preferred_compute_device", "");
    if (result.bundle_path.empty() || result.neuron_count == 0 || result.rate_steps == 0 ||
        result.rate_trace_stride == 0 || result.input_neuron >= result.neuron_count ||
        result.output_neuron >= result.neuron_count)
      throw std::invalid_argument{"invalid network configuration"};
    if (!std::isfinite(result.rate_leak) || result.rate_leak <= 0.0 || result.rate_leak > 1.0 ||
        !std::isfinite(result.rate_gain))
      throw std::invalid_argument{"invalid rate model configuration"};
    if (result.experiment_role != ExperimentRole::Standalone && result.group_id.empty())
      throw std::invalid_argument{"paired experiment requires a group_id"};
    validate_provenance(result.structure_provenance, "provenance.structure");
    validate_provenance(result.pathways_provenance, "provenance.pathways");
    validate_provenance(result.weights_provenance, "provenance.weights");
    return result;
  } catch (const nlohmann::json::exception& error) {
    throw std::invalid_argument{"invalid manifest: " + std::string{error.what()}};
  }
}
std::string run_manifest_to_json(const RunManifest& x) {
  const json root{{"schema_version", x.schema_version},
                  {"name", x.name},
                  {"seed", x.seed},
                  {"dataset", {{"id", x.dataset_id}, {"version", x.dataset_version}}},
                  {"model",
                   {{"kind", x.model_kind},
                    {"backend", x.backend_kind},
                    {"leak", x.rate_leak},
                    {"gain", x.rate_gain},
                    {"steps", x.rate_steps},
                    {"trace_stride", x.rate_trace_stride}}},
                  {"network",
                   {{"bundle_path", x.bundle_path},
                    {"neuron_count", x.neuron_count},
                    {"input_neuron", x.input_neuron},
                    {"output_neuron", x.output_neuron}}},
                  {"scenario",
                   {{"origin", to_string(x.origin)},
                    {"expected_joint_angle", x.expected_joint_angle},
                    {"observed_joint_angle", x.observed_joint_angle}}},
                  {"experiment",
                   {{"group_id", x.group_id},
                    {"role", to_string(x.experiment_role)},
                    {"provenance",
                     {{"structure", x.structure_provenance},
                      {"pathways", x.pathways_provenance},
                      {"weights", x.weights_provenance}}}}},
                  {"execution", {{"preferred_compute_device", x.preferred_compute_device}}}};
  return root.dump(2) + '\n';
}
}  // namespace flylab
