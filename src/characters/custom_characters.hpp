// SPDX-License-Identifier: GPL-3.0-only
// Custom characters declared by installed mods ([Character] in mod.ini), start to finish.
#pragma once
#include "characters/figure_registry.hpp"
#include "mods/asset_mods.hpp"
#include "mods/lua_mods.hpp"
#include <windows.h>

namespace crabe::di2 {
// Reads the declarations and prepares their files. Returns the characters that are complete; when
// the game cannot support them at all, none. Every decision is described in messages.
std::vector<CustomFigure> prepareCustomCharacterMods(HMODULE host, const mods::Index& index, mods::AssetIndex& assets,
    const std::wstring& gameAssets, bool everyWorld, std::vector<std::string>& messages);
// Registers their script patches and texts. Call before other character patches, so those see the
// new actors.
void installCustomCharacters(HMODULE host, mods::Index& index, std::vector<CustomFigure>& figures);
}
