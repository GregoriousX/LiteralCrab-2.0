// SPDX-License-Identifier: GPL-3.0-only
// The production DI2 completion path, with a synthetic allocator/status object.
#include "../src/asset_loader.cpp"
#include <array>
#include <cstdio>
using namespace crabe::di2;
static unsigned signals{}, nativeCalls{}, requestedBytes{};
static bool failedAllocation{};
static void __fastcall fakeSignal(void*, void*) { ++signals; }
static void* __cdecl fakeAllocate(unsigned bytes, bool, unsigned*, void*) {
    requestedBytes = bytes; return failedAllocation ? nullptr : std::malloc(bytes);
}
static bool __cdecl fakeLoad(const char*, void*, unsigned, unsigned, void*) { ++nativeCalls; return false; }
static bool __cdecl fakeAlloc(const char*, void**, unsigned, bool, void*, void*) { ++nativeCalls; return false; }
static bool fakeProvider(const char* name, std::string& data) {
    if (std::strcmp(name, "matched")) return false;
    data = "mod bytes"; return true;
}
static void check(bool ok) { if (!ok) { std::puts("FAIL: DI2 asset completion ABI"); std::exit(1); } }
int main() {
    signal = reinterpret_cast<SignalFn>(&fakeSignal); allocate = &fakeAllocate;
    provider = &fakeProvider; originalLoad = &fakeLoad; originalLoadAndAlloc = &fakeAlloc;
    std::array<unsigned, 8> status{};
    char buffer[16]{};
    check(hookLoad("matched", buffer, 4, 4, status.data()));
    check(std::string_view(buffer, 4) == "byte" && status[5] == 4 && status[4] == 0 &&
          status[6] == reinterpret_cast<unsigned>(buffer) && signals == 1);
    check(!hookLoad("absent", buffer, 4, 0, status.data()) && nativeCalls == 1);
    check(!hookLoad("matched", buffer, 4, 100, status.data()) && nativeCalls == 2 && signals == 1);
    void* out{};
    check(hookLoadAndAlloc("matched", &out, 2, false, nullptr, status.data()));
    check(out && requestedBytes == 11 && status[5] == 11 && status[6] == reinterpret_cast<unsigned>(out) &&
          std::string_view(static_cast<char*>(out), 9) == "mod bytes" &&
          static_cast<char*>(out)[9] == 0 && static_cast<char*>(out)[10] == 0 && signals == 2);
    std::free(out); out = nullptr;
    check(!hookLoadAndAlloc("matched", &out, UINT_MAX, false, nullptr, status.data()) && !out && nativeCalls == 3);
    failedAllocation = true;
    check(!hookLoadAndAlloc("matched", &out, 0, false, nullptr, status.data()) && !out && nativeCalls == 4 && signals == 2);
    std::puts("PASS: DI2 asset read/allocate completion, partial reads, missing-file and allocation fallback");
}
