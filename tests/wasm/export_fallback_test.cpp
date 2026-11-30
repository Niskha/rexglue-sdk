/**
 * @file        tests/wasm/export_fallback_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     With modules linked into the executable (REX_STATIC_MODULES), the kernel's fallback
 *              definitions of export symbols are weak, so a title's own function of the same name
 *              wins (rex/platform.h). This file plays the title: it defines two such symbols, one
 *              the kernel stubs and one it forwards, which would not link if the fallbacks were
 *              strong.
 */

#include "rex_test.h"

#include <algorithm>
#include <atomic>

#include <rex/kernel/export.h>
#include <rex/ppc/context.h>

namespace {
std::atomic<int> g_stub_calls{0};
std::atomic<int> g_forward_calls{0};
}  // namespace

// What generated code defines for a statically linked XDK routine: the original entry point.
extern "C" void __imp__D3DDevice_Clear(PPCContext& ctx, rex::u8*) {
  g_stub_calls.fetch_add(1);
  ctx.r3.u64 = 0x1234;
}

extern "C" void __imp__CopyFileA(PPCContext& ctx, rex::u8*) {
  g_forward_calls.fetch_add(1);
  ctx.r3.u64 = 0x5678;
}

namespace {

const rex::kernel::ExportEntry* FindXAMExport(std::string_view name) {
  const auto table = rex::kernel::GetExports(rex::kernel::ExportModule::kXAM);
  const auto it = std::ranges::find(table, name, &rex::kernel::ExportEntry::name);
  return it == table.end() ? nullptr : &*it;
}

}  // namespace

REX_TEST_CASE("A title's own definition replaces the kernel's export stub of the same name",
              "[wasm][static_modules]") {
  const rex::kernel::ExportEntry* entry = FindXAMExport("D3DDevice_Clear");
  REQUIRE(entry != nullptr);
  REQUIRE(entry->fn == &__imp__D3DDevice_Clear);
  PPCContext ctx{};
  entry->fn(ctx, nullptr);
  CHECK(g_stub_calls.load() == 1);
  CHECK(ctx.r3.u64 == 0x1234);
}

REX_TEST_CASE("A title's own definition replaces the kernel's XAM forwarder of the same name",
              "[wasm][static_modules]") {
  const rex::kernel::ExportEntry* entry = FindXAMExport("CopyFileA");
  REQUIRE(entry != nullptr);
  REQUIRE(entry->fn == &__imp__CopyFileA);
  PPCContext ctx{};
  entry->fn(ctx, nullptr);
  CHECK(g_forward_calls.load() == 1);
  CHECK(ctx.r3.u64 == 0x5678);
}
