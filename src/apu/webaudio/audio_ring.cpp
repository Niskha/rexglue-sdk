/**
 * @file        apu/webaudio/audio_ring.cpp
 * @brief       A single-producer, single-consumer ring of audio frames
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include "apu/webaudio/audio_ring.h"

#include <algorithm>
#include <cstring>

namespace rex::apu::webaudio {

AudioRing::AudioRing(uint32_t capacity_frames, uint32_t channels)
    : data_(static_cast<size_t>(std::max(capacity_frames, 1u)) * std::max(channels, 1u)),
      capacity_(std::max(capacity_frames, 1u)),
      channels_(std::max(channels, 1u)) {}

uint32_t AudioRing::Readable() const {
  return static_cast<uint32_t>(written_.load(std::memory_order_acquire) -
                               read_.load(std::memory_order_acquire));
}

uint32_t AudioRing::Writable() const {
  return capacity_ - Readable();
}

uint32_t AudioRing::Write(const float* interleaved, uint32_t frames) {
  const uint64_t written = written_.load(std::memory_order_relaxed);
  const uint64_t read = read_.load(std::memory_order_acquire);
  const uint32_t room = capacity_ - static_cast<uint32_t>(written - read);
  const uint32_t count = std::min(frames, room);
  for (uint32_t done = 0; done < count;) {
    const uint32_t at = static_cast<uint32_t>((written + done) % capacity_);
    const uint32_t run = std::min(count - done, capacity_ - at);
    std::memcpy(data_.data() + static_cast<size_t>(at) * channels_,
                interleaved + static_cast<size_t>(done) * channels_,
                static_cast<size_t>(run) * channels_ * sizeof(float));
    done += run;
  }
  written_.store(written + count, std::memory_order_release);
  return count;
}

uint32_t AudioRing::ReadPlanar(float* planar, uint32_t frames) {
  const uint64_t read = read_.load(std::memory_order_relaxed);
  const uint64_t written = written_.load(std::memory_order_acquire);
  const uint32_t count = std::min(frames, static_cast<uint32_t>(written - read));
  for (uint32_t i = 0; i < count; ++i) {
    const float* frame = data_.data() + static_cast<size_t>((read + i) % capacity_) * channels_;
    for (uint32_t c = 0; c < channels_; ++c) {
      planar[static_cast<size_t>(c) * frames + i] = frame[c];
    }
  }
  for (uint32_t c = 0; c < channels_; ++c) {
    std::fill_n(planar + static_cast<size_t>(c) * frames + count, frames - count, 0.0f);
  }
  read_.store(read + count, std::memory_order_release);
  return count;
}

}  // namespace rex::apu::webaudio
