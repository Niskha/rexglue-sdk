# The browser audio driver (Emscripten only): Web Audio through a Wasm Audio Worklet, fed from a
# ring by a thread of its own (webaudio_audio_driver.h). Linked into the executable as a static
# module, like every module on Emscripten (decision 0005 in re:Blue Web).
add_library(rexapu-webaudio SHARED webaudio_audio_driver.cpp audio_ring.cpp)
add_library(rex::apu-webaudio ALIAS rexapu-webaudio)
rexglue_link_host_allocator(rexapu-webaudio)
set_target_properties(
  rexapu-webaudio
  PROPERTIES EXPORT_NAME apu-webaudio
             CXX_VISIBILITY_PRESET hidden
             VISIBILITY_INLINES_HIDDEN ON
)
target_include_directories(rexapu-webaudio PRIVATE ${REXGLUE_ROOT}/src)
target_link_libraries(rexapu-webaudio PRIVATE rexbase)
# Every executable linking the module needs Emscripten's Wasm Audio Worklet support, which is built
# on Wasm Workers (beside the pthreads).
target_link_options(rexapu-webaudio INTERFACE -sAUDIO_WORKLET=1 -sWASM_WORKERS=1)
