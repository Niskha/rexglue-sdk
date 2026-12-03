/**
 * @file        tests/unit/base/precise_wait_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include "rex_test.h"

#include <array>
#include <limits>
#include <vector>

#include "base/precise_wait.h"

using rex::platform::precise_wait::kCoarseThresholdMs;
using rex::platform::precise_wait::TimerIsCoarse;

REX_TEST_CASE("1 ms waits that take about 1 ms are a fine timer", "[base][precise_wait]") {
  const std::array<double, 5> waited{1.05, 1.1, 1.02, 1.3, 1.08};
  CHECK_FALSE(TimerIsCoarse(waited));
}

REX_TEST_CASE("1 ms waits that end on a 15.6 ms tick are a coarse timer", "[base][precise_wait]") {
  // Firefox on Windows at its default timer: each wait ends on the next tick, some sooner.
  const std::array<double, 5> waited{15.6, 9.2, 15.7, 3.1, 15.5};
  CHECK(TimerIsCoarse(waited));
}

REX_TEST_CASE("A coarse timer is judged by the median, not one slow wait", "[base][precise_wait]") {
  const std::array<double, 5> one_slow{1.1, 1.0, 40.0, 1.2, 1.1};
  CHECK_FALSE(TimerIsCoarse(one_slow));
  const std::array<double, 5> one_fast{15.6, 1.0, 15.6, 15.6, 15.6};
  CHECK(TimerIsCoarse(one_fast));
}

REX_TEST_CASE("The threshold is where coarse starts", "[base][precise_wait]") {
  const std::array<double, 1> at{kCoarseThresholdMs};
  CHECK(TimerIsCoarse(at));
  const std::array<double, 1> below{kCoarseThresholdMs - 0.01};
  CHECK_FALSE(TimerIsCoarse(below));
}

REX_TEST_CASE("No usable samples are no evidence of a coarse timer", "[base][precise_wait]") {
  CHECK_FALSE(TimerIsCoarse(std::span<const double>()));
  const std::array<double, 3> nonsense{std::numeric_limits<double>::quiet_NaN(), -5.0,
                                       std::numeric_limits<double>::infinity()};
  CHECK_FALSE(TimerIsCoarse(nonsense));
}
