/**
 * @file        apu/webaudio/webaudio_audio_driver.cpp
 * @brief       The browser audio driver (Web Audio, a Wasm Audio Worklet) and its provider
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include "apu/webaudio/webaudio_audio_driver.h"

#include <emscripten/emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>
#include <emscripten/webaudio.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

#include <rex/logging/log_category.h>

namespace rex::apu::webaudio {

// The worklet's view of an output, as Emscripten's AudioSampleFrame (kept out of the header).
struct AudioSampleFrameView : AudioSampleFrame {};

namespace {

constexpr uint32_t kChannels = 2;
// The ring holds about 170 ms; the feeder keeps it about 43 ms full (2048 frames) while the
// worklet consumes. A fill is one mix period of the audio system (256 frames).
constexpr uint32_t kRingFrames = 8192;
constexpr uint32_t kTargetFrames = 2048;
constexpr uint32_t kChunkFrames = kAudioChannelSamples;
constexpr uint32_t kWorkletStackBytes = 64 * 1024;
// No frames consumed for this long means the AudioContext isn't running (suspended until the
// user's first input, or a tab in the background): the feeder then pulls at the wall clock's rate
// and drops the samples, so the game's audio keeps moving, as SDL's silence timer does.
constexpr auto kStalledAfter = std::chrono::milliseconds(150);

std::unique_ptr<IDriver> CreateDriver() {
  return std::make_unique<WebAudioDriver>();
}

constexpr std::array<DriverRegistration, 1> kDrivers = {
    DriverRegistration{DriverType::kAudio, "webaudio", {}, &CreateDriver}};

// Resumes the context at the user's first key, mouse or touch input (browsers start it suspended).
EM_JS_DEPS(rexwebaudio, "$autoResumeAudioContext,$emscriptenGetAudioObject");
EM_JS(void, rex_webaudio_auto_resume, (int context),
      { autoResumeAudioContext(emscriptenGetAudioObject(context)); });

void StartOnMain(void* driver) {
  static_cast<WebAudioDriver*>(driver)->StartOnMainThread();
}

void StopOnMain(void* driver) {
  static_cast<WebAudioDriver*>(driver)->StopOnMainThread();
}

void WorkletThreadStarted(EMSCRIPTEN_WEBAUDIO_T, bool success, void* driver) {
  static_cast<WebAudioDriver*>(driver)->OnWorkletThreadStarted(success);
}

void ProcessorCreated(EMSCRIPTEN_WEBAUDIO_T, bool success, void* driver) {
  static_cast<WebAudioDriver*>(driver)->OnProcessorCreated(success);
}

bool ProcessAudio(int, const AudioSampleFrame*, int numOutputs, AudioSampleFrame* outputs, int,
                  const AudioParamFrame*, void* driver) {
  return static_cast<WebAudioDriver*>(driver)->Process(numOutputs,
                                                       static_cast<AudioSampleFrameView*>(outputs));
}

}  // namespace

WebAudioDriver::WebAudioDriver() : ring_(kRingFrames, kChannels) {}

void WebAudioDriver::RunOnMainThread(void (*step)(void*)) {
  if (emscripten_is_main_runtime_thread()) {
    step(this);
    return;
  }
  emscripten_proxy_sync(emscripten_proxy_get_system_queue(), emscripten_main_runtime_thread_id(),
                        step, this);
}

WebAudioDriver::~WebAudioDriver() {
  CloseDevice();
}

std::string_view WebAudioDriver::GetName() const {
  return "webaudio";
}

Result<void> WebAudioDriver::Initialize(IDriverContext&) {
  return Ok();
}

void WebAudioDriver::Shutdown() {
  CloseDevice();
}

Result<u32> WebAudioDriver::OpenDevice(u32, AudioFill fill) {
  CloseDevice();
  fill_ = std::move(fill);
  // The context and the worklet are made on the page's main thread, which owns Web Audio; the
  // node starts asking for frames once both are ready and the context runs.
  RunOnMainThread(&StartOnMain);
  if (context_ == 0) {
    fill_ = nullptr;
    return Err<u32>(ErrorCategory::kPlatform, "this browser has no Web Audio (AudioContext)");
  }
  running_ = true;
  feeder_ = std::thread([this] { Feed(); });
  return kChannels;
}

void WebAudioDriver::CloseDevice() {
  running_ = false;
  if (feeder_.joinable()) {
    feeder_.join();
  }
  if (context_ != 0) {
    active_ = false;
    RunOnMainThread(&StopOnMain);
  }
  fill_ = nullptr;
}

bool WebAudioDriver::IsDeviceLost() const {
  return false;
}

void WebAudioDriver::StartOnMainThread() {
  EmscriptenWebAudioCreateAttributes attributes = {};
  attributes.latencyHint = "interactive";
  attributes.sampleRate = kAudioSampleRate;
  context_ = emscripten_create_audio_context(&attributes);
  if (context_ == 0) {
    return;
  }
  rex_webaudio_auto_resume(context_);
  worklet_stack_.reset(new uint8_t[kWorkletStackBytes]);
  emscripten_start_wasm_audio_worklet_thread_async(context_, worklet_stack_.get(),
                                                   kWorkletStackBytes, &WorkletThreadStarted, this);
}

void WebAudioDriver::StopOnMainThread() {
  // Closing the context stops the node; the worklet sees active_ false meanwhile and plays silence.
  emscripten_destroy_audio_context(context_);
  context_ = 0;
  node_ = 0;
}

void WebAudioDriver::OnWorkletThreadStarted(bool success) {
  if (!success || context_ == 0) {
    REXAPU_WARN("the audio worklet thread did not start; the browser plays no sound");
    return;
  }
  WebAudioWorkletProcessorCreateOptions options = {};
  options.name = "rexglue-audio";
  emscripten_create_wasm_audio_worklet_processor_async(context_, &options, &ProcessorCreated, this);
}

void WebAudioDriver::OnProcessorCreated(bool success) {
  if (!success || context_ == 0) {
    REXAPU_WARN("the audio worklet processor was not created; the browser plays no sound");
    return;
  }
  int output_channels[1] = {kChannels};
  EmscriptenAudioWorkletNodeCreateOptions options = {};
  options.numberOfInputs = 0;
  options.numberOfOutputs = 1;
  options.outputChannelCounts = output_channels;
  node_ = emscripten_create_wasm_audio_worklet_node(context_, "rexglue-audio", &options,
                                                    &ProcessAudio, this);
  emscripten_audio_node_connect(node_, context_, 0, 0);
  active_ = true;
  REXAPU_INFO("web audio: {} Hz, {} frames a quantum, worklet started",
              emscripten_audio_context_sample_rate(context_),
              emscripten_audio_context_quantum_size(context_));
}

// The browser's audio thread: never waits. A short ring plays silence for what it lacks.
bool WebAudioDriver::Process(int numOutputs, AudioSampleFrameView* outputs) {
  if (numOutputs < 1) {
    return true;
  }
  AudioSampleFrame& out = outputs[0];
  const uint32_t frames = static_cast<uint32_t>(out.samplesPerChannel);
  if (!active_.load(std::memory_order_acquire) ||
      static_cast<uint32_t>(out.numberOfChannels) != kChannels) {
    std::fill_n(out.data, static_cast<size_t>(out.numberOfChannels) * frames, 0.0f);
    return true;
  }
  const uint32_t got = ring_.ReadPlanar(out.data, frames);
  frames_played_.fetch_add(got, std::memory_order_relaxed);
  if (got < frames) {
    frames_short_.fetch_add(frames - got, std::memory_order_relaxed);
  }
  return true;
}

void WebAudioDriver::Feed() {
  using Clock = std::chrono::steady_clock;
  std::vector<f32> chunk(static_cast<size_t>(kChunkFrames) * kChannels);
  uint64_t last_played = 0;
  auto last_progress = Clock::now();
  auto paced_from = Clock::now();
  uint64_t paced_frames = 0;
  auto report_at = Clock::now() + std::chrono::seconds(10);
  float peak = 0.0f;
  while (running_.load(std::memory_order_acquire)) {
    const auto now = Clock::now();
    const uint64_t played = frames_played_.load(std::memory_order_relaxed);
    if (played != last_played) {
      last_played = played;
      last_progress = now;
    }
    const bool stalled = (now - last_progress) > kStalledAfter;
    uint32_t wanted = 0;
    if (!stalled) {
      // The worklet consumes: keep the ring at its target.
      const uint32_t readable = ring_.Readable();
      wanted = readable < kTargetFrames ? kTargetFrames - readable : 0;
      paced_from = now;
      paced_frames = 0;
    } else {
      // Nothing consumes: pull what real time asks for, and drop it (the ring stays as it is).
      const auto elapsed = std::chrono::duration<double>(now - paced_from).count();
      const uint64_t due = static_cast<uint64_t>(elapsed * kAudioSampleRate);
      wanted = due > paced_frames ? static_cast<uint32_t>(due - paced_frames) : 0;
    }
    for (uint32_t done = 0; done < wanted && running_.load(std::memory_order_relaxed);
         done += kChunkFrames) {
      fill_(std::span<f32>(chunk.data(), chunk.size()), kChannels);
      for (const f32 sample : chunk) {
        peak = std::max(peak, std::fabs(sample));
      }
      if (stalled) {
        paced_frames += kChunkFrames;
      } else {
        ring_.Write(chunk.data(), kChunkFrames);
      }
    }
    if (now >= report_at) {
      REXAPU_DEBUG("web audio: {} frames played, {} short, peak {:.3f}{}", played,
                   frames_short_.load(std::memory_order_relaxed), peak,
                   stalled ? ", context not running" : "");
      peak = 0.0f;
      report_at = now + std::chrono::seconds(10);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(4));
  }
}

std::string_view WebAudioProvider::GetName() const {
  return "rexapu-webaudio";
}

Result<void> WebAudioProvider::Connect(IInterfaceFactory&) {
  return Ok();
}

void WebAudioProvider::Disconnect() {}

Result<void> WebAudioProvider::Init() {
  return Ok();
}

void WebAudioProvider::Shutdown() {}

std::span<const DriverRegistration> WebAudioProvider::GetDrivers() const {
  return kDrivers;
}

}  // namespace rex::apu::webaudio

REX_DECLARE_MODULE(rex::apu::webaudio::WebAudioProvider)
