// SPDX-License-Identifier: GPL-3.0-only
// Resolution, field-of-view and menu placement for the measured DI2 Gold PC build.
// The simulation clock stays the game's own wall-time millisecond timer. These hooks
// never write it: frame pacing delays Present, and the projection hooks only adjust
// camera and menu geometry.
#include "engine.hpp"
#include "common.hpp"
#include "display.hpp"
#include "engine_profile.hpp"
#include "render_targets.hpp"
#include "minhook/MinHook.h"
#include <intrin.h>
#include <cmath>
#include <cstdint>

namespace crabe::di2 {
namespace {
    std::uintptr_t base{};
    std::uint32_t contextSlot{};
    void* supportedOriginal{};
    void* resolutionListOriginal{};
    void* viewportOriginal{};
    void* fovOriginal{};
    void* aspectOriginal{};
    bool installedSupported{};
    bool installedResolutionList{};
    bool installedViewport{};
    bool installedFov{};
    bool installedAspect{};
    using TargetFn = void* (__cdecl*)();
    TargetFn defaultTarget{};

    float physicalAspect(float fallback) {
        const auto display = displaySnapshot();
        RECT client{};
        if (display.managed && display.window && !IsIconic(display.window) &&
            GetClientRect(display.window, &client) && client.right > 0 && client.bottom > 0)
            return static_cast<float>(client.right) / static_cast<float>(client.bottom);
        return fallback;
    }
    const std::uint8_t* sceneContext() noexcept {
        if (!contextSlot || !readable(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(contextSlot)), sizeof(void*)))
            return nullptr;
        return *reinterpret_cast<const std::uint8_t* const*>(static_cast<std::uintptr_t>(contextSlot));
    }
    bool __cdecl isSupported(std::uint32_t width, std::uint32_t height) {
        const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - base;
        if (caller == GameProfile::supportedCaller + 5 && plausibleMode(width, height)) return true;
        return reinterpret_cast<bool (__cdecl*)(std::uint32_t, std::uint32_t)>(supportedOriginal)(width, height);
    }
    void __fastcall initializeResolutionList(void* self, void* edx, bool useDisplayModes) {
        using Fn = void (__fastcall*)(void*, void*, bool);
        reinterpret_cast<Fn>(resolutionListOriginal)(self, edx, useDisplayModes);
        auto list = static_cast<std::uint8_t*>(self);
        if (!list || !readable(list, 0x18)) return;
        auto modes = *reinterpret_cast<Resolution**>(list + 0xC);
        auto count = reinterpret_cast<unsigned*>(list + 0x10);
        const unsigned capacity = *reinterpret_cast<const unsigned*>(list + 0x14);
        if (!*count || *count > capacity || *count > 16384 || !readable(modes, *count * sizeof(Resolution))) return;
        const unsigned previous = *count;
        *count = normalizeResolutions(modes, *count);
        log("Rendering resolution list: %u unique modes, ordered by pixel count (%u entries before normalization). "
            "Membership checks require a mode actually reported in this list.", *count, previous);
        for (unsigned index = 0; index < *count; ++index)
            log("Resolution [%u]: %ux%u.", index, modes[index].width, modes[index].height);
    }
    void __fastcall setViewport(void* self, void* edx, float x, float y, float width, float height) {
        UiViewport viewport{x, y, width, height};
        if (defaultTarget) {
            const auto target = static_cast<const std::uint8_t*>(defaultTarget());
            if (target && readable(target + GameProfile::targetWidthOffset, 4)) {
                viewport = centreUi(viewport,
                    *reinterpret_cast<const std::int16_t*>(target + GameProfile::targetWidthOffset),
                    *reinterpret_cast<const std::int16_t*>(target + GameProfile::targetHeightOffset),
                    physicalAspect(0));
            }
        }
        using Fn = void (__fastcall*)(void*, void*, float, float, float, float);
        reinterpret_cast<Fn>(viewportOriginal)(self, edx, viewport.x, viewport.y, viewport.width, viewport.height);
    }
    void __fastcall setAspect(void* self, void* edx, float aspect) {
        if (reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - base == GameProfile::aspectCall + 5 && defaultTarget) {
            const auto target = static_cast<const std::uint8_t*>(defaultTarget());
            if (target && readable(target + GameProfile::targetAspectYOffset, sizeof(float))) {
                const float renderAspect = *reinterpret_cast<const float*>(target + GameProfile::targetAspectYOffset);
                if (std::isfinite(renderAspect) && renderAspect > 0)
                    aspect = correctProjectionAspect(aspect, renderAspect, physicalAspect(renderAspect));
            }
        }
        using Fn = void (__fastcall*)(void*, void*, float);
        reinterpret_cast<Fn>(aspectOriginal)(self, edx, aspect);
    }
    void __fastcall setFov(void* self, void* edx, float degrees) {
        const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - base;
        const bool converted = caller == GameProfile::fovConvertedCall + 5;
        const bool plain = caller == GameProfile::fovPlainCall + 5;
        if ((converted || plain) && defaultTarget) {
            const auto target = static_cast<const std::uint8_t*>(defaultTarget());
            if (target && readable(target + GameProfile::targetWidthOffset, 0x14)) {
                const int width = *reinterpret_cast<const std::int16_t*>(target + GameProfile::targetWidthOffset);
                const int height = *reinterpret_cast<const std::int16_t*>(target + GameProfile::targetHeightOffset);
                float renderAspect = *reinterpret_cast<const float*>(target + GameProfile::targetAspectYOffset);
                if (!(std::isfinite(renderAspect) && renderAspect > 0.f) && width > 0 && height > 0)
                    renderAspect = static_cast<float>(width) / static_cast<float>(height);
                bool ready = width > 0 && height > 0 && std::isfinite(renderAspect) && renderAspect > 0.f &&
                    std::isfinite(degrees) && degrees > 0.f;
                if (ready && converted) {
                    const auto context = sceneContext();
                    const float* sceneX = context ? reinterpret_cast<const float*>(context + GameProfile::sceneAspectXOffset) : nullptr;
                    if (!sceneX || !readable(sceneX, sizeof(float)) || !std::isfinite(*sceneX) || *sceneX <= 0.f) ready = false;
                    else degrees = undoNativeVerticalFov(degrees, renderAspect * *sceneX);
                }
                if (ready) {
                    const float displayAspect = physicalAspect(renderAspect);
                    const float corrected = correctVerticalFov(degrees, renderAspect, 16.f / 9.f, false, displayAspect);
                    static thread_local float lastAspect = -1.f;
                    if (std::abs(lastAspect - displayAspect) > 0.001f) {
                        log("Projection FOV: target %dx%d; render aspect %.5f; display aspect %.5f; vertical %.3f -> %.3f degrees.",
                            width, height, renderAspect, displayAspect, degrees, corrected);
                        lastAspect = displayAspect;
                    }
                    degrees = corrected;
                }
            }
        }
        using Fn = void (__fastcall*)(void*, void*, float);
        reinterpret_cast<Fn>(fovOriginal)(self, edx, degrees);
    }
    bool create(std::uint32_t rva, void* detour, void** original) {
        const auto result = MH_CreateHook(reinterpret_cast<void*>(base + rva), detour, original);
        if (result != MH_OK) {
            log("Engine hook 0x%X refused: %s.", rva, MH_StatusToString(result));
            return false;
        }
        return true;
    }
    void discard(std::uint32_t rva) {
        MH_DisableHook(reinterpret_cast<void*>(base + rva));
        MH_RemoveHook(reinterpret_cast<void*>(base + rva));
    }
    bool installPair(std::uint32_t first, void* firstDetour, void** firstOriginal,
                     std::uint32_t second, void* secondDetour, void** secondOriginal) {
        if (!create(first, firstDetour, firstOriginal) || !create(second, secondDetour, secondOriginal)) {
            discard(first);
            discard(second);
            return false;
        }
        const auto firstStatus = MH_EnableHook(reinterpret_cast<void*>(base + first));
        const auto secondStatus = firstStatus == MH_OK ? MH_EnableHook(reinterpret_cast<void*>(base + second)) : firstStatus;
        if (firstStatus != MH_OK || secondStatus != MH_OK) {
            log("Engine hook 0x%X could not be enabled: %s.",
                firstStatus != MH_OK ? first : second, MH_StatusToString(firstStatus != MH_OK ? firstStatus : secondStatus));
            discard(first);
            discard(second);
            return false;
        }
        return true;
    }
    bool resolutionMatches() {
        return codeMatches(base + GameProfile::supportedRva, GameProfile::supportedPattern) &&
            codeMatches(base + GameProfile::resolutionListRva, GameProfile::resolutionListPattern) &&
            codeMatches(base + GameProfile::containsRva, GameProfile::containsPattern) &&
            callsTo(base, GameProfile::supportedCaller, GameProfile::supportedRva) &&
            callsTo(base, GameProfile::resolutionListCaller, GameProfile::resolutionListRva) &&
            callsTo(base, GameProfile::containsCallerA, GameProfile::containsRva) &&
            callsTo(base, GameProfile::containsCallerB, GameProfile::containsRva);
    }
    bool loadTarget() {
        if (!codeMatches(base + GameProfile::targetRva, GameProfile::targetPattern)) return false;
        const auto slot = reinterpret_cast<const std::uint32_t*>(base + GameProfile::targetRva + 1);
        if (!readable(slot, sizeof(*slot)) || !*slot) return false;
        contextSlot = *slot;
        defaultTarget = reinterpret_cast<TargetFn>(base + GameProfile::targetRva);
        return true;
    }
    bool projectionMatches() {
        if (!codeMatches(base + GameProfile::fovRva, GameProfile::setterPattern) ||
            !codeMatches(base + GameProfile::aspectRva, GameProfile::setterPattern) ||
            !codeMatches(base + GameProfile::aspectCall, GameProfile::applyPattern)) return false;
        const auto slot = reinterpret_cast<const std::uint32_t*>(base + GameProfile::aspectCall + 12);
        return callsTo(base, GameProfile::aspectCall, GameProfile::aspectRva) &&
            callsTo(base, GameProfile::targetCall, GameProfile::targetRva) &&
            callsTo(base, GameProfile::fovConvertedCall, GameProfile::fovRva) &&
            callsTo(base, GameProfile::fovPlainCall, GameProfile::fovRva) &&
            readable(slot, sizeof(*slot)) && *slot == contextSlot;
    }
    bool viewportMatches() {
        return codeMatches(base + GameProfile::viewportRva, GameProfile::viewportPattern) &&
            callsTo(base, GameProfile::viewportTargetCallA, GameProfile::targetRva) &&
            callsTo(base, GameProfile::viewportTargetCallB, GameProfile::targetRva);
    }
}
bool supportedBuild(HMODULE module) noexcept {
    const auto bytes = reinterpret_cast<const BYTE*>(module);
    if (!readable(bytes, sizeof(IMAGE_DOS_HEADER))) return false;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000) return false;
    const auto pe = reinterpret_cast<const IMAGE_NT_HEADERS32*>(bytes + dos->e_lfanew);
    return readable(pe, sizeof(*pe)) && pe->Signature == IMAGE_NT_SIGNATURE &&
        pe->FileHeader.Machine == IMAGE_FILE_MACHINE_I386 &&
        pe->FileHeader.TimeDateStamp == GameProfile::timeDateStamp &&
        pe->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
        pe->OptionalHeader.SizeOfImage == GameProfile::sizeOfImage;
}
bool installEngineHooks(HMODULE module) {
    base = reinterpret_cast<std::uintptr_t>(module);
    if (config().unlockResolutions) {
        if (!resolutionMatches())
            log("Resolution unlock skipped: whitelist, list builder or membership code does not match.");
        else if (!installPair(GameProfile::supportedRva, reinterpret_cast<void*>(&isSupported), &supportedOriginal,
                              GameProfile::resolutionListRva, reinterpret_cast<void*>(&initializeResolutionList), &resolutionListOriginal))
            log("Resolution unlock skipped: the hooks could not be installed.");
        else {
            installedSupported = installedResolutionList = true;
            log("Driver resolutions unlocked and sorted; native resolution membership retained.");
        }
    }
    const bool wantGeometry = config().fixFov || config().fixUiAspect;
    const bool targetOk = wantGeometry && loadTarget();
    if (wantGeometry && !targetOk)
        log("Render-target getter does not match. Field-of-view and menu centring left unchanged.");
    if (config().fixFov && targetOk) {
        if (!projectionMatches())
            log("FOV correction skipped: camera projection code does not match. Native field of view left unchanged.");
        else if (!installPair(GameProfile::fovRva, reinterpret_cast<void*>(&setFov), &fovOriginal,
                              GameProfile::aspectRva, reinterpret_cast<void*>(&setAspect), &aspectOriginal))
            log("FOV correction skipped: the hooks could not be installed. Native field of view left unchanged.");
        else {
            installedFov = installedAspect = true;
            log("FOV correction installed: SetViewAngle RVA 0x%X and SetAspectRatio RVA 0x%X; ApplyProjection callers only.",
                GameProfile::fovRva, GameProfile::aspectRva);
            log("Wide screens keep the 16:9 vertical view. Narrower screens gain vertical view. Split-screen cameras still share the full frame.");
        }
    }
    if (config().fixUiAspect && targetOk) {
        if (!viewportMatches())
            log("UI centring skipped: SetViewport does not match. Menus keep the game's placement.");
        else if (!create(GameProfile::viewportRva, reinterpret_cast<void*>(&setViewport), &viewportOriginal) ||
                 MH_EnableHook(reinterpret_cast<void*>(base + GameProfile::viewportRva)) != MH_OK) {
            discard(GameProfile::viewportRva);
            log("UI centring skipped: the viewport hook could not be installed.");
        } else {
            installedViewport = true;
            log("UI centring installed: SetViewport RVA 0x%X; target dimensions +0x%X/+0x%X.",
                GameProfile::viewportRva, GameProfile::targetWidthOffset, GameProfile::targetHeightOffset);
        }
    }
    // Validate and capture the original target getter before installing its scene-cache hook.
    initializeRenderTargetResize(module);
    return true;
}
void removeEngineHooks() {
    removeRenderTargetResize();
    if (installedAspect) discard(GameProfile::aspectRva);
    if (installedFov) discard(GameProfile::fovRva);
    if (installedViewport) discard(GameProfile::viewportRva);
    if (installedResolutionList) discard(GameProfile::resolutionListRva);
    if (installedSupported) discard(GameProfile::supportedRva);
    installedAspect = installedFov = installedViewport = installedResolutionList = installedSupported = false;
    defaultTarget = nullptr;
    contextSlot = 0;
}
}
