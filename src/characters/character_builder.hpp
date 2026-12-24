// SPDX-License-Identifier: GPL-3.0-only
// Builds everything a custom character needs from the player's own game files and the mod's
// manifest: a private player DNA, tool set, skill tree and model, and its rows for the actor
// lists and dependency maps. All of it is data made at startup. Shipped files are only read, and
// explicit manifest values always win.
#pragma once
#include "characters/character_assets.hpp"
#include "characters/native_catalog.hpp"

namespace crabe::di2 {
// Prepares each figure that has a Source and removes those that cannot work, with a reason.
// everyWorld: [Gameplay] CharactersInAnyPlayset loads the Toy Box rows in every play set, so a
// figure needs no rows of its own there.
void prepareCustomCharacters(mods::AssetIndex& assets, const std::wstring& gameAssets, bool everyWorld,
    std::vector<CustomFigure>& figures, std::vector<std::string>& messages);
// Adds the prepared rows and the author's DNA scripts to the script index.
void addCustomCharacterPatches(mods::Index& index, const std::vector<CustomFigure>& figures);
// First line of a private DNA file, which names it when the game loads it without a file name.
std::string customDnaMarker(const CustomFigure& figure);
}
