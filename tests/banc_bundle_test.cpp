#include "flylab/core/banc_bundle.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "flylab/core/subgraph_bundle.hpp"

namespace {

void write(const std::filesystem::path& path, const std::string& contents) {
  std::ofstream output{path};
  assert(output);
  output << contents;
}

struct TemporaryRoot {
  std::filesystem::path path;
  ~TemporaryRoot() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};

}  // namespace

int main() {
  const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
  TemporaryRoot temporary{std::filesystem::temp_directory_path() /
                          ("flylab-banc-bundle-test-" + std::to_string(suffix))};
  const auto staging = temporary.path / "staging";
  const auto output = temporary.path / "bundle";
  std::filesystem::create_directories(staging);
  write(staging / "neurons.csv",
        "local_index,source_neuron_id,cell_type,role\n"
        "0,100,sensory,sensory\n"
        "1,200,descending,descending\n"
        "2,300,motor,motor\n");
  write(staging / "edges.csv", "# source,target,weight\n0,1,0.4\n1,2,0.8\n");
  write(staging / "layout.csv", "local_index,x,y,z\n0,10,20,30\n1,20,30,40\n2,30,40,50\n");
  const auto source = [](const std::string& name) {
    return nlohmann::json{{"name", name}, {"size_bytes", 100}, {"sha256", std::string(64, 'a')}};
  };
  const nlohmann::json summary{
      {"schema_version", 1},
      {"dataset_id", "banc"},
      {"dataset_version", "v888"},
      {"neuron_count", 3},
      {"edge_count", 2},
      {"source_files",
       {{"metadata", source("meta.feather")},
        {"edgelist", source("edges.feather")},
        {"neurotransmitters", source("nt.csv")}}},
      {"selection", {{"seed_ids", {"100"}}, {"hops", 1}}},
      {"weights", {{"kind", "post_input_fraction"}, {"signed", false}}},
      {"coordinates", {{"source_columns", {"root_position_nm"}}, {"fallback_count", 0}}},
      {"neurotransmitter_counts", {{"acetylcholine", 2}, {"gaba", 1}}}};
  write(staging / "export_summary.json", summary.dump(2) + '\n');

  const auto result = flylab::finalize_banc_bundle(staging, output);
  assert(result.neuron_count == 3);
  assert(result.edge_count == 2);
  assert(!result.checksum.empty());
  assert(!std::filesystem::exists(staging));
  const auto bundle = flylab::load_subgraph_bundle(output.string(), "banc", "v888", 3);
  assert(bundle.graph.edges().size() == 2);
  assert(bundle.positions.size() == 3);
  std::ifstream metadata_input{output / "metadata.json"};
  const auto metadata = nlohmann::json::parse(metadata_input);
  assert(metadata.at("scientific_data").get<bool>());
  assert(metadata.at("provenance").at("weights").at("signed").get<bool>() == false);
  assert(metadata.at("layout").at("coordinate_space") == "banc_v888_nm");
}
