# Tests of the runtime core for Emscripten builds, run under Node through CMake's
# crosscompiling emulator. A subset of tests/unit: only what the core-only browser
# build links (base, ppc, xenos, filesystem, kernel).
set(CMAKE_FOLDER "tests/wasm")

set(_unit "${CMAKE_CURRENT_SOURCE_DIR}/../unit")

add_executable(
  wasm_core_tests
  ${_unit}/test_memory.cpp
  ${_unit}/base/folded_views_test.cpp
  ${_unit}/kernel/heap_allocation_test.cpp
  ${_unit}/base/fiber_test.cpp
  ${_unit}/base/posix_wait_test.cpp
  threading_test.cpp
  # memory_test, guest_memory_test and memory_view_test need kernel_fixture, which brings up the
  # app layer and codegen tool runtime; they join once those build for Emscripten.
)

target_include_directories(
  wasm_core_tests
  PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/tests ${PROJECT_SOURCE_DIR}/thirdparty
          ${_unit} $<TARGET_PROPERTY:rexkernel-objects,INTERFACE_INCLUDE_DIRECTORIES>
)

target_link_libraries(
  wasm_core_tests
  PRIVATE rexkernel
          rexfilesystem
          rexppc
          rexbase
          simde
          tlsf
          Catch2::Catch2WithMain
)
target_compile_definitions(wasm_core_tests PRIVATE REX_BUILDING_KERNEL)
rexglue_link_host_allocator(wasm_core_tests)

# The folded guest window takes about 3 GiB of linear memory, so memory must be able to grow to
# the wasm32 maximum. Tests start host threads; the pool avoids creating workers on demand, which
# needs the main thread to yield.
target_link_options(
  wasm_core_tests
  PRIVATE
  -sALLOW_MEMORY_GROWTH=1
  -sMAXIMUM_MEMORY=4GB
  -sSTACK_SIZE=1MB
  -sPTHREAD_POOL_SIZE=16
  -sEXIT_RUNTIME=1
  -sENVIRONMENT=node
)

add_test(NAME wasm_core_tests COMMAND wasm_core_tests)

add_custom_target(rexglue_tests COMMENT "Building the tests")
add_dependencies(rexglue_tests wasm_core_tests)
