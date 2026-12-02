/**
 * @file        tests/wasm/page_exit_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     In a browser the page outlives the app: App::Shutdown tells it the app has finished
 * through Module.onAppExit(code) on the main thread (app/page_exit_emscripten.cpp), since
 * Emscripten keeps the runtime alive and never calls Module.onExit. re:Blue's page goes back to
 * its home screen then; without the notice, quitting the game left the page hanging.
 */

#include "rex_test.h"

#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>

#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

#include "app/page_exit.h"

namespace {

// The test's page hook: records "code/onMainThread" in Module.rexPageExitCall, or throws.
EM_JS_DEPS(rexpageexittest, "$stringToNewUTF8");
// clang-format off
EM_JS(void, install_exit_hook_js, (int mode), {
  delete Module['rexPageExitCall'];
  if (mode === 0) {
    delete Module['onAppExit'];
    return;
  }
  Module['onAppExit'] = function(code) {
    var onMain = typeof ENVIRONMENT_IS_PTHREAD === 'undefined' || !ENVIRONMENT_IS_PTHREAD;
    Module['rexPageExitCall'] = code + '/' + onMain;
    if (mode === 2) {
      throw new Error('hook failed');
    }
  };
});
// clang-format on

// clang-format off
EM_JS(char*, recorded_exit_js, (), {
  return stringToNewUTF8(Module['rexPageExitCall'] || 'none');
});
// clang-format on

void OnMain(void (*fn)(void*), void* arg) {
  emscripten_proxy_sync(emscripten_proxy_get_system_queue(), emscripten_main_runtime_thread_id(),
                        fn, arg);
}

void InstallHook(int mode) {
  OnMain([](void* m) { install_exit_hook_js(static_cast<int>(reinterpret_cast<intptr_t>(m))); },
         reinterpret_cast<void*>(static_cast<intptr_t>(mode)));
}

std::string Recorded() {
  char* text = nullptr;
  OnMain([](void* out) { *static_cast<char**>(out) = recorded_exit_js(); }, &text);
  std::string result(text);
  free(text);
  return result;
}

// The notice is queued: waits until the hook has run, or 2 s.
std::string RecordedAfterWait() {
  for (int i = 0; i < 200; ++i) {
    std::string call = Recorded();
    if (call != "none") {
      return call;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return "none";
}

void NotifyFromWorker(int code) {
  std::thread worker([code] { rex::app::detail::NotifyPageOfExit(code); });
  worker.join();
}

}  // namespace

REX_TEST_CASE("the page is told on its main thread when the app has finished", "[wasm][app]") {
  InstallHook(1);
  NotifyFromWorker(3);
  CHECK(RecordedAfterWait() == "3/true");
  InstallHook(0);
}

REX_TEST_CASE("without a page hook, or with one that throws, the notice is harmless",
              "[wasm][app]") {
  InstallHook(0);
  NotifyFromWorker(0);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  CHECK(Recorded() == "none");
  InstallHook(2);
  NotifyFromWorker(1);
  CHECK(RecordedAfterWait() == "1/true");
  InstallHook(0);
}
