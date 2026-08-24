#include "flylab/core/subgraph_bundle.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <stdexcept>

#include "flylab/core/csv.hpp"

namespace flylab {
namespace {
std::string read_file(const std::filesystem::path& path) {
  std::ifstream input{path, std::ios::binary};
  if (!input) throw std::runtime_error{"cannot read bundle file: " + path.string()};
  return {std::istreambuf_iterator<char>{input}, {}};
}
std::string checksum(const std::vector<std::string>& contents) {
  std::uint64_t value = 14695981039346656037ULL;
  for (const auto& content : contents)
    for (const unsigned char byte : content) {
      value ^= byte;
      value *= 1099511628211ULL;
    }
  std::ostringstream output;
  output << std::hex << std::setfill('0') << std::setw(16) << value;
  return output.str();
}
std::vector<NeuronRecord> parse_neurons(const std::string& raw) {
  std::istringstream input{raw};
  std::string line;
  std::getline(input, line);
  if (parse_csv_row(line) !=
      std::vector<std::string>{"local_index", "source_neuron_id", "cell_type", "role"})
    throw std::invalid_argument{"invalid neurons.csv header"};
  std::vector<NeuronRecord> neurons;
  std::set<std::string> source_ids;
  while (std::getline(input, line)) {
    if (line.empty()) continue;
    const auto row = parse_csv_row(line);
    if (row.size() != 4) throw std::invalid_argument{"invalid neurons.csv row"};
    const auto local = std::stoull(row[0]);
    if (local != neurons.size() || row[1].empty() || !source_ids.insert(row[1]).second)
      throw std::invalid_argument{"non-contiguous index or duplicate source neuron ID"};
    neurons.push_back({local, row[1], row[2], row[3]});
  }
  return neurons;
}
double parse_coordinate(const std::string& value) {
  std::size_t parsed{};
  const auto coordinate = std::stod(value, &parsed);
  if (parsed != value.size() || !std::isfinite(coordinate))
    throw std::invalid_argument{"layout coordinate must be finite"};
  return coordinate;
}
std::vector<NeuronPosition> parse_layout(const std::string& raw, const std::size_t expected_count) {
  std::istringstream input{raw};
  std::string line;
  std::getline(input, line);
  if (parse_csv_row(line) != std::vector<std::string>{"local_index", "x", "y", "z"})
    throw std::invalid_argument{"invalid layout.csv header"};
  std::vector<NeuronPosition> positions;
  while (std::getline(input, line)) {
    if (line.empty()) continue;
    const auto row = parse_csv_row(line);
    if (row.size() != 4 || std::stoull(row[0]) != positions.size())
      throw std::invalid_argument{"invalid or non-contiguous layout.csv row"};
    positions.push_back(
        {parse_coordinate(row[1]), parse_coordinate(row[2]), parse_coordinate(row[3])});
  }
  if (positions.size() != expected_count)
    throw std::invalid_argument{"layout.csv count does not match manifest"};
  return positions;
}
}  // namespace
SubgraphBundle load_subgraph_bundle(const std::string& path, const std::string& expected_dataset_id,
                                    const std::string& expected_dataset_version,
                                    const std::size_t expected_neuron_count) {
  const std::filesystem::path root{path};
  const auto metadata_raw = read_file(root / "metadata.json");
  const auto neurons_raw = read_file(root / "neurons.csv");
  const auto edges_raw = read_file(root / "edges.csv");
  const auto metadata = nlohmann::json::parse(metadata_raw);
  if (metadata.at("bundle_schema_version").get<int>() != 1 ||
      metadata.at("dataset_id").get<std::string>() != expected_dataset_id ||
      metadata.at("dataset_version").get<std::string>() != expected_dataset_version ||
      metadata.at("neuron_count").get<std::size_t>() != expected_neuron_count)
    throw std::invalid_argument{"bundle metadata does not match manifest"};
  auto neurons = parse_neurons(neurons_raw);
  if (neurons.size() != expected_neuron_count)
    throw std::invalid_argument{"neurons.csv count does not match manifest"};
  auto graph = load_edge_csv((root / "edges.csv").string(), expected_neuron_count);
  if (graph.edges().size() != metadata.at("edge_count").get<std::size_t>())
    throw std::invalid_argument{"edges.csv count does not match metadata"};
  std::vector<NeuronPosition> positions;
  std::string layout_kind;
  std::string coordinate_space;
  std::string coordinate_units;
  std::vector<std::string> checksum_contents{metadata_raw, neurons_raw, edges_raw};
  if (metadata.contains("layout")) {
    const auto& layout = metadata.at("layout");
    if (layout.at("file").get<std::string>() != "layout.csv")
      throw std::invalid_argument{"bundle layout file must be layout.csv"};
    layout_kind = layout.at("kind").get<std::string>();
    coordinate_space = layout.at("coordinate_space").get<std::string>();
    coordinate_units = layout.at("units").get<std::string>();
    if (layout_kind.empty() || coordinate_space.empty() || coordinate_units.empty())
      throw std::invalid_argument{"bundle layout provenance is incomplete"};
    const auto layout_raw = read_file(root / "layout.csv");
    positions = parse_layout(layout_raw, expected_neuron_count);
    checksum_contents.push_back(layout_raw);
  } else if (std::filesystem::exists(root / "layout.csv")) {
    throw std::invalid_argument{"layout.csv requires metadata.layout provenance"};
  }
  return {std::move(graph),           std::move(neurons),          std::move(positions),
          std::move(layout_kind),     std::move(coordinate_space), std::move(coordinate_units),
          checksum(checksum_contents)};
}
}  // namespace flylab
