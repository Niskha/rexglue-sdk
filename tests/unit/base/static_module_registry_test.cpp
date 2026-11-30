/**
 * @file        tests/unit/base/static_module_registry_test.cpp
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * @remarks     The linked module table that REX_DECLARE_MODULE fills where modules are static
 *              archives (REX_STATIC_MODULES). The table itself is built on every platform.
 */

#include "rex_test.h"

#include <rex/module.h>

namespace {

const char* FirstIdentity() {
  return "first";
}

const char* SecondIdentity() {
  return "second";
}

rex::IInterface* CreateNothing(const char*, rex::u32) {
  return nullptr;
}

rex::u32 EnumerateNothing(rex::InterfaceType*, rex::u32) {
  return 0;
}

}  // namespace

REX_TEST_CASE("A registered linked module is found by its name", "[base][static_modules]") {
  rex::detail::RegisterStaticModule(
      {"rex-test-static-found", &FirstIdentity, &CreateNothing, &EnumerateNothing});
  const rex::detail::StaticModule* found = rex::detail::FindStaticModule("rex-test-static-found");
  REQUIRE(found != nullptr);
  CHECK(std::string_view(found->name) == "rex-test-static-found");
  CHECK(found->identity == &FirstIdentity);
  CHECK(found->create == &CreateNothing);
  CHECK(found->enumerate == &EnumerateNothing);
}

REX_TEST_CASE("A name no module registered finds nothing", "[base][static_modules]") {
  CHECK(rex::detail::FindStaticModule("rex-test-static-missing") == nullptr);
  CHECK(rex::detail::FindStaticModule("") == nullptr);
}

REX_TEST_CASE("A second module under a registered name is ignored", "[base][static_modules]") {
  rex::detail::RegisterStaticModule(
      {"rex-test-static-twice", &FirstIdentity, &CreateNothing, &EnumerateNothing});
  const rex::detail::StaticModule* before = rex::detail::FindStaticModule("rex-test-static-twice");
  rex::detail::RegisterStaticModule(
      {"rex-test-static-twice", &SecondIdentity, &CreateNothing, &EnumerateNothing});
  const rex::detail::StaticModule* after = rex::detail::FindStaticModule("rex-test-static-twice");
  REQUIRE(after != nullptr);
  CHECK(after == before);
  CHECK(std::string_view(after->identity()) == "first");
}

REX_TEST_CASE("A found linked module stays valid while more modules register",
              "[base][static_modules]") {
  rex::detail::RegisterStaticModule(
      {"rex-test-static-stable", &FirstIdentity, &CreateNothing, &EnumerateNothing});
  const rex::detail::StaticModule* found = rex::detail::FindStaticModule("rex-test-static-stable");
  static const char* const kNames[] = {
      "rex-test-static-a", "rex-test-static-b", "rex-test-static-c", "rex-test-static-d",
      "rex-test-static-e", "rex-test-static-f", "rex-test-static-g", "rex-test-static-h"};
  for (const char* name : kNames) {
    rex::detail::RegisterStaticModule({name, &SecondIdentity, &CreateNothing, &EnumerateNothing});
  }
  REQUIRE(found == rex::detail::FindStaticModule("rex-test-static-stable"));
  CHECK(std::string_view(found->name) == "rex-test-static-stable");
  CHECK(std::string_view(found->identity()) == "first");
}
