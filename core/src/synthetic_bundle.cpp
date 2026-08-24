#include "flylab/core/synthetic_bundle.hpp"

#include <cstdint>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace flylab {
namespace {
void require_new_bundle_directory(const std::filesystem::path& directory) {
  for (const auto* name : {"metadata.json", "neurons.csv", "edges.csv"})
    if (std::filesystem::exists(directory / name))
      throw std::invalid_argument{"output directory already contains a bundle"};
}

double deterministic_weight(const std::size_t source, const std::size_t offset,
                            const std::size_t seed) {
  const auto bucket = (source * 1315423911ULL + offset * 2654435761ULL + seed) % 900ULL;
  return 0.1 + static_cast<double>(bucket) / 1000.0;
}
}  // namespace

SyntheticBundleResult generate_synthetic_bundle(const SyntheticBundleConfig& config) {
  if (config.neuron_count < 2) throw std::invalid_argument{"neuron count must be at least 2"};
  if (config.fan_out == 0 || config.fan_out >= config.neuron_count)
    throw std::invalid_argument{"fan-out must be between 1 and neuron_count - 1"};
  if (config.neuron_count > std::numeric_limits<std::uint32_t>::max())
    throw std::invalid_argument{"neuron count exceeds graph index capacity"};
  if (config.neuron_count > std::numeric_limits<std::size_t>::max() / config.fan_out)
    throw std::overflow_error{"synthetic edge count overflow"};

  require_new_bundle_directory(config.output_directory);
  std::filesystem::create_directories(config.output_directory);
  const auto edge_count = config.neuron_count * config.fan_out;
  const auto version = "n" + std::to_string(config.neuron_count) + "-f" +
                       std::to_string(config.fan_out) + "-s" + std::to_string(config.seed);

  std::ofstream neurons{config.output_directory / "neurons.csv"};
  if (!neurons) throw std::runtime_error{"cannot create synthetic neurons.csv"};
  neurons << "local_index,source_neuron_id,cell_type,role\n";
  for (std::size_t index = 0; index < config.neuron_count; ++index)
    neurons << index << ",SCALE-" << index << ",synthetic_scale,benchmark\n";

  std::ofstream edges{config.output_directory / "edges.csv"};
  if (!edges) throw std::runtime_error{"cannot create synthetic edges.csv"};
  edges << "# source,target,weight\n";
  for (std::size_t source = 0; source < config.neuron_count; ++source)
    for (std::size_t offset = 0; offset < config.fan_out; ++offset) {
      const auto target = (source + offset + 1) % config.neuron_count;
      edges << source << ',' << target << ',' << deterministic_weight(source, offset, config.seed)
            << '\n';
    }

  const nlohmann::json metadata{{"bundle_schema_version", 1},
                                {"dataset_id", "synthetic-scale"},
                                {"dataset_version", version},
                                {"neuron_count", config.neuron_count},
                                {"edge_count", edge_count},
                                {"provenance",
                                 {{"source", "FlyLab deterministic scalability fixture"},
                                  {"scientific_data", false},
                                  {"generator", "flylab-generate-synthetic-bundle"},
                                  {"fan_out", config.fan_out},
                                  {"seed", config.seed}}}};
  std::ofstream metadata_output{config.output_directory / "metadata.json"};
  if (!metadata_output) throw std::runtime_error{"cannot create synthetic metadata.json"};
  metadata_output << metadata.dump(2) << '\n';
  return {version, config.neuron_count, edge_count};
}

}  // namespace flylab
