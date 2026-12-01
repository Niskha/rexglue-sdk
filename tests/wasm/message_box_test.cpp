/**
 * @file        tests/wasm/message_box_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     In a browser, message boxes asked for on a title's threads (Web Workers) are shown
 * by the page's main thread (ui/sdl3/message_box_emscripten.cpp): SDL's own calls alert() on the
 * calling thread, which a worker lacks, and that took the program down.
 */

#include "rex_test.h"

#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>

#include <cstdlib>
#include <string>
#include <thread>

#include "ui/sdl3/message_box.h"

namespace {

// The test's page hook, on the main thread: records its call in Module.rexMessageBoxCall and
// answers `answer` (JSON, or "throw" to throw). JavaScript in EM_JS, since EM_ASM splits code at
// commas.
EM_JS_DEPS(rexmessageboxtest, "$UTF8ToString,$stringToNewUTF8");
// clang-format off
EM_JS(void, install_hook_js, (const char* answer_utf8), {
  var answer = UTF8ToString(answer_utf8);
  Module['rexShowMessageBox'] = function(type, title, body, buttons) {
    var onMain = typeof ENVIRONMENT_IS_PTHREAD === 'undefined' || !ENVIRONMENT_IS_PTHREAD;
    Module['rexMessageBoxCall'] = [type, title, body, buttons.join('|'), onMain].join('/');
    if (answer === 'throw') {
      throw new Error('hook failed');
    }
    return JSON.parse(answer);
  };
});
// clang-format on

// clang-format off
EM_JS(void, remove_hook_js, (), {
  delete Module['rexShowMessageBox'];
  delete Module['rexMessageBoxCall'];
});
// clang-format on

// clang-format off
EM_JS(char*, recorded_call_js, (), {
  return stringToNewUTF8(Module['rexMessageBoxCall'] || 'none');
});
// clang-format on

// Runs fn(arg) on the main thread and waits, as the message box itself does.
void OnMain(void (*fn)(void*), void* arg) {
  emscripten_proxy_sync(emscripten_proxy_get_system_queue(), emscripten_main_runtime_thread_id(),
                        fn, arg);
}

void InstallHook(const char* answer) {
  OnMain([](void* a) { install_hook_js(static_cast<const char*>(a)); }, const_cast<char*>(answer));
}

void RemoveHook() {
  OnMain([](void*) { remove_hook_js(); }, nullptr);
}

std::string RecordedCall() {
  char* text = nullptr;
  OnMain([](void* out) { *static_cast<char**>(out) = recorded_call_js(); }, &text);
  std::string result(text);
  free(text);
  return result;
}

// Asks for a box from a worker thread, as a title's threads do.
rex::Result<rex::u32> FromWorker(rex::MessageType type, const std::string& title,
                                 const std::string& body, std::span<const std::string> buttons) {
  rex::Result<rex::u32> result = rex::Err<rex::u32>(rex::ErrorCategory::kPlatform, "not run");
  std::thread worker(
      [&] { result = rex::ui::sdl3::ShowNativeBox(type, title, body, buttons, nullptr); });
  worker.join();
  return result;
}

}  // namespace

REX_TEST_CASE("a worker's message box is shown on the main thread", "[wasm][ui]") {
  InstallHook("1");
  const std::string buttons[] = {"Retry", "Quit"};
  const auto pressed =
      FromWorker(rex::MessageType::kError, "File Load Error", "missing file", buttons);
  REQUIRE(pressed);
  CHECK(*pressed == 1);
  CHECK(RecordedCall() == std::to_string(static_cast<int>(rex::MessageType::kError)) +
                              "/File Load Error/missing file/Retry|Quit/true");
  RemoveHook();
}

REX_TEST_CASE("an answer the box has no button for counts as the last button", "[wasm][ui]") {
  const std::string buttons[] = {"Yes", "No", "Cancel"};
  for (const char* answer : {"7", "-1", "\"0\"", "null", "throw"}) {
    InstallHook(answer);
    const auto pressed = FromWorker(rex::MessageType::kWarning, "t", "b", buttons);
    REQUIRE(pressed);
    CHECK(*pressed == 2);
    RemoveHook();
  }
}

REX_TEST_CASE("a box without buttons has an OK one", "[wasm][ui]") {
  InstallHook("0");
  const auto pressed = FromWorker(rex::MessageType::kInfo, "", "note", {});
  REQUIRE(pressed);
  CHECK(*pressed == 0);
  CHECK(RecordedCall() ==
        std::to_string(static_cast<int>(rex::MessageType::kInfo)) + "//note/OK/true");
  RemoveHook();
}

REX_TEST_CASE("without a page hook or a window the last button is returned", "[wasm][ui]") {
  RemoveHook();
  const std::string buttons[] = {"OK", "Cancel"};
  const auto pressed = FromWorker(rex::MessageType::kError, "t", "no window in Node", buttons);
  REQUIRE(pressed);
  CHECK(*pressed == 1);
}
