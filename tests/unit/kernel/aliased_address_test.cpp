/**
 * @file        tests/unit/kernel/aliased_address_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     Guest addresses in aliased views (the XEX alias at 0x90000000, the physical views
 *              at 0xA0000000, 0xC0000000 and 0xE0000000, GPU writeback at 0x7F000000) must come
 *              back from the host exactly as the guest gave them. Natively every view has its own
 *              host range, so this holds trivially; with folded views (the browser build) aliases
 *              share host bytes and plain reverse translation gives the canonical alias. These
 *              tests pin the paths that keep the guest's address: pointer results of native
 *              functions, guest lists, APC delivery and XAM results.
 */

#include "rex_test.h"

#include <atomic>
#include <cstddef>

#include <rex/kernel/function_dispatcher.h>
#include <rex/kernel/heap.h>
#include <rex/kernel/types/list.h>
#include <rex/memory/mapped_ptr.h>
#include <rex/ppc/call.h>

#include "kernel_fixture.h"
#include "kernel/title_state.h"

using rex::u32;
using rex::test::Caller;
using rex::test::KernelFixture;

namespace {

/** A guest physical allocation and the 0xA0000000 alias of the same bytes. */
struct PhysicalBlock {
  u32 view_e0;
  u32 view_a0;
};

PhysicalBlock AllocPhysical(rex::kernel::GuestAddressSpace& memory, u32 size) {
  rex::kernel::BaseHeap* heap = memory.LookupHeapByType(true, 4096);
  REQUIRE(heap != nullptr);
  u32 address = 0;
  REQUIRE(heap->Alloc(
      size, 0x1000, rex::kernel::kMemoryAllocationReserve | rex::kernel::kMemoryAllocationCommit,
      rex::kernel::kMemoryProtectRead | rex::kernel::kMemoryProtectWrite, false, &address));
  REQUIRE(address >= 0xE0000000);
  const u32 physical = (address & 0x1FFFFFFF) + 0x1000;
  return {address, 0xA0000000 + physical};
}

u32 KThread(Caller& c) {
  return c.Load32(c.GetContext().r13.u32 + 0x100);
}

char* Plus16(char* pointer) {
  return pointer + 16;
}

char* SecondPlus4(char* first, char* second) {
  (void)first;
  return second + 4;
}

char* MappedPlus8(rex::memory::MappedPtr<void> pointer) {
  return static_cast<char*>(pointer.GetHostPtr()) + 8;
}

char* AlwaysNull(char* pointer) {
  (void)pointer;
  return nullptr;
}

/** One guest address in every range, each 16 bytes or more below the end of its range. */
constexpr u32 kAddressInEveryRange[] = {
    0x40001000u, 0x7F001000u, 0x82001000u, 0x92001000u,
    0xA0002000u, 0xC0002000u, 0xE0001000u, 0xFFFFF010u,
};

alignas(64) rex::u8 g_unused_base[16] = {};

struct ListedObject {
  rex::be_u32 value;
  rex::kernel::X_LIST_ENTRY entry;
};
using ObjectList = rex::kernel::X_TYPED_LIST<ListedObject, offsetof(ListedObject, entry)>;

}  // namespace

REX_TEST_CASE("A pointer a native function derives from its argument returns in the same view",
              "[kernel][aliased]") {
  for (const u32 address : kAddressInEveryRange) {
    CAPTURE(address);
    PPCContext ctx{};
    ctx.r3.u64 = address;
    rex::ppc::GuestToHostThunk<&Plus16>(ctx, g_unused_base);
    CHECK(ctx.r3.u32 == address + 16);

    ctx = {};
    ctx.r3.u64 = address;
    rex::ppc::GuestToHostThunk<&MappedPlus8>(ctx, g_unused_base);
    CHECK(ctx.r3.u32 == address + 8);
  }
}

REX_TEST_CASE("A pointer result takes the view of the argument it derives from, not the first",
              "[kernel][aliased]") {
  for (const u32 address : kAddressInEveryRange) {
    CAPTURE(address);
    PPCContext ctx{};
    ctx.r3.u64 = 0x40000000u;
    ctx.r4.u64 = address;
    rex::ppc::GuestToHostThunk<&SecondPlus4>(ctx, g_unused_base);
    CHECK(ctx.r3.u32 == address + 4);
  }
}

REX_TEST_CASE("A null pointer result is returned as 0", "[kernel][aliased]") {
  PPCContext ctx{};
  ctx.r3.u64 = 0xE0001000u;
  rex::ppc::GuestToHostThunk<&AlwaysNull>(ctx, g_unused_base);
  CHECK(ctx.r3.u64 == 0);
}

