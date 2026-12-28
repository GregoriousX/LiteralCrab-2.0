// SPDX-License-Identifier: GPL-3.0-only
// Measured DisneyInfinity2.exe sites for Octane::Audio::Internal::EnoughReserve.
// These addresses belong to this executable only.
#pragma once
#include <cstdint>

namespace crabe::di2 {
struct CustomAudioProfile {
    // Octane::Audio::Internal::EnoughReserve(const HandlerData&, bool loadGroup, int8_t* priority).
    static constexpr std::uint32_t enoughReserve = 0xFF4440;
    // The push at +0x0E is an image address (".fev"). The loader relocates it.
    static constexpr const char* enoughReservePrologue =
        "83 EC 4C 53 55 8B 6C 24 58 8B 45 04 56 57 68 ?? ?? ?? ?? 50 89 4C 24 18";
    static constexpr std::uint32_t fevExtPush = 0xFF444E;
    static constexpr std::uint32_t fevExt = 0x1340F90;
    static constexpr std::uint32_t fsbExtPush = 0xFF45B0;
    static constexpr std::uint32_t fsbExt = 0x1341050;
    static constexpr std::uint32_t groupMemCheck = 0xFF446F;
    static constexpr const char* groupMemPattern =
        "83 3D ?? ?? ?? ?? 00 BE ?? ?? ?? ?? 0F 84 90 02";
    static constexpr std::uint32_t groupMemTable = 0x15478D8;
    static constexpr std::uint32_t bankMemCheck = 0xFF464D;
    static constexpr const char* bankMemPattern =
        "83 3D ?? ?? ?? ?? 00 BF ?? ?? ?? ?? 0F 84 B2 00";
    static constexpr std::uint32_t bankMemTable = 0x154A560;
    static constexpr std::uint32_t heapCheckFev = 0xFF450D;
    static constexpr const char* heapCheckFevPattern =
        "8B 8D 64 02 00 00 E8 ?? ?? ?? ?? 8B 55 28 03 57";
    static constexpr std::uint32_t heapCheckFsb = 0xFF4688;
    static constexpr const char* heapCheckFsbPattern =
        "8B 8D 64 02 00 00 E8 ?? ?? ?? ?? 8B 4D 28 03 4F";
    static constexpr std::uint32_t notFoundReturn = 0xFF4711;
    static constexpr const char* notFoundPattern = "5F 5E 5D 32 C0 5B 83 C4 4C C2 0C 00";
    static constexpr std::uint32_t totalFree = 0x30E0;
    static constexpr const char* totalFreePattern = "6A 01 E8 09 F6 FF FF C3";
    static constexpr std::uint32_t totalFreeCalls[] = {0xFF4513, 0xFF4570, 0xFF468E};
    static constexpr std::uint32_t enoughReserveCallers[] = {0xFF516C, 0xFF5D10, 0xFF6424, 0xFF663A};
    static constexpr std::uint32_t heapOffset = 0x264;
    static constexpr std::uint32_t heapReserveOffset = 0x28;
    // CarAudio::StartEngine(const char* engineName) -> bool, __thiscall (ret 4).
    // Returns false with mEngineHandle == -1 when the requested <CreationKey>_engine event is absent.
    static constexpr std::uint32_t startEngine = 0x8EFF80;
    static constexpr const char* startEnginePrologue =
        "56 8B F1 8B 46 7C 40 57 8D 7E 7C 74 07 5F 32 C0 5E C2 04 00";
    static constexpr std::uint32_t startEngineTail = 0x8F0005;
    static constexpr const char* startEngineTailPattern =
        "83 C4 0C 33 C0 83 3F FF 5F 0F 95 C0 5E C2 04 00";
    static constexpr std::uint32_t startEngineCall = 0x80BB97;
    static constexpr std::uint32_t startEngineTailJump = 0x7FC432;
    static constexpr const char* startEngineTailJumpPattern = "E9 49 3B 0F 00";
    static constexpr std::uint32_t engineHandleOffset = 0x7C;
};
}
