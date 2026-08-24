#pragma once
#include <functional>
#include <memory>
#include <stdexcept>

#include "flylab/core/run_manifest.hpp"
#include "flylab/core/simulation_result.hpp"
namespace flylab {
class SimulationCancelled final : public std::runtime_error {
 public:
  SimulationCancelled() : std::runtime_error{"simulation cancelled"} {}
};
using SimulationProgressCallback = std::function<void(std::size_t completed, std::size_t total)>;
class SimulationEngine {
 public:
  virtual ~SimulationEngine() = default;
  [[nodiscard]] virtual SimulationResult run(
      const RunManifest& manifest, const SimulationProgressCallback& progress = {}) const = 0;
  [[nodiscard]] virtual const char* backend_name() const = 0;
};
[[nodiscard]] std::unique_ptr<SimulationEngine> make_simulation_engine(const RunManifest& manifest);
}  // namespace flylab
