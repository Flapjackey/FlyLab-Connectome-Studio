#include "flylab/core/simulation_engine.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "flylab/core/run_manifest.hpp"

int main() {
  std::ifstream input{"experiments/self_vs_external.json"};
  assert(input);
  const std::string raw{std::istreambuf_iterator<char>{input}, {}};
  const auto manifest = flylab::parse_run_manifest(raw);
  const auto reparsed = flylab::parse_run_manifest(flylab::run_manifest_to_json(manifest));
  assert(reparsed.neuron_count == 5);
  assert(reparsed.group_id == "example-self-vs-external-v0");
  assert(reparsed.experiment_role == flylab::ExperimentRole::Control);
  assert(reparsed.structure_provenance == "known");
  const auto result = flylab::make_simulation_engine(reparsed)->run(reparsed);
  assert(result.activity_trace.size() == reparsed.rate_steps);
  assert(result.activity_steps.size() == result.activity_trace.size());
  assert(result.activity_steps.front() == 0);
  assert(result.activity_steps.back() == reparsed.rate_steps - 1);
  assert(result.activity_trace.back().size() == reparsed.neuron_count);
  assert(result.neurons.size() == reparsed.neuron_count);
  assert(result.layout_kind == "synthetic_layout");
  assert(result.coordinate_space == "flylab_demo");
  assert(result.coordinate_units == "arbitrary");
  assert(result.neurons.front().has_position);
  assert(result.neurons.front().position_x == -1.0);
  assert(!result.edges.empty());
  assert(result.self_evidence > 0.0);

  const auto cache_fixture =
      std::filesystem::temp_directory_path() / "flylab-simulation-engine-cache-test";
  std::filesystem::remove_all(cache_fixture);
  std::filesystem::copy("data/examples/minimal_leg_bundle", cache_fixture,
                        std::filesystem::copy_options::recursive);
  auto cached_manifest = reparsed;
  cached_manifest.bundle_path = cache_fixture.string();
  const auto first_cached = flylab::make_simulation_engine(cached_manifest)->run(cached_manifest);
  std::filesystem::remove(cache_fixture / "edges.csv");
  const auto second_cached = flylab::make_simulation_engine(cached_manifest)->run(cached_manifest);
  assert(first_cached.bundle_checksum == second_cached.bundle_checksum);
  assert(first_cached.self_evidence == second_cached.self_evidence);
  std::filesystem::remove_all(cache_fixture);
}
