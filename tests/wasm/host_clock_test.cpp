/**
 * @file        tests/wasm/host_clock_test.cpp
 * @brief       Host and guest clocks keep real time when the clock's resolution is a browser's.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     browser_clock_res.js makes clock_getres report 1 us, as Chrome does, while
 *              clock_gettime still counts nanoseconds. Taking the resolution for the tick
 *              frequency ran every guest clock, and the game's play time, 1000x fast.
 */

#include "rex_test.h"

#include <chrono>
#include <thread>
#include <time.h>

#include <rex/chrono.h>

REX_TEST_CASE("The test clock's resolution is a browser's", "[wasm][clock]") {
  timespec res{};
  REQUIRE(clock_getres(CLOCK_MONOTONIC, &res) == 0);
  CHECK(res.tv_sec == 0);
  CHECK(res.tv_nsec == 1000);
}

REX_TEST_CASE("Host ticks count at their frequency over a browser's clock", "[wasm][clock]") {
  CHECK(rex::Clock::GetHostTickFrequency() == 1000000000ull);
  const rex::u64 start = rex::Clock::GetHostTickCount();
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  const double seconds = static_cast<double>(rex::Clock::GetHostTickCount() - start) /
                         static_cast<double>(rex::Clock::GetHostTickFrequency());
  CHECK(seconds >= 0.19);
  CHECK(seconds < 2.0);
}

REX_TEST_CASE("Guest timebase ticks run at 50 MHz of real time", "[wasm][clock]") {
  const rex::u64 frequency = rex::Clock::GetGuestTickFrequency();
  rex::Clock::SetGuestTickFrequency(50000000);
  const rex::u64 start = rex::Clock::QueryGuestTickCount();
  const auto wall_start = std::chrono::steady_clock::now();
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  const rex::u64 ticks = rex::Clock::QueryGuestTickCount() - start;
  const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_start).count();
  const double rate = static_cast<double>(ticks) / wall;
  CHECK(rate > 45e6);
  CHECK(rate < 55e6);
  rex::Clock::SetGuestTickFrequency(frequency);
}
