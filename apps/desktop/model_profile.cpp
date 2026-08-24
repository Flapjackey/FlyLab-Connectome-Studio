#include "model_profile.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace flylab::desktop {
namespace {
ModelProfile parse_profile(const nlohmann::json& value) {
  const auto& dataset = value.at("dataset");
  const auto& network = value.at("network");
  const auto& model = value.at("model");
  const auto& provenance = value.at("provenance");
  ModelProfile result{.id = value.at("id").get<std::string>(),
                      .display_name = value.at("display_name").get<std::string>(),
                      .description = value.value("description", ""),
                      .experiment_name = value.at("experiment_name").get<std::string>(),
                      .dataset_id = dataset.at("id").get<std::string>(),
                      .dataset_version = dataset.at("version").get<std::string>(),
                      .bundle_path = network.at("bundle_path").get<std::string>(),
                      .neuron_count = network.at("neuron_count").get<std::size_t>(),
                      .input_neuron = network.at("input_neuron").get<std::size_t>(),
                      .output_neuron = network.at("output_neuron").get<std::size_t>(),
                      .leak = model.at("leak").get<double>(),
                      .gain = model.at("gain").get<double>(),
                      .steps = model.at("steps").get<std::size_t>(),
                      .trace_stride = model.at("trace_stride").get<std::size_t>(),
                      .structure_provenance = provenance.at("structure").get<std::string>(),
                      .pathways_provenance = provenance.at("pathways").get<std::string>(),
                      .weights_provenance = provenance.at("weights").get<std::string>()};
  if (result.id.empty() || result.display_name.empty() || result.experiment_name.empty() ||
      result.dataset_id.empty() || result.dataset_version.empty() || result.bundle_path.empty() ||
      result.neuron_count == 0 || result.input_neuron >= result.neuron_count ||
      result.output_neuron >= result.neuron_count || result.leak <= 0.0 || result.leak > 1.0 ||
      result.gain < 0.0 || result.steps == 0 || result.trace_stride == 0 ||
      result.trace_stride > result.steps)
    throw std::invalid_argument{"invalid model profile: " + result.id};
  return result;
}
}  // namespace

std::vector<ModelProfile> load_model_profiles(const std::filesystem::path& catalog_path) {
  std::ifstream input{catalog_path};
  if (!input)
    throw std::runtime_error{"cannot open model profile catalog: " + catalog_path.string()};
  const auto document = nlohmann::json::parse(input);
  if (document.at("schema_version").get<int>() != 1 || !document.at("profiles").is_array())
    throw std::invalid_argument{"unsupported model profile catalog"};
  std::vector<ModelProfile> result;
  for (const auto& value : document.at("profiles")) result.push_back(parse_profile(value));
  if (result.empty()) throw std::invalid_argument{"model profile catalog is empty"};
  return result;
}

}  // namespace flylab::desktop
