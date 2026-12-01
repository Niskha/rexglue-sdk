/**
 * @file        tests/wasm/sdl_threads_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     SDL in the Emscripten build is thread safe. SDL builds without threads there unless
 *              asked (thirdparty/CMakeLists.txt sets SDL_PTHREADS), and then its mutexes do
 *              nothing: in the browser the UI thread's event queue was corrupted by a wakeup event
 *              pushed from another thread while it waited, and every later wait ran to its timeout.
 */

#include "rex_test.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <thread>
#include <vector>

REX_TEST_CASE("SDL mutexes exclude another thread", "[wasm][sdl]") {
  SDL_Mutex* mutex = SDL_CreateMutex();
  REQUIRE(mutex != nullptr);
  SDL_LockMutex(mutex);
  bool other_got_it = true;
  std::thread([&] {
    other_got_it = SDL_TryLockMutex(mutex);
    if (other_got_it) {
      SDL_UnlockMutex(mutex);
    }
  }).join();
  CHECK_FALSE(other_got_it);
  SDL_UnlockMutex(mutex);

  bool other_got_it_after_unlock = false;
  std::thread([&] {
    other_got_it_after_unlock = SDL_TryLockMutex(mutex);
    if (other_got_it_after_unlock) {
      SDL_UnlockMutex(mutex);
    }
  }).join();
  CHECK(other_got_it_after_unlock);
  SDL_DestroyMutex(mutex);
}

REX_TEST_CASE("SDL's event queue keeps every event pushed from other threads", "[wasm][sdl]") {
  REQUIRE(SDL_InitSubSystem(SDL_INIT_EVENTS));
  const Uint32 type = SDL_RegisterEvents(1);
  REQUIRE(type != 0);
  SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);

  constexpr int kPushers = 4;
  constexpr int kEach = 5000;
  std::atomic<int> pushed{0};
  std::atomic<int> refused{0};
  std::vector<std::thread> pushers;
  for (int p = 0; p < kPushers; ++p) {
    pushers.emplace_back([&, p] {
      for (int i = 0; i < kEach; ++i) {
        SDL_Event event{};
        event.type = type;
        event.user.code = p;
        if (SDL_PushEvent(&event)) {
          pushed.fetch_add(1, std::memory_order_relaxed);
        } else {
          refused.fetch_add(1, std::memory_order_relaxed);
        }
      }
    });
  }

  // Taken off the queue meanwhile, as the UI thread does while others push.
  int received = 0;
  const auto drain = [&] {
    SDL_Event event;
    while (SDL_PeepEvents(&event, 1, SDL_GETEVENT, type, type) > 0) {
      ++received;
    }
  };
  while (pushed.load() + refused.load() < kPushers * kEach) {
    drain();
  }
  for (std::thread& pusher : pushers) {
    pusher.join();
  }
  drain();

  CHECK(refused.load() == 0);
  CHECK(received == pushed.load());
  CHECK(received == kPushers * kEach);
  CHECK(SDL_PeepEvents(nullptr, 0, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 0);

  // The queue still works: an event pushed now comes back.
  SDL_Event event{};
  event.type = type;
  REQUIRE(SDL_PushEvent(&event));
  SDL_Event back{};
  CHECK(SDL_PeepEvents(&back, 1, SDL_GETEVENT, type, type) == 1);
  SDL_QuitSubSystem(SDL_INIT_EVENTS);
}
