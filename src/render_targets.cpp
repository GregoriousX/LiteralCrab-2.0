// SPDX-License-Identifier: GPL-3.0-only
// Framebuffer ownership and entry layouts verified against the supported PC executable.
#include "render_targets.hpp"
#include "common.hpp"
#include "engine_profile.hpp"
#include "minhook/MinHook.h"
#include <d3d9.h>
#include <array>
#include <cstring>
#include <intrin.h>

namespace crabe::di2 {
namespace {
    std::uintptr_t image{}, contextPointer{}, createDefault{};
    bool available{}, sceneAvailable{};
    void* targetGetterOriginal{};
    constexpr unsigned textures[]{0x3BF0, 0x3C20, 0x3C50};
    constexpr unsigned textureSize = 0x30, targetSize = 0xB0, recordSize = 0x28;
    constexpr unsigned sceneConfigSize = 0x2244, sceneConfigsOffset = 0x5C34;
    __declspec(naked) int __cdecl createDefaultTarget(void*, const void*) {
        __asm {
            push esi
            mov esi, [esp + 8]
            mov eax, [esp + 12]
            call dword ptr [createDefault]
            pop esi
            ret
        }
    }
    std::uintptr_t pointerAt(const void* address) {
        std::uintptr_t value{};
        std::memcpy(&value, address, sizeof(value));
        return value;
    }
    void releaseTexture(const std::uint8_t* texture) {
        for (const unsigned offset : {0x1Cu, 0x20u}) {
            auto resource = reinterpret_cast<IUnknown*>(pointerAt(texture + offset));
            if (resource) resource->Release();
        }
    }
    bool textureMatches(const std::uint8_t* texture, unsigned width, unsigned height) {
        D3DSURFACE_DESC desc{};
        auto surface = reinterpret_cast<IDirect3DSurface9*>(pointerAt(texture + 0x20));
        auto resource = reinterpret_cast<IDirect3DTexture9*>(pointerAt(texture + 0x1C));
        const HRESULT result = surface ? surface->GetDesc(&desc) : resource ?
            resource->GetLevelDesc(0, &desc) : E_FAIL;
        return SUCCEEDED(result) && desc.Width == width && desc.Height == height;
    }
    // Runs for every scene view on the render thread. VirtualQuery waits for the process's
    // address-space lock, which the game's own allocator takes often, so check each
    // environment once. The game reads the same pointer itself right after this call.
    std::uintptr_t checkedEnvironment{};
    std::uint8_t* sceneTemplateTarget() {
        const auto environment = pointerAt(reinterpret_cast<const void*>(image + GameProfile::sceneEnvironmentRva));
        if (!environment) return nullptr;
        auto mainTarget = reinterpret_cast<std::uint8_t*>(environment + sceneConfigsOffset + 0x950);
        if (environment != checkedEnvironment) {
            if (!readable(mainTarget, 0x90)) return nullptr;
            checkedEnvironment = environment;
        }
        return mainTarget;
    }
    void* __cdecl sceneSizeReference() {
        const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - image;
        // The native fast path equates the presentation size with the scene template's
        // size. After a window resize that template may still be smaller. Comparing
        // against its actual target lets the native cache build correctly sized colour,
        // depth, SSAO, postprocess and material parameters together.
        if (caller == GameProfile::sceneTemplateComparison + 5 || caller == GameProfile::hudTemplateComparison + 5) {
            if (auto* target = sceneTemplateTarget()) return target;
        }
        return reinterpret_cast<void* (__cdecl*)()>(targetGetterOriginal)();
    }
    void synchronizeSceneViewports(std::uint8_t* context, unsigned width, unsigned height) {
        if (!sceneAvailable) return;
        const unsigned previousWidth = *reinterpret_cast<const unsigned*>(context + 0x39C0);
        const unsigned previousHeight = *reinterpret_cast<const unsigned*>(context + 0x39C4);
        if (!plausibleMode(previousWidth, previousHeight)) return;
        const auto countSlot = reinterpret_cast<const unsigned*>(image + GameProfile::splitScreenCountRva);
        auto screens = reinterpret_cast<const std::uint8_t*>(image + GameProfile::splitScreensRva);
        if (!readable(countSlot, 4) || !*countSlot || *countSlot > 4 || !readable(screens, *countSlot * 0x30)) return;
        std::array<SceneViewport, 4> viewports{};
        for (unsigned index = 0; index < *countSlot; ++index) {
            auto& viewport = viewports[index];
            std::memcpy(&viewport, screens + index * 0x30, sizeof(viewport));
            if (!resizeSceneViewport(viewport, {previousWidth, previousHeight}, {width, height})) return;
        }
        *reinterpret_cast<unsigned*>(context + 0x39C0) = width;
        *reinterpret_cast<unsigned*>(context + 0x39C4) = height;
        using UpdateScreens = void (__cdecl*)(const void*, unsigned);
        if (previousWidth != width || previousHeight != height)
            reinterpret_cast<UpdateScreens>(image + GameProfile::updateSplitScreensRva)(viewports.data(), *countSlot);
        log("Scene submission resolution changed: %ux%u -> %ux%u; %u viewports updated; native scene/effect cache selects buffers by actual dimensions.",
            previousWidth, previousHeight, width, height, *countSlot);
    }
}
void initializeRenderTargetResize(HMODULE host) {
    image = reinterpret_cast<std::uintptr_t>(host);
    available = codeMatches(image + GameProfile::targetRva, GameProfile::targetPattern) &&
        codeMatches(image + GameProfile::createDefaultTargetRva, GameProfile::createDefaultTargetPattern) &&
        codeMatches(image + GameProfile::textureStoresRva, GameProfile::textureStoresPattern) &&
        codeMatches(image + GameProfile::textureRecordRva, GameProfile::textureRecordPattern) &&
        codeMatches(image + GameProfile::criticalEnterRva, GameProfile::criticalPattern) &&
        codeMatches(image + GameProfile::criticalLeaveRva, GameProfile::criticalPattern) &&
        callsTo(image, 0xC475F, 0xBE360) && callsTo(image, 0xC476C, 0xBE360) &&
        callsTo(image, 0xC4781, 0xBE360) && callsTo(image, 0xC47B8, 0xB3730);
    if (!available) { log("Scene resolution synchronization skipped: framebuffer code does not match."); return; }
    contextPointer = pointerAt(reinterpret_cast<const void*>(image + GameProfile::targetRva + 1));
    createDefault = image + GameProfile::createDefaultTargetRva;
    sceneAvailable = readable(reinterpret_cast<const void*>(image + GameProfile::sceneEnvironmentRva), 4) &&
        codeMatches(image + GameProfile::mainTextureDescriptionRva, GameProfile::mainTextureDescriptionPattern) &&
        codeMatches(image + GameProfile::updateSplitScreensRva, GameProfile::updateSplitScreensPattern) &&
        codeMatches(image + GameProfile::sceneTemplateComparison, GameProfile::sceneTemplateComparisonPattern) &&
        codeMatches(image + GameProfile::hudTemplateComparison, GameProfile::hudTemplateComparisonPattern) &&
        codeMatches(image + GameProfile::sceneCacheLookupRva, GameProfile::sceneCacheLookupPattern) &&
        codeMatches(image + GameProfile::sceneCacheStrideRva, GameProfile::sceneCacheStridePattern) &&
        callsTo(image, GameProfile::sceneTemplateComparison, GameProfile::targetRva) &&
        callsTo(image, GameProfile::hudTemplateComparison, GameProfile::targetRva) &&
        pointerAt(reinterpret_cast<const void*>(image + GameProfile::mainTextureDescriptionRva + 2)) == contextPointer &&
        pointerAt(reinterpret_cast<const void*>(image + GameProfile::updateSplitScreensRva + 6)) == image + GameProfile::splitScreenCountRva &&
        pointerAt(reinterpret_cast<const void*>(image + GameProfile::updateSplitScreensRva + 19)) == image + GameProfile::splitScreensRva &&
        pointerAt(reinterpret_cast<const void*>(image + 0x6D5117)) == image + GameProfile::sceneEnvironmentRva;
    if (sceneAvailable) {
        const auto hook = MH_CreateHook(reinterpret_cast<void*>(image + GameProfile::targetRva),
            reinterpret_cast<void*>(&sceneSizeReference), &targetGetterOriginal);
        sceneAvailable = hook == MH_OK && MH_EnableHook(reinterpret_cast<void*>(image + GameProfile::targetRva)) == MH_OK;
        if (!sceneAvailable && hook == MH_OK) MH_RemoveHook(reinterpret_cast<void*>(image + GameProfile::targetRva));
    }
    log("Scene resolution synchronization enabled for the default colour and depth buffers.");
    log("Native scene cache and submission viewport synchronization %s.", sceneAvailable ? "enabled" : "unavailable");
}
void removeRenderTargetResize() {
    if (sceneAvailable) {
        MH_DisableHook(reinterpret_cast<void*>(image + GameProfile::targetRva));
        MH_RemoveHook(reinterpret_cast<void*>(image + GameProfile::targetRva));
    }
    available = sceneAvailable = false;
    targetGetterOriginal = nullptr;
}
bool canResizeSceneTargets(unsigned width, unsigned height) {
    // Windowed D3D requests may use zero for the current client size. The display
    // hook preserves the existing dimension during minimized-window recovery.
    if (!width || !height) return true;
    if (!sceneAvailable || !readable(reinterpret_cast<const void*>(contextPointer), 4)) return true;
    auto context = reinterpret_cast<const std::uint8_t*>(pointerAt(reinterpret_cast<const void*>(contextPointer)));
    const auto environmentSlot = reinterpret_cast<const void*>(image + GameProfile::sceneEnvironmentRva);
    if (!context || !readable(context, 0x3C80) || !readable(environmentSlot, 4)) return true;
    const auto environment = pointerAt(environmentSlot);
    if (!environment) return true; // Device creation precedes scene environment initialization.
    const auto countAddress = reinterpret_cast<const unsigned*>(environment + 0x5C30);
    const auto screenCount = reinterpret_cast<const unsigned*>(image + GameProfile::splitScreenCountRva);
    if (!readable(countAddress, 4) || !readable(screenCount, 4) || !*screenCount || *screenCount > 4) return false;
    const unsigned count = *countAddress;
    if (!count || count > 8) return false;
    const auto configurations = reinterpret_cast<const std::uint8_t*>(environment + sceneConfigsOffset);
    if (!readable(configurations, count * sceneConfigSize)) return false;
    const Resolution previous{*reinterpret_cast<const unsigned*>(context + 0x39C0),
                              *reinterpret_cast<const unsigned*>(context + 0x39C4)};
    std::array<SceneViewport, 4> newViews{};
    unsigned needed{};
    for (unsigned index = 0; index < *screenCount; ++index) {
        const auto screen = reinterpret_cast<const void*>(image + GameProfile::splitScreensRva + index * 0x30);
        if (!readable(screen, sizeof(SceneViewport))) return false;
        auto& viewport = newViews[index];
        std::memcpy(&viewport, screen, sizeof(viewport));
        if (!resizeSceneViewport(viewport, previous, {width, height})) return false;
        bool cached{};
        // The fast path uses the measured base target, whose viewport is initialized.
        if (!std::memcmp(&viewport, configurations + 0x950 + 0x3C, 8)) cached = true;
        for (unsigned entry = 0; !cached && entry < count; ++entry)
            cached = !std::memcmp(&viewport, configurations + entry * sceneConfigSize + 8, 8);
        for (unsigned entry = 0; !cached && entry < index; ++entry)
            cached = !std::memcmp(&viewport, &newViews[entry], 8);
        if (!cached) ++needed;
    }
    if (needed > 8 - count) {
        log("Scene resize refused: the native cache has %u/8 entries and needs %u more. Restart the game before selecting another new scene size.", count, needed);
        return false;
    }
    return true;
}
void synchronizeRenderTargets(unsigned width, unsigned height) {
    if (!available || !plausibleMode(width, height) ||
        !readable(reinterpret_cast<const void*>(contextPointer), 4)) return;
    auto context = reinterpret_cast<std::uint8_t*>(pointerAt(reinterpret_cast<const void*>(contextPointer)));
    if (!context || !readable(context, 0x3C80)) return;
    auto target = context + 0x3B40;
    const auto oldWidth = *reinterpret_cast<const std::int16_t*>(target + 0x40);
    const auto oldHeight = *reinterpret_cast<const std::int16_t*>(target + 0x42);
    if (oldWidth <= 0 || oldHeight <= 0) return;
    if (static_cast<unsigned>(oldWidth) == width && static_cast<unsigned>(oldHeight) == height) {
        bool verified = true;
        for (const unsigned offset : textures) verified = textureMatches(context + offset, width, height) && verified;
        log("Scene and presentation resolution %s: %ux%u; GPU colour/depth buffers %s.",
            verified ? "agree" : "do not agree", width, height, verified ? "verified" : "do not match");
        if (verified) synchronizeSceneViewports(context, width, height);
        return;
    }
    const auto slot = reinterpret_cast<const void*>(image + 0x15AE054);
    if (!readable(slot, 4)) return;
    const auto driver = pointerAt(slot);
    if (!driver || !readable(reinterpret_cast<const void*>(driver + 4), 4)) return;
    const auto implementation = pointerAt(reinterpret_cast<const void*>(driver + 4));
    auto database = reinterpret_cast<std::uint8_t*>(implementation + 0x4C);
    if (!implementation || !readable(database, 0x20)) return;
    auto critical = reinterpret_cast<CRITICAL_SECTION*>(pointerAt(database + 0x14));
    if (!critical || !readable(critical, sizeof(*critical))) return;
    EnterCriticalSection(critical);
    struct Unlock { CRITICAL_SECTION* value; ~Unlock() { LeaveCriticalSection(value); } } unlock{critical};
    const unsigned count = *reinterpret_cast<const unsigned*>(database + 0x1C);
    auto records = reinterpret_cast<std::uint8_t*>(pointerAt(database + 0x18));
    if (!count || count > 16384 || !records || !readable(records, count * recordSize)) {
        log("Scene resize refused: the texture restore table is unavailable."); return;
    }
    std::array<std::uint8_t*, 3> cached{};
    std::array<std::array<std::uint8_t, textureSize>, 3> previous{};
    for (unsigned index = 0; index < 3; ++index) {
        auto texture = context + textures[index];
        for (unsigned entry = 0; entry < count; ++entry) {
            auto record = records + entry * recordSize;
            if (pointerAt(record) == reinterpret_cast<std::uintptr_t>(texture)) cached[index] = record;
        }
        if (!cached[index] || !textureMatches(texture, oldWidth, oldHeight)) {
            log("Scene resize refused: default framebuffer %u is not a matching owned texture.", index); return;
        }
        std::memcpy(previous[index].data(), texture, textureSize);
    }
    std::array<std::uint8_t, targetSize> previousTarget{};
    std::memcpy(previousTarget.data(), target, targetSize);
    std::array<unsigned, 12> parameters{};
    parameters[7] = width;
    parameters[8] = height;
    const int result = createDefaultTarget(context, parameters.data());
    bool rebuilt = result == 0;
    for (unsigned index = 0; index < 3; ++index)
        rebuilt = textureMatches(context + textures[index], width, height) && rebuilt;
    if (!rebuilt) {
        // The old GPU references remain owned until all new buffers have been verified.
        for (unsigned index = 0; index < 3; ++index) {
            releaseTexture(context + textures[index]);
            std::memcpy(context + textures[index], previous[index].data(), textureSize);
        }
        std::memcpy(target, previousTarget.data(), targetSize);
        log("Scene resize failed; the previous %dx%d buffers were retained.", oldWidth, oldHeight);
        return;
    }
    for (unsigned index = 0; index < 3; ++index) {
        // Native restore records must retain the new dimensions after later device recovery.
        *reinterpret_cast<std::uint16_t*>(cached[index] + 0x18) = static_cast<std::uint16_t>(width);
        *reinterpret_cast<std::uint16_t*>(cached[index] + 0x1A) = static_cast<std::uint16_t>(height);
        releaseTexture(previous[index].data());
    }
    auto scene = context + 0x39DC;
    if (*reinterpret_cast<const std::int16_t*>(scene + 4) == oldWidth &&
        *reinterpret_cast<const std::int16_t*>(scene + 6) == oldHeight) {
        *reinterpret_cast<std::int16_t*>(scene + 4) = static_cast<std::int16_t>(width);
        *reinterpret_cast<std::int16_t*>(scene + 6) = static_cast<std::int16_t>(height);
        *reinterpret_cast<float*>(scene + 0x10) = static_cast<float>(height) / width;
        *reinterpret_cast<float*>(scene + 0x14) = static_cast<float>(width) / height;
    }
    log("Scene resolution changed: %dx%d -> %ux%u; both GPU colour buffers and depth buffer verified at %ux%u.",
        oldWidth, oldHeight, width, height, width, height);
    synchronizeSceneViewports(context, width, height);
}
}
