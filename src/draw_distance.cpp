// SPDX-License-Identifier: GPL-3.0-only
// [Display] DetailDistance: how far small objects stay drawn in the main view.
//
// Every frame the visibility setup reads the main view's pop and fade radii from a
// static table. An object whose bounding sphere covers less than the pop radius on
// screen is skipped; between pop and fade it is drawn translucent. The option writes
// smaller radii into entry 0 once, before the engine starts. Shadow cascades, the
// far plane, fog, level-of-detail swaps and actor shutdown distances keep their values.
#include "draw_distance.hpp"
#include "common.hpp"
#include "engine_profile.hpp"
#include "policy.hpp"
#include <cmath>
#include <cstring>

namespace crabe::di2 {
namespace {
    bool operandIs(std::uintptr_t base, unsigned offset, std::uint32_t rva) {
        const auto address = base + GameProfile::detailCullRva + offset;
        return readable(reinterpret_cast<void*>(address), 4) &&
            *reinterpret_cast<const std::uint32_t*>(address) == base + rva;
    }
    bool tableIs(std::uintptr_t base, std::uint32_t rva, const float (&expected)[4]) {
        const auto* table = reinterpret_cast<const void*>(base + rva);
        return readable(table, sizeof(expected)) && std::memcmp(table, expected, sizeof(expected)) == 0;
    }
    bool writeFloat(std::uintptr_t address, float value) {
        DWORD old{};
        if (!VirtualProtect(reinterpret_cast<void*>(address), sizeof(value), PAGE_READWRITE, &old)) return false;
        std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(value));
        DWORD ignored{};
        VirtualProtect(reinterpret_cast<void*>(address), sizeof(value), old, &ignored);
        return true;
    }
}

void installDetailDistance(HMODULE module) {
    const float multiplier = config().detailDistance;
    if (multiplier == 0.f) {
        log("Detail distance: small objects keep the native culling distance.");
        return;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    if (!codeMatches(base + GameProfile::detailCullRva, GameProfile::detailCullPattern) ||
        !operandIs(base, GameProfile::detailPixelOperand, GameProfile::detailPixelRva) ||
        !operandIs(base, GameProfile::detailPopOperand, GameProfile::detailPopRva) ||
        !operandIs(base, GameProfile::detailFadeOperand, GameProfile::detailFadeRva) ||
        !tableIs(base, GameProfile::detailPopRva, GameProfile::detailPopTable) ||
        !tableIs(base, GameProfile::detailFadeRva, GameProfile::detailFadeTable)) {
        log("Detail distance unavailable: visibility code or tables differ. Native distance kept.");
        return;
    }
    const auto radii = detailCullRadii(multiplier);
    // Pop first: while only one entry has changed, fade stays above pop.
    if (!writeFloat(base + GameProfile::detailPopRva, radii.pop) ||
        !writeFloat(base + GameProfile::detailFadeRva, radii.fade)) {
        writeFloat(base + GameProfile::detailPopRva, GameProfile::detailPopTable[0]);
        log("Detail distance: table write refused (Win32 %lu). Native distance kept.", GetLastError());
        return;
    }
    log("Detail distance x%.2f: main-view pop/fade radius %.3f/%.3f px at 1280x720 (native 5/10).",
        multiplier, radii.pop, radii.fade);
}

namespace {
    // Read by the ExpendablesManager constructor through the redirected operands.
    float propPopin{}, propPopout{};
    bool writeOperand(std::uintptr_t address, const void* target) {
        DWORD old{};
        if (!VirtualProtect(reinterpret_cast<void*>(address), 4, PAGE_EXECUTE_READWRITE, &old)) return false;
        const auto value = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(target));
        std::memcpy(reinterpret_cast<void*>(address), &value, 4);
        DWORD ignored{};
        VirtualProtect(reinterpret_cast<void*>(address), 4, old, &ignored);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(address), 4);
        return true;
    }
    bool pointsTo(std::uintptr_t address, std::uintptr_t target) {
        return readable(reinterpret_cast<void*>(address), 4) &&
            *reinterpret_cast<const std::uint32_t*>(address) == target;
    }
}

void installPropDistance(HMODULE module) {
    const float multiplier = config().propDistance;
    if (multiplier == 0.f) return;
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const auto store = base + GameProfile::propStoreRva;
    const float nativePopin = 7800.f, nativePopout = 8000.f;
    if (!codeMatches(store, GameProfile::propStorePattern) ||
        !pointsTo(store + GameProfile::propPopinOperand, base + GameProfile::propPopinRva) ||
        !pointsTo(store + GameProfile::propPopoutOperand, base + GameProfile::propPopoutRva) ||
        !readable(reinterpret_cast<void*>(base + GameProfile::propPopinRva), 4) ||
        std::memcmp(reinterpret_cast<void*>(base + GameProfile::propPopinRva), &nativePopin, 4) != 0 ||
        std::memcmp(reinterpret_cast<void*>(base + GameProfile::propPopoutRva), &nativePopout, 4) != 0 ||
        !callsTo(base, GameProfile::propCtorCaller, GameProfile::propCtorRva) ||
        !codeMatches(base + GameProfile::propGlobalStore, GameProfile::propGlobalStorePattern) ||
        !pointsTo(base + GameProfile::propGlobalStore + 1, base + GameProfile::propGlobalRva)) {
        log("Prop distance unavailable: expendables code differs. Native distance kept.");
        return;
    }
    const auto radii = propRadii(multiplier);
    propPopin = radii.popinSquared;
    propPopout = radii.popoutSquared;
    const auto manager = *reinterpret_cast<std::uintptr_t*>(base + GameProfile::propGlobalRva);
    if (manager) {
        // Already constructed: the fields are the ones the constructor filled.
        auto* fields = reinterpret_cast<float*>(manager + GameProfile::propPopinField);
        if (!readable(fields, 8) || fields[0] != nativePopin || fields[1] != nativePopout) {
            log("Prop distance unavailable: expendables manager already changed. Native distance kept.");
            return;
        }
        fields[0] = propPopin;
        fields[1] = propPopout;
    }
    // Pop-out first: while only one operand points at the new value, pop-out stays above pop-in.
    if (!writeOperand(store + GameProfile::propPopoutOperand, &propPopout) ||
        !writeOperand(store + GameProfile::propPopinOperand, &propPopin)) {
        writeOperand(store + GameProfile::propPopoutOperand, reinterpret_cast<void*>(base + GameProfile::propPopoutRva));
        log("Prop distance: code write refused (Win32 %lu). Native distance kept.", GetLastError());
        return;
    }
    log("Prop distance x%.2f: street props appear within %.0f m and leave beyond %.0f m (native 88/89 m).",
        multiplier, std::sqrt(propPopin), std::sqrt(propPopout));
}
}
