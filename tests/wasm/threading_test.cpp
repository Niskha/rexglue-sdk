/**
 * @file        tests/wasm/threading_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     Threading behavior specific to the Emscripten build: native Wasm exceptions and
 *              setjmp/longjmp, the refusal of signal based suspend and redirect, and the
 *              thread-fiber-only fiber layer (docs: "Threads" in the port notes).
 */

#include "rex_test.h"

#include <rex/platform/sync.h>
#include <rex/platform/thread.h>
#include <rex/ppc/recompiled_code.h>

#include <atomic>
#include <chrono>
#include <csetjmp>
#include <stdexcept>
#include <thread>

using namespace std::chrono_literals;
using rex::platform::Event;
using rex::platform::Fiber;
using rex::platform::Thread;
using rex::platform::WaitResult;

namespace {

template <typename Predicate>
bool WaitUntil(Predicate ready, std::chrono::milliseconds limit = 5s) {
  const auto deadline = std::chrono::steady_clock::now() + limit;
  while (!ready()) {
    if (std::chrono::steady_clock::now() >= deadline) {
      return false;
    }
    std::this_thread::sleep_for(100us);
  }
  return true;
}

struct SetOnDestroy {
  std::atomic<bool>& flag;
  ~SetOnDestroy() { flag = true; }
};

bool AcceptAnyPc(rex::u64, void*) {
  return true;
}

void NeverCalled() {
  std::abort();
}

}  // namespace

REX_TEST_CASE("A C++ exception thrown and caught on a host thread works under Wasm",
              "[wasm][thread][exceptions]") {
  std::atomic<int> caught{0};
  auto thread = Thread::Create({}, [&] {
    try {
      throw std::runtime_error("expected");
    } catch (const std::runtime_error&) {
      caught = 1;
    }
  });
  REQUIRE(thread != nullptr);
  REQUIRE(rex::platform::Wait(thread.get(), false) == WaitResult::kSuccess);
  REQUIRE(caught.load() == 1);
}

REX_TEST_CASE("Thread::Exit unwinds the thread body and runs its destructors",
              "[wasm][thread][exceptions]") {
  std::atomic<bool> destroyed{false};
  std::atomic<bool> after_exit{false};
  auto thread = Thread::Create({}, [&] {
    SetOnDestroy guard{destroyed};
    Thread::Exit(7);
    after_exit = true;
  });
  REQUIRE(thread != nullptr);
  REQUIRE(rex::platform::Wait(thread.get(), false) == WaitResult::kSuccess);
  REQUIRE(destroyed.load());
  REQUIRE_FALSE(after_exit.load());
}

REX_TEST_CASE("Guest setjmp and LongJump return to the saved point with the value",
              "[wasm][ppc][setjmp]") {
  constexpr rex::u32 kBuffer = 0x70001000;
  volatile int passes = 0;
  const int value = setjmp(rex::ppc::GetJumpBuffer(kBuffer));
  passes = passes + 1;
  if (value == 0) {
    rex::ppc::LongJump(kBuffer, 5);
  }
  REQUIRE(value == 5);
  REQUIRE(passes == 2);
}

REX_TEST_CASE("Suspending or redirecting another thread is refused and it keeps running",
              "[wasm][thread]") {
  std::atomic<bool> stop{false};
  std::atomic<rex::u64> spins{0};
  auto thread = Thread::Create({}, [&] {
    while (!stop.load()) {
      spins.fetch_add(1);
    }
  });
  REQUIRE(thread != nullptr);
  REQUIRE(WaitUntil([&] { return spins.load() > 0; }));

  rex::u32 previous = 99;
  REQUIRE_FALSE(thread->Suspend(&previous));
  REQUIRE(previous == 0);
  REQUIRE_FALSE(thread->SuspendIf(AcceptAnyPc, nullptr));
  REQUIRE_FALSE(thread->Redirect(AcceptAnyPc, nullptr, NeverCalled));

  const rex::u64 seen = spins.load();
  REQUIRE(WaitUntil([&] { return spins.load() > seen; }));
  stop = true;
  REQUIRE(rex::platform::Wait(thread.get(), false) == WaitResult::kSuccess);
}

REX_TEST_CASE("A thread can still suspend itself until another thread resumes it",
              "[wasm][thread]") {
  std::atomic<int> stage{0};
  auto thread = Thread::Create({}, [&] {
    stage = 1;
    Thread::GetCallingThread()->Suspend();
    stage = 2;
  });
  REQUIRE(thread != nullptr);
  REQUIRE(WaitUntil([&] { return stage.load() == 1; }));
  std::this_thread::sleep_for(20ms);
  REQUIRE(stage.load() == 1);
  rex::u32 previous = 0;
  REQUIRE(WaitUntil([&] { return thread->Resume(&previous) && previous == 1; }));
  REQUIRE(rex::platform::Wait(thread.get(), false) == WaitResult::kSuccess);
  REQUIRE(stage.load() == 2);
}

REX_TEST_CASE("A callback queued from another thread runs in the target's alertable wait",
              "[wasm][thread]") {
  auto never = Event::CreateManualResetEvent(false);
  std::atomic<bool> waiting{false};
  std::atomic<bool> ran_on_target{false};
  WaitResult result = WaitResult::kFailed;
  auto thread = Thread::Create({}, [&] {
    waiting = true;
    result = rex::platform::Wait(never.get(), true);
  });
  REQUIRE(thread != nullptr);
  REQUIRE(WaitUntil([&] { return waiting.load(); }));
  std::this_thread::sleep_for(20ms);
  const auto queuer = std::this_thread::get_id();
  thread->QueueUserCallback([&] { ran_on_target = std::this_thread::get_id() != queuer; });
  REQUIRE(rex::platform::Wait(thread.get(), false, 5000ms) == WaitResult::kSuccess);
  REQUIRE(result == WaitResult::kUserCallback);
  REQUIRE(ran_on_target.load());
}

REX_TEST_CASE("A converted thread fiber is current, and creating a fiber is refused",
              "[wasm][fiber]") {
  REQUIRE(Fiber::GetCurrent() == nullptr);
  Fiber* main = Fiber::ConvertCurrentThread();
  REQUIRE(main != nullptr);
  REQUIRE(Fiber::GetCurrent() == main);

  REQUIRE(Fiber::Create(size_t{256} * 1024, [](void*) {}, nullptr) == nullptr);

  // Switching to the running fiber does nothing and keeps it current.
  Fiber::SwitchTo(main);
  REQUIRE(Fiber::GetCurrent() == main);

  main->Destroy();
  REQUIRE(Fiber::GetCurrent() == nullptr);
}
