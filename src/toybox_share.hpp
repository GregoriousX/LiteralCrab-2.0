// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "common.hpp"
#include <string_view>
#include "toybox_menu.hpp"
#include "mods/lua_mods.hpp"

namespace crabe::di2 {
// [ToyBoxes] Enabled: the Toy Box Share menu with the Toy Boxes of the toyboxes folder and servers.
bool installToyBoxShare(HMODULE host, const Config& options);
bool toyBoxShareActive() noexcept;
// Publish virtual saves only after the Lua save-list filter is ready.
void startToyBoxShare(bool scriptsReady);
// Internal catalogue service for the built-in menus; uses the already validated Lua API.
void bindToyBoxCatalogue(const mods::LuaApi& api);
int __cdecl toyBoxCatalogue(lua_State* state);
// Built-in scripts cover the Toy Box submenu, offline categories and native GameLoad lists.
}
