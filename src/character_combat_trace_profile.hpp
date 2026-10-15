// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>

namespace crabe::di2 {
// Measured DI2 executable only. Diagnostics forward every native argument.
struct CharacterCombatTraceProfile {
    struct Vector { float x, y, z; };
    using FireFn = bool(__thiscall*)(void*);
    using TeamFn = bool(__thiscall*)(void*, std::uint32_t, std::uint32_t, int, int, float*);
    using ImpactFn = void(__cdecl*)(std::uint32_t, std::uint32_t, std::uint32_t,
        std::uint32_t, std::uint32_t, std::uint32_t, float, float, int,
        Vector, Vector, Vector, std::uint32_t, const char*);
    static constexpr std::uint32_t meleeFire = 0xE7E3E0;
    static constexpr std::uint32_t sendImpact = 0xE6E330;
    static constexpr std::uint32_t checkTeam = 0x398700;
    static constexpr std::size_t shooter = 0x1C, owner = 0x20, target = 0x24;
    struct Pattern { std::uint32_t rva; const char* bytes; };
    static constexpr Pattern patterns[] = {
        {meleeFire, "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 14"},
        {0xE7E409, "8B 46 1C 50 E8"},
        {0xE7E41F, "8B 4E 20 51 E8"},
        {0xE7E77D, "B0 01 8B 4C 24 24 64 89 0D 00 00 00 00 5F 5E 5D 5B 83 C4 20 C3"},
        {0xE7E792, "8B 4C 24 24 5F 5E 5D 32 C0 64 89 0D 00 00 00 00 5B 83 C4 20 C3"},
        {sendImpact, "81 EC 90 00 00 00 53 8D 4C 24 04 E8"},
        {0xE6E51C, "81 C4 90 00 00 00 C3"},
        // This caller constructs 80 stack bytes, and cleans them after return.
        {0xE9D4F6, "83 C4 50"},
        {checkTeam, "83 EC 0C 8B 44 24 10 53 55 56 8B 35 ?? ?? ?? ?? 57 50"},
        {0x3987F4, "8B 4C 24 20 0F 57 C0 F3 0F 11 01"},
        {0x3987FF, "B0 01 83 C4 0C C2 14 00"},
        {0x398807, "80 7C 24 1C 00 75 F3 B0 01 83 C4 0C C2 14 00"},
    };
    struct Call { std::uint32_t site, target; };
    static constexpr Call calls[] = {
        {0xE7E40D, 0x383CE0}, {0xE7E423, 0x383CE0},
        {0xE9D4E0, sendImpact}, {0xE6E4EA, 0x399E10},
        {0x399E30, checkTeam},
    };
};
static_assert(sizeof(CharacterCombatTraceProfile::Vector) == 12);
}
