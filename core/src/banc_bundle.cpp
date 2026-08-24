#include "flylab/core/banc_bundle.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "flylab/core/subgraph_bundle.hpp"

namespace flylab {
namespace {

nlohmann::json read_json(const std::filesystem::path& path) {
  std::ifstream input{path};
  if (!input) throw std::runtime_error{"cannot read BANC export summary: " + path.string()};
  return nlohmann::json::parse(input);
}

void require_file(const std::filesystem::path& root, const std::string& name) {
  const auto path = root / name;
  if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) == 0)
    throw std::invalid_argument{"BANC staging file is missing or empty: " + name};
}

void validate_source(const nlohmann::json& source, const std::string& key) {
  const auto& file = source.at(key);
  if (file.at("name").get<std::string>().empty() ||
      file.at("size_bytes").get<std::uintmax_t>() == 0)
    throw std::invalid_argument{"invalid BANC source file description: " + key};
  const auto digest = file.at("sha256").get<std::string>();
  if (digest.size() != 64 || digest.find_first_not_of("0123456789abcdef") != std::string::npos)
    throw std::invalid_argument{"invalid BANC source SHA-256: " + key};
}

}  // namespace

BancBundleResult finalize_banc_bundle(const std::filesystem::path& staging_directory,
                                      const std::filesystem::path& output_directory) {
  if (!std::filesystem::is_directory(staging_directory))
    throw std::invalid_argument{"BANC staging directory does not exist"};
  if (std::filesystem::exists(output_directory))
    throw std::invalid_argument{"BANC output directory already exists"};
  require_file(staging_directory, "neurons.csv");
  require_file(staging_directory, "edges.csv");
  require_file(staging_directory, "layout.csv");

  const auto summary = read_json(staging_directory / "export_summary.json");
  if (summary.at("schema_version").get<int>() != 1 ||
      summary.at("dataset_id").get<std::string>() != "banc" ||
      summary.at("dataset_version").get<std::string>() != "v888")
    throw std::invalid_argument{"unsupported BANC export summary"};
  const auto neuron_count = summary.at("neuron_count").get<std::size_t>();
  const auto edge_count = summary.at("edge_count").get<std::size_t>();
  if (neuron_count == 0 || edge_count == 0)
    throw std::invalid_argument{"BANC export must contain neurons and edges"};
  const auto& source_files = summary.at("source_files");
  validate_source(source_files, "metadata");
  validate_source(source_files, "edgelist");
  validate_source(source_files, "neurotransmitters");

  const nlohmann::json metadata{
      {"bundle_schema_version", 1},
      {"dataset_id", "banc"},
      {"dataset_version", "v888"},
      {"neuron_count", neuron_count},
      {"edge_count", edge_count},
      {"scientific_data", true},
      {"layout",
       {{"file", "layout.csv"},
        {"kind", "source_coordinates"},
        {"coordinate_space", "banc_v888_nm"},
        {"units", "nanometer"},
        {"source_columns", summary.at("coordinates").at("source_columns")},
        {"fallback_count", summary.at("coordinates").at("fallback_count")}}},
      {"provenance",
       {{"source", "BANC v888 public compiled snapshot"},
        {"source_files", source_files},
        {"selection", summary.at("selection")},
        {"weights", summary.at("weights")},
        {"neurotransmitter_counts", summary.at("neurotransmitter_counts")},
        {"adapter", "banc_tools/export_bundle.py"},
        {"finalizer", "flylab-import-banc"}}}};
  {
    std::ofstream output{staging_directory / "metadata.json"};
    if (!output) throw std::runtime_error{"cannot write BANC bundle metadata"};
    output << metadata.dump(2) << '\n';
  }

  const auto bundle =
      load_subgraph_bundle(staging_directory.string(), "banc", "v888", neuron_count);
  if (bundle.graph.edges().size() != edge_count || bundle.positions.size() != neuron_count)
    throw std::invalid_argument{"final BANC bundle validation failed"};
  if (!output_directory.parent_path().empty())
    std::filesystem::create_directories(output_directory.parent_path());
  std::filesystem::rename(staging_directory, output_directory);
  return {neuron_count, edge_count, bundle.checksum};
}

}  // namespace flylab
