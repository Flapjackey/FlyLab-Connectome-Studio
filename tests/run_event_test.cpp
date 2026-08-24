#include "flylab/core/run_event.hpp"

#include <cassert>
#include <nlohmann/json.hpp>
#include <string>

int main() {
  const flylab::RunEvent original{123456, "diagnostic",
                                  nlohmann::json{{"message", "quoted \"value\""}, {"count", 7}}};
  const auto parsed = flylab::parse_run_event(flylab::serialize_run_event(original));
  assert(parsed.timestamp_ms == original.timestamp_ms);
  assert(parsed.type == original.type);
  assert(parsed.payload == original.payload);
}
