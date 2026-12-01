/**
 * @file        apu/webaudio/webaudio_audio_driver.h
 * @brief       The browser audio driver (Web Audio, a Wasm Audio Worklet) and its provider
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * Emscripten only. The audio system's fill takes its mixer locks and runs the streams' played
 * callbacks, which may wait; neither the page's main thread (where SDL's Emscripten audio runs it,
 * from a ScriptProcessorNode) nor the browser's audio thread may wait. So a feeder thread of this
 * driver calls the fill and keeps an AudioRing a few periods ahead, and a Wasm Audio Worklet only
 * copies from the ring, on the browser's audio thread, with atomics and no locks.
 */

#pragma once

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

#include <rex/apu/audio_driver.h>
#include <rex/driver_context.h>
#include <rex/driver_module.h>
#include <rex/driver_registration.h>

#include "apu/webaudio/audio_ring.h"

namespace rex::apu::webaudio {

struct AudioSampleFrameView;

/** Plays stereo at 48 kHz through an AudioContext and a Wasm Audio Worklet node. */
class WebAudioDriver final : public IAudioDriver {
 public:
  WebAudioDriver();
  ~WebAudioDriver() override;

  std::string_view GetName() const override;
  [[nodiscard]] Result<void> Initialize(IDriverContext& context) override;
  void Shutdown() override;

  [[nodiscard]] Result<u32> OpenDevice(u32 channels, AudioFill fill) override;
  void CloseDevice() override;
  bool IsDeviceLost() const override;

  // The steps that run on the page's main thread and the browser's audio thread (the .cpp).
  void StartOnMainThread();
  void StopOnMainThread();
  void OnWorkletThreadStarted(bool success);
  void OnProcessorCreated(bool success);
  bool Process(int numOutputs, AudioSampleFrameView* outputs);

 private:
  void Feed();
  void RunOnMainThread(void (*step)(void*));

  AudioRing ring_;
  AudioFill fill_;
  std::thread feeder_;
  std::atomic<bool> running_{false};
  std::atomic<bool> active_{false};
  std::atomic<uint64_t> frames_played_{0};
  std::atomic<uint64_t> frames_short_{0};
  std::unique_ptr<uint8_t[]> worklet_stack_;
  int context_ = 0;
  int node_ = 0;
};

/** The module that registers the browser audio driver under the name "webaudio". */
class WebAudioProvider final : public IModule, public IDriverModule {
 public:
  REX_MODULE_SERVES(::rex::IDriverModule)

  std::string_view GetName() const override;
  [[nodiscard]] Result<void> Connect(IInterfaceFactory& factory) override;
  void Disconnect() override;
  [[nodiscard]] Result<void> Init() override;
  void Shutdown() override;
  IInterface* QueryInterface(std::string_view name, u32 version) override {
    return FindModuleInterface<IDriverModule>(*this, name, version);
  }
  std::span<const DriverRegistration> GetDrivers() const override;
};

}  // namespace rex::apu::webaudio
