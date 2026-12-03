/**
 * @file        base/precise_wait_emscripten.cpp
 * @brief       The metronome that ends short timed waits on time over a coarse host timer
 *              (base/precise_wait.h).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <rex/platform.h>

static_assert(REX_PLATFORM_EMSCRIPTEN, "This file is Emscripten-only");

#include "base/precise_wait.h"

#include <rex/logging/log_category.h>

#include <emscripten/emscripten.h>
#include <emscripten/threading.h>
#include <pthread.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cmath>
#include <mutex>

// emscripten_futex_wait's own, which the link renames for the wrapper below to call.
extern "C" int __real_emscripten_futex_wait(volatile void* address, uint32_t value, double max_wait_ms);

namespace rex::platform::precise_wait {

namespace {

struct Slot {
  std::atomic<uintptr_t> address{0};  // 0 for a free slot
  std::atomic<double> deadline{INFINITY};
};

constexpr double kRewakeMs = 0.25;

std::array<Slot, kSlots> g_slots;
// The metronome's futex word: bumped when a deadline is registered, so a sleeping metronome looks.
std::atomic<uint32_t> g_changes{0};
std::atomic<bool> g_active{false};
std::atomic<bool> g_started{false};
std::atomic<pthread_t> g_metronome{};
std::atomic<TimedWait> g_underlying{&__real_emscripten_futex_wait};
std::atomic<void (*)()> g_after_register{nullptr};  // tests
std::mutex g_start_mutex;
bool g_decided = false;  // by g_start_mutex

int Underlying(volatile void* address, uint32_t value, double max_wait_ms) {
  return g_underlying.load(std::memory_order_acquire)(address, value, max_wait_ms);
}

void* Metronome(void*) {
  emscripten_set_thread_name(pthread_self(), "rex precise waits");
  while (true) {
    const uint32_t seen = g_changes.load(std::memory_order_acquire);
    double earliest = INFINITY;
    size_t which = kSlots;
    for (size_t i = 0; i < kSlots; ++i) {
      if (!g_slots[i].address.load(std::memory_order_acquire))
        continue;
      const double deadline = g_slots[i].deadline.load(std::memory_order_acquire);
      if (deadline < earliest) {
        earliest = deadline;
        which = i;
      }
    }
    if (which == kSlots) {
      // Nothing pending: sleep until a waiter registers (a wake-up, never late).
      Underlying(&g_changes, seen, INFINITY);
      continue;
    }
    const double now = emscripten_get_now();
    if (now < earliest) {
      // Far off: a timed wait that ends no later than the timer allows, then spin the rest. A new
      // registration ends it early.
      constexpr double kCoarseTickMs = 16.0;
      if (earliest - now > 2.0 * kCoarseTickMs)
        Underlying(&g_changes, seen, earliest - now - kBackstopMs);
      continue;
    }
    // A wake-up the waiter hasn't started waiting for yet is lost (it registers, then waits): so a
    // slot is woken again every kRewakeMs until its waiter clears it on the way out.
    const uintptr_t address = g_slots[which].address.load(std::memory_order_acquire);
    g_slots[which].deadline.store(now + kRewakeMs, std::memory_order_release);
    if (address)
      emscripten_futex_wake(reinterpret_cast<volatile void*>(address), INT_MAX);
  }
  return nullptr;
}

}  // namespace

bool Start(Mode mode) {
  std::lock_guard<std::mutex> lock(g_start_mutex);
  if (g_started.load(std::memory_order_acquire)) {
    if (mode == Mode::kOn)
      g_active.store(true, std::memory_order_release);
    return g_active.load(std::memory_order_acquire);
  }
  if (mode == Mode::kOff) {
    g_decided = true;
    return false;
  }
  if (mode == Mode::kAuto) {
    // The host's timer is measured once; kOn (tests) can still start the metronome later.
    if (g_decided || emscripten_is_main_browser_thread())
      return false;  // the main thread's waits spin anyway, and it mustn't block to measure
    g_decided = true;
    uint32_t dummy = 0;
    std::array<double, 5> waited{};
    for (double& ms : waited) {
      const double before = emscripten_get_now();
      Underlying(&dummy, 0, 1.0);
      ms = emscripten_get_now() - before;
    }
    const bool coarse = TimerIsCoarse(waited);
    REXLOG_INFO("Timed waits of 1 ms took {:.1f} to {:.1f} ms here: {}",
                *std::min_element(waited.begin(), waited.end()),
                *std::max_element(waited.begin(), waited.end()),
                coarse ? "short waits end on a metronome thread" : "they keep their own timeouts");
    if (!coarse)
      return false;
  }
  pthread_t thread{};
  if (pthread_create(&thread, nullptr, &Metronome, nullptr) != 0) {
    REXLOG_WARN("No metronome thread: short timed waits keep the host's coarse timer");
    return false;
  }
  pthread_detach(thread);
  g_metronome.store(thread, std::memory_order_release);
  g_started.store(true, std::memory_order_release);
  g_active.store(true, std::memory_order_release);
  return true;
}

bool Active() {
  return g_active.load(std::memory_order_acquire);
}

void SetActiveForTest(bool active) {
  g_active.store(active && g_started.load(std::memory_order_acquire), std::memory_order_release);
}

void SetAfterRegisterForTest(void (*hook)()) {
  g_after_register.store(hook, std::memory_order_release);
}

void SetUnderlyingWaitForTest(TimedWait wait) {
  g_underlying.store(wait ? wait : &__real_emscripten_futex_wait, std::memory_order_release);
}

}  // namespace rex::platform::precise_wait

// Every emscripten_futex_wait of the program comes here (the link's --wrap). A short timed wait on
// a worker, while the metronome is active, registers its deadline and waits for a wake-up; anything
// else goes straight through.
extern "C" int __wrap_emscripten_futex_wait(volatile void* address, uint32_t value, double max_wait_ms) {
  using namespace rex::platform::precise_wait;
  if (!g_active.load(std::memory_order_relaxed) || !(max_wait_ms > 0.0) || max_wait_ms > kLongestPreciseMs ||
      emscripten_is_main_browser_thread() || pthread_self() == g_metronome.load(std::memory_order_relaxed))
    return Underlying(address, value, max_wait_ms);
  Slot* slot = nullptr;
  for (Slot& candidate : g_slots) {
    uintptr_t free = 0;
    if (candidate.address.compare_exchange_strong(free, reinterpret_cast<uintptr_t>(address),
                                                  std::memory_order_acq_rel)) {
      slot = &candidate;
      break;
    }
  }
  if (!slot)
    return Underlying(address, value, max_wait_ms);
  const double deadline = emscripten_get_now() + max_wait_ms;
  slot->deadline.store(deadline, std::memory_order_release);
  g_changes.fetch_add(1, std::memory_order_acq_rel);
  emscripten_futex_wake(&g_changes, 1);
  if (void (*hook)() = g_after_register.load(std::memory_order_acquire))
    hook();
  int result = Underlying(address, value, max_wait_ms + kBackstopMs);
  slot->deadline.store(INFINITY, std::memory_order_release);
  slot->address.store(0, std::memory_order_release);
  // The metronome's wake at the deadline is the timeout the caller asked for, if nothing changed.
  if (result == 0 && emscripten_get_now() >= deadline &&
      __atomic_load_n(reinterpret_cast<volatile uint32_t*>(address), __ATOMIC_ACQUIRE) == value)
    result = -ETIMEDOUT;
  return result;
}
