#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>

namespace flylab {

struct RunEvent {
  std::int64_t timestamp_ms{};
  std::string type;
  nlohmann::json payload = nlohmann::json::object();
};

std::string serialize_run_event(const RunEvent& event);
RunEvent parse_run_event(const std::string& json);

}  // namespace flylab
