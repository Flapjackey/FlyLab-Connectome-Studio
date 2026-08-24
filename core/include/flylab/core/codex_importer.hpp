#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace flylab {
struct CodexImportConfig {
  std::filesystem::path neurons_csv;
  std::filesystem::path connections_csv;
  std::filesystem::path selected_ids;
  std::filesystem::path output_directory;
  std::string dataset_id;
  std::string dataset_version;
  double minimum_synapse_count{1.0};
};
struct CodexImportResult {
  std::size_t neuron_count{}, edge_count{};
  std::size_t neuron_rows_scanned{}, connection_rows_scanned{};
  std::size_t selected_connection_rows{}, filtered_connection_rows{};
};
[[nodiscard]] CodexImportResult import_codex_subgraph(const CodexImportConfig& config);
}  // namespace flylab
