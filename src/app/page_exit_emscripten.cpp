/**
 * @file        app/page_exit_emscripten.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

// The page's notice that the app has finished (app/page_exit.h). JavaScript in EM_JS, since
// EM_ASM's macro splits code at commas.
#include "app/page_exit.h"

#include <cstdint>

#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>

namespace rex::app::detail {
namespace {

// clang-format off
EM_JS(void, rex_page_exit_js, (int code), {
  var hook = Module['onAppExit'];
  if (typeof hook !== 'function') {
    return;
  }
  try {
    hook(code);
  } catch (e) {
    err('onAppExit threw: ' + e);
  }
});
// clang-format on

void OnMain(void* arg) {
  rex_page_exit_js(static_cast<int>(reinterpret_cast<intptr_t>(arg)));
}

}  // namespace

void NotifyPageOfExit(int code) {
  void* arg = reinterpret_cast<void*>(static_cast<intptr_t>(code));
  if (emscripten_is_main_runtime_thread()) {
    OnMain(arg);
    return;
  }
  // Queued, not waited for: the app's last thread needn't wait on the page.
  emscripten_proxy_async(emscripten_proxy_get_system_queue(), emscripten_main_runtime_thread_id(),
                         OnMain, arg);
}

}  // namespace rex::app::detail
