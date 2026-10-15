// SPDX-License-Identifier: GPL-3.0-only
#include "../src/gamma.cpp"
#include <cstdio>
#include <cstdlib>
namespace crabe::di2 {
    unsigned probes{};
    const Config& config() noexcept { static Config options; return options; }
    bool readable(const void*, std::size_t) noexcept { ++probes; return false; }
    bool codeMatches(std::uintptr_t, const char*) noexcept { return false; }
    bool callsTo(std::uintptr_t, std::uint32_t, std::uint32_t) noexcept { return false; }
    void log(const char*, ...) {}
}
using namespace crabe::di2;
static void __fastcall unusedApply(void*, void*) {}
int main() {
    armed = true; apply = reinterpret_cast<ApplyGamma>(&unusedApply);
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    minInterval = frequency.QuadPart / 2;
    for (unsigned i = 0; i < 10000; ++i) serviceGamma();
    if (probes != 1) return 1;
    nextCheck = 0; serviceGamma();
    if (probes != 2) return 1;
    armed = false; serviceGamma();
    if (probes != 2) return 1;
    std::puts("PASS: gamma polling throttles validation even when objects are not ready");
}
