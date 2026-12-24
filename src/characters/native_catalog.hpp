// SPDX-License-Identifier: GPL-3.0-only
// Startup lookups in the effective game data: a mod's asset member when one replaces a file,
// otherwise the shipped archive. Everything is read when it is first needed, cached for the
// startup pass and never written back.
#pragma once
#include "characters/lua_data.hpp"
#include "mods/asset_mods.hpp"
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace crabe::di2 {
struct NativeActor {
    std::string name, type, subType, dna, parms, list;  // dna: the DNAFile parameter, as written.
};
struct ArchiveEntry {
    std::shared_ptr<const mods::zip::Archive> archive;
    std::size_t entry{};
};
// DI2 keeps every tool in plain Lua tables, one file per character plus one shared file that is
// always loaded.
struct ToolInfo {
    std::string id, group, file;      // file: gamedb/core/..._toolset.lua
    std::vector<std::string> actors;  // Creation keys of the actors it spawns, e.g. "Tool_NickFuryGun".
};
struct ToolSetInfo {
    std::string name, file;
    std::vector<std::string> slots;   // In slot order; "+Name" adds a shared set.
};
struct ToolIndex {
    std::map<std::string, ToolInfo> tools;     // Key: lowercase id.
    std::map<std::string, ToolSetInfo> sets;   // Key: lowercase name.
    const ToolInfo* tool(std::string_view id) const;
    const ToolSetInfo* set(std::string_view name) const;
    // Every tool id a set gives, with shared sets expanded in place.
    std::vector<std::string> expand(const ToolSetInfo& set) const;
};
inline constexpr std::string_view sharedToolFile = "gamedb/core/in2_core_toolset.lua";
// Worlds with their own actor list and dependency map. Toy Box comes first.
inline constexpr std::string_view worldNames[] = {"toybox", "avengers", "spiderman", "guardians"};

class NativeCatalog {
public:
    NativeCatalog(const mods::AssetIndex& assets, std::wstring gameAssets);
    // Effective bytes of a resource name such as "characters/TS_Zurg.dnax".
    std::string read(std::string_view name);
    std::optional<std::string> tryRead(std::string_view name);
    bool exists(std::string_view name);
    // Evaluated pure-data chunk (cached by lowercase name).
    const data::Globals& chunk(std::string_view name);
    // First actor row with this name (ignoring case): Toy Box, then the story worlds, then the
    // common list.
    const NativeActor* actor(std::string_view name);
    // The row in one world's list, or null.
    const NativeActor* actorIn(std::string_view world, std::string_view name);
    // One world's dependency row for an actor, or null.
    const data::Table* dependencies(std::string_view world, std::string_view actor);
    // True when that world's map, or the core map every world uses, has the entry.
    bool mapped(std::string_view world, std::string_view group, std::string_view name);
    const ToolIndex& tools();
    // An archive below assets, e.g. "characters/lr_butch/lr_butch.zip"; null when absent.
    std::shared_ptr<const mods::zip::Archive> archive(std::string_view path);
    // Canonical resource names in the archives of a model ("characters/avg_sif/avg_sifmg"): its
    // own archive and its folder's. Names below "characters/" or "textures/" are absolute, others
    // belong to the archive's folder.
    std::map<std::string, ArchiveEntry> modelMembers(std::string_view model);
    const mods::AssetIndex& assets() const noexcept { return index; }
    const std::wstring& gameAssets() const noexcept { return root; }
private:
    const data::Table* map(std::string_view world);
    void addMembers(std::map<std::string, ArchiveEntry>& result, const std::string& path);
    const mods::AssetIndex& index;
    std::wstring root;
    std::map<std::string, std::shared_ptr<const mods::zip::Archive>> archives;
    std::map<std::string, data::Globals> chunks;
    std::optional<std::vector<NativeActor>> actorRows;
    std::optional<ToolIndex> toolIndex;
};

std::string lowerPath(std::string_view value);
// "characters/lr_butch" + "../biped/a.oct" -> "characters/biped/a.oct"; throws on escape.
std::string joinPath(std::string_view directory, std::string_view relative);
// Relative reference from directory to a canonical path.
std::string relativePath(std::string_view directory, std::string_view target);
std::string directoryOf(std::string_view path);
// Splits "A,B , C" the way the game's tables do.
std::vector<std::string> splitList(std::string_view text);
}
