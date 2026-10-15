// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
namespace crabe::di2 {
struct ToyBoxProfile {
    // Set IDs are virtual file contexts, not a patched native slot limit.
    // 0x7C8490 belongs to VehicleHeliControllerCreator and MUST NOT be modified.
    static constexpr unsigned firstVirtualSlot = 301, saveVersion = 95;
    // CSaveGame::TotalSets: ToyBox/TbxAdventure branch, verified through LoadDataAsync.
    static constexpr std::uint32_t setLimit = 0xCD89A3, setLimitCaller = 0xCF260C, totalSets = 0xCD88D0;
    static constexpr const char* setLimitPattern = "B8 2C 01 00 00 5B 83 C4 08 C2 04 00";
    static constexpr std::uint32_t setPrefix = 0x91BC75, slotPrefix = 0x91BCAE;
    static constexpr const char* setPrefixPattern = "68 ?? ?? ?? ?? 8B CB E8 ?? ?? ?? ??";
    static constexpr std::uint32_t slotFormatter = 0x91B550;
    static constexpr const char* slotFormatterPattern = "04 41 0F BE C8 51 68 ?? ?? ?? ?? 56 E8";
    static constexpr std::uint32_t legacyReader = 0x83EAA6;
    static constexpr const char* legacyPattern = "83 F8 1F 75 5D 6A 01 55";
    static constexpr std::uint32_t versionWriter = 0x83C369;
    static constexpr const char* versionPattern =
        "8D 4C 24 5C 51 6A 01 68 ?? ?? ?? ?? 57 C7 44 24 6C 5F 00 00 00 E8";
    static constexpr std::uint32_t directoryReader = 0xFECA3F;
    static constexpr const char* directoryPattern =
        "8B 03 8D 8C 24 10 02 00 00 51 50 FF 15 ?? ?? ?? ??";
    // The native loader still accepts the UGC header container used by Toy Box packages.
    static constexpr std::uint32_t ugcHeaderReader = 0xCEF7F5;
    static constexpr const char* ugcPattern = "6A 00 6A 00 68 ?? ?? ?? ?? 8B CE E8";
};
}
