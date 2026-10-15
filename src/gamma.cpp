// SPDX-License-Identifier: GPL-3.0-only
// DI2's PC video page omits the 0..1 brightness slider DI1 showed. The game still
// stores that slider and folds it into the colour-correction curve. Gamma=default
// does not write it. Bloom, depth of field, and motion blur are not touched.
#include "gamma.hpp"
#include "common.hpp"
#include "engine_profile.hpp"
#include <cmath>
#include <cstring>

namespace crabe::di2 {
namespace {
    using ApplyGamma = void (__thiscall*)(void* settings);
    bool armed{};
    float desired = 0.5f;
    std::uintptr_t settingsAddress{};
    std::uintptr_t realmAddress{};
    unsigned char* table{};
    ApplyGamma apply{};
    long long nextCheck{};
    long long minInterval{};
    bool announced{};

    bool writable(const void* address, std::size_t length) noexcept {
        if (!readable(address, length)) return false;
        auto cursor = reinterpret_cast<std::uintptr_t>(address);
        const auto end = cursor + length;
        while (cursor < end) {
            MEMORY_BASIC_INFORMATION info{};
            if (!VirtualQuery(reinterpret_cast<void*>(cursor), &info, sizeof(info))) return false;
            const auto protect = info.Protect & 0xFF;
            if (protect != PAGE_READWRITE && protect != PAGE_WRITECOPY &&
                protect != PAGE_EXECUTE_READWRITE && protect != PAGE_EXECUTE_WRITECOPY) return false;
            const auto next = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
            if (next <= cursor) return false;
            cursor = next;
        }
        return true;
    }
    std::uint32_t readImmediate(std::uintptr_t address) noexcept {
        std::uint32_t value{};
        std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
        return value;
    }
}
void installGamma(HMODULE module) {
    const Config& options = config();
    if (!options.gammaOverride) {
        log("Gamma: default. The game's saved brightness is unchanged.");
        return;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const bool matched = codeMatches(base + GameProfile::setGammaRva, GameProfile::setGammaPattern) &&
        codeMatches(base + GameProfile::applyGammaRva, GameProfile::applyGammaPattern) &&
        codeMatches(base + GameProfile::setGammaTableRva + GameProfile::tableStore, GameProfile::gammaTableStore) &&
        callsTo(base, GameProfile::setGammaRva + GameProfile::setGammaCall, GameProfile::applyGammaRva) &&
        callsTo(base, GameProfile::applyGammaRva + GameProfile::applyTableCall, GameProfile::setGammaTableRva);
    if (!matched) {
        log("Gamma unavailable: brightness code differs. The game's saved brightness is unchanged.");
        return;
    }
    const auto settingsA = readImmediate(base + GameProfile::setGammaRva + GameProfile::settingsImmediate);
    const auto settingsB = readImmediate(base + GameProfile::setGammaRva + GameProfile::settingsImmediateRepeat);
    const auto realm = readImmediate(base + GameProfile::applyGammaRva + GameProfile::realmImmediate);
    const auto tableBase = readImmediate(base + GameProfile::setGammaTableRva + GameProfile::tableImmediate);
    if (!settingsA || settingsA != settingsB || !realm || !tableBase) {
        log("Gamma unavailable: brightness pointers differ. The game's saved brightness is unchanged.");
        return;
    }
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    settingsAddress = settingsA;
    realmAddress = realm;
    table = reinterpret_cast<unsigned char*>(static_cast<std::uintptr_t>(tableBase));
    apply = reinterpret_cast<ApplyGamma>(base + GameProfile::applyGammaRva);
    desired = options.gamma;
    minInterval = frequency.QuadPart / 2;
    armed = true;
    log("Gamma %.3f armed. It is applied when the game's settings object exists.", desired);
}
void serviceGamma() noexcept {
    if (!armed || !apply) return;
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (nextCheck && now.QuadPart < nextCheck) return;
    nextCheck = now.QuadPart + minInterval;
    if (!readable(reinterpret_cast<const void*>(settingsAddress), sizeof(void*)) ||
        !readable(reinterpret_cast<const void*>(realmAddress), sizeof(void*))) return;
    auto* settings = *reinterpret_cast<unsigned char**>(settingsAddress);
    if (!writable(settings, GameProfile::gammaSubobject + sizeof(void*))) return;
    auto* block = *reinterpret_cast<unsigned char**>(settings + GameProfile::gammaSubobject);
    if (!writable(block, GameProfile::gammaSlider + sizeof(float))) return;
    // The curve is marked for rebuild only once a realm exists. Retry until the
    // object is large enough for that mark (realm + 0x50, then two dwords at +0x5D8).
    auto* realm = *reinterpret_cast<unsigned char**>(realmAddress);
    if (!readable(realm + 0x628, 8)) return;
    float current{};
    std::memcpy(&current, block + GameProfile::gammaSlider, sizeof(current));
    if (std::isfinite(current) && std::fabs(current - desired) < 0.0005f) return;
    std::memcpy(block + GameProfile::gammaSlider, &desired, sizeof(desired));
    apply(settings);
    unsigned sample = 0;
    if (readable(table + 128, 1)) sample = table[128];
    if (!announced) {
        log("Gamma slider %.3f applied (exponent %.3f, mid curve byte %u).",
            desired, gammaExponent(desired), sample);
        announced = true;
    }
}
}
