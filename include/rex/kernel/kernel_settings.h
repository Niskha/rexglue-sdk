/**
 * @file        kernel/kernel_settings.h
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *              All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <string>

#include <rex/platform.h>
#include <rex/setting.h>
#include <rex/types.h>

namespace rex::kernel {

class REX_KERNEL_API KernelSettings final : public SettingOwner {
 public:
  REX_SETTING(bool, headless, false, "System dialogs answer at once without showing");
  REX_SETTING(u32, user_language, 1, "XLanguage ID, 0 follows the host language", kLockedInGame);
  REX_SETTING(u32, user_country, 103, "Console country code", kLockedInGame);
  REX_SETTING(u32, license_mask, 0, "Content license mask", kLockedInGame);
  REX_SETTING(std::string, command_line, "", "Arguments the title sees after default.xex",
              kLockedInGame);
  REX_SETTING(std::string, debug_text_encoding, "utf8",
              "Encoding of narrow debug text of the title", Allowed("utf8", "shift_jis"));
  // Host stack of each guest thread. Recompiled code keeps the guest stack in guest memory, so the
  // host stack only holds host frames (at most about 40 KiB measured natively). Natively it is a
  // lazy reservation; in the browser build it is allocated from linear memory beside the guest
  // window, so it defaults smaller there, where stack overflow checks trap an overflow.
  REX_SETTING(u32, guest_host_stack_kib, REX_PLATFORM_EMSCRIPTEN ? 1024 : 16384,
              "Host stack of each guest thread in KiB", Range{64, 65536}, kLockedInGame);

  KernelSettings();
};

}  // namespace rex::kernel
