#include "flylab/core/rate_network.hpp"

#include <cassert>
int main() {
  flylab::DirectedGraph graph{2};
  graph.add_edge({0, 1, 1.0});
  const auto result =
      flylab::RateNetwork{graph, {.leak = 1.0, .gain = 1.0, .steps = 2}}.run({1.0, 0.0});
  assert(result.size() == 2);
  assert(result[0] == 1.0);
  assert(result[1] == 1.0);

  const auto trace =
      flylab::RateNetwork{graph, {.leak = 1.0, .gain = 1.0, .steps = 5, .trace_stride = 2}}
          .run_trace({1.0, 0.0});
  assert(trace.size() == 3);
}
