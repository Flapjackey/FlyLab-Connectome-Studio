#include "flylab/core/graph.hpp"

#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>

#include "flylab/core/csv.hpp"

namespace flylab {
namespace {
std::uint32_t parse_index(const std::string& value) {
  std::size_t parsed{};
  const auto number = std::stoull(value, &parsed);
  if (parsed != value.size() || number > std::numeric_limits<std::uint32_t>::max())
    throw std::invalid_argument{"invalid edge index"};
  return static_cast<std::uint32_t>(number);
}

double parse_weight(const std::string& value) {
  std::size_t parsed{};
  const auto weight = std::stod(value, &parsed);
  if (parsed != value.size() || !std::isfinite(weight))
    throw std::invalid_argument{"edge weight must be finite"};
  return weight;
}
}  // namespace

DirectedGraph::DirectedGraph(const std::size_t count) : neuron_count_(count) {}
void DirectedGraph::add_edge(const Edge edge) {
  if (edge.source >= neuron_count_ || edge.target >= neuron_count_)
    throw std::out_of_range{"edge index exceeds neuron count"};
  edges_.push_back(edge);
}
std::size_t DirectedGraph::neuron_count() const { return neuron_count_; }
const std::vector<Edge>& DirectedGraph::edges() const { return edges_; }
DirectedGraph load_edge_csv(const std::string& path, const std::size_t count) {
  std::ifstream input{path};
  if (!input) throw std::runtime_error{"cannot open edge CSV: " + path};
  DirectedGraph graph{count};
  for (std::string line; std::getline(input, line);) {
    if (line.empty() || line.starts_with('#')) continue;
    const auto row = parse_csv_row(line);
    if (row.size() != 3) throw std::invalid_argument{"invalid edge CSV row"};
    graph.add_edge({parse_index(row[0]), parse_index(row[1]), parse_weight(row[2])});
  }
  return graph;
}
}  // namespace flylab
