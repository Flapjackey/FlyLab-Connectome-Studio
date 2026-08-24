#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace flylab {
struct Edge {
  std::uint32_t source{}, target{};
  double weight{};
};
class DirectedGraph {
 public:
  explicit DirectedGraph(std::size_t neuron_count = 0);
  void add_edge(Edge edge);
  [[nodiscard]] std::size_t neuron_count() const;
  [[nodiscard]] const std::vector<Edge>& edges() const;

 private:
  std::size_t neuron_count_{};
  std::vector<Edge> edges_;
};
[[nodiscard]] DirectedGraph load_edge_csv(const std::string& path, std::size_t neuron_count);
}  // namespace flylab
