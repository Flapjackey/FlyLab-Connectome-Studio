#include "crash_diagnostics.hpp"

#include <QMessageLogContext>
#include <QString>
#include <QtGlobal>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string_view>
#include <thread>

#ifdef _WIN32
// DbgHelp requires Windows SDK base types to be declared first.
// clang-format off
#include <Windows.h>
#include <DbgHelp.h>
// clang-format on
#endif

namespace flylab::desktop {
namespace {

std::mutex diagnostics_mutex;
std::filesystem::path diagnostics_directory;
QtMessageHandler previous_qt_handler{};
std::terminate_handler previous_terminate_handler{};
bool installed{};

#ifdef _WIN32
LPTOP_LEVEL_EXCEPTION_FILTER previous_exception_filter{};
#endif

std::int64_t timestamp_ms() {
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

const char* message_type_name(const QtMsgType type) {
  switch (type) {
    case QtDebugMsg:
      return "debug";
    case QtInfoMsg:
      return "info";
    case QtWarningMsg:
      return "warning";
    case QtCriticalMsg:
      return "critical";
    case QtFatalMsg:
      return "fatal";
  }
  return "unknown";
}

void append_line(const std::filesystem::path& filename, const std::string_view line) noexcept {
  try {
    std::ofstream output{diagnostics_directory / filename, std::ios::app};
    if (output) output << line << '\n';
  } catch (...) {
    // Crash diagnostics must never cause a second failure.
  }
}

#ifdef _WIN32
std::string windows_stack_trace() noexcept {
  std::ostringstream output;
  std::array<void*, 64> frames{};
  const auto frame_count =
      CaptureStackBackTrace(0, static_cast<DWORD>(frames.size()), frames.data(), nullptr);
  auto* process = GetCurrentProcess();
  std::array<std::byte, sizeof(SYMBOL_INFO) + MAX_SYM_NAME> symbol_storage{};
  auto* symbol = reinterpret_cast<SYMBOL_INFO*>(symbol_storage.data());
  symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
  symbol->MaxNameLen = MAX_SYM_NAME;
  IMAGEHLP_LINE64 source_line{};
  source_line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
  for (USHORT index = 0; index < frame_count; ++index) {
    const auto address = reinterpret_cast<DWORD64>(frames[index]);
    DWORD64 displacement{};
    DWORD line_displacement{};
    output << "\n  #" << index << " 0x" << std::hex << address << std::dec;
    if (SymFromAddr(process, address, &displacement, symbol))
      output << ' ' << symbol->Name << "+0x" << std::hex << displacement << std::dec;
    if (SymGetLineFromAddr64(process, address, &line_displacement, &source_line))
      output << " (" << source_line.FileName << ':' << source_line.LineNumber << ')';
  }
  return output.str();
}

void write_minidump(EXCEPTION_POINTERS* exception) noexcept {
  try {
    const auto path = diagnostics_directory / ("crash-" + std::to_string(timestamp_ms()) + ".dmp");
    const auto file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    MINIDUMP_EXCEPTION_INFORMATION information{};
    information.ThreadId = GetCurrentThreadId();
    information.ExceptionPointers = exception;
    information.ClientPointers = FALSE;
    MiniDumpWriteDump(
        GetCurrentProcess(), GetCurrentProcessId(), file,
        static_cast<MINIDUMP_TYPE>(MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory),
        exception == nullptr ? nullptr : &information, nullptr, nullptr);
    CloseHandle(file);
  } catch (...) {
  }
}

LONG WINAPI unhandled_exception_handler(EXCEPTION_POINTERS* exception) {
  std::scoped_lock lock{diagnostics_mutex};
  append_line("crash.log", std::to_string(timestamp_ms()) + " unhandled_windows_exception");
  write_minidump(exception);
  return EXCEPTION_EXECUTE_HANDLER;
}
#else
std::string windows_stack_trace() noexcept { return {}; }
#endif

void qt_message_handler(const QtMsgType type, const QMessageLogContext& context,
                        const QString& message) {
  {
    std::scoped_lock lock{diagnostics_mutex};
    std::ostringstream line;
    line << timestamp_ms() << " [" << message_type_name(type) << "]" << " [thread "
         << std::this_thread::get_id() << "]";
    if (context.category != nullptr) line << " [" << context.category << ']';
    if (context.file != nullptr) line << ' ' << context.file << ':' << context.line;
    if (context.function != nullptr) line << " (" << context.function << ')';
    line << " - " << message.toStdString();
    if (type == QtCriticalMsg || type == QtFatalMsg) line << windows_stack_trace();
    append_line("qt-messages.log", line.str());
#ifdef _WIN32
    if (type == QtFatalMsg) write_minidump(nullptr);
#endif
  }
  if (previous_qt_handler != nullptr) previous_qt_handler(type, context, message);
}

[[noreturn]] void terminate_handler() noexcept {
  {
    std::scoped_lock lock{diagnostics_mutex};
    append_line("crash.log",
                std::to_string(timestamp_ms()) + " std_terminate" + windows_stack_trace());
#ifdef _WIN32
    write_minidump(nullptr);
#endif
  }
  std::abort();
}

}  // namespace

void install_crash_diagnostics(const std::filesystem::path& session_directory) {
  std::scoped_lock lock{diagnostics_mutex};
  if (installed) return;
  diagnostics_directory = session_directory;
  std::filesystem::create_directories(diagnostics_directory);
#ifdef _WIN32
  SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
  SymInitialize(GetCurrentProcess(), nullptr, TRUE);
  previous_exception_filter = SetUnhandledExceptionFilter(unhandled_exception_handler);
#endif
  previous_qt_handler = qInstallMessageHandler(qt_message_handler);
  previous_terminate_handler = std::set_terminate(terminate_handler);
  installed = true;
  append_line("breadcrumbs.log", std::to_string(timestamp_ms()) + " diagnostics_installed");
}

void uninstall_crash_diagnostics() {
  std::scoped_lock lock{diagnostics_mutex};
  if (!installed) return;
  qInstallMessageHandler(previous_qt_handler);
  std::set_terminate(previous_terminate_handler);
#ifdef _WIN32
  SetUnhandledExceptionFilter(previous_exception_filter);
  SymCleanup(GetCurrentProcess());
#endif
  installed = false;
}

void set_crash_checkpoint(const std::string& checkpoint) {
  std::scoped_lock lock{diagnostics_mutex};
  append_line("breadcrumbs.log", std::to_string(timestamp_ms()) + " " + checkpoint);
}

}  // namespace flylab::desktop
