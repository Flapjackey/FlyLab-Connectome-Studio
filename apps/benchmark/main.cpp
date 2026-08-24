#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <numeric>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "flylab/core/run_manifest.hpp"
#include "flylab/core/simulation_engine.hpp"

namespace {
double mean(const std::vector<double>& values) {
  return std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
}

double median(std::vector<double> values) {
  std::sort(values.begin(), values.end());
  const auto middle = values.size() / 2;
  return values.size() % 2 == 0 ? (values[middle - 1] + values[middle]) / 2.0 : values[middle];
}

std::size_t positive_count(const char* value, const char* option) {
  std::size_t position{};
  const auto parsed = std::stoull(value, &position);
  if (position != std::string_view{value}.size())
    throw std::invalid_argument{std::string{option} + " must be an integer"};
  if (parsed == 0) throw std::invalid_argument{std::string{option} + " must be positive"};
  return parsed;
}

void apply_bundle_override(flylab::RunManifest& manifest, const std::string& bundle_path) {
  const auto metadata_path = std::filesystem::path{bundle_path} / "metadata.json";
  std::ifstream input{metadata_path};
  if (!input) throw std::runtime_error{"cannot read override bundle metadata"};
  const auto metadata = nlohmann::json::parse(input);
  manifest.bundle_path = bundle_path;
  manifest.dataset_id = metadata.at("dataset_id").get<std::string>();
  manifest.dataset_version = metadata.at("dataset_version").get<std::string>();
  manifest.neuron_count = metadata.at("neuron_count").get<std::size_t>();
  if (manifest.neuron_count < 2) throw std::invalid_argument{"benchmark bundle is too small"};
  manifest.input_neuron = 0;
  manifest.output_neuron = manifest.neuron_count - 1;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "Usage: flylab-benchmark <manifest.json> [--backend cpu|cuda] "
                 "[--device cuda:N] [--bundle path] [--trace-stride N] "
                 "[--repeats N] [--warmup N]\n";
    return 2;
  }
  try {
    std::ifstream manifest_input{argv[1]};
    if (!manifest_input) throw std::runtime_error{"cannot read benchmark manifest"};
    const std::string raw{std::istreambuf_iterator<char>{manifest_input}, {}};
    auto manifest = flylab::parse_run_manifest(raw);
    std::size_t repeats = 5;
    std::size_t warmup = 1;
    std::string bundle_override;
    for (int index = 2; index < argc; index += 2) {
      if (index + 1 >= argc) throw std::invalid_argument{"benchmark option requires a value"};
      const std::string_view option{argv[index]};
      if (option == "--backend")
        manifest.backend_kind = argv[index + 1];
      else if (option == "--device")
        manifest.preferred_compute_device = argv[index + 1];
      else if (option == "--bundle")
        bundle_override = argv[index + 1];
      else if (option == "--trace-stride")
        manifest.rate_trace_stride = positive_count(argv[index + 1], "--trace-stride");
      else if (option == "--repeats")
        repeats = positive_count(argv[index + 1], "--repeats");
      else if (option == "--warmup")
        warmup = positive_count(argv[index + 1], "--warmup");
      else
        throw std::invalid_argument{"unknown benchmark option: " + std::string{option}};
    }
    if (!bundle_override.empty()) apply_bundle_override(manifest, bundle_override);
    if (manifest.backend_kind == "cpu") manifest.preferred_compute_device.clear();

    const auto engine = flylab::make_simulation_engine(manifest);
    for (std::size_t run = 0; run < warmup; ++run) static_cast<void>(engine->run(manifest));

    std::vector<double> wall_times;
    std::vector<double> device_times;
    wall_times.reserve(repeats);
    device_times.reserve(repeats);
    double reference_output{};
    flylab::SimulationResult last_result;
    for (std::size_t run = 0; run < repeats; ++run) {
      const auto started = std::chrono::steady_clock::now();
      auto result = engine->run(manifest);
      const auto wall_ms =
          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
              .count();
      if (run == 0)
        reference_output = result.self_evidence;
      else if (std::abs(result.self_evidence - reference_output) >
               1e-9 * std::max({1.0, std::abs(result.self_evidence), std::abs(reference_output)}))
        throw std::runtime_error{"benchmark output changed between repetitions"};
      wall_times.push_back(wall_ms);
      if (result.device_elapsed_ms > 0.0) device_times.push_back(result.device_elapsed_ms);
      last_result = std::move(result);
    }

    nlohmann::json timing{{"scope", "cached engine run after warmup"},
                          {"minimum_ms", *std::min_element(wall_times.begin(), wall_times.end())},
                          {"median_ms", median(wall_times)},
                          {"mean_ms", mean(wall_times)}};
    if (!device_times.empty()) timing["cuda_elapsed_mean_ms"] = mean(device_times);
    const nlohmann::json output{{"status", "completed"},
                                {"backend", manifest.backend_kind},
                                {"repeats", repeats},
                                {"warmup", warmup},
                                {"neurons", manifest.neuron_count},
                                {"edges", last_result.edges.size()},
                                {"steps", manifest.rate_steps},
                                {"trace_stride", manifest.rate_trace_stride},
                                {"captured_steps", last_result.activity_trace.size()},
                                {"self_evidence", reference_output},
                                {"bundle_checksum", last_result.bundle_checksum},
                                {"device",
                                 {{"id", last_result.compute_device_id},
                                  {"name", last_result.compute_device_name},
                                  {"uuid", last_result.compute_device_uuid},
                                  {"compute_major", last_result.compute_major},
                                  {"compute_minor", last_result.compute_minor}}},
                                {"timing", std::move(timing)}};
    std::cout << output.dump(2) << '\n';
  } catch (const std::exception& error) {
    std::cerr << "Benchmark failed: " << error.what() << '\n';
    return 1;
  }
}
