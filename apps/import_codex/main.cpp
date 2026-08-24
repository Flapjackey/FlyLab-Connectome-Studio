#include <iostream>
#include <string>
#include <string_view>

#include "flylab/core/codex_importer.hpp"

int main(int argc, char** argv) {
  if (argc != 7 && argc != 9) {
    std::cerr << "Usage: flylab-import-codex <neurons.csv> <connections.csv> <selected_ids.txt> "
                 "<output_dir> <dataset_id> <dataset_version> "
                 "[--minimum-synapses <count>]\n";
    return 2;
  }
  try {
    double minimum_synapses = 1.0;
    if (argc == 9) {
      if (std::string_view{argv[7]} != "--minimum-synapses") {
        std::cerr << "Unknown option: " << argv[7] << '\n';
        return 2;
      }
      minimum_synapses = std::stod(argv[8]);
    }
    const auto result = flylab::import_codex_subgraph(
        {argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], minimum_synapses});
    std::cout << "neurons=" << result.neuron_count << " edges=" << result.edge_count
              << " neuron_rows_scanned=" << result.neuron_rows_scanned
              << " connection_rows_scanned=" << result.connection_rows_scanned
              << " selected_connection_rows=" << result.selected_connection_rows
              << " filtered_connection_rows=" << result.filtered_connection_rows << '\n';
  } catch (const std::exception& error) {
    std::cerr << "Import failed: " << error.what() << '\n';
    return 1;
  }
}
