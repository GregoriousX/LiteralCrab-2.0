// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/lua_mods.hpp"
#include <string>

namespace crabe::di2 {
// Read the installed, CRC-checked avatar customization tables. The adapter
// returns an original compiled chunk; the Lua patch supplies its own sandbox.
// CommitCharacterCustomization records one immutable, validated UID plan;
// OwnsCharacterCustomization queries it when later native files are compiled.
bool bindCharacterCustomization(mods::LuaApi& api, const std::wstring& gameDbDirectory,
                                mods::LogFunction logger);
}
