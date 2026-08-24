#include "flylab/core/codex_importer.hpp"

#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <map>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "flylab/core/csv.hpp"

namespace flylab {
namespace {
std::size_t column(const std::vector<std::string>& header, const std::vector<std::string>& aliases,
                   const bool required = true) {
  for (const auto& alias : aliases)
    for (std::size_t i = 0; i < header.size(); ++i)
      if (header[i] == alias) return i;
  if (required) throw std::invalid_argument{"required CSV column is missing"};
  return header.size();
}
std::vector<std::string> selected_ids(const std::filesystem::path& path) {
  std::ifstream input{path};
  if (!input) throw std::runtime_error{"cannot read selected neuron IDs"};
  std::vector<std::string> ids;
  std::string id;
  while (std::getline(input, id)) {
    if (!id.empty() && id.back() == '\r') id.pop_back();
    if (ids.empty() && id.starts_with("\xEF\xBB\xBF")) id.erase(0, 3);
    if (!id.empty()) ids.push_back(id);
  }
  if (ids.empty()) throw std::invalid_argument{"selected neuron ID list is empty"};
  return ids;
}
double coordinate(const std::string& value) {
  std::size_t parsed{};
  const auto result = std::stod(value, &parsed);
  if (parsed != value.size() || !std::isfinite(result))
    throw std::invalid_argument{"neuron coordinate must be finite"};
  return result;
}
}  // namespace
CodexImportResult import_codex_subgraph(const CodexImportConfig& config) {
  if (!std::isfinite(config.minimum_synapse_count) || config.minimum_synapse_count <= 0.0)
    throw std::invalid_argument{"minimum synapse count must be finite and positive"};
  const auto ids = selected_ids(config.selected_ids);
  std::unordered_map<std::string, std::size_t> local_index;
  for (std::size_t i = 0; i < ids.size(); ++i)
    if (!local_index.emplace(ids[i], i).second)
      throw std::invalid_argument{"duplicate selected neuron ID"};

  std::ifstream neurons_input{config.neurons_csv};
  if (!neurons_input) throw std::runtime_error{"cannot read Codex neurons CSV"};
  std::string line;
  std::getline(neurons_input, line);
  const auto neuron_header = parse_csv_row(line);
  const auto root_column = column(neuron_header, {"root_id", "id"});
  const auto type_column =
      column(neuron_header, {"resolved_type", "cell_type", "primary_type"}, false);
  const auto role_column = column(neuron_header, {"flow", "super_class", "class"}, false);
  const auto x_column = column(neuron_header, {"x", "x_nm", "soma_x", "pt_x"}, false);
  const auto y_column = column(neuron_header, {"y", "y_nm", "soma_y", "pt_y"}, false);
  const auto z_column = column(neuron_header, {"z", "z_nm", "soma_z", "pt_z"}, false);
  const auto has_coordinates = x_column < neuron_header.size() && y_column < neuron_header.size() &&
                               z_column < neuron_header.size();
  std::vector<std::string> types(ids.size()), roles(ids.size());
  std::vector<std::array<double, 3>> positions(ids.size());
  std::vector<bool> position_found(ids.size());
  std::vector<bool> found(ids.size());
  std::size_t neuron_rows_scanned{};
  while (std::getline(neurons_input, line)) {
    ++neuron_rows_scanned;
    const auto row = parse_csv_row(line);
    if (root_column >= row.size()) continue;
    const auto match = local_index.find(row[root_column]);
    if (match == local_index.end()) continue;
    const auto i = match->second;
    found[i] = true;
    if (type_column < row.size()) types[i] = row[type_column];
    if (role_column < row.size()) roles[i] = row[role_column];
    if (has_coordinates) {
      if (x_column >= row.size() || y_column >= row.size() || z_column >= row.size())
        throw std::invalid_argument{"selected neuron has incomplete coordinates"};
      positions[i] = {coordinate(row[x_column]), coordinate(row[y_column]),
                      coordinate(row[z_column])};
      position_found[i] = true;
    }
  }
  for (std::size_t i = 0; i < found.size(); ++i)
    if (!found[i])
      throw std::invalid_argument{"selected neuron missing from neurons CSV: " + ids[i]};
  if (has_coordinates)
    for (std::size_t i = 0; i < position_found.size(); ++i)
      if (!position_found[i])
        throw std::invalid_argument{"selected neuron is missing coordinates: " + ids[i]};

  std::ifstream connection_input{config.connections_csv};
  if (!connection_input) throw std::runtime_error{"cannot read Codex connections CSV"};
  std::getline(connection_input, line);
  const auto connection_header = parse_csv_row(line);
  const auto pre_column =
      column(connection_header, {"pre_root_id", "pre_pt_root_id", "source_root_id"});
  const auto post_column =
      column(connection_header, {"post_root_id", "post_pt_root_id", "target_root_id"});
  const auto weight_column = column(connection_header, {"syn_count", "synapse_count", "weight"});
  std::map<std::pair<std::size_t, std::size_t>, double> edges;
  std::size_t connection_rows_scanned{};
  std::size_t selected_connection_rows{};
  std::size_t filtered_connection_rows{};
  while (std::getline(connection_input, line)) {
    ++connection_rows_scanned;
    const auto row = parse_csv_row(line);
    if (pre_column >= row.size() || post_column >= row.size() || weight_column >= row.size())
      continue;
    const auto pre = local_index.find(row[pre_column]);
    const auto post = local_index.find(row[post_column]);
    if (pre == local_index.end() || post == local_index.end()) continue;
    ++selected_connection_rows;
    const auto weight = std::stod(row[weight_column]);
    if (!std::isfinite(weight) || weight < 0.0)
      throw std::invalid_argument{"connection weight must be finite and non-negative"};
    if (weight >= config.minimum_synapse_count)
      edges[{pre->second, post->second}] += weight;
    else
      ++filtered_connection_rows;
  }

  std::filesystem::create_directories(config.output_directory);
  std::ofstream neurons_output{config.output_directory / "neurons.csv"};
  neurons_output << "local_index,source_neuron_id,cell_type,role\n";
  for (std::size_t i = 0; i < ids.size(); ++i)
    neurons_output << i << ',' << escape_csv_field(ids[i]) << ',' << escape_csv_field(types[i])
                   << ',' << escape_csv_field(roles[i]) << '\n';
  std::ofstream edges_output{config.output_directory / "edges.csv"};
  edges_output << "# source,target,weight\n";
  for (const auto& [key, weight] : edges)
    edges_output << key.first << ',' << key.second << ',' << weight << '\n';
  nlohmann::json metadata{{"bundle_schema_version", 1},
                          {"dataset_id", config.dataset_id},
                          {"dataset_version", config.dataset_version},
                          {"neuron_count", ids.size()},
                          {"edge_count", edges.size()},
                          {"provenance",
                           {{"source", "FlyWire Codex static CSV export"},
                            {"neurons_file", config.neurons_csv.filename().string()},
                            {"connections_file", config.connections_csv.filename().string()},
                            {"minimum_synapse_count", config.minimum_synapse_count}}}};
  if (has_coordinates) {
    std::ofstream layout_output{config.output_directory / "layout.csv"};
    if (!layout_output) throw std::runtime_error{"cannot create layout.csv"};
    layout_output << "local_index,x,y,z\n" << std::setprecision(17);
    for (std::size_t i = 0; i < positions.size(); ++i)
      layout_output << i << ',' << positions[i][0] << ',' << positions[i][1] << ','
                    << positions[i][2] << '\n';
    const auto nanometers = neuron_header[x_column].ends_with("_nm") &&
                            neuron_header[y_column].ends_with("_nm") &&
                            neuron_header[z_column].ends_with("_nm");
    metadata["layout"] = {
        {"file", "layout.csv"},
        {"kind", "source_coordinates"},
        {"coordinate_space", "source_export"},
        {"units", nanometers ? "nanometer" : "source_units"},
        {"source_columns",
         {neuron_header[x_column], neuron_header[y_column], neuron_header[z_column]}}};
  }
  std::ofstream metadata_output{config.output_directory / "metadata.json"};
  metadata_output << metadata.dump(2) << '\n';
  return {ids.size(),
          edges.size(),
          neuron_rows_scanned,
          connection_rows_scanned,
          selected_connection_rows,
          filtered_connection_rows};
}
}  // namespace flylab
