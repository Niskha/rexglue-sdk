/**
 * @file        tests/unit/base/folded_views_test.cpp
 * @brief       The folded guest view layout used where the host cannot alias memory (Emscripten).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     The fold is compiled on every host so it is checked natively too. It must give two
 *              guest addresses the same host offset exactly when the native view layout
 *              (kViewRanges in src/kernel/memory.cpp) maps them onto the same memory.
 */

#include "rex_test.h"

#include <array>
#include <cstddef>
#include <unordered_map>

#include <rex/memory/mapped_ptr.h>

namespace {

using rex::u32;
using rex::u64;
namespace detail = rex::memory::detail;

// Copy of kViewRanges from src/kernel/memory.cpp: guest range and its native host target, where
// 0x100000000 and up is physical memory.
struct ViewRange {
  u64 start;
  u64 end;  // inclusive
  u64 target;
};
constexpr std::array<ViewRange, 8> kNativeViews{{
    {0x00000000, 0x3FFFFFFF, 0x000000000ull},
    {0x40000000, 0x7EFFFFFF, 0x040000000ull},
    {0x7F000000, 0x7FFFFFFF, 0x100000000ull},
    {0x80000000, 0x8FFFFFFF, 0x080000000ull},
    {0x90000000, 0x9FFFFFFF, 0x080000000ull},
    {0xA0000000, 0xBFFFFFFF, 0x100000000ull},
    {0xC0000000, 0xDFFFFFFF, 0x100000000ull},
    {0xE0000000, 0xFFFFFFFF, 0x100001000ull},
}};

u64 NativeTarget(u32 addr) {
  for (const ViewRange& v : kNativeViews) {
    if (addr >= v.start && addr <= v.end) {
      return v.target + (addr - v.start);
    }
  }
  return ~u64{0};
}

// The folded host offset a native target must land on: physical memory at 0xA0000000.
u64 ExpectedFolded(u64 target) {
  return target >= 0x100000000ull ? 0xA0000000ull + (target - 0x100000000ull) : target;
}

u32 Folded(u32 addr) {
  return addr + detail::FoldedViewOffset(addr);
}

template <typename Fn>
void ForEachPageEdge(Fn&& fn) {
  for (u64 page = 0; page < 0x100000000ull; page += 0x1000) {
    fn(static_cast<u32>(page));
    fn(static_cast<u32>(page + 0xFFF));
  }
}

}  // namespace

REX_TEST_CASE("folded views: the table matches the branch fold", "[base][memory][folded]") {
  bool equal = true;
  ForEachPageEdge([&](u32 addr) {
    equal &= detail::kFoldedViewTable[addr >> 24] == detail::FoldedViewOffset(addr);
  });
  CHECK(equal);
}

REX_TEST_CASE("folded views: reproduce native aliasing on every page edge",
              "[base][memory][folded]") {
  u64 mismatches = 0;
  u32 first = 0;
  ForEachPageEdge([&](u32 addr) {
    if (Folded(addr) != ExpectedFolded(NativeTarget(addr)) && mismatches++ == 0) {
      first = addr;
    }
  });
  INFO("first mismatch at guest 0x" << std::hex << first);
  CHECK(mismatches == 0);
}

REX_TEST_CASE("folded views: unrelated pages never share a host page", "[base][memory][folded]") {
  std::unordered_map<u32, u64> host_to_target;
  bool collision = false;
  for (u64 page = 0; page < 0x100000000ull; page += 0x1000) {
    const u32 addr = static_cast<u32>(page);
    const auto [it, inserted] = host_to_target.emplace(Folded(addr), NativeTarget(addr));
    collision |= !inserted && it->second != NativeTarget(addr);
  }
  CHECK_FALSE(collision);
}

REX_TEST_CASE("folded views: the window bounds every guest byte", "[base][memory][folded]") {
  u64 end = 0;
  ForEachPageEdge([&](u32 addr) { end = std::max<u64>(end, u64{Folded(addr)} + 1); });
  CHECK(end == detail::kFoldedWindowSize);
  CHECK(Folded(0xFFFFFFFFu) == detail::kFoldedWindowSize - 1);
}

REX_TEST_CASE("folded views: boundaries land where documented", "[base][memory][folded]") {
  CHECK(Folded(0x7EFFFFFFu) == 0x7EFFFFFFu);
  CHECK(Folded(0x7F000000u) == 0xA0000000u);
  CHECK(Folded(0x90000000u) == 0x80000000u);
  CHECK(Folded(0xC0000000u) == 0xA0000000u);
  CHECK(Folded(0xE0000000u) == 0xA0001000u);
}

