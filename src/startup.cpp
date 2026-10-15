// SPDX-License-Identifier: GPL-3.0-only
// The PC startup list queues three movies: AvLogo, StudioLogos and DIS.
// Skipping the queue leaves it empty. The game already returns immediately
// from an empty list, which is what it does when those movies are absent.
#include "startup.hpp"
#include "common.hpp"
#include "engine_profile.hpp"

namespace crabe::di2 {
void installStartup(HMODULE module) {
    if (!config().skipIntro) {
        log("Startup: logo movies play as usual.");
        return;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const bool matched = codeMatches(base + GameProfile::logoRva, GameProfile::logoPrologue) &&
        codeMatches(base + GameProfile::logoLoopRva, GameProfile::logoLoopPattern) &&
        callsTo(base, GameProfile::logoCaller, GameProfile::logoRva);
    const auto displacement = static_cast<int>(GameProfile::logoIncRva - (GameProfile::logoLoopRva + 2));
    if (!matched || displacement < -128 || displacement > 127) {
        log("Startup: SkipIntro unavailable: logo sequence differs. Movies play as usual.");
        return;
    }
    auto* site = reinterpret_cast<unsigned char*>(base + GameProfile::logoLoopRva);
    DWORD previous{};
    if (!VirtualProtect(site, 2, PAGE_EXECUTE_READWRITE, &previous)) {
        log("Startup: SkipIntro unavailable: the logo list cannot be changed. Movies play as usual.");
        return;
    }
    site[0] = 0xEB;
    site[1] = static_cast<unsigned char>(displacement);
    DWORD restored{};
    VirtualProtect(site, 2, previous, &restored);
    FlushInstructionCache(GetCurrentProcess(), site, 2);
    log("Startup: logo movies skipped. The movie files were left in place.");
}
}
