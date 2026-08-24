#pragma once

#include <filesystem>
#include <string>

namespace flylab::desktop {

// Independent from DesktopLogger so diagnostics still work while Qt or the
// normal event logger is failing.
void install_crash_diagnostics(const std::filesystem::path& session_directory);
void uninstall_crash_diagnostics();
void set_crash_checkpoint(const std::string& checkpoint);

}  // namespace flylab::desktop
