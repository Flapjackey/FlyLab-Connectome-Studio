#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "flylab/core/banc_bundle.hpp"

#ifndef FLYLAB_BANC_EXPORT_SCRIPT
#error FLYLAB_BANC_EXPORT_SCRIPT must be defined
#endif
#ifndef FLYLAB_BANC_DEFAULT_PYTHON
#define FLYLAB_BANC_DEFAULT_PYTHON "python3"
#endif

namespace {

struct Options {
  std::filesystem::path raw_directory;
  std::filesystem::path seed_ids;
  std::filesystem::path output_directory;
  std::string python{FLYLAB_BANC_DEFAULT_PYTHON};
  std::string hops{"1"};
  std::string max_neurons{"5000"};
  std::string max_edges{"250000"};
  std::string minimum_synapses{"5"};
};

void usage() {
  std::cerr << "Usage: flylab-import-banc <raw_dir> <seed_ids.txt> <output_dir>\n"
               "       [--hops N] [--max-neurons N] [--max-edges N]\n"
               "       [--minimum-synapses N] [--python PATH]\n";
}

Options parse_options(const int argc, char** argv) {
  if (argc < 4) {
    usage();
    throw std::invalid_argument{"missing BANC import arguments"};
  }
  Options result{argv[1], argv[2], argv[3]};
  for (int index = 4; index < argc; index += 2) {
    if (index + 1 >= argc) throw std::invalid_argument{"BANC import option needs a value"};
    const std::string_view option{argv[index]};
    const std::string value{argv[index + 1]};
    if (option == "--hops")
      result.hops = value;
    else if (option == "--max-neurons")
      result.max_neurons = value;
    else if (option == "--max-edges")
      result.max_edges = value;
    else if (option == "--minimum-synapses")
      result.minimum_synapses = value;
    else if (option == "--python")
      result.python = value;
    else
      throw std::invalid_argument{"unknown BANC import option: " + std::string{option}};
  }
  return result;
}

int run_adapter(const Options& options, const std::filesystem::path& staging) {
  std::vector<std::string> arguments{
      options.python,
      FLYLAB_BANC_EXPORT_SCRIPT,
      options.raw_directory.string(),
      options.seed_ids.string(),
      staging.string(),
      "--hops",
      options.hops,
      "--max-neurons",
      options.max_neurons,
      "--max-edges",
      options.max_edges,
      "--minimum-synapses",
      options.minimum_synapses,
  };
  std::vector<char*> raw_arguments;
  raw_arguments.reserve(arguments.size() + 1);
  for (auto& argument : arguments) raw_arguments.push_back(argument.data());
  raw_arguments.push_back(nullptr);

  const auto process = fork();
  if (process < 0) throw std::runtime_error{"cannot fork BANC adapter"};
  if (process == 0) {
    if (options.python.find('/') == std::string::npos)
      execvp(raw_arguments.front(), raw_arguments.data());
    else
      execv(raw_arguments.front(), raw_arguments.data());
    _exit(127);
  }
  int status{};
  while (waitpid(process, &status, 0) < 0) {
    if (errno != EINTR) throw std::runtime_error{"cannot wait for BANC adapter"};
  }
  if (!WIFEXITED(status)) throw std::runtime_error{"BANC adapter terminated abnormally"};
  return WEXITSTATUS(status);
}

}  // namespace

int main(int argc, char** argv) {
  std::filesystem::path staging;
  try {
    const auto options = parse_options(argc, argv);
    if (!std::filesystem::is_directory(options.raw_directory))
      throw std::invalid_argument{"BANC raw directory does not exist"};
    if (!std::filesystem::is_regular_file(options.seed_ids))
      throw std::invalid_argument{"BANC seed ID file does not exist"};
    if (std::filesystem::exists(options.output_directory))
      throw std::invalid_argument{"BANC output directory already exists"};
    auto parent = options.output_directory.parent_path();
    if (parent.empty()) parent = std::filesystem::current_path();
    std::filesystem::create_directories(parent);
    staging = parent / (".flylab-banc-" + options.output_directory.filename().string() + "-" +
                        std::to_string(getpid()) + ".staging");
    if (std::filesystem::exists(staging))
      throw std::invalid_argument{"BANC staging directory already exists"};
    std::filesystem::create_directory(staging);

    const auto adapter_status = run_adapter(options, staging);
    if (adapter_status != 0)
      throw std::runtime_error{"BANC Feather adapter failed with exit code " +
                               std::to_string(adapter_status)};
    const auto result = flylab::finalize_banc_bundle(staging, options.output_directory);
    staging.clear();
    std::cout << "dataset=banc version=v888 neurons=" << result.neuron_count
              << " edges=" << result.edge_count << " checksum=" << result.checksum << '\n';
    return 0;
  } catch (const std::exception& error) {
    if (!staging.empty()) {
      const auto filename = staging.filename().string();
      if (filename.starts_with(".flylab-banc-") && filename.ends_with(".staging")) {
        std::error_code ignored;
        std::filesystem::remove_all(staging, ignored);
      }
    }
    std::cerr << "BANC import failed: " << error.what() << '\n';
    return 1;
  }
}
