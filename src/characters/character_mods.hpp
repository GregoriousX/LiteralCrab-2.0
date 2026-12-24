// SPDX-License-Identifier: GPL-3.0-only
// What the player sees of a custom character: its place and pictures in My Collection, the
// revive screen, its HUD icon and its texts.
#pragma once
#include "characters/figure_registry.hpp"
#include "mods/asset_mods.hpp"
#include "mods/lua_mods.hpp"

namespace crabe::di2 {
// Fits each figure's Icon into portal and HUD pictures. Pictures a mod supplies under the final
// names are kept. Removes figures whose icon cannot be used.
void prepareCustomCharacterPictures(mods::AssetIndex& assets, const std::wstring& gameAssets,
    std::vector<CustomFigure>& figures, std::vector<std::string>& messages);
// Registry, My Collection and revive screen patches.
void addCustomCharacterPortal(mods::Index& index, const std::vector<CustomFigure>& figures);
std::string customCharacterCatalogPatch(const std::vector<CustomFigure>& figures);
std::string customCharacterScreenPatch(const std::vector<CustomFigure>& figures);

// The figures the running game knows about. Set once, before the game starts its scripts.
void setCustomCharacters(const std::vector<CustomFigure>& figures);
// Lets the portal patches ask whether the registry accepted a figure. Needs toLString and
// pushBoolean.
void addCustomCharacterAdapters(mods::LuaApi& api);

// Text for a key of a custom character, or null for every other key. native asks the game for a
// shipped text: shipped skill texts get the character's name in place of the hero they name.
using NativeText = const char* (*)(void* context, const char* key);
const char* customCharacterText(const char* key, NativeText native, void* context) noexcept;
}
