/**
 * @file        tests/wasm/static_modules_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     The modules linked into a browser build: each registers under its library name
 *              and ModuleGroup::Load finds it there instead of opening a file.
 */

#include "rex_test.h"

#include <string>
#include <vector>

#include <rex/module.h>

#include "base/module_group.h"

namespace {

/** The modules rex::app::App loads, and the driver modules built for the browser: SDL3 for input and
 * the window, Web Audio for sound. */
constexpr const char* kLinkedModules[] = {
    "rexfilesystem", "rexhid",  "rexhid-sdl3", "rexapu",  "rexapu-webaudio", "rexui",
    "rexui-sdl3",    "rexgpu",  "rexkernel",   "rexxam",  "rexxbdm",
};

}  // namespace

REX_TEST_CASE("Every module of the browser build is linked and serves IModule first",
              "[wasm][static_modules]") {
  for (const char* name : kLinkedModules) {
    INFO(name);
    const rex::detail::StaticModule* module = rex::detail::FindStaticModule(name);
    REQUIRE(module != nullptr);
    REQUIRE(module->identity != nullptr);
    CHECK(std::string(module->identity()) == REXGLUE_BUILD_IDENTITY);

    const rex::u32 count = module->enumerate(nullptr, 0);
    REQUIRE(count >= 1);
    std::vector<rex::InterfaceType> types(count);
    REQUIRE(module->enumerate(types.data(), count) == count);
    CHECK(std::string_view(types.front().name) == rex::IModule::kInterface.name);

    auto* instance = static_cast<rex::IModule*>(
        module->create(rex::IModule::kInterface.name, rex::IModule::kInterface.version));
    REQUIRE(instance != nullptr);
    CHECK(module->create("rex.test.no-such-interface", 1) == nullptr);
  }
}

REX_TEST_CASE("Loading a linked module by name succeeds once", "[wasm][static_modules]") {
  rex::ModuleGroup group;
  REQUIRE(group.Load("rexfilesystem"));
  REQUIRE(group.Load("rexfilesystem"));
}

REX_TEST_CASE("Loading a module that is not linked fails with its name", "[wasm][static_modules]") {
  rex::ModuleGroup group;
  const auto loaded = group.Load("rexmissing");
  REQUIRE_FALSE(loaded);
  CHECK(loaded.error().message.find("'rexmissing' is not linked") != std::string::npos);
}

REX_TEST_CASE("The browser build plays through Web Audio, without SDL's audio",
              "[wasm][static_modules]") {
  // SDL's Emscripten audio would run the mix on the page's main thread, which must not take the
  // SDK's locks; rexapu-sdl3 isn't built for the browser.
  CHECK(rex::detail::FindStaticModule("rexapu-webaudio") != nullptr);
  CHECK(rex::detail::FindStaticModule("rexapu-sdl3") == nullptr);
}
