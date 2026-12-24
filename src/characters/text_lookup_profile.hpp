// SPDX-License-Identifier: GPL-3.0-only
// Verified addresses (RVA) of the game's text lookup.
#pragma once
#include <cstdint>

namespace crabe::di2 {
// const char* __thiscall Translate(key, secondary, returnKeyIfMissing).
struct TextLookupProfile {
    static constexpr std::uint32_t lookup = 0x2D6E30, lookupEnd = 0x2D7174;
    static constexpr const char* pattern =
        "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 81 EC 24 08 00 00 80 BC 24 3C 08 00 00 00";
    static constexpr const char* endPattern = "C2 0C 00";
    // Flash texts and the script function Translator_TranslateString both come through here.
    static constexpr std::uint32_t callers[] = {0x4225FE, 0x422612};
};
}
