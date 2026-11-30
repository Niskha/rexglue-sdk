/**
 * @file        tests/unit/kernel/guest_host_stack_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     kernel.guest_host_stack_kib sizes the host stack of every guest thread.
 */

#include "rex_test.h"

#include <pthread.h>

#include <atomic>

#include <rex/kernel/kernel_settings.h>
#include <rex/kernel/title_runtime.h>
#include <rex/setting.h>

#include "kernel_fixture.h"

using rex::test::Caller;
using rex::test::KernelFixture;

namespace {

size_t CurrentStackSize() {
  pthread_attr_t attr;
  if (pthread_getattr_np(pthread_self(), &attr) != 0) {
    return 0;
  }
  size_t size = 0;
  pthread_attr_getstacksize(&attr, &size);
  pthread_attr_destroy(&attr);
  return size;
}

size_t GuestThreadStackSize(KernelFixture& fixture) {
  std::atomic<size_t> size{0};
  fixture.RunOnGuestThread([&size](Caller& c) {
    const rex::u32 thread = c.Spawn([&size](Caller&) { size = CurrentStackSize(); });
    rex::test::Join(c, thread);
  });
  return size.load();
}

}  // namespace

REX_TEST_CASE("A guest thread gets the platform's default host stack", "[kernel][threads]") {
  // 1 MiB in the browser build, where stacks come out of linear memory; 16 MiB natively.
  constexpr size_t kExpected = REX_PLATFORM_EMSCRIPTEN ? 1024u * 1024 : 16u * 1024 * 1024;
  KernelFixture fixture;
  CHECK(size_t{fixture.GetRuntime().GetKernelSettings().guest_host_stack_kib.Get()} * 1024 ==
        kExpected);
  const size_t size = GuestThreadStackSize(fixture);
  CHECK(size >= kExpected);
  CHECK(size < kExpected + 1024u * 1024);
}

REX_TEST_CASE("kernel.guest_host_stack_kib sets the host stack of guest threads",
              "[kernel][threads]") {
  KernelFixture fixture;
  auto& setting = fixture.GetRuntime().GetKernelSettings().guest_host_stack_kib;
  REQUIRE(setting.Set(rex::SettingLayer::kTitle, 512));
  const size_t size = GuestThreadStackSize(fixture);
  // Settings outlive a fixture in one test process, so the default comes back for later tests.
  CHECK(setting.Reset());
  CHECK(size >= 512u * 1024);
  CHECK(size < 1024u * 1024);
}
