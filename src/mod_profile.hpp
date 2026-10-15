// SPDX-License-Identifier: GPL-3.0-only
// Measured Lua 5.1 and archive-loader ABI of the supported DI2 PC executable.
#pragma once
#include <cstdint>

namespace crabe::di2 {
struct ModFunction { std::uint32_t rva; const char* pattern; std::uint32_t caller; };
inline constexpr ModFunction luaFunctions[] = {
    {0x6B120, "83 EC 08 8B 44 24 10 8B 54 24 18 8B 4C 24 14 52", 0x79519}, // loadbuffer, loadstring
    {0x69420, "8B 4C 24 04 8B 41 08 2B 41 0C C1 F8 03 C3", 0x78D59},     // gettop, print
    {0x69430, "8B 4C 24 08 8B 44 24 04 85 C9 78 37 8B 50 0C", 0x79850},  // settop, xpcall
    {0x695E0, "8B 4C 24 08 56 8B 74 24 08 8B D6 E8 20 FC FF FF 8B 4E 08 8B 10 89 11", 0x78D83}, // pushvalue
    {0x69510, "56 8B 74 24 08 57 8B 7C 24 10 81 FF EF D8 FF FF", 0x7987A}, // insert, xpcall
    {0x69C20, "56 57 8B 7C 24 0C 8B 47 10 8B 48 44 3B 48 40", 0x79D73},   // pushcclosure, base open
    {0x6A2A0, "8B 4C 24 10 83 EC 08 56 8B 74 24 10 85 C9 75 04", 0x79864}, // pcall, xpcall
    {0x698E0, "56 8B 74 24 08 57 8B 7C 24 10 8B CF 8B D6", 0x78D9E},       // tolstring, print
};
struct ModLibrary { std::uint32_t rva; const char* prefix; unsigned count; };
inline constexpr ModLibrary modLibraries[] = {
    {0x11BC730, "", 26}, {0x11BC0D0, "table.", 9},
    {0x11BB9D0, "string.", 15}, {0x11BB820, "math.", 28},
};
struct AssetProfile {
    static constexpr std::uint32_t load = 0x1EE90, loadAlloc = 0x1F270;
    static constexpr std::uint32_t signal = 0x1E2D0, allocate = 0xA0A0;
    static constexpr const char* loadPattern =
        "8B 44 24 04 81 EC 84 00 00 00 57 50 8D 4C 24 0C 68 80 00 00 00 51 E8 35 F6 FF FF";
    static constexpr const char* allocPattern =
        "8B 44 24 04 81 EC 84 00 00 00 56 50 8D 4C 24 0C 68 80 00 00 00 51 E8 55 F2 FF FF";
    static constexpr const char* signalPattern = "8B 01 50 FF 15 ?? ?? ?? ?? C3";
    static constexpr const char* allocatePattern = "8B 44 24 0C 8B 4C 24 04 85 C0 74 02 89 08";
    static constexpr const char* loadStatus = "89 79 18 89 71 14 C7 41 10 00 00 00 00";
    static constexpr const char* allocStatus = "89 51 18 8B 46 10 03 C7 83 C4 1C 89 41 14 C7 41 10 00 00 00 00";
};
}
