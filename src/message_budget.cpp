// SPDX-License-Identifier: GPL-3.0-only
// Once per frame the game handles window messages until the queue is empty. While the mouse
// moves, new messages can arrive as fast as they are handled, and no frame is drawn until the
// movement stops: hitches of 50 to 380 ms were measured. Limit the time spent per frame. The
// remaining messages stay in the Windows queue and are handled in the next frame.
#include "message_budget.hpp"
#include "common.hpp"
#include "engine_profile.hpp"
#include "imports.hpp"
#include <intrin.h>

namespace crabe::di2 {
namespace {
ImportPatch peekImport, sleepImport;
std::uintptr_t sleepReturn{};
FrameSleep frameSleep;
std::uintptr_t loopReturn{};
long long limit{}, frequency{};
MessageBudget budget;  // Only touched by the one call site, which runs on the window thread.

long long ticks() noexcept { LARGE_INTEGER value{}; QueryPerformanceCounter(&value); return value.QuadPart; }
BOOL WINAPI peekMessage(LPMSG message, HWND window, UINT first, UINT last, UINT remove) {
    const auto original = reinterpret_cast<decltype(&PeekMessageW)>(peekImport.original);
    if (reinterpret_cast<std::uintptr_t>(_ReturnAddress()) != loopReturn)
        return original(message, window, first, last, remove);
    if (budget.spent(ticks(), limit)) {
        static bool reported{};
        if (!reported) {
            reported = true;
            log("Message budget: first long message run ended after %u message(s); the rest waits for the next frame.",
                budget.count());
        }
        return FALSE;
    }
    const BOOL result = original(message, window, first, last, remove);
    budget.fetched(result != FALSE);
    return result;
}
void WINAPI windowSleep(DWORD milliseconds) {
    if (milliseconds == 1 && reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == sleepReturn &&
        frameSleep.skip(presentCount())) return;
    reinterpret_cast<decltype(&Sleep)>(sleepImport.original)(milliseconds);
}
}
void installSleeplessWindow(HMODULE host) {
    if (!config().sleeplessWindow) return;
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!codeMatches(base + GameProfile::messageSleepRva, GameProfile::messageSleepPattern)) {
        log("Sleepless window thread unavailable: the message loop differs. Native sleep kept.");
        return;
    }
    sleepReturn = base + GameProfile::messageSleepReturn;
    if (sleepImport.install(host, "KERNEL32.dll", "Sleep", reinterpret_cast<void*>(&windowSleep)))
        log("Sleepless window thread: the 1 ms sleep before each frame is skipped.");
}
void installMessageBudget(HMODULE host) {
    const unsigned milliseconds = config().messageBudget;
    if (!milliseconds) {
        log("Message budget: off. The game handles every waiting message before each frame.");
        return;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!codeMatches(base + GameProfile::messageLoopRva, GameProfile::messageLoopPattern)) {
        log("Message budget unavailable: the message loop differs. Native handling kept.");
        return;
    }
    LARGE_INTEGER value{};
    QueryPerformanceFrequency(&value);
    frequency = value.QuadPart;
    limit = frequency * milliseconds / 1000;
    loopReturn = base + GameProfile::messageLoopReturn;
    if (peekImport.install(host, "USER32.dll", "PeekMessageW", reinterpret_cast<void*>(&peekMessage)))
        log("Message budget: at most about %u ms of window messages per frame.", milliseconds);
}
}
