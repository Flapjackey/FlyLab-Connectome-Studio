#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace flylab::desktop {

struct ModelProfile {
  std::string id;
  std::string display_name;
  std::string description;
  std::string experiment_name;
  std::string dataset_id;
  std::string dataset_version;
  std::string bundle_path;
  std::size_t neuron_count{};
  std::size_t input_neuron{};
  std::size_t output_neuron{};
  double leak{};
  double gain{};
  std::size_t steps{};
  std::size_t trace_stride{};
  std::string structure_provenance;
  std::string pathways_provenance;
  std::string weights_provenance;
};

[[nodiscard]] std::vector<ModelProfile> load_model_profiles(
    const std::filesystem::path& catalog_path);

}  // namespace flylab::desktop
