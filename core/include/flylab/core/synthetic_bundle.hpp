#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace flylab {

struct SyntheticBundleConfig {
  std::filesystem::path output_directory;
  std::size_t neuron_count{};
  std::size_t fan_out{};
  std::size_t seed{42};
};

struct SyntheticBundleResult {
  std::string dataset_version;
  std::size_t neuron_count{};
  std::size_t edge_count{};
};

[[nodiscard]] SyntheticBundleResult generate_synthetic_bundle(const SyntheticBundleConfig& config);

}  // namespace flylab
