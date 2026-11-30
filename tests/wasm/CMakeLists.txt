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
  ${_unit}/benchmark_pool.cpp
  ${_unit}/kernel/kernel_fixture.cpp
  ${_unit}/kernel/memory_test.cpp
  ${_unit}/kernel/guest_memory_test.cpp
  ${_unit}/kernel/memory_view_test.cpp
  # The fixture runs a codegen ToolApp: its runtime file needs only the app layer, while the rest
  # of rexcodegen is the host-side recompiler, which is not built here.
  ${PROJECT_SOURCE_DIR}/src/codegen/tool_runtime.cpp
  static_modules_test.cpp
  threading_test.cpp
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
)
# REX_TEST_REAL_MODULES: the app finds every module by name in the linked module table, the path a
# browser build takes (tests/object_app.h), instead of the module objects native tests register.
target_compile_definitions(wasm_core_tests PRIVATE REX_BUILDING_KERNEL REX_TEST_REAL_MODULES)
rexglue_link_host_allocator(wasm_core_tests)
rexglue_link_static_modules(wasm_core_tests)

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
