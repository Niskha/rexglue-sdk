/**
 * @file        ui/sdl3/message_box_emscripten.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

// Message boxes in a browser. SDL's Emscripten message box calls alert() on the calling thread, but
// a title's threads are Web Workers, which have no alert(): the call throws and takes the program
// down, losing the message (seen with a missing-file error). The page's main thread shows the box
// instead, through Module.rexShowMessageBox(type, title, body, buttons) when the page defines one
// (it returns the pressed button's index), else through confirm() for a choice or alert(). Without
// a window (Node), the message goes to stderr and the last button, the cancel one, is returned.
#include <string>

#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>

#include "ui/sdl3/message_box.h"

namespace rex::ui::sdl3 {
namespace {

// Runs on the page's main thread. JavaScript in EM_JS, since EM_ASM's macro splits code at commas.
EM_JS_DEPS(rexmessagebox, "$UTF8ToString");
// clang-format off
EM_JS(int, rex_show_message_box_js,
      (int type, const char* title_utf8, const char* body_utf8, const char* buttons_utf8,
       int button_count),
      {
        var title = UTF8ToString(title_utf8);
        var body = UTF8ToString(body_utf8);
        var buttons = button_count ? UTF8ToString(buttons_utf8).split('\n') : ['OK'];
        var count = buttons.length;
        var hook = Module['rexShowMessageBox'];
        if (hook) {
          var answer;
          try {
            answer = hook(type, title, body, buttons);
          } catch (e) {
            err('rexShowMessageBox threw: ' + e);
            return count - 1;
          }
          return (typeof answer === 'number' && answer >= 0 && answer < count) ? (answer | 0) : count - 1;
        }
        var text = title ? title + '\n\n' + body : body;
        if (typeof window === 'undefined' || typeof window.alert !== 'function') {
          err(text);
          return count - 1;
        }
        if (count >= 2) {
          return window.confirm(text) ? 0 : count - 1;
        }
        window.alert(text);
        return 0;
      });
// clang-format on

struct BoxCall {
  int type;
  const char* title;
  const char* body;
  const char* buttons;
  int button_count;
  int pressed;
};

void ShowOnMainThread(void* arg) {
  auto* call = static_cast<BoxCall*>(arg);
  call->pressed = rex_show_message_box_js(call->type, call->title, call->body, call->buttons,
                                          call->button_count);
}

}  // namespace

[[nodiscard]] Result<u32> ShowNativeBox(MessageType type, const std::string& title,
                                        const std::string& body,
                                        std::span<const std::string> buttons,
                                        SDL_Window* /*parent*/) {
  std::string joined;
  for (size_t index = 0; index < buttons.size(); ++index) {
    if (index) {
      joined += '\n';
    }
    joined += buttons[index];
  }
  const int count = buttons.empty() ? 1 : static_cast<int>(buttons.size());
  BoxCall call{static_cast<int>(type),
               title.c_str(),
               body.c_str(),
               joined.c_str(),
               static_cast<int>(buttons.size()),
               -1};
  // Synchronous: the calling thread waits for the page's answer.
  if (emscripten_is_main_runtime_thread()) {
    ShowOnMainThread(&call);
  } else {
    emscripten_proxy_sync(emscripten_proxy_get_system_queue(), emscripten_main_runtime_thread_id(),
                          ShowOnMainThread, &call);
  }
  const int pressed = call.pressed;
  return static_cast<u32>(pressed >= 0 && pressed < count ? pressed : count - 1);
}

}  // namespace rex::ui::sdl3
