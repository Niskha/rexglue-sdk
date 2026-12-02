/**
 * @file        app/page_exit.h
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#pragma once

namespace rex::app::detail {

#if defined(__EMSCRIPTEN__)
// In a browser the page outlives the app: when the app has shut down (App::Shutdown), this tells
// the page by calling Module.onAppExit(code) on the page's main thread, if the page defines it, so
// it can go back to its own screen. Emscripten keeps the runtime alive after exit()
// (EXIT_RUNTIME=0), so Module.onExit is never called and nothing else would. Returns at once (the
// call is queued).
void NotifyPageOfExit(int code);
#else
inline void NotifyPageOfExit(int) {}
#endif

}  // namespace rex::app::detail
