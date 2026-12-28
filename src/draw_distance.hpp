// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "engine_profile.hpp"
#include "policy.hpp"
#include <windows.h>

namespace crabe::di2 {
// [Display] DetailDistance. "default" writes nothing.
void installDetailDistance(HMODULE module);
// [Display] PropDistance: street-prop (expendables) spawn distance.
void installPropDistance(HMODULE module);

// The constructor and an existing manager must use the same distances.
template<class Write>
bool applyPropDistance(std::uintptr_t base, float* fields, const PropRadii& radii, Write write) {
    const auto store = base + GameProfile::propStoreRva;
    const auto out = store + GameProfile::propPopoutOperand;
    if (!write(out, &radii.popoutSquared)) return false;
    if (!write(store + GameProfile::propPopinOperand, &radii.popinSquared)) {
        const auto error = GetLastError();
        write(out, reinterpret_cast<const void*>(base + GameProfile::propPopoutRva));
        SetLastError(error);
        return false;
    }
    if (fields) {
        fields[1] = radii.popoutSquared;
        fields[0] = radii.popinSquared;
    }
    return true;
}
// Enable the matching shutdown distance before extending moving NPC placement.
bool installTrafficDistance(HMODULE module, float multiplier);
bool installTrafficFade(HMODULE module, float moving, float parked);
}
