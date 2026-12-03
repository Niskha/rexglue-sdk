/**
 * @file        tests/wasm/precise_wait_test.cpp
 * @brief       Short timed waits end on time over a coarse host timer (base/precise_wait.h).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     Node's timer is fine, so a coarse one is emulated under the layer: every finite
 *              timeout ends on the next 15.625 ms tick of the clock, as Firefox's waits do on
 *              Windows at its default timer, while a wake-up still arrives at once.
 */

#include "rex_test.h"

#include <emscripten/emscripten.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include "base/precise_wait.h"

extern "C" int __real_emscripten_futex_wait(volatile void* address, uint32_t value, double max_wait_ms);

namespace {

namespace pw = rex::platform::precise_wait;

constexpr double kTickMs = 15.625;

int CoarseWait(volatile void* address, uint32_t value, double max_wait_ms) {
  if (max_wait_ms > 0.0 && std::isfinite(max_wait_ms)) {
    const double now = emscripten_get_now();
    max_wait_ms = std::ceil((now + max_wait_ms) / kTickMs) * kTickMs - now;
  }
  return __real_emscripten_futex_wait(address, value, max_wait_ms);
}

// The average a sleep of ms takes, over count sleeps.
double AverageSleep(double ms, int count) {
  const double before = emscripten_get_now();
  for (int i = 0; i < count; ++i)
    std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(ms));
  return (emscripten_get_now() - before) / count;
}

// Emulates the coarse timer for a test, and puts things back after it.
struct CoarseTimer {
  CoarseTimer() { pw::SetUnderlyingWaitForTest(&CoarseWait); }
  ~CoarseTimer() {
    pw::SetActiveForTest(false);
    pw::SetUnderlyingWaitForTest(nullptr);
  }
};

}  // namespace

REX_TEST_CASE("Over a coarse timer, short sleeps run a tick late without the metronome",
              "[wasm][precise_wait]") {
  CoarseTimer coarse;
  pw::SetActiveForTest(false);
  // 1 ms sleeps end on the next 15.6 ms tick: about 8 ms on average.
  CHECK(AverageSleep(1.0, 12) > 4.0);
}

REX_TEST_CASE("Over a coarse timer, short sleeps end on time with the metronome", "[wasm][precise_wait]") {
  CoarseTimer coarse;
  REQUIRE(pw::Start(pw::Mode::kOn));
  pw::SetActiveForTest(true);
  CHECK(pw::Active());
  const double one = AverageSleep(1.0, 20);
  CHECK(one >= 0.9);
  CHECK(one < 3.0);
  const double five = AverageSleep(5.0, 8);
  CHECK(five >= 4.9);
  CHECK(five < 8.0);
}

REX_TEST_CASE("Over a coarse timer, a condition variable's timeout ends on time", "[wasm][precise_wait]") {
  CoarseTimer coarse;
  REQUIRE(pw::Start(pw::Mode::kOn));
  pw::SetActiveForTest(true);
  std::mutex mutex;
  std::condition_variable cv;
  std::unique_lock<std::mutex> lock(mutex);
  const double before = emscripten_get_now();
  const auto status = cv.wait_for(lock, std::chrono::milliseconds(6));
  const double took = emscripten_get_now() - before;
  CHECK(status == std::cv_status::timeout);
  CHECK(took >= 5.9);
  CHECK(took < 12.0);
}

REX_TEST_CASE("With the metronome, a notify still ends a wait at once", "[wasm][precise_wait]") {
  CoarseTimer coarse;
  REQUIRE(pw::Start(pw::Mode::kOn));
  pw::SetActiveForTest(true);
  std::mutex mutex;
  std::condition_variable cv;
  bool ready = false;
  std::thread notifier([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
    {
      std::lock_guard<std::mutex> guard(mutex);
      ready = true;
    }
    cv.notify_one();
  });
  std::unique_lock<std::mutex> lock(mutex);
  const double before = emscripten_get_now();
  const bool woke = cv.wait_for(lock, std::chrono::milliseconds(200), [&] { return ready; });
  const double took = emscripten_get_now() - before;
  lock.unlock();
  notifier.join();
  CHECK(woke);
  CHECK(took < 50.0);
}

REX_TEST_CASE("With the metronome, several threads' short sleeps all end on time", "[wasm][precise_wait]") {
  CoarseTimer coarse;
  REQUIRE(pw::Start(pw::Mode::kOn));
  pw::SetActiveForTest(true);
  constexpr int kThreads = 6;
  std::vector<double> averages(kThreads, 0.0);
  std::vector<std::thread> threads;
  for (int t = 0; t < kThreads; ++t)
    threads.emplace_back([&averages, t] { averages[t] = AverageSleep(2.0, 15); });
  for (std::thread& thread : threads)
    thread.join();
  for (const double average : averages) {
    CHECK(average >= 1.9);
    CHECK(average < 5.0);
  }
}

REX_TEST_CASE("Long timed waits keep their own timeout", "[wasm][precise_wait]") {
  CoarseTimer coarse;
  REQUIRE(pw::Start(pw::Mode::kOn));
  pw::SetActiveForTest(true);
  // Past kLongestPreciseMs a tick late is a small share: the coarse timer stands.
  const double took = AverageSleep(pw::kLongestPreciseMs + 10.0, 1);
  CHECK(took >= pw::kLongestPreciseMs + 10.0);
  CHECK(took < pw::kLongestPreciseMs + 10.0 + kTickMs + 5.0);
}

REX_TEST_CASE("With the metronome, a wake-up isn't lost before its waiter starts waiting",
              "[wasm][precise_wait]") {
  // Sleeps shorter than the gap between a waiter registering and waiting: a single wake-up sent
  // into that gap was lost, and the sleep ran to its backstop (20 ms and a coarse tick late).
  CoarseTimer coarse;
  REQUIRE(pw::Start(pw::Mode::kOn));
  pw::SetActiveForTest(true);
  constexpr int kThreads = 6;
  std::vector<double> longest(kThreads, 0.0);
  std::vector<std::thread> threads;
  for (int t = 0; t < kThreads; ++t) {
    threads.emplace_back([&longest, t] {
      for (int i = 0; i < 200; ++i) {
        const double before = emscripten_get_now();
        std::this_thread::sleep_for(std::chrono::microseconds(300));
        longest[t] = std::max(longest[t], emscripten_get_now() - before);
      }
    });
  }
  for (std::thread& thread : threads)
    thread.join();
  for (const double ms : longest)
    CHECK(ms < pw::kBackstopMs);
}

REX_TEST_CASE("With the metronome, a waiter that starts waiting after its deadline is still woken",
              "[wasm][precise_wait]") {
  // The waiter stalls between registering and waiting until well past its deadline, so the
  // metronome's first wake-up comes before the wait: it must wake the waiter again.
  CoarseTimer coarse;
  REQUIRE(pw::Start(pw::Mode::kOn));
  pw::SetActiveForTest(true);
  pw::SetAfterRegisterForTest([] {
    const double until = emscripten_get_now() + 3.0;
    while (emscripten_get_now() < until) {
    }
  });
  const double before = emscripten_get_now();
  std::this_thread::sleep_for(std::chrono::microseconds(500));
  const double took = emscripten_get_now() - before;
  pw::SetAfterRegisterForTest(nullptr);
  CHECK(took >= 3.0);
  CHECK(took < 3.0 + 5.0);  // woken soon after it waits, not at the backstop (20 ms and a tick)
}
