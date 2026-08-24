#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace flylab {

struct BancBundleResult {
  std::size_t neuron_count{};
  std::size_t edge_count{};
  std::string checksum;
};

// Finalizes a staging export produced by banc_tools/export_bundle.py. The
// function validates its summary, writes canonical metadata, loads the bundle
// through the normal strict loader, then atomically renames it to output.
[[nodiscard]] BancBundleResult finalize_banc_bundle(const std::filesystem::path& staging_directory,
                                                    const std::filesystem::path& output_directory);

}  // namespace flylab
