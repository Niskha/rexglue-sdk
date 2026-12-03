# Tests of the runtime for Emscripten builds, run under Node through CMake's crosscompiling
# emulator. A subset of tests/unit: what the browser build links (the runtime core and the app layer
# with its subsystem modules), plus Emscripten-specific tests in this folder.
set(CMAKE_FOLDER "tests/wasm")

set(_unit "${CMAKE_CURRENT_SOURCE_DIR}/../unit")

add_executable(
  wasm_core_tests
  ${_unit}/test_memory.cpp
  ${_unit}/base/folded_views_test.cpp
  ${_unit}/kernel/heap_allocation_test.cpp
  ${_unit}/base/fiber_test.cpp
  ${_unit}/base/posix_wait_test.cpp
  ${_unit}/base/static_module_registry_test.cpp
  ${_unit}/ppc/cr_mask_test.cpp
  ${_unit}/benchmark_pool.cpp
  ${_unit}/kernel/kernel_fixture.cpp
  ${_unit}/kernel/memory_test.cpp
  ${_unit}/kernel/guest_memory_test.cpp
  ${_unit}/kernel/memory_view_test.cpp
  ${_unit}/kernel/aliased_address_test.cpp
  ${_unit}/kernel/guest_host_stack_test.cpp
  ${_unit}/kernel/threads_test.cpp
  ${_unit}/kernel/thread_wait_test.cpp
  ${_unit}/kernel/sync_test.cpp
  ${_unit}/kernel/handles_test.cpp
  ${_unit}/kernel/files_test.cpp
  ${_unit}/kernel/exports_test.cpp
  ${_unit}/kernel/timeout_test.cpp
  ${_unit}/kernel/dpc_test.cpp
  ${_unit}/kernel/tls_test.cpp
  ${_unit}/kernel/shutdown_test.cpp
  ${_unit}/kernel/wait_spin_test.cpp
  ${_unit}/kernel/pinned_wait_test.cpp
  ${_unit}/kernel/object_table_test.cpp
  ${_unit}/kernel/notify_test.cpp
  ${_unit}/kernel/interrupt_test.cpp
  # The fixture runs a codegen ToolApp: its runtime file needs only the app layer, while the rest
  # of rexcodegen is the host-side recompiler, which is not built here.
  ${PROJECT_SOURCE_DIR}/src/codegen/tool_runtime.cpp
  static_modules_test.cpp
  export_fallback_test.cpp
  threading_test.cpp
  sdl_threads_test.cpp
  message_box_test.cpp
  page_exit_test.cpp
  precise_wait_test.cpp
  ${_unit}/base/precise_wait_test.cpp
  host_clock_test.cpp
)

target_include_directories(
  wasm_core_tests
  PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/tests ${PROJECT_SOURCE_DIR}/thirdparty
          ${_unit} $<TARGET_PROPERTY:rexkernel-objects,INTERFACE_INCLUDE_DIRECTORIES>
)

target_link_libraries(
  wasm_core_tests
  PRIVATE rexapp
          rexxam
          rexxbdm
          rexgpu
          rexapu
          rexhid
          rexui
          rexkernel
          rexfilesystem
          rexppc
          rexbase
          simde
          tlsf
          Catch2::Catch2WithMain
          SDL3::SDL3
)
# REX_TEST_REAL_MODULES: the app finds every module by name in the linked module table, the path a
# browser build takes (tests/object_app.h), instead of the module objects native tests register.
target_compile_definitions(wasm_core_tests PRIVATE REX_BUILDING_KERNEL REX_TEST_REAL_MODULES)
rexglue_link_host_allocator(wasm_core_tests)
rexglue_link_static_modules(wasm_core_tests)

# The folded guest window takes about 3 GiB of linear memory, so memory must be able to grow to
# the wasm32 maximum. Tests start many host threads: main() runs on a pthread (PROXY_TO_PTHREAD)
# so the JavaScript main thread stays free to start workers when the pool runs out, which it cannot
# do while a blocking test runs on it.
target_link_options(
  wasm_core_tests
  PRIVATE
  -sALLOW_MEMORY_GROWTH=1
  -sMAXIMUM_MEMORY=4GB
  -sSTACK_SIZE=1MB
  -sPTHREAD_POOL_SIZE=16
  -sPROXY_TO_PTHREAD=1
  -Wl,--wrap=emscripten_futex_wait
  # A browser's 1 us clock resolution instead of Node's 1 ns (host_clock_test.cpp).
  "--js-library=${CMAKE_CURRENT_SOURCE_DIR}/browser_clock_res.js"
  -sSTACK_OVERFLOW_CHECK=2
  -sEXIT_RUNTIME=1
  -sENVIRONMENT=node
)

# Excluded, each a documented difference of the browser build (docs/sdk-emscripten-port.md):
# - [socket], [net]: a browser has no sockets and Emscripten only emulates them, so a guest thread
#   blocked in a socket call neither receives nor can be stopped. Networking needs its own design.
# - [forced_stop]: stopping a thread where it runs needs a signal, which Wasm cannot deliver.
# - [fiber] outside [base] and [wasm]: guest fibers need stack switching (fiber_emscripten.cpp).
set_property(TARGET wasm_core_tests APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/browser_clock_res.js")
add_test(NAME wasm_core_tests COMMAND wasm_core_tests
                                      "~[socket]~[net]~[forced_stop]~[fiber],[base][fiber],[wasm][fiber]")

add_custom_target(rexglue_tests COMMENT "Building the tests")
add_dependencies(rexglue_tests wasm_core_tests)
