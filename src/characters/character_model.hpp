// SPDX-License-Identifier: GPL-3.0-only
// Private animated entities for custom characters. The avatar animation tree plays animations by
// alias (WALKRUN, PUSH_BUTTON, ...) that a player model lists in its BENT entity. In DI2 that list
// is flat and every player biped declares the same channels, so an entity can take any alias it
// lacks from another player. NPCs, mission givers and cut characters lack most of them, and some
// ship only a mesh. This module builds a private entity that keeps the source mesh and borrows a
// stock template's animations, serving every file from the player's own game archives under the
// figure's private folder. Stock entities are never replaced.
#pragma once
#include "characters/character_assets.hpp"
#include "characters/native_catalog.hpp"
#include <array>
#include <map>
#include <set>

namespace crabe::di2 {
struct ModelInfo {
    bool entity{};                  // A BENT exists for the model path.
    bool scene{};                   // The mesh scene exists (with or without an entity).
    std::string mesh;               // Canonical path of the mesh scene.
    std::set<std::string> aliases;  // Lowercase animation aliases.
    std::set<std::string> motions;  // Canonical files referenced by the entity.
    std::set<std::string> controls; // Cntrl_* skeleton nodes named by the mesh scene.
    // Bind-pose joint positions (lowercase names), scaled to the head's height.
    std::map<std::string, std::array<double, 3>> pose;
};
ModelInfo inspectModel(NativeCatalog& catalog, std::string_view model);
// The stock biped skeleton's limb and head joints. Mission givers and other humanoids on their own
// animation trees share it with player bipeds, so a template's animations drive them. Cars, robots,
// animals and the round townspeople lack it.
bool bipedSkeleton(const ModelInfo& model);
// Mean offset of the shared limb and spine joints, or a negative value with fewer than eight in
// common. Animations are not retargeted, so they look right on a rig close to their own.
double rigDistance(const std::map<std::string, std::array<double, 3>>& a, const std::map<std::string, std::array<double, 3>>& b);

struct PlayerModel {
    AnimationMode mode{AnimationMode::Source};  // Source: nothing was generated.
    std::size_t files{};
    std::size_t addedAliases{};
    bool channelsDiffer{};
};
// sourceModel and templateModel are entity paths such as "characters/TS_Zurg/TS_Zurg". Auto
// completes a player entity with the aliases it lacks, and gives an entity that is not a player's,
// or a mesh without one, the template's whole animation list. An entity the author mounted in the
// figure's private folder is completed in place. Throws before publishing anything when a
// referenced file is missing or a scene is malformed.
PlayerModel preparePlayerModel(NativeCatalog& catalog, mods::AssetIndex& assets, std::string_view namespaceKey,
    std::string_view sourceModel, std::string_view templateModel, AnimationMode mode, ResourceAliases& aliases);
}
