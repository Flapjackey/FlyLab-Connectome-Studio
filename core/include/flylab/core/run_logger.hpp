#pragma once

#include <filesystem>
#include <string>

namespace flylab {

class RunLogger {
 public:
  explicit RunLogger(std::filesystem::path run_directory);

  void write_manifest(const std::string& json) const;
  void event(const std::string& type, const std::string& payload_json) const;

 private:
  std::filesystem::path run_directory_;
};

}  // namespace flylab
