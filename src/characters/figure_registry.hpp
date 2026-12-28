// SPDX-License-Identifier: GPL-3.0-only
// Custom figures declared by [Character] in a mod's mod.ini, and their rows in the game's
// encrypted figure registry (gateway.lua, table Category1).
#pragma once
#include "mods/mod_index.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace crabe::di2 {
using ResourceAliases = std::vector<std::pair<std::string, std::string>>;
// How the private player DNA is built. Auto uses the source DNA when it is already a player
// avatar, otherwise the template's player DNA with the source's visual identity on it.
enum class BodyMode { Auto, Source, Template };
// How the private model gets the player animations. Complete adds the ones the source entity
// lacks; Template gives the source mesh the template's whole animation list.
enum class AnimationMode { Auto, Source, Complete, Template };
// Tool groups of the DI2 tool manager, in the order figures list their starting tools.
enum ToolSlot : unsigned { SlotItem, SlotProp, SlotJumpMode, SlotPowerup, SlotAbility, SlotAbility2, SlotCount };
inline constexpr const char* toolGroups[SlotCount] = {"Items", "Props", "Mode", "Powerups", "Abilities", "Abilities2"};
inline constexpr const char* toolSettings[SlotCount] = {"Item", "Prop", "JumpMode", "Powerup", "Ability", "Ability2"};

struct FigureText { std::string key, text; };
// One row a world's actor list and dependency map get.
struct WorldRow { std::string world, actorLua, dependencyLua; };

struct CustomGameplay {
    std::string sourceActor, sourceDna;
    std::array<std::string, SlotCount> start;      // Explicit starting tools.
    std::string inventorySource;                   // Tool set or figure whose tools the figure carries.
    std::vector<std::string> inventoryExclude, tools;
    std::string skillTree;                         // Native skill tree or figure.
    std::string audio;                             // Sound bank to load.
    std::vector<std::pair<std::string, std::string>> stats;
    std::vector<std::string> preloadActors, preloadIncludes, preloadFiles;
    std::optional<std::array<double, 3>> aimOffset;
    std::string templateFigure, animationTemplate;
    BodyMode body{BodyMode::Auto};
    AnimationMode animations{AnimationMode::Auto};
    // Author files, read and checked with the manifest: data tables merged at startup, and an
    // optional script that runs on the private DNA when the game loads it.
    std::string dnaOverlay, toolOverlay, skillOverlay, dnaScript;
    bool enabled() const noexcept { return !sourceDna.empty() || !sourceActor.empty(); }
    // Resolved at startup.
    std::string dnaPath, toolSet, treeName, engineAudio;
    std::vector<WorldRow> rows;
};
struct CustomFigure {
    std::uint32_t sku{};
    std::string name, gateway, actor, baseCharacter, displayName, description, icon, playset;
    // Portal presentation: series label (text, or "@key" naming a native text key; empty keeps the
    // base character's) and list position ("first", "last", "after:X", "before:X").
    std::string series, portalPosition;
    std::vector<FigureText> texts;  // [Character.Text]: the author's own text keys.
    CustomGameplay gameplay;
    std::string assetDirectory;     // Files of this figure only, never a global replacement.
    bool exportAssets{};            // Write the source's files into the mod folder for editing.
    std::wstring modPath;
    std::string folder;
    ResourceAliases assetAliases;
    // Resolved at startup.
    std::string hudIcon;                // Icon resource for the HUD and the skill tree.
    std::vector<std::string> heroKeys;  // Text keys of the heroes shipped skill texts may name.
    std::vector<std::pair<std::string, std::string>> skillTexts;  // Private key -> shipped key.
};

// The input is the already enabled, ordered mod list. user.ini contributes only through the mod
// index's own enable decision.
std::vector<CustomFigure> loadCustomFigures(const std::vector<mods::Mod>& mods, std::vector<std::string>& messages);
// Appends encrypted Category1 rows after the original chunk runs. Unknown table shapes and
// conflicting rows are left unchanged; repeating the patch changes nothing.
std::string customFigureGatewayPatch(const std::vector<CustomFigure>& figures);
// Raw bytes identifying the encrypted Category1 key in the original compiled registry chunk.
std::string_view customFigureGatewayMarker();
// Exposed for byte-exact format tests. The field IV depends on the one-based array position.
std::string encryptFigureString(std::string_view value, std::uint32_t row);
std::string encryptFigureNumber(double value, std::uint32_t row);
// Stable default SkuId for a Name: 1000200..1999999.
std::uint32_t defaultFigureSku(std::string_view name);

struct StockFigure { std::string_view gateway; std::uint32_t sku; bool biped; };
const std::vector<StockFigure>& stockFigures();
// The figure with this registry name (ignoring case), or null.
const StockFigure* stockFigure(std::string_view gateway);
// Stock playable bipeds that can supply the body, tools and animations.
bool templateFigure(std::string_view gateway);
// Stock playable cars, which can only lend their skills and missing parts to another car.
bool carFigure(std::string_view gateway);
}
