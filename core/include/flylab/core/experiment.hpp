#pragma once

#include <string>

namespace flylab {

enum class PerturbationOrigin { SelfGenerated, External };

[[nodiscard]] std::string make_experiment_id();
[[nodiscard]] std::string to_string(PerturbationOrigin origin);

}  // namespace flylab
