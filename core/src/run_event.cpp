#include "flylab/core/run_event.hpp"

#include <stdexcept>

namespace flylab {

std::string serialize_run_event(const RunEvent& event) {
  if (event.type.empty()) throw std::invalid_argument{"event type must not be empty"};
  return nlohmann::json{
      {"timestamp_ms", event.timestamp_ms}, {"type", event.type}, {"payload", event.payload}}
      .dump();
}

RunEvent parse_run_event(const std::string& json) {
  try {
    const auto value = nlohmann::json::parse(json);
    RunEvent result;
    result.timestamp_ms = value.at("timestamp_ms").get<std::int64_t>();
    result.type = value.at("type").get<std::string>();
    result.payload = value.at("payload");
    if (result.type.empty()) throw std::invalid_argument{"event type must not be empty"};
    return result;
  } catch (const nlohmann::json::exception& error) {
    throw std::invalid_argument{std::string{"invalid run event: "} + error.what()};
  }
}

}  // namespace flylab
