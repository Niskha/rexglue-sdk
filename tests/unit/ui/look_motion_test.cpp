/**
 * @file        tests/unit/ui/look_motion_test.cpp
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *              All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include "rex_test.h"

#include "ui/sdl3/look_motion.h"

using namespace rex::ui;

REX_TEST_CASE("Where the pointer warps, the turn is measured from the centre and it goes back",
              "[ui][sdl3][look]") {
  const LookMotion motion = LockedLookMotion(true, 650.0f, 352.0f, 3.0f, -1.0f, 640.0f, 360.0f);
  CHECK(motion.dx == 10.0f);
  CHECK(motion.dy == -8.0f);
  CHECK(motion.recenter);
}

REX_TEST_CASE("Where the pointer warps, a pointer at the centre turns nothing and stays",
              "[ui][sdl3][look]") {
  const LookMotion motion = LockedLookMotion(true, 640.0f, 360.0f, 0.0f, 0.0f, 640.0f, 360.0f);
  CHECK(motion.dx == 0.0f);
  CHECK(motion.dy == 0.0f);
  CHECK_FALSE(motion.recenter);
}

REX_TEST_CASE("Where the pointer can't warp, the turn is the motion itself", "[ui][sdl3][look]") {
  // A pointer resting far off centre, moved by a pixel: one pixel of turn, not 500.
  const LookMotion motion = LockedLookMotion(false, 1140.0f, 360.0f, 1.0f, 0.0f, 640.0f, 360.0f);
  CHECK(motion.dx == 1.0f);
  CHECK(motion.dy == 0.0f);
  CHECK_FALSE(motion.recenter);
}

REX_TEST_CASE("Where the pointer can't warp, motions in turn add up to the motion made",
              "[ui][sdl3][look]") {
  // Before, every motion of a pointer resting right of centre turned right by its distance from the
  // centre, whatever way it moved: the look spun one way without end.
  f32 total = 0.0f;
  f32 x = 1000.0f;
  for (const f32 step : {2.0f, -3.0f, 1.0f, -1.0f}) {
    x += step;
    total += LockedLookMotion(false, x, 360.0f, step, 0.0f, 640.0f, 360.0f).dx;
  }
  CHECK(total == -1.0f);
}

REX_TEST_CASE("The browser build can't warp the pointer", "[ui][sdl3][look]") {
#if defined(__EMSCRIPTEN__)
  CHECK_FALSE(kCanWarpPointer);
#else
  CHECK(kCanWarpPointer);
#endif
}
