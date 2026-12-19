// SPDX-License-Identifier: GPL-3.0-only
#include "footsteps.hpp"
#include "character_profile.hpp"
#include "common.hpp"
#include <cstring>

namespace crabe::di2 {
namespace {
using View = std::string_view;
using Lookup = bool(__thiscall*)(void*, const void*, const char*, void*, int);
using Assign = void(__thiscall*)(void*, const char*);
Lookup originalLookup{};
Assign assignName{};
constexpr unsigned lookupCall = 0xC8881F, entityCall = 0xC88766, lookupRva = 0xC86CF0;

bool equal(View a, View b) noexcept {
    return a.size() == b.size() && !_strnicmp(a.data(), b.data(), a.size());
}

using EventName = char[64];
bool joinEvent(View requested, EventName& output, std::initializer_list<View> parts) noexcept {
    size_t size = 0;
    for (View part : parts) {
        if (part.size() >= sizeof(output) - size) return false;
        if (!part.empty()) std::memcpy(output + size, part.data(), part.size());
        size += part.size();
    }
    output[size] = 0;
    return requested != output;
}

bool clothingName(View requested, EventName& output) noexcept {
    constexpr View marker = "_cloth_movement_";
    const auto pos = requested.find(marker);
    if (pos == View::npos) return false;
    const auto actor = requested.substr(0, pos);
    const auto action = requested.substr(pos + marker.size());
    if (action != "small" && action != "medium" && action != "heavy" && action != "walkrun") return false;
    View target;
    if (equal(actor, "TB_MickeyMouse")) target = "mickey";
    else if (equal(actor, "PIR_Barbossa") || equal(actor, "BRV_Merida")) target = "PIR_JackSparrow";
    else if (equal(actor, "FRO_Anna") || equal(actor, "FRO_Elsa") || equal(actor, "TAN_Rapunzel") ||
             equal(actor, "LR_LoneRanger") || equal(actor, "LR_Tonto")) target = "princess";
    else return false;
    return joinEvent(requested, output, {target, marker, action});
}

// Keep the material-specific samples from Steps. Several destructible and
// indestructible materials share the same recordings.
View stepSurface(View surface) noexcept {
    static constexpr View samples[] = {
        "default", "cardboard", "carpet", "cloth", "deepwater", "forcefield", "glass", "grass",
        "gravel", "heavywood", "ice", "leaves", "metal", "moneypile", "rock", "sand",
        "shallowwater", "thinmetal", "tile", "vegitation", "wood"
    };
    if (equal(surface.substr(0, 2), "nd")) {
        surface.remove_prefix(2);
        for (View sample : {"cardboard", "carpet", "heavywood", "metal", "thinmetal", "tile", "wood"})
            if (equal(surface, sample)) return sample;
        if (equal(surface, "concrete") || equal(surface, "pavement") || equal(surface, "sheetrock")) return "default";
        return {};
    }
    for (View sample : samples) if (equal(surface, sample)) return sample;
    if (equal(surface, "electronic")) return "forcefield";
    if (equal(surface, "hay") || equal(surface, "tallgrass")) return "grass";
    if (equal(surface, "murkywater")) return "deepwater";
    if (equal(surface, "opaqueglass")) return "glass";
    if (equal(surface, "snow")) return "ice";
    if (equal(surface, "vegetation")) return "vegitation";
    for (View hard : {"asphalt", "bounceMed", "chainlink", "concrete", "dirt", "fence",
                      "pavement", "plastic", "sheetrock"})
        if (equal(surface, hard)) return "default";
    return {};
}

// Impact markers request [actor_]surface_action. Several actors share a set
// of footsteps, while others have their own events for individual surfaces.
bool footstepName(View requested, char (&output)[64]) noexcept {
    struct FootstepSet { View actor, prefix; };
    static constexpr FootstepSet sets[] = {
        {"AVG_Hulk_", "AVG_Hulk_"}, {"BHS_Baymax_", "AVG_Hulk_"}, {"GOG_Groot_", "AVG_Hulk_"},
        {"SPD_GreenGoblin_", "AVG_Hulk_"}, {"SPD_Venom_", "AVG_Hulk_"},
        {"MU_Sully_", "MU_Sully_"}, {"WR_Ralph_", "MU_Sully_"},
        {"MU_Mike_", "MU_Mike_"}, {"PNF_Perry_", "MU_Mike_"}, {"LAS_Stitch_", "MU_Mike_"},
        {"TB_DonaldDuck_", "MU_Mike_"}, {"TAN_Rapunzel_", "MU_Mike_"},
        {"AL_Aladdin_", "MU_Mike_"}, {"GOG_RocketRaccoon_", "MU_Mike_"},
        {"GOG_Drax_", ""}, {"GOG_Gamora_", ""}, {"PIR_DavyJones_", ""}, {"MU_Randall_", ""}
    };
    View name = requested;
    View bank, owner;
    for (auto [actor, target] : sets) {
        if (equal(name.substr(0, actor.size()), actor)) {
            owner = actor;
            name.remove_prefix(actor.size());
            bank = target;
            break;
        }
    }
    const auto split = name.find('_');
    if (!split || split == View::npos) return false;
    const View raw = name.substr(0, split);
    const View surface = stepSurface(raw);
    if (surface.empty()) return false;
    View action = name.substr(split + 1);
    if (equal(action, "walkrun")) action = "walkrun";
    else if (equal(action, "land")) action = "land";
    else if (equal(action, "scuff")) action = "scuff";
    else if (equal(action, "run") && (bank == "AVG_Hulk_" || owner == "GOG_Drax_"))
        return joinEvent(requested, output, {owner == "GOG_Drax_" ? owner : bank, "default_run"});
    else if (owner.empty() && equal(action, "hugeland"))
        return joinEvent(requested, output, {"dirt_hugeland"});
    else if (owner.empty() && equal(action, "splat")) {
        if (surface == "moneypile") return joinEvent(requested, output, {"moneypile_land"});
        if (surface == "ice" || equal(raw, "sheetrock")) return joinEvent(requested, output, {"default_splat"});
        if (equal(raw.substr(0, 2), "nd")) return joinEvent(requested, output, {surface, "_splat"});
        return false;
    }
    else return false;

    if (surface == "moneypile") return joinEvent(requested, output, {surface, "_", action});
    if ((owner == "PIR_DavyJones_" && action == "walkrun") || (owner == "MU_Randall_" && action != "scuff")) {
        if (!equal(raw.substr(0, 2), "nd") && !equal(raw, "snow") && !equal(raw, "sheetrock")) return false;
        return joinEvent(requested, output, {owner, surface, "_", action});
    }
    if (action == "scuff") {
        if (owner == "MU_Randall_" && equal(raw, "concrete")) return false;
        for (View sample : {"carpet", "cloth", "grass", "gravel", "metal", "thinmetal", "tile", "wood"})
            if (surface == sample) return joinEvent(requested, output, {sample, "_scuff"});
        return joinEvent(requested, output, {"default_scuff"});
    }
    if (bank.empty()) return joinEvent(requested, output, {surface, "_", action});
    View target = "default";
    if (surface == "grass" || surface == "leaves" || equal(raw, "snow") ||
        (bank == "MU_Mike_" && surface == "sand")) target = "grass";
    else if (surface == "shallowwater" || surface == "deepwater" ||
             surface == "forcefield" || surface == "vegitation") target = surface;
    else if (bank == "MU_Mike_" && (surface == "carpet" || surface == "cloth")) target = "carpet";
    if (owner == "SPD_GreenGoblin_" && action == "walkrun" && target == "default") bank = owner;
    return joinEvent(requested, output, {bank, target, "_", action});
}

// Leave playback and all existing native mapping tables to SoundCommon.
template<bool entity>
bool __fastcall lookupMotion(void* self, void*, const void* map, const char* name, void* result, int depth) {
    if (map) return originalLookup(self, map, name, result, depth);
    EventName replacement;
    if (!name || !result) return false;
    if (!(entity ? clothingName(name, replacement) : footstepName(name, replacement))) return false;
    assignName(result, replacement);
    static volatile LONG reported{};
    if (InterlockedCompareExchange(&reported, 1, 0) == 0)
        tryLog("Motion audio: missing %s, mapped %s to %s.", entity ? "sfx.map" : "impact.map", name, replacement);
    return true;
}

bool matchesFootsteps(std::uintptr_t base) {
    return codeMatches(base + 0xC88804, "8B 5C 24 24 85 DB 74 66 80 3B 00 74 61 8B 4E 10 6A 00 "
                       "8D 44 24 10 50 53 51 8B CE E8 ?? ?? ?? ?? 84 C0 74 4A 8B 54 24 0C 83 7A F4 00") &&
        callsTo(base, lookupCall, lookupRva) &&
        codeMatches(base + 0xC88754, "8B 5C 24 28 8B 4E 18 6A 00 8D 44 24 10 50 53 51 8B CE "
                    "E8 ?? ?? ?? ?? 8D 4E 1C 84 C0 74 28 8B 54 24 0C 83 7A F4 00") &&
        callsTo(base, entityCall, lookupRva) &&
        codeMatches(base + 0xC86D09, "55 56 8B 74 24 28 57 89 4C 24 18 C6 44 24 13 00 85 F6 0F 84 FA 00 00 00") &&
        codeMatches(base + 0xC86E31, "C2 10 00 8B 74 24 34 6B C0 34 8D 44 28 04 50 8B CE") &&
        callsTo(base, 0xC86E42, CharacterProfile::assignLiteral) &&
        codeMatches(base + CharacterProfile::assignLiteral, CharacterProfile::assignPattern) &&
        codeMatches(base + CharacterProfile::assignReturn, CharacterProfile::ret4);
}

void redirectLookup(std::uintptr_t base, unsigned call, decltype(&lookupMotion<false>) bridge, const char* table) {
    auto* site = reinterpret_cast<void*>(base + call + 1);
    const auto offset = reinterpret_cast<std::uintptr_t>(bridge) - (base + call + 5);
    DWORD old{}, ignored{};
    if (!VirtualProtect(site, sizeof(offset), PAGE_EXECUTE_READWRITE, &old)) {
        log("Motion audio: cannot change %s lookup.", table);
        return;
    }
    std::memcpy(site, &offset, sizeof(offset));
    const BOOL restored = VirtualProtect(site, sizeof(offset), old, &ignored);
    const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(offset));
    if (!restored || !flushed) log("Motion audio: protection restored=%d, cache flushed=%d.", restored, flushed);
    else log("Motion audio: fallback enabled when %s is missing.", table);
}
}

void installFootsteps(HMODULE host) {
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!matchesFootsteps(base)) {
        log("Motion audio: lookup differs. Keeping native sound mapping.");
        return;
    }
    originalLookup = reinterpret_cast<Lookup>(base + lookupRva);
    assignName = reinterpret_cast<Assign>(base + CharacterProfile::assignLiteral);
    redirectLookup(base, lookupCall, &lookupMotion<false>, "impact.map");
    redirectLookup(base, entityCall, &lookupMotion<true>, "sfx.map");
}
}
