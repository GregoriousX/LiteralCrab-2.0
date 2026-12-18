// SPDX-License-Identifier: GPL-3.0-only
// The PC startup list queues three movies: AvLogo, StudioLogos and DIS.
// Skipping the queue leaves it empty. The game already returns immediately
// from an empty list, which is what it does when those movies are absent.
#include "startup.hpp"
#include "common.hpp"
#include "engine_profile.hpp"
#include <cstring>

namespace crabe::di2 {
void installHostTimeout(HMODULE module) {
    if (!config().shortHostTimeout) {
        log("World loading: ShortHostTimeout disabled.");
        return;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    if (!codeMatches(base + GameProfile::hostWaitRva, GameProfile::hostWaitPattern)) {
        log("World loading: host timeout unchanged because the session code differs.");
        return;
    }
    // Change only the immediate in ADD EAX, 20000. The game still initiates the
    // session, accepts early completion and runs its own timeout handling.
    auto* site = reinterpret_cast<void*>(base + GameProfile::hostTimeoutRva);
    constexpr auto ms = GameProfile::shortHostTimeoutMs;
    DWORD previous{};
    if (!VirtualProtect(site, sizeof(ms), PAGE_EXECUTE_READWRITE, &previous)) {
        log("World loading: cannot change host timeout (Win32 %lu).", GetLastError());
        return;
    }
    std::memcpy(site, &ms, sizeof(ms));
    DWORD ignored{};
    const BOOL restored = VirtualProtect(site, sizeof(ms), previous, &ignored);
    const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), site, sizeof(ms));
    if (!restored || !flushed) {
        log("World loading: host timeout written, protection restored=%d, cache flushed=%d.", restored, flushed);
        return;
    }
    log("World loading: host session timeout reduced from 20000 to %u ms.", ms);
}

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
