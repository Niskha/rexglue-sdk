/**
 * @file        base/precise_wait.cpp
 * @brief       The platform-independent part of the precise waits (base/precise_wait.h).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include "base/precise_wait.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace rex::platform::precise_wait {

bool TimerIsCoarse(std::span<const double> waited_ms) {
  std::vector<double> samples;
  samples.reserve(waited_ms.size());
  for (const double ms : waited_ms) {
    if (std::isfinite(ms) && ms >= 0.0)
      samples.push_back(ms);
  }
  if (samples.empty())
    return false;
  const auto middle = samples.begin() + static_cast<std::ptrdiff_t>(samples.size() / 2);
  std::nth_element(samples.begin(), middle, samples.end());
  return *middle >= kCoarseThresholdMs;
}

}  // namespace rex::platform::precise_wait
