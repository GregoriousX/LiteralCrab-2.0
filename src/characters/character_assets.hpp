// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "characters/figure_registry.hpp"
#include "characters/lua_data.hpp"
#include "mods/asset_mods.hpp"
#include <map>

namespace crabe::di2 {
// Mounts one mod-local folder into a canonical, caller-owned namespace. Keys
// are lowercase resource paths, for example "1000900" or "tools/lcr_blaster".
// Validation failures throw without publishing members, redirects or aliases.
void preparePrivateAssetDirectory(mods::AssetIndex& assets, const std::wstring& gameAssets, const std::wstring& modPath,
    std::string_view directory, std::string_view namespaceKey, ResourceAliases& aliases);
std::string privateAssetPath(const ResourceAliases& aliases, std::string_view logical);
// Rewrites the 8-byte texture keys of a native BNDL v1 / TEXB v3 bundle and
// validates its MATP metadata; keys absent from the map are kept.
// Shader names of a material bundle; empty for a picture.
std::vector<std::string> bundleShaders(std::string_view bundle);
void rebindBundleTextures(std::string& bundle, const std::map<std::string, std::string>& textures);
// Redirects every resource path in a data table, in place.
void remapAliases(data::Value& value, const ResourceAliases& aliases);
// Publishes a file made at startup. Throws when a mod already supplies that name.
void addGenerated(mods::AssetIndex& assets, std::string path, std::string bytes);
std::string customAssetPath(const CustomFigure& figure, std::string_view logical);
}
