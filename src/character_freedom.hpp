// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/lua_mods.hpp"
#include <windows.h>
#include <cstdint>

namespace crabe::di2 {
// True when the option is off or the whole feature installed. False leaves every gate original.
bool installCharacterFreedom(HMODULE host);
bool characterFreedomActive() noexcept;
void removeCharacterFreedom();
void addCharacterFreedomAdapters(mods::LuaApi& api, std::uintptr_t base);
}
