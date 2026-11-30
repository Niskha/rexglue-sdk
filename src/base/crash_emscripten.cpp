/**
 * @file        base/crash_emscripten.cpp
 * @brief       Crash reporter platform layer for Emscripten (WebAssembly).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     WebAssembly traps (out-of-bounds access, unreachable) end the
 *              module through the JavaScript host rather than raising POSIX
 *              signals, and there is no native stack to walk or host register
 *              context to read. This layer therefore installs nothing and
 *              reports what it can: the report text still reaches stderr and
 *              the crash log through WriteRaw. The browser's own error and
 *              stack reporting covers traps.
 */

#include <rex/platform.h>
#include <rex/platform/exception_handler.h>
#include <rex/platform/process.h>

static_assert(REX_PLATFORM_EMSCRIPTEN, "This file is Emscripten-only");

#include <cstdlib>
#include <string_view>

#include <unistd.h>

#include "base/crash_report.h"
#include "base/logger.h"

namespace rex::platform {

namespace {

void WriteAll(int fd, std::string_view text) {
  while (!text.empty()) {
    const ssize_t written = write(fd, text.data(), text.size());
    if (written <= 0) {
      return;
    }
    text.remove_prefix(static_cast<size_t>(written));
  }
}

}  // namespace

u64 SignalPC(void* /*signal_context*/) {
  return 0;  // no host program counter in WebAssembly
}

[[noreturn]] void DieWithDefaultDisposition(int /*signal_number*/) {
  std::abort();
}

void ReportFatalSignal(int /*signal_number*/, siginfo_t* /*info*/, void* /*signal_context*/) {
  // Signals are never delivered for faults in WebAssembly; nothing to report.
}

void ForwardSignal(struct sigaction& original, int signal_number, siginfo_t* info,
                   void* signal_context) {
  // Only a signal raised in software arrives here, since traps never become signals, so a fault
  // cannot repeat and the POSIX repeat guard is not needed. Otherwise as on POSIX: a default or
  // ignored action ends the process, and any other runs once.
  if (original.sa_handler == SIG_DFL || original.sa_handler == SIG_IGN) {
    ReportFatalSignal(signal_number, info, signal_context);
    DieWithDefaultDisposition(signal_number);
  }
  const struct sigaction called = original;
  if (original.sa_flags & SA_RESETHAND) {
    original = {};
    original.sa_handler = SIG_DFL;
  }
  if (called.sa_flags & SA_SIGINFO) {
    called.sa_sigaction(signal_number, info, signal_context);
  } else {
    called.sa_handler(signal_number);
  }
}

namespace detail {

bool IsReadable(u64 /*address*/, u64 /*size*/) {
  // Linear memory has no per-page protection to probe; callers only use this
  // to scan host stacks, which do not exist here.
  return false;
}

void WriteRaw(std::string_view text) {
  const int log_fd = log::GetLoggerInstance().GetCrashFD();
  for (const int fd : {STDERR_FILENO, log_fd}) {
    if (fd >= 0) {
      WriteAll(fd, text);
      WriteAll(fd, "\n");
    }
  }
}

std::string_view DescribeCode(u64 /*address*/, std::span<char> /*out*/) {
  return {};  // no loaded-module map to resolve addresses against
}

void LogBacktrace() {
  WriteRaw("backtrace: not available on Emscripten");
}

[[nodiscard]] Result<void> InstallPlatform() {
  return Ok();
}

void UninstallPlatform() {}

}  // namespace detail

void PrepareThreadForCrash() {
  // No alternate signal stack needed: faults do not run signal handlers.
}

}  // namespace rex::platform