REX_TEST_CASE("folded views: unfolding returns an alias of the original address",
              "[base][memory][folded]") {
  bool aliases = true;
  bool identity_where_unaliased = true;
  ForEachPageEdge([&](u32 addr) {
    const u32 back = detail::UnfoldHostOffset(Folded(addr));
    aliases &= NativeTarget(back) == NativeTarget(addr);
    // Ranges with a single guest name come back unchanged.
    if (addr < 0x7F000000u || (addr >= 0x80000000u && addr < 0x90000000u) ||
        (addr >= 0xA0000000u && addr < 0xC0000000u)) {
      identity_where_unaliased &= back == addr;
    }
  });
  CHECK(aliases);
  CHECK(identity_where_unaliased);
}

REX_TEST_CASE("folded views: reverse translation into its own range returns every page edge",
              "[base][memory][folded]") {
  // The host offset translation produces on this build, folded (32-bit sum) or native.
  const auto host_offset = [](u32 addr) -> std::size_t {
    if constexpr (detail::kFoldedGuestViews) {
      return static_cast<u32>(addr + detail::PhysicalHostOffset(addr));
    } else {
      return static_cast<std::size_t>(addr) + detail::PhysicalHostOffset(addr);
    }
  };
  u32 mismatches = 0;
  u32 first_mismatch = 0;
  ForEachPageEdge([&](u32 addr) {
    if (detail::RemovePhysicalHostOffsetLike(host_offset(addr), addr) != addr) {
      if (mismatches++ == 0) {
        first_mismatch = addr;
      }
    }
  });
  CAPTURE(first_mismatch);
  CHECK(mismatches == 0);
}

REX_TEST_CASE("folded views: a range ranks every fold class separately", "[base][memory][folded]") {
  // Ranges with the same fold offset (0 for virtual, XEX and canonical physical) stay distinct.
  CHECK(detail::FoldedRange(0x7EFFFFFFu) != detail::FoldedRange(0x80000000u));
  CHECK(detail::FoldedRange(0x8FFFFFFFu) != detail::FoldedRange(0xA0000000u));
  CHECK(detail::FoldedRange(0x40000000u) != detail::FoldedRange(0xA0000000u));
  ForEachPageEdge([&](u32 addr) {
    if (detail::FoldedRange(addr) == detail::FoldedRange(addr & 0xFF000000u)) {
      return;
    }
    FAIL_CHECK("a range boundary inside a 16 MiB block at " << addr);
  });
}

REX_TEST_CASE("folded views: reverse translation takes a hint's range only where it reaches",
              "[base][memory][folded]") {
  if constexpr (!detail::kFoldedGuestViews) {
    SKIP("native views each have their own host range; nothing is shared to choose between");
  } else {
    // Physical byte 0x1000, reached at 0xA0001000, 0xC0001000 and 0xE0000000.
    const u32 physical = 0xA0001000u;
    CHECK(detail::RemovePhysicalHostOffsetLike(physical, 0xE0000000u) == 0xE0000000u);
    CHECK(detail::RemovePhysicalHostOffsetLike(physical, 0xC0000000u) == 0xC0001000u);
    CHECK(detail::RemovePhysicalHostOffsetLike(physical, 0xA0000000u) == 0xA0001000u);
    CHECK(detail::RemovePhysicalHostOffsetLike(physical, 0x7F000000u) == 0x7F001000u);
    // Physical byte 0x800: the 0xE0000000 view starts at 0x1000 and does not reach it.
    CHECK(detail::RemovePhysicalHostOffsetLike(0xA0000800u, 0xE0000000u) == 0xA0000800u);
    // A virtual hint does not claim a physical byte, and a physical hint not a virtual one.
    CHECK(detail::RemovePhysicalHostOffsetLike(physical, 0x40000000u) == 0xA0001000u);
    CHECK(detail::RemovePhysicalHostOffsetLike(0x40001000u, 0xE0000000u) == 0x40001000u);
    // The XEX image and its alias.
    CHECK(detail::RemovePhysicalHostOffsetLike(0x82000000u, 0x90000000u) == 0x92000000u);
    CHECK(detail::RemovePhysicalHostOffsetLike(0x82000000u, 0xA0000000u) == 0x82000000u);
    // The top 4 KiB of the 0xE0000000 view has no alias.
    CHECK(detail::RemovePhysicalHostOffsetLike(0xC0000010u, 0x90000000u) == 0xFFFFF010u);
  }
}
