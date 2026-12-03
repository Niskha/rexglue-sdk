/**
 * @file        base/precise_wait.h
 * @brief       Short timed waits that end on time where the host's timer is coarse (Emscripten).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     Every timed wait and sleep of a browser build's threads ends in emscripten_futex_wait,
 *              a WebAssembly atomic wait with a timeout. Where the browser runs that wait on an OS
 *              wait whose timeout follows the system timer, a short timeout ends on the timer's next
 *              tick: Firefox on Windows, at its default 15.6 ms. A title whose threads sleep a few
 *              milliseconds between polls then answers 15.6 ms late each time, and a thread that
 *              waits on them several times a frame slows to match: Blue Dragon's logic took 80 ms a
 *              tick instead of 8, 11 frames a second (a player's report; the same figures on Linux
 *              with the timer emulated). A wake-up, by contrast, arrives at once.
 *
 *              So where a measured 1 ms wait takes too long, short timed waits (kLongestPreciseMs
 *              and under) are given to a metronome thread: the waiter registers its deadline and
 *              waits for a wake-up, with its own timeout only as a backstop, and the metronome wakes
 *              it at the deadline, spinning while a deadline is near and sleeping without a timeout
 *              while none is pending. emscripten_futex_wait is wrapped at link time
 *              (-Wl,--wrap=emscripten_futex_wait, rexglue_target.cmake), which reaches the C
 *              library's condition variables and sleeps as well as the SDK's own waits. Where the
 *              timer is fine (Chrome, Linux, macOS) nothing changes.
 */

#pragma once

#include <cstdint>
#include <span>

#include <rex/platform.h>

namespace rex::platform::precise_wait {

// A measured 1 ms wait taking this long or more (the median of a few) means a coarse timer.
inline constexpr double kCoarseThresholdMs = 4.0;
// Longer waits keep their own timeout: a tick late is a small share of them.
inline constexpr double kLongestPreciseMs = 250.0;
// How much past its deadline a waiter's own timeout ends, should the metronome not wake it.
inline constexpr double kBackstopMs = 20.0;
// Waits registered at once; one more waits on its own timeout.
inline constexpr int kSlots = 128;

// Whether 1 ms waits that took these times show a coarse timer: their median against the threshold.
REX_API bool TimerIsCoarse(std::span<const double> waited_ms);

enum class Mode {
  kAuto,  // measure the host's timer, and use the metronome where it is coarse
  kOn,    // use the metronome (tests)
  kOff,   // never
};

#if defined(__EMSCRIPTEN__)
// On the calling thread, which must be a worker (App::Init's): kAuto measures a few 1 ms waits, once,
// and starts the metronome where they show a coarse timer; kOn starts it in any case (tests); kOff
// decides against it. True while the metronome takes short timed waits.
REX_API bool Start(Mode mode = Mode::kAuto);
REX_API bool Active();

// Tests: whether the metronome takes short timed waits, once Start has started it.
REX_API void SetActiveForTest(bool active);

// The wait below this layer (emscripten_futex_wait's own by default), for tests that emulate a
// coarse timer under it. Set before Start.
using TimedWait = int (*)(volatile void* address, uint32_t value, double max_wait_ms);
REX_API void SetUnderlyingWaitForTest(TimedWait wait);

// Tests: runs between a waiter registering its deadline and starting to wait, where a wake-up the
// metronome sends is otherwise lost.
REX_API void SetAfterRegisterForTest(void (*hook)());
#else
inline bool Start(Mode = Mode::kAuto) {
  return false;
}
inline bool Active() {
  return false;
}
#endif

}  // namespace rex::platform::precise_wait
