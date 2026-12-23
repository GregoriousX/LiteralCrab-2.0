// SPDX-License-Identifier: GPL-3.0-only
#include "../src/traffic_distance.cpp"
#include "engine_profile.hpp"
#include <cstdio>
#include <cstdlib>

using namespace crabe::di2;
namespace {
void check(bool pass, const char* label) {
    if (!pass) {
        std::fprintf(stderr, "FAIL: %s\n", label);
        std::exit(1);
    }
}

void __fastcall capture(float* destination, void*, float value) {
    *destination = value;
}

// Exercise the real call boundary with a synthetic traffic record.
// Keep a normal call boundary so the compiler spills volatile XMM registers
// around the inline assembly, just as it does at the game's setter call.
__declspec(noinline) void invoke(void* record, float* destination, float value) {
    __asm {
        push esi
        mov esi, record
        mov ecx, destination
        push value
        call movingDistanceBridge
        pop esi
    }
}

__declspec(noinline) void invokeFade(void* record, float* destination, float value) {
    __asm {
        push esi
        mov esi, record
        mov ecx, destination
        push value
        call trafficFadeBridge
        pop esi
    }
}

void testFade() {
    unsigned char manager[0xB0]{}, record[0x28]{};
    auto* pointer = manager;
    std::memcpy(record + 0x24, &pointer, sizeof(pointer));
    setAlpha = reinterpret_cast<SetDistance>(reinterpret_cast<std::uintptr_t>(&capture));
    movingFadeScale = parkedFadeScale = 1.5f;
    const MovingDistances moving{225, 247.5f, 30, 120, 225}, parked{300, 322.5f, 120, 120, 300};
    std::memcpy(manager + 0x88, &moving, sizeof(moving));
    std::memcpy(manager + 0x9C, &parked, sizeof(parked));
    const auto alpha = [&](unsigned type, float value) {
        float result = -1.f;
        std::memcpy(record + 0x18, &type, sizeof(type));
        invokeFade(record, &result, value);
        return result;
    };
    for (unsigned type : {2u, 3u}) {
        check(alpha(type, 0) == 0 && alpha(type, 0.125f) == 0.5f && alpha(type, 0.25f) == 1 &&
              alpha(type, 0.75f) == 1 && alpha(type, 1) == 1, "quarter second NPC fade");
    }
    for (unsigned type : {0u, 1u, 4u}) check(alpha(type, 0.5f) == 0.5f, "non-car timing");
    parkedFadeScale = 0;
    check(alpha(3, 0.25f) == 0.25f && alpha(2, 0.25f) == 1, "independent options");
    std::memset(manager, 0, sizeof(manager));
    check(alpha(2, 0.125f) == 0.125f, "unmodified zone timing");
}

void testBridge() {
    unsigned char manager[0x9C]{}, record[0x28]{};
    auto* pointer = manager;
    std::memcpy(record + 0x24, &pointer, sizeof(pointer));
    setDistance = reinterpret_cast<SetDistance>(reinterpret_cast<std::uintptr_t>(&capture));
    trafficScale = 1.5f;
    float result{};
    const auto run = [&](MovingDistances values, float value = 170.f) {
        std::memcpy(manager + 0x88, &values, sizeof(values));
        invoke(record, &result, value);
        return result;
    };
    const MovingDistances extended{225, 247.5f, 30, 120, 225};
    check(run(extended) == 255, "moving NPC shutdown follows zone distances");
    check(run(extended, 20) == 20, "parked shutdown unchanged");
    check(run({150, 165, 30, 80, 150}) == 170, "stock zones unchanged");
    check(run({225, 247.5f, 30, 80, 225}) == 170, "partial zone override ignored");
    check(run({300, 322.5f, 80, 80, 300}) == 170, "parked data ignored");
    std::memset(record, 0, sizeof(record));
    invoke(record, &result, 170);
    check(result == 170, "missing manager keeps native value");
}

void testImage(const char* path) {
    HMODULE image = LoadLibraryExA(path, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    check(image != nullptr, "load EXE as data");
    const auto* src = reinterpret_cast<const unsigned char*>(reinterpret_cast<std::uintptr_t>(image) & ~3u);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(src + reinterpret_cast<const IMAGE_DOS_HEADER*>(src)->e_lfanew);
    check(nt->OptionalHeader.SizeOfImage == GameProfile::sizeOfImage, "game image size");
    auto* data = static_cast<unsigned char*>(VirtualAlloc(nullptr, GameProfile::sizeOfImage,
                                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    check(data != nullptr, "scratch image");
    const auto base = reinterpret_cast<std::uintptr_t>(data);
    for (unsigned rva : {0x900FF0u, 0x1294D30u, setter, 0x8FC76Fu, 0x8FC8C8u, 0x8BAC50u})
        std::memcpy(data + rva, src + rva, 96);
    std::memcpy(data + 0x910F60, src + 0x910F60, 128);
    std::memcpy(data + alphaSetter, src + alphaSetter, 48);
    for (unsigned rva : {0x901034u, 0x901018u}) {
        unsigned value{};
        std::memcpy(&value, data + rva, 4);
        value += base - nt->OptionalHeader.ImageBase;
        std::memcpy(data + rva, &value, 4);
    }
    FreeLibrary(image);
    const auto host = reinterpret_cast<HMODULE>(data);
    check(matchesTrafficCode(base), "Gold Edition traffic layout");
    check(matchesFadeCode(base), "Gold Edition traffic fade");
    data[fadeCall+1] ^= 1;
    check(!matchesFadeCode(base), "reject changed fade call");
    data[fadeCall+1] ^= 1;
    check(!installTrafficDistance(host, 1.f), "default leaves code unchanged");
    for (unsigned rva : {0x901034u, 0x8FC76Fu, 0x8BAC70u, movingCall + 1, parkedCall + 1, setter}) {
        data[rva] ^= 1;
        check(!matchesTrafficCode(base), "reject incompatible traffic code");
        data[rva] ^= 1;
    }
    DWORD old{};
    check(VirtualProtect(data, GameProfile::sizeOfImage, PAGE_READONLY, &old) != 0, "protect image");
    check(installTrafficDistance(host, 1.5f), "install moving NPC override");
    check(installTrafficFade(host, 1.5f, 1.5f) &&
          callsTo(base, fadeCall, reinterpret_cast<std::uintptr_t>(&trafficFadeBridge) - base),
          "install traffic fade override");
    check(callsTo(base, movingCall, reinterpret_cast<std::uintptr_t>(&movingDistanceBridge) - base) &&
          callsTo(base, parkedCall, setter) && codeMatches(base + 0x1294D30, "00 00 2A 43"),
          "only moving call redirected");
    MEMORY_BASIC_INFORMATION info{};
    check(VirtualQuery(data + movingCall, &info, sizeof(info)) && info.Protect == PAGE_READONLY, "protection restored");
    VirtualFree(data, 0, MEM_RELEASE);
}
}

int main() {
    check(!clampTrafficDistance(NAN) && !clampTrafficDistance(1) && clampTrafficDistance(3) == 2, "scale limits");
    testBridge();
    testFade();
    if (const char* path = std::getenv("DI2_EXE"); path && *path) testImage(path);
    else std::puts("SKIP installed image check (DI2_EXE unset)");
    std::puts("PASS traffic shutdown distance");
}
