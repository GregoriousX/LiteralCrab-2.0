// SPDX-License-Identifier: GPL-3.0-only
// Ported from CrabeLoader dev RenderHook::paceFrame: QPC + waitable timer + short final spin.
#include "frame_pacer.hpp"
#include <intrin.h>

namespace crabe::di2 {
namespace {
    long long now() { LARGE_INTEGER value{}; QueryPerformanceCounter(&value); return value.QuadPart; }
}
FramePacer::~FramePacer() { if (timer) CloseHandle(timer); }
void FramePacer::reset() noexcept { next = 0; }
void FramePacer::pace(unsigned limit) {
    if (!frequency) { LARGE_INTEGER value{}; QueryPerformanceFrequency(&value); frequency = value.QuadPart; }
    if (!frequency || !limit) { next = 0; return; }
    const long long period = frequency / limit;
    long long current = now();
    // Loads and Alt+Tab do not cause a burst of catch-up frames.
    if (!next || current - next > period) next = current;
    if (!timerAttempted) {
        timerAttempted = true;
        timer = CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
        highResolution = timer != nullptr;
        if (!timer) timer = CreateWaitableTimerExW(nullptr,nullptr,0,TIMER_ALL_ACCESS);
    }
    // Start at 0.2 ms, adapting to measured timer wake-up lateness. Keep the
    // legacy margin for fallback timers and >=500 FPS: measured wake jitter
    // is material at 1 ms periods. Never retry failed timer creation per frame.
    if (!timerMargin) timerMargin = frequency / 5000;
    const bool adaptive = highResolution && limit < 500;
    for (;;) {
        current = now();
        const long long remaining = next - current;
        if (remaining <= 0) break;
        const long long spin = adaptive ? timerMargin : frequency * 3 / 2000;
        if (remaining > spin) {
            LARGE_INTEGER due{};
            due.QuadPart = -((remaining - spin) * 10000000LL / frequency);
            if (timer && SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)) {
                const auto wakeAt = next - spin;
                WaitForSingleObject(timer,INFINITE);
                if (adaptive) {
                    const auto late = now() - wakeAt;
                    const auto desired = late + frequency / 10000;
                    const auto bounded = desired < frequency / 5000 ? frequency / 5000 :
                        desired > frequency * 9 / 10000 ? frequency * 9 / 10000 : desired;
                    if (bounded > timerMargin) timerMargin = bounded;
                    else timerMargin -= (timerMargin - bounded) / 64;
                }
            } else Sleep(1);
        } else YieldProcessor();
    }
    next += period;
}
}
