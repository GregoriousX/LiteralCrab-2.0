// SPDX-License-Identifier: GPL-3.0-only
// Verified addresses (RVA) of the avatar progression gadget.
#pragma once
#include <cstdint>

namespace crabe::di2 {
struct SkillUnlockProfile {
    // Runs every frame for each avatar: void __cdecl Update(ProgressionData*, float).
    static constexpr std::uint32_t update = 0xEEC850;
    static constexpr const char* updatePattern =
        "8B 4C 24 04 85 C9 74 11 F3 0F 10 44 24 08 51 F3 0F 11 04 24 E8 ?? ?? ?? ?? C3";
    // The game's own "MaxProgression" effect: level 20, every skill bought, saved.
    static constexpr std::uint32_t unlockAll = 0xEEC870, unlockAllCaller = 0x995553;
    static constexpr const char* unlockAllPattern =
        "83 EC 10 53 55 56 8B F1 83 7E 08 00 57 0F 84 ?? ?? ?? ?? 51 8B 0E C7 46 0C 14 00 00 00 8B C4 89 08";
    // void __thiscall SetBit(bit, unlocked). Also saves.
    static constexpr std::uint32_t setBit = 0xEE7710, setBitCaller = 0xEEC953;
    static constexpr const char* setBitPattern =
        "56 8B F1 8B 4C 24 08 8B C1 83 E1 07 BA 01 00 00 00 C1 E8 03 D3 E2 80 7C 24 0C 00 74 0F 08 54 30 10";
    // int __thiscall PlayerFromAvatar(handle) on the player list; negative for anyone else.
    static constexpr std::uint32_t playerOf = 0xC9F5E0, playerOfCaller = 0xEE7661;
    static constexpr const char* playerOfPattern = "83 7C 24 04 00 53 8B D9 75 07 83 C8 FF 5B C2 04 00";
    static constexpr std::uint32_t playersInsn = 0xEE765B, players = 0x16877C4;
    // How the game tells a skill reset from a skill: a required level above zero at +44.
    static constexpr std::uint32_t resetCheck = 0xA71696;
    static constexpr const char* resetCheckPattern = "F3 0F 10 40 44 0F 2F 05";
    // The game's confirmation sound: Play(result, name).
    static constexpr std::uint32_t playSound = 0x377FF0, playSoundCaller = 0x995562;
    static constexpr const char* playSoundPattern = "F3 0F 10 05 ?? ?? ?? ?? 8B 44 24 08 56 8B 74 24 08 51";
};
}