REX_TEST_CASE(
    "A guest list with its head in physical memory iterates and links by the guest's "
    "addresses",
    "[kernel][aliased][list]") {
  KernelFixture fixture;
  rex::kernel::GuestAddressSpace& memory = *StateOf(fixture.GetRuntime()).GetAddressSpace();
  for (const bool through_alias : {false, true}) {
    CAPTURE(through_alias);
    const PhysicalBlock block = AllocPhysical(memory, 0x1000);
    // The guest may reach the same bytes through either view; the list must keep the one it used.
    const u32 base = through_alias ? block.view_a0 : block.view_e0;
    const u32 head_guest = base;
    const u32 first_guest = base + 0x100;
    auto* head = memory.TranslateVirtual<ObjectList*>(head_guest);
    auto* first = memory.TranslateVirtual<ListedObject*>(first_guest);
    rex::kernel::InitializeListHead(head, head_guest);

    int count = 0;
    for ([[maybe_unused]] ListedObject& object : head->IterateForward(&memory)) {
      if (++count > 4) {
        break;
      }
    }
    CHECK(count == 0);
    CHECK(head->empty(&memory));

    first->value = 0x1234;
    head->InsertTail(first, first_guest, &memory);
    CHECK(head->flink_ptr == first_guest + offsetof(ListedObject, entry));
    CHECK(first->entry.flink_ptr == head_guest);
    CHECK(first->entry.blink_ptr == head_guest);
    CHECK(head->HeadObjectAddress() == first_guest);

    // An entry linked by host pointer elsewhere in guest memory still links back to the head as
    // the guest addressed it.
    rex::kernel::BaseHeap* virtual_heap = memory.LookupHeap(0x10000000);
    REQUIRE(virtual_heap != nullptr);
    u32 second_guest = 0;
    REQUIRE(virtual_heap->Alloc(
        0x1000, 0x1000,
        rex::kernel::kMemoryAllocationReserve | rex::kernel::kMemoryAllocationCommit,
        rex::kernel::kMemoryProtectRead | rex::kernel::kMemoryProtectWrite, false, &second_guest));
    auto* second = memory.TranslateVirtual<ListedObject*>(second_guest);
    second->value = 0x5678;
    rex::kernel::InsertTailList(head, &second->entry, &memory);
    CHECK(second->entry.flink_ptr == head_guest);
    CHECK(second->entry.blink_ptr == first_guest + offsetof(ListedObject, entry));

    count = 0;
    rex::u32 values[2] = {};
    for (ListedObject& object : head->IterateForward(&memory)) {
      if (count < 2) {
        values[count] = object.value;
      }
      if (++count > 4) {
        break;
      }
    }
    CHECK(count == 2);
    CHECK(values[0] == 0x1234);
    CHECK(values[1] == 0x5678);
    CHECK(virtual_heap->Release(second_guest));
  }
}

REX_TEST_CASE("An APC in physical memory reaches its kernel routine at the guest's address",
              "[kernel][aliased][apc]") {
  static std::atomic<u32> g_delivered_apc;
  KernelFixture fixture;
  rex::kernel::GuestAddressSpace& memory = *StateOf(fixture.GetRuntime()).GetAddressSpace();
  for (const bool through_alias : {false, true}) {
    CAPTURE(through_alias);
    const PhysicalBlock block = AllocPhysical(memory, 0x1000);
    const u32 apc = through_alias ? block.view_a0 : block.view_e0;
    g_delivered_apc = 0;
    fixture.RunOnGuestThread([apc](Caller& c) {
      auto* dispatcher = StateOf(c.GetRuntime()).GetFunctionDispatcher();
      const u32 kernel_routine = dispatcher->AllocateThunk(
          +[](PPCContext& ctx, rex::u8*) {
            g_delivered_apc = ctx.r3.u32;
            ctx.r3.u64 = 0;
          },
          0);
      // A normal routine makes it a user mode APC, which an alertable wait delivers.
      const u32 normal_routine =
          dispatcher->AllocateThunk(+[](PPCContext& ctx, rex::u8*) { ctx.r3.u64 = 0; }, 0);
      c.Kernel("KeInitializeApc", {apc, KThread(c), kernel_routine, 0, normal_routine, 1, 0});
      REQUIRE(c.Kernel("KeInsertQueueApc", {apc, 0, 0, 0}) == 1);
      c.Kernel("KeDelayExecutionThread", {1, 1, c.AllocQuad(-10000)});
    });
    CHECK(g_delivered_apc.load() == apc);
  }
}

REX_TEST_CASE("A profile read into physical memory points its settings at the guest's buffer",
              "[kernel][aliased][xam]") {
  KernelFixture fixture;
  rex::kernel::GuestAddressSpace& memory = *StateOf(fixture.GetRuntime()).GetAddressSpace();
  const PhysicalBlock block = AllocPhysical(memory, 0x1000);
  for (const u32 buffer : {block.view_e0, block.view_a0}) {
    CAPTURE(buffer);
    fixture.RunOnGuestThread([buffer](Caller& c) {
      const u32 setting_ids = c.Alloc(4);
      c.Store32(setting_ids, 0x10040003);
      const u32 size_ptr = c.Alloc(4);
      c.Store32(size_ptr, 0x200);
      REQUIRE(c.XAM("XamUserReadProfileSettings",
                    {0, 0, 0, 0, 1, setting_ids, size_ptr, buffer, 0}) == 0);
      CHECK(c.Load32(buffer) == 1);
      CHECK(c.Load32(buffer + 4) == buffer + 8);
    });
  }
}
