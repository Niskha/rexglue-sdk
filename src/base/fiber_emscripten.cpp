/**
 * @file        base/fiber_emscripten.cpp
 * @brief       Fiber platform layer for Emscripten (WebAssembly).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     WebAssembly has no ucontext and cannot switch the native call stack. Emscripten's
 *              fiber API needs Asyncify, which instruments every function that may switch and
 *              would grow and slow the whole recompiled title. This layer therefore supports only
 *              what every guest thread uses: KernelThread::Execute converts its thread into a
 *              fiber. Creating a fiber fails (nullptr, as the API allows), so the CreateFiber shim
 *              registers no host fiber and SwitchToFiber skips the switch with a warning.
 *              Switching to another fiber is a caller error, since none can exist.
 */

#include <rex/platform.h>

static_assert(REX_PLATFORM_EMSCRIPTEN, "This file is Emscripten-only");

#include <rex/logging/log_category.h>
#include <rex/platform/thread.h>

#include <memory>

namespace rex::platform {

namespace {
thread_local Fiber* g_current_fiber = nullptr;
}  // namespace

Fiber* Fiber::GetCurrent() {
  return g_current_fiber;
}

Fiber* Fiber::ConvertCurrentThread() {
  auto f = std::make_unique<Fiber>();
  f->is_thread_fiber_ = true;
  g_current_fiber = f.get();
  return f.release();
}

Fiber* Fiber::Create(size_t stack_size, void (*entry)(void*), void* arg) {
  (void)entry;
  (void)arg;
  REXSYS_WARN("Fiber::Create: fibers are not supported on WebAssembly (stack size {:#x})",
              stack_size);
  return nullptr;
}

void Fiber::SwitchTo(Fiber* target) {
  // Only thread fibers exist, and each thread can reach only its own. Returning without switching
  // would run the caller's code in place of the target's, so a real switch request is fatal.
  if (target != g_current_fiber) {
    REXSYS_FATAL("Fiber::SwitchTo: fibers are not supported on WebAssembly");
  }
}

void Fiber::Destroy() {
  if (g_current_fiber == this) {
    g_current_fiber = nullptr;
  }
  delete this;
}

}  // namespace rex::platform
