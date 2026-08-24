#include "model_profile.hpp"

#include <cassert>

#ifndef FLYLAB_TEST_MODEL_CATALOG
#error FLYLAB_TEST_MODEL_CATALOG must be defined
#endif

int main() {
  const auto profiles = flylab::desktop::load_model_profiles(FLYLAB_TEST_MODEL_CATALOG);
  assert(profiles.size() == 2);
  assert(profiles.front().id == "synthetic-minimal-v0");
  const auto& banc = profiles.back();
  assert(banc.id == "banc-v888-dnp32-h1-n2000-v2");
  assert(banc.dataset_id == "banc");
  assert(banc.dataset_version == "v888");
  assert(banc.neuron_count == 173);
  assert(banc.input_neuron == 0);
  assert(banc.output_neuron == 152);
  assert(banc.trace_stride == 5);
}
