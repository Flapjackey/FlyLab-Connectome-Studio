#include <iostream>
#include <string>
#include <string_view>

#include "flylab/core/synthetic_bundle.hpp"

namespace {
std::size_t parse_count(const char* value, const char* name) {
  std::size_t position{};
  const auto result = std::stoull(value, &position);
  if (position != std::string_view{value}.size())
    throw std::invalid_argument{std::string{name} + " must be an integer"};
  return result;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 4 && argc != 6) {
    std::cerr << "Usage: flylab-generate-synthetic-bundle <output_dir> <neurons> <fan_out> "
                 "[--seed N]\n";
    return 2;
  }
  try {
    std::size_t seed = 42;
    if (argc == 6) {
      if (std::string_view{argv[4]} != "--seed") {
        std::cerr << "Unknown option: " << argv[4] << '\n';
        return 2;
      }
      seed = parse_count(argv[5], "seed");
    }
    const auto result = flylab::generate_synthetic_bundle(
        {argv[1], parse_count(argv[2], "neurons"), parse_count(argv[3], "fan_out"), seed});
    std::cout << "dataset=synthetic-scale version=" << result.dataset_version
              << " neurons=" << result.neuron_count << " edges=" << result.edge_count << '\n';
  } catch (const std::exception& error) {
    std::cerr << "Synthetic bundle generation failed: " << error.what() << '\n';
    return 1;
  }
}
