// SPDX-License-Identifier: GPL-3.0-only
#include "../src/footsteps.cpp"
#include <cstdio>
#include <cstdlib>

using namespace crabe::di2;
namespace {
void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}
void __fastcall assign(void* dest, void*, const char* value) {
    static_cast<std::string*>(dest)->assign(value);
}
bool __fastcall native(void* self, void*, const void* map, const char* name, void* dest, int depth) {
    check(self == dest && map == dest && depth == 0, "native arguments");
    static_cast<std::string*>(dest)->assign(name);
    return false;
}
}

int main() {
    const auto lookupImpact = &lookupMotion<false>;
    const auto lookupEntity = &lookupMotion<true>;
    assignName = reinterpret_cast<Assign>(reinterpret_cast<std::uintptr_t>(&assign));
    originalLookup = reinterpret_cast<Lookup>(reinterpret_cast<std::uintptr_t>(&native));
    std::string result;
    const auto mapped = [&](const char* input, const char* expected) {
        result.clear();
        check(lookupImpact(&result, nullptr, nullptr, input, &result, 0) && result == expected, input);
    };
    mapped("AVG_Hulk_concrete_walkrun", "AVG_Hulk_default_walkrun");
    mapped("AVG_Hulk_ndpavement_land", "AVG_Hulk_default_land");
    mapped("AVG_Hulk_asphalt_run", "AVG_Hulk_default_run");
    mapped("AVG_Hulk_Grass_WalkRun", "AVG_Hulk_grass_walkrun");
    mapped("AVG_Hulk_murkywater_land", "AVG_Hulk_deepwater_land");
    mapped("GOG_Groot_metal_walkrun", "AVG_Hulk_default_walkrun");
    mapped("PNF_Perry_wood_walkrun", "MU_Mike_default_walkrun");
    mapped("PNF_Perry_carpet_land", "MU_Mike_carpet_land");
    mapped("WR_Ralph_grass_land", "MU_Sully_grass_land");
    mapped("concrete_walkrun", "default_walkrun");
    mapped("ndmetal_walkrun", "metal_walkrun");
    mapped("ndwood_splat", "wood_splat");
    mapped("moneypile_splat", "moneypile_land");
    mapped("PIR_DavyJones_moneypile_walkrun", "moneypile_walkrun");
    mapped("ice_splat", "default_splat");
    mapped("concrete_hugeland", "dirt_hugeland");
    mapped("snow_land", "ice_land");
    mapped("opaqueglass_walkrun", "glass_walkrun");
    mapped("electronic_land", "forcefield_land");
    mapped("dirt_scuff", "default_scuff");
    mapped("GOG_Drax_metal_run", "GOG_Drax_default_run");
    mapped("GOG_Gamora_ndwood_walkrun", "wood_walkrun");
    mapped("SPD_GreenGoblin_asphalt_walkrun", "SPD_GreenGoblin_default_walkrun");
    mapped("PNF_Perry_sand_walkrun", "MU_Mike_grass_walkrun");
    mapped("LAS_Stitch_cloth_land", "MU_Mike_carpet_land");
    mapped("MU_Randall_ndtile_land", "MU_Randall_tile_land");
    mapped("PIR_DavyJones_ndwood_walkrun", "PIR_DavyJones_wood_walkrun");
    mapped("AVG_Hulk_ndthinmetal_scuff", "thinmetal_scuff");
    for (const char* key : {"", "AVG_Hulk_default_walkrun", "AVG_Hulk_grass_walkrun",
                            "AVG_Hulk_deepwater_splat", "AVG_Hulk_mega_clap", "AVG_Hulk__land",
                            "custom_concrete_walkrun", "perry_hat_live", "av_mcqueen_engine", "wood_land",
                            "MU_Randall_concrete_scuff", "PIR_DavyJones_asphalt_walkrun", "asphalt_splat",
                            "AVG_Hulk_custom_land", "TB_MickeyMouse_cloth_movement_small"}) {
        result = "untouched";
        check(!lookupImpact(&result, nullptr, nullptr, key, &result, 0) && result == "untouched", key);
    }
    check(!lookupImpact(&result, nullptr, &result, "AVG_Hulk_concrete_walkrun", &result, 0) &&
          result == "AVG_Hulk_concrete_walkrun", "an installed mapping table has priority even on a miss");
    for (auto action : {"small", "medium", "heavy", "walkrun"}) {
        for (auto actor : {"FRO_Anna", "FRO_Elsa", "LR_LoneRanger", "LR_Tonto", "TAN_Rapunzel",
                           "TB_MickeyMouse", "PIR_Barbossa", "BRV_Merida"}) {
            std::string suffix = std::string("_cloth_movement_") + action;
            auto input = actor + suffix;
            const char* target = actor[0] == 'T' && actor[1] == 'B' ? "mickey" :
                actor[0] == 'P' || actor[0] == 'B' ? "PIR_JackSparrow" : "princess";
            check(lookupEntity(&result, nullptr, nullptr, input.c_str(), &result, 0) &&
                result == target + suffix, input.c_str());
        }
    }
    for (const char* key : {"", "FRO_Elsa_cloth_movement_custom", "PIR_DavyJones_cloth_movement_small",
                            "wood_land", "FRO_Anna_attack", "custom_cloth_movement_heavy"})
        check(!lookupEntity(&result, nullptr, nullptr, key, &result, 0), key);
    check(!lookupEntity(&result, nullptr, &result, "FRO_Elsa_cloth_movement_medium", &result, 0) &&
          result == "FRO_Elsa_cloth_movement_medium", "native SFX mapping has priority");
    if (const char* path = std::getenv("DI2_EXE"); path && *path) {
        HMODULE image = LoadLibraryExA(path, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        check(image != nullptr, "load EXE as data");
        const auto base = reinterpret_cast<std::uintptr_t>(image) & ~3u;
        check(matchesFootsteps(base), "impact lookup and string assignment signatures");
        FreeLibrary(image);
    }
    std::puts("PASS footstep routing");
}
