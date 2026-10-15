// SPDX-License-Identifier: GPL-3.0-only
// [Camera] ReturnDelay: seconds the camera waits after the player turns it
// before it swings back behind the character.
//
// Every camera reads that wait through the same property getter. The getter
// copies the camera's own value out; the option replaces Delay in that copy.
// The stored camera data is left alone, and "default" does not install the hook.
#include "camera.hpp"
#include "common.hpp"
#include "engine_profile.hpp"
#include "minhook/MinHook.h"
#include <cstring>

namespace crabe::di2 {
namespace {
    using GetFn = void*(__thiscall*)(void*, void*, void*);
    GetFn original{};
    float delay{};

    void* __fastcall hookGet(void* property, void*, void* out, void* context) {
        void* value = original(property, out, context);
        if (value)
            *reinterpret_cast<float*>(static_cast<unsigned char*>(value) + GameProfile::cameraDelayOffset) = delay;
        return value;
    }
}

void installCamera(HMODULE module) {
    const float requested = config().cameraReturnDelay;
    if (requested < 0.f) {
        log("Camera: return delay left at each camera's own timing.");
        return;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const auto* name = codeMatches(base + GameProfile::cameraDelayReaderRva, GameProfile::cameraDelayReaderPattern)
        ? *reinterpret_cast<const char* const*>(base + GameProfile::cameraDelayReaderRva + 1) : nullptr;
    const bool slotMatches = readable(reinterpret_cast<void*>(base + GameProfile::cameraGetSlot), 4) &&
        *reinterpret_cast<const std::uintptr_t*>(base + GameProfile::cameraGetSlot) == base + GameProfile::cameraGetRva;
    if (!codeMatches(base + GameProfile::cameraGetRva, GameProfile::cameraGetPattern) ||
        !codeMatches(base + GameProfile::cameraGetRva + GameProfile::cameraGetCopy, GameProfile::cameraGetCopyPattern) ||
        !slotMatches || !name || !readable(name, 6) || std::memcmp(name, "Delay", 6) != 0) {
        log("Camera: ReturnDelay unavailable: camera code differs. Each camera keeps its own timing.");
        return;
    }
    delay = requested;
    auto* target = reinterpret_cast<void*>(base + GameProfile::cameraGetRva);
    if (MH_CreateHook(target, reinterpret_cast<void*>(&hookGet), reinterpret_cast<void**>(&original)) != MH_OK ||
        MH_EnableHook(target) != MH_OK) {
        MH_RemoveHook(target);
        log("Camera: ReturnDelay hook refused. Each camera keeps its own timing.");
        return;
    }
    log("Camera: return delay %.2f s for every camera.", delay);
}
}
