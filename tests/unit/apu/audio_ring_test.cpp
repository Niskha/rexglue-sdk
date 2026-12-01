/**
 * @file        tests/unit/apu/audio_ring_test.cpp
 * @brief       The browser audio driver's ring between its feeder thread and the audio worklet
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include "rex_test.h"

#include <atomic>
#include <thread>
#include <vector>

#include "apu/webaudio/audio_ring.h"

using rex::apu::webaudio::AudioRing;

namespace {

// Interleaved stereo frames whose samples encode their frame number and channel.
std::vector<float> Frames(uint32_t first, uint32_t count) {
  std::vector<float> out;
  for (uint32_t i = 0; i < count; ++i) {
    out.push_back(static_cast<float>(first + i));
    out.push_back(-static_cast<float>(first + i));
  }
  return out;
}

}  // namespace

REX_TEST_CASE("audio ring: frames come out planar, in order", "[apu][webaudio]") {
  AudioRing ring(8, 2);
  REQUIRE(ring.Write(Frames(0, 5).data(), 5) == 5);
  CHECK(ring.Readable() == 5);
  CHECK(ring.Writable() == 3);
  std::vector<float> planar(2 * 4);
  CHECK(ring.ReadPlanar(planar.data(), 4) == 4);
  CHECK(planar == std::vector<float>{0, 1, 2, 3, -0.0f, -1, -2, -3});
  CHECK(ring.Readable() == 1);
}

REX_TEST_CASE("audio ring: a short read is padded with silence", "[apu][webaudio]") {
  AudioRing ring(8, 2);
  ring.Write(Frames(10, 2).data(), 2);
  std::vector<float> planar(2 * 4, 99.0f);
  CHECK(ring.ReadPlanar(planar.data(), 4) == 2);
  CHECK(planar == std::vector<float>{10, 11, 0, 0, -10, -11, 0, 0});
  CHECK(ring.ReadPlanar(planar.data(), 4) == 0);
  CHECK(planar == std::vector<float>(8, 0.0f));
}

REX_TEST_CASE("audio ring: a full ring takes no more, and wraps around", "[apu][webaudio]") {
  AudioRing ring(4, 2);
  CHECK(ring.Write(Frames(0, 6).data(), 6) == 4);
  CHECK(ring.Writable() == 0);
  std::vector<float> planar(2 * 3);
  ring.ReadPlanar(planar.data(), 3);
  CHECK(ring.Write(Frames(4, 3).data(), 3) == 3);  // wraps past the end
  std::vector<float> rest(2 * 4);
  CHECK(ring.ReadPlanar(rest.data(), 4) == 4);
  CHECK(rest == std::vector<float>{3, 4, 5, 6, -3, -4, -5, -6});
}

REX_TEST_CASE("audio ring: zero sizes are clamped", "[apu][webaudio]") {
  AudioRing ring(0, 0);
  CHECK(ring.capacity() == 1);
  CHECK(ring.channels() == 1);
  float one = 7.0f;
  CHECK(ring.Write(&one, 1) == 1);
  CHECK(ring.Write(&one, 1) == 0);
}

REX_TEST_CASE("audio ring: a producer and a consumer thread", "[apu][webaudio]") {
  AudioRing ring(256, 2);
  constexpr uint32_t kTotal = 200000;
  std::thread producer([&] {
    uint32_t next = 0;
    while (next < kTotal) {
      const uint32_t count = std::min<uint32_t>(64, kTotal - next);
      const auto frames = Frames(next, count);
      next += ring.Write(frames.data(), count);
      std::this_thread::yield();
    }
  });
  uint32_t expected = 0;
  bool ordered = true;
  std::vector<float> planar(2 * 128);
  while (expected < kTotal) {
    const uint32_t got = ring.ReadPlanar(planar.data(), 128);
    for (uint32_t i = 0; i < got; ++i) {
      ordered = ordered && planar[i] == static_cast<float>(expected + i) &&
                planar[128 + i] == -static_cast<float>(expected + i);
    }
    expected += got;
  }
  producer.join();
  CHECK(ordered);
  CHECK(ring.Readable() == 0);
}
