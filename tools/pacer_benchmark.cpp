// SPDX-License-Identifier: GPL-3.0-only
// Interleaved standalone timing/CPU comparison; never loads or launches the game.
#include "frame_pacer.hpp"
#include <intrin.h>
#include <algorithm>
#include <cstdio>
#include <vector>

static long long ticks() { LARGE_INTEGER t{}; QueryPerformanceCounter(&t); return t.QuadPart; }
static unsigned long long cpuTicks() {
    FILETIME creation{}, exit{}, kernel{}, user{};
    GetThreadTimes(GetCurrentThread(), &creation, &exit, &kernel, &user);
    const auto value = [](FILETIME t) {
        return (static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    return value(kernel) + value(user);
}
// The 0.4.1 pacer, retained here as a measurement baseline only.
struct BaselinePacer {
    long long frequency{}, next{};
    HANDLE timer{};
    ~BaselinePacer() { if (timer) CloseHandle(timer); }
    void pace(unsigned limit) {
        if (!frequency) { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); frequency = f.QuadPart; }
        if (!frequency || !limit) { next = 0; return; }
        const auto period = frequency / limit;
        auto current = ticks();
        if (!next || current - next > period) next = current;
        if (!timer) {
            timer = CreateWaitableTimerExW(nullptr, nullptr, 0x2, TIMER_ALL_ACCESS);
            if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
        }
        const auto spin = frequency * 3 / 2000;
        for (;;) {
            current = ticks();
            const auto remaining = next - current;
            if (remaining <= 0) break;
            if (remaining > spin) {
                LARGE_INTEGER due{}; due.QuadPart = -((remaining - spin) * 10000000LL / frequency);
                if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE);
                else Sleep(1);
            } else YieldProcessor();
        }
        next += period;
    }
};
template<class Pacer> static void sample(const char* variant, unsigned trial, unsigned cap, long long frequency) {
    Pacer pacer;
    for (unsigned i = 0; i < cap / 4; ++i) pacer.pace(cap);
    std::vector<double> intervals; intervals.reserve(cap * 2);
    const auto cpuStart = cpuTicks();
    const auto start = ticks(); auto previous = start;
    for (unsigned i = 0; i < cap * 2; ++i) {
        pacer.pace(cap);
        const auto current = ticks();
        intervals.push_back((current - previous) * 1000.0 / frequency);
        previous = current;
    }
    const auto elapsed = (previous - start) / static_cast<double>(frequency);
    const auto cpuMs = (cpuTicks() - cpuStart) / 10000.0;
    std::sort(intervals.begin(), intervals.end());
    const auto percentile = [&](unsigned p) { return intervals[(intervals.size()-1) * p / 100]; };
    std::printf("%s,%u,%u,%.6f,%.3f,%.3f,%.3f,%.6f,%.6f,%.6f,%.6f\n", variant, trial, cap,
        elapsed, intervals.size()/elapsed, cpuMs, cpuMs/(elapsed*10), percentile(50), percentile(95), percentile(99), intervals.back());
    std::fflush(stdout);
}
int main() {
    LARGE_INTEGER f{}; QueryPerformanceFrequency(&f);
    std::puts("variant,trial,cap,seconds,fps,cpu_ms,cpu_percent_one_logical_cpu,p50_ms,p95_ms,p99_ms,max_ms");
    for (unsigned trial = 1; trial <= 3; ++trial) {
        for (unsigned cap : {60u,120u,240u,1000u}) {
            if (trial % 2) sample<BaselinePacer>("baseline", trial, cap, f.QuadPart);
            sample<crabe::di2::FramePacer>("adaptive", trial, cap, f.QuadPart);
            if (!(trial % 2)) sample<BaselinePacer>("baseline", trial, cap, f.QuadPart);
        }
    }
}
