#include "flylab/core/codex_importer.hpp"

#include <cassert>
#include <filesystem>

#include "flylab/core/subgraph_bundle.hpp"

int main() {
  const auto output = std::filesystem::temp_directory_path() / "flylab-codex-importer-test";
  std::filesystem::remove_all(output);
  const auto result = flylab::import_codex_subgraph(
      {"tests/fixtures/codex_neurons.csv", "tests/fixtures/codex_connections.csv",
       "tests/fixtures/selected_ids.txt", output, "banc", "v888", 1.0});
  assert(result.neuron_count == 3);
  assert(result.edge_count == 2);
  assert(result.neuron_rows_scanned == 4);
  assert(result.connection_rows_scanned == 4);
  assert(result.selected_connection_rows == 2);
  assert(result.filtered_connection_rows == 0);
  const auto bundle = flylab::load_subgraph_bundle(output.string(), "banc", "v888", 3);
  assert(bundle.graph.edges().size() == 2);
  assert(bundle.neurons[2].source_neuron_id == "103");
  assert(bundle.positions.size() == 3);
  assert(bundle.positions[0].x == 10.0);
  assert(bundle.positions[2].y == 40.0);
  assert(bundle.layout_kind == "source_coordinates");
  assert(bundle.coordinate_space == "source_export");
  assert(bundle.coordinate_units == "nanometer");
  std::filesystem::remove_all(output);
}
