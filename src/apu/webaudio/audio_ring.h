/**
 * @file        apu/webaudio/audio_ring.h
 * @brief       A single-producer, single-consumer ring of audio frames
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * Carries mixed audio from the web audio driver's feeder thread to the browser's audio thread
 * (an AudioWorklet), which must never wait on a lock: the two only share atomic counters. Kept
 * free of Emscripten so it can be tested natively.
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace rex::apu::webaudio {

class AudioRing {
 public:
  /** A ring of capacity_frames frames of channels interleaved floats. */
  AudioRing(uint32_t capacity_frames, uint32_t channels);

  uint32_t capacity() const { return capacity_; }
  uint32_t channels() const { return channels_; }

  /** Frames waiting to be read. Either side may ask. */
  uint32_t Readable() const;

  /** Frames that fit. Either side may ask. */
  uint32_t Writable() const;

  /** Producer: appends up to `frames` interleaved frames; returns how many fitted. */
  uint32_t Write(const float* interleaved, uint32_t frames);

  /**
   * Consumer: fills `frames` frames of planar output (channel c at planar + c * frames) with the
   * oldest frames, and silence where the ring runs out; returns the frames that came from the ring.
   */
  uint32_t ReadPlanar(float* planar, uint32_t frames);

 private:
  std::vector<float> data_;
  const uint32_t capacity_;
  const uint32_t channels_;
  // Frames written and read since the start; their difference is what is waiting.
  std::atomic<uint64_t> written_{0};
  std::atomic<uint64_t> read_{0};
};

}  // namespace rex::apu::webaudio
