#include "flylab/core/experiment.hpp"

#include <chrono>
#include <random>
#include <sstream>

namespace flylab {
std::string make_experiment_id() {
  const auto now = std::chrono::system_clock::now().time_since_epoch().count();
  std::mt19937_64 generator{static_cast<std::mt19937_64::result_type>(now)};
  std::ostringstream stream;
  stream << "run-" << std::hex << now << '-' << generator();
  return stream.str();
}

std::string to_string(const PerturbationOrigin origin) {
  return origin == PerturbationOrigin::SelfGenerated ? "self_generated" : "external";
}

}  // namespace flylab
