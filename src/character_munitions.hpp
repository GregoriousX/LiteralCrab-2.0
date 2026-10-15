// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/lua_mods.hpp"
#include <string>
namespace crabe::di2 {
bool bindCharacterMunitions(mods::LuaApi& api, const std::wstring& coreArchive, mods::LogFunction logger);
}
