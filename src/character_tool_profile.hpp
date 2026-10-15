// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>

namespace crabe::di2 {
// Measured against the shipped DI2 PC executable; DI1 layouts differ.
struct CharacterToolProfile {
    using UnlockedFn = bool(__thiscall*)(void*, const char*); // native result is AL
    using WorldFn = int(__thiscall*)(void*, const void*);
    using RefreshFn = void(__thiscall*)(void*, bool);
    static constexpr std::uint32_t unlocked = 0xD47F60;
    static constexpr std::uint32_t world = 0xD85120;
    static constexpr std::uint32_t refresh = 0xD986E0;
    static constexpr std::size_t entries = 0x10, count = 0x14;
    static constexpr std::size_t owner = 0, name = 0x34, prefixes = 0x14;
    static constexpr std::size_t cachedWorld = 0x70, flags = 0x7C;
    struct Pattern { std::uint32_t rva; const char* bytes; };
    static constexpr Pattern patterns[] = {
        {unlocked, "8B 44 24 04 53 55 56 57 6A 00 50 8B F9 E8"},
        {0xD47F72, "8B 5F 14 83 C4 08 33 F6 8B E8 85 DB"},
        {0xD47F80, "56 8D 4F 10 E8 ?? ?? ?? ?? 8B 08 8D 41 14"},
        {0xD47FA5, "8A 41 7C 5F 5E C0 E8 02 5D 24 01 5B C2 04 00"},
        {world, "53 8B D9 83 7B 70 FF 0F 85"},
        {0xD851C7, "8B 43 70 5B C2 04 00"},
        {refresh, "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 0C"},
        {0xD98709, "8B 06 57 50 E8"},
        {0xD98931, "F6 46 7C 04 0F 84 ?? ?? ?? ?? 8B 46 14 85 C0"},
        {0xD9894A, "85 C0 0F 95 C0 02 C0 02 C0 32 46 7C 24 04 30 46 7C"},
        {0xD98A76, "C2 04 00"},
        {0xD9DCF1, "89 0E 8D 4E 04"},
        {0xD9DD0D, "8B 44 24 28 6A 00 50 89 46 34"},
        {0xD9DD6A, "8D 47 04 89 46 14"},
        {0xD9DE30, "C7 46 70 FF FF FF FF"},
        {0x3A1120, "8B 01 8B 4C 24 04 8D 04 88 C2 04 00"},
    };
    struct Call { std::uint32_t site, target; };
    static constexpr Call calls[] = {
        {0xD47F84, 0x3A1120},
        {0x6A5B77, unlocked}, // script query
        {0x774C7C, unlocked}, // auto-equip command
        {0xD9878C, world}, // upgrade validation
        {0xD98945, world}, // after native unlock/progression checks
        {0xD9870D, 0x383CE0}, // direct parent actor handle
        {0xD9DE3A, refresh}, // initial inventory construction
        {0xD9D53D, refresh}, // ordinary native availability refresh
    };
};
}
