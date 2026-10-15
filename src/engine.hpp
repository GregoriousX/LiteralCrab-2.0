// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>

namespace crabe::di2 {
bool supportedBuild(HMODULE module) noexcept;
// Installs the resolution, FOV and UI hooks that match this executable.
// A feature whose bytes differ is left disabled and logged. Window and frame
// pacing hooks are independent and are installed by installDisplayHooks.
bool installEngineHooks(HMODULE module);
void removeEngineHooks();
}
