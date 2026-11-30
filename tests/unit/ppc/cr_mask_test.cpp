/**
 * @file        tests/unit/ppc/cr_mask_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     CR6 from a vector compare: SetFromFloatMask reads the 4 lane sign bits,
 *              SetFromByteMask the 16 byte sign bits. Both run natively and in the WebAssembly
 *              build, where the vector types are one type (SIMDe's native Wasm SIMD).
 */

#include "rex_test.h"

#include <rex/ppc/context.h>

using rex::ppc::CRRegister;

namespace {

simde__m128i Bytes(unsigned char fill) {
  return simde_mm_set1_epi8(static_cast<char>(fill));
}

}  // namespace

REX_TEST_CASE("SetFromFloatMask sets lt for all lanes and eq for none", "[ppc][cr]") {
  CRRegister cr{};
  cr.SetFromFloatMask(simde_mm_castsi128_ps(Bytes(0xFF)), 0xF);
  CHECK((cr.lt == 1 && cr.gt == 0 && cr.eq == 0 && cr.so == 0));

  cr.SetFromFloatMask(simde_mm_castsi128_ps(Bytes(0x00)), 0xF);
  CHECK((cr.lt == 0 && cr.eq == 1));

  // Only lane 0 true: neither all nor none.
  cr.SetFromFloatMask(simde_mm_castsi128_ps(simde_mm_set_epi32(0, 0, 0, -1)), 0xF);
  CHECK((cr.lt == 0 && cr.eq == 0));
}

REX_TEST_CASE("SetFromByteMask sets lt for all bytes and eq for none", "[ppc][cr]") {
  CRRegister cr{};
  cr.SetFromByteMask(Bytes(0x80), 0xFFFF);
  CHECK((cr.lt == 1 && cr.gt == 0 && cr.eq == 0 && cr.so == 0));

  cr.SetFromByteMask(Bytes(0x7F), 0xFFFF);
  CHECK((cr.lt == 0 && cr.eq == 1));

  // One byte true: neither all nor none.
  cr.SetFromByteMask(simde_mm_set_epi8(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1), 0xFFFF);
  CHECK((cr.lt == 0 && cr.eq == 0));
}
