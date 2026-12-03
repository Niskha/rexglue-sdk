/**
 * @file        ui/sdl3/look_motion.h
 * @brief       How far a mouse motion turns a locked pointer's look when relative mode is off
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *              All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <rex/types.h>

namespace rex::ui {

/**
 * Whether the platform can move the pointer itself. A browser can't: SDL_WarpMouseInWindow does
 * nothing there, so a pointer can't be held at the window's centre.
 */
#if defined(__EMSCRIPTEN__)
inline constexpr bool kCanWarpPointer = false;
#else
inline constexpr bool kCanWarpPointer = true;
#endif

/** A motion's turn, and whether the pointer goes back to the centre after it. */
struct LookMotion {
  f32 dx = 0.0f;
  f32 dy = 0.0f;
  bool recenter = false;
};

/**
 * The turn of one motion while the pointer is locked but SDL's relative mode couldn't be had
 * (SDL refuses it while the pointer is outside the window).
 *
 * Where the pointer can be warped, the turn is how far it went from the window's centre, and it is
 * put back there after each motion. Where it can't (a browser), measuring from the centre would
 * read a pointer resting off centre as a large turn on every motion, however small, and spin the
 * look towards it without end: the turn is the motion itself instead.
 *
 * @param can_warp Whether the pointer can be put back at the centre (kCanWarpPointer).
 * @param x, y The pointer's position, in window coordinates.
 * @param xrel, yrel The motion since the last position, in window coordinates.
 * @param center_x, center_y The window's centre.
 */
inline LookMotion LockedLookMotion(bool can_warp, f32 x, f32 y, f32 xrel, f32 yrel, f32 center_x,
                                   f32 center_y) {
  if (!can_warp) {
    return {xrel, yrel, false};
  }
  const f32 dx = x - center_x;
  const f32 dy = y - center_y;
  return {dx, dy, dx != 0.0f || dy != 0.0f};
}

}  // namespace rex::ui
