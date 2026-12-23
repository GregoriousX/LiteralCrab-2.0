// SPDX-License-Identifier: GPL-3.0-only
// Measured against Disney Infinity 2.0 Gold Edition PC (DisneyInfinity2.exe).
// Patterns use "??" for absolute addresses, which the loader relocates.
#pragma once
#include <cstdint>

namespace crabe::di2 {
struct GameProfile {
    static constexpr std::uint32_t timeDateStamp = 0x58544921;
    static constexpr std::uint32_t sizeOfImage = 0x0184D000;

    // Input driver setup: DirectInput8Create, its result test and the EnumDevices call it guards.
    // The branch at controllerBranchRva skips the call when DirectInput could not be created.
    static constexpr std::uint32_t controllerSearchRva = 0xA3E2A;
    static constexpr std::uint32_t controllerBranchRva = 0xA3E37;
    static constexpr std::uint32_t controllerCallbackOperandRva = 0xA3E44;
    static constexpr std::uint32_t controllerCallbackRva = 0xA27C0;
    static constexpr const char* controllerSearchPattern =
        "68 00 08 00 00 52 E8 ?? ?? ?? ?? 85 C0 75 14 8B 03 8B 08 8B 51 10 6A 01 56 68 ?? ?? ?? ?? 6A 04 50 FF D2 33 ED";

    // Resolution whitelist walker. One display caller appends a mode when this returns true.
    static constexpr std::uint32_t supportedRva = 0xA56C0;
    static constexpr std::uint32_t supportedCaller = 0x2597A;
    static constexpr const char* supportedPattern =
        "8B 0D ?? ?? ?? ?? 33 C0 56 85 C9 7E 1F 8B 54 24 0C 8B 74 24 08 "
        "3B 34 C5 ?? ?? ?? ?? 75 09 3B 14 C5 ?? ?? ?? ?? 74 09 40 3B C1 7C E9 32 C0 5E C3 B0 01 5E C3";
    static constexpr std::uint32_t resolutionListRva = 0x258E0;
    static constexpr const char* resolutionListPattern =
        "55 8B EC 83 E4 F8 81 EC 6C 02 00 00 53 56 57 8D 71 08 89 4C 24 1C 6A 00";
    static constexpr std::uint32_t resolutionListCaller = 0x338100;

    // Resolution membership stays native: only modes actually in the list are accepted.
    static constexpr std::uint32_t containsRva = 0x257C0;
    static constexpr std::uint32_t containsCallerA = 0x338159;
    static constexpr std::uint32_t containsCallerB = 0x33818D;
    static constexpr const char* containsPattern =
        "53 56 57 E8 ?? ?? ?? ?? 33 D2 85 C0 7E 25 8B 74 24 14 8B 36 8B 49 0C 8B 7C 24 10 "
        "EB 03 8D 49 00 39 71 04 75 06 8B 19 3B 1F 74 10 42 83 C1 08 3B D0 7C ED "
        "5F 5E 32 C0 5B C2 08 00 5F 5E B0 01 5B C2 08 00";

    // r_defaultTarget(): context pointer, then the default colour target.
    static constexpr std::uint32_t targetRva = 0xA8BF0;
    static constexpr const char* targetPattern = "A1 ?? ?? ?? ?? 05 40 3B 00 00 C3";
    static constexpr unsigned targetWidthOffset = 0x40;
    static constexpr unsigned targetHeightOffset = 0x42;
    static constexpr unsigned targetAspectYOffset = 0x50;
    static constexpr unsigned sceneAspectXOffset = 0x39EC;

    static constexpr std::uint32_t createDefaultTargetRva = 0xC4700;
    static constexpr const char* createDefaultTargetPattern =
        "83 EC 54 66 8B 50 1C 66 8B 40 20 53 55 33 C9 57 51 89 4C 24 14 89 4C 24 18 89 4C 24 1C 8D 4C 24 10 51";
    static constexpr std::uint32_t textureStoresRva = 0xBE2BC;
    static constexpr const char* textureStoresPattern =
        "8B 4C 24 0C 66 89 56 0E 8B 54 24 20 56 C7 46 08 00 00 00 00 66 89 6E 0C 66 89 46 10 89 4E 1C 89 56 20";
    static constexpr std::uint32_t textureRecordRva = 0xAD1B0;
    static constexpr const char* textureRecordPattern = "8B 44 24 04 8B 09 8D 04 80 8D 04 C1 C2 04 00";
    static constexpr std::uint32_t criticalEnterRva = 0xCDA0, criticalLeaveRva = 0xCDB0;
    static constexpr const char* criticalPattern = "51 FF 15 ?? ?? ?? ?? C3";

    // The scene template uses context display dimensions. The native scene cache
    // creates all colour/depth/effect textures and material offsets for each viewport.
    static constexpr std::uint32_t mainTextureDescriptionRva = 0x6C23B0;
    static constexpr const char* mainTextureDescriptionPattern =
        "8B 0D ?? ?? ?? ?? 56 66 8B B1 C0 39 00 00 66 8B 89 C4 39 00 00 33 D2";
    static constexpr std::uint32_t updateSplitScreensRva = 0x6C1E90;
    static constexpr std::uint32_t splitScreenCountRva = 0x14CA5DC, splitScreensRva = 0x1655DE8;
    static constexpr const char* updateSplitScreensPattern =
        "8B 54 24 08 89 15 ?? ?? ?? ?? 85 D2 74 37 8B 44 24 04 B9 ?? ?? ?? ?? EB 07";
    static constexpr std::uint32_t sceneEnvironmentRva = 0x1655BDC;
    static constexpr std::uint32_t sceneTemplateComparison = 0x6D50CE, hudTemplateComparison = 0x6D3732;
    static constexpr const char* sceneTemplateComparisonPattern =
        "E8 ?? ?? ?? ?? 66 3B 68 40 75 54 66 8B 4C 24 12 66 3B 48 42 75 49";
    static constexpr const char* hudTemplateComparisonPattern =
        "E8 ?? ?? ?? ?? 66 3B 78 40 75 36 66 8B 4C 24 1A 66 3B 48 42 75 2B";
    static constexpr std::uint32_t sceneCacheLookupRva = 0x6D512D;
    static constexpr const char* sceneCacheLookupPattern =
        "8B 15 ?? ?? ?? ?? 8B 8A 30 5C 00 00 33 C0 8D 9A 34 5C 00 00 85 C9 74 43";
    static constexpr std::uint32_t sceneCacheStrideRva = 0x6D5177;
    static constexpr const char* sceneCacheStridePattern = "40 81 C2 44 22 00 00 3B C1 72 C6";

    // Flash::Movie::SetViewport. Full-screen movies read target width/height at +0x40/+0x42.
    static constexpr std::uint32_t viewportRva = 0x421290;
    static constexpr std::uint32_t viewportTargetCallA = viewportRva + 0x13;
    static constexpr std::uint32_t viewportTargetCallB = viewportRva + 0x1C;
    static constexpr const char* viewportPattern =
        "83 EC 34 53 57 8B D9 33 FF 39 7B 2C 0F 84 AD 00 00 00 56 E8 ?? ?? ?? ?? "
        "0F BF 70 40 E8 ?? ?? ?? ?? 0F BF 40 42";

    // CameraNode::SetViewAngle / SetAspectRatio, used by Camera::ApplyProjection.
    static constexpr std::uint32_t fovRva = 0xB1000;
    static constexpr std::uint32_t aspectRva = 0xB1050;
    static constexpr const char* setterPattern =
        "8B D1 E8 E9 FF FF FF D9 44 24 04 D9 C9 DF E9 DD D8 9F F6 C4 44 7B 1E F3";
    static constexpr std::uint32_t aspectCall = 0x1067179;
    static constexpr std::uint32_t targetCall = 0x106717E;
    static constexpr std::uint32_t fovConvertedCall = 0x10671EB;
    static constexpr std::uint32_t fovPlainCall = 0x1067204;
    static constexpr const char* applyPattern =
        "E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 3D ?? ?? ?? ?? F3 0F 10 40 50 "
        "F3 0F 10 8F F0 39 00 00 0F 2F C8";

    // Brightness slider. The PC video page does not list it; these functions still apply it.
    // Absolute addresses are wildcards because the loader relocates them.
    static constexpr std::uint32_t setGammaRva = 0x733C50;
    static constexpr std::uint32_t applyGammaRva = 0xE34510;
    static constexpr std::uint32_t setGammaTableRva = 0xA7AE0;
    static constexpr std::uint32_t dirtyGammaRva = 0x289640;
    static constexpr unsigned setGammaCall = 74;
    static constexpr unsigned settingsImmediate = 56;
    static constexpr unsigned settingsImmediateRepeat = 70;
    static constexpr unsigned applyTableCall = 38;
    static constexpr unsigned realmImmediate = 44;
    static constexpr unsigned dirtyJump = 58;
    static constexpr unsigned tableStore = 0x31;
    static constexpr unsigned tableImmediate = 0x33;
    static constexpr unsigned gammaSubobject = 0x10;
    static constexpr unsigned gammaSlider = 0x14;
    static constexpr const char* setGammaPattern =
        "8B 44 24 04 6A 01 50 E8 ?? ?? ?? ?? D9 54 24 0C D9 EE 83 C4 08 DF F1 DD D8 76 05 "
        "0F 57 C0 EB 16 F3 0F 10 44 24 04 F3 0F 10 0D ?? ?? ?? ?? 0F 2F C1 76 03 0F 28 C1 "
        "8B 0D ?? ?? ?? ?? 8B 51 10 F3 0F 11 42 14 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 C0 C2 04 00";
    static constexpr const char* applyGammaPattern =
        "8B 41 10 F3 0F 10 05 ?? ?? ?? ?? F3 0F 5C 40 14 F3 0F 59 05 ?? ?? ?? ?? "
        "F3 0F 58 05 ?? ?? ?? ?? 51 F3 0F 11 04 24 E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? "
        "83 C4 04 85 C0 74 08 8D 48 50 E9 ?? ?? ?? ?? C3";
    static constexpr const char* gammaTableStore = "88 86";

    // HostGame success, deadline calculation, expiry check and native fallback.
    static constexpr std::uint32_t hostWaitRva = 0x6BF3B6;
    static constexpr std::uint32_t hostTimeoutRva = hostWaitRva + 16;
    static constexpr std::uint32_t shortHostTimeoutMs = 1000;
    static constexpr const char* hostWaitPattern =
        "E8 25 DF 5A 00 83 F8 01 75 2B E8 FB DD 94 FF 05 20 4E 00 00 "
        "89 86 38 03 00 00 EB 26 E8 E9 DD 94 FF 3B 86 38 03 00 00 76 19 "
        "E8 8C C7 5A 00 C7 40 40 02 00 00 00 C7 86 10 03 00 00 0A 00 00 00 89 5E 08";

    // Startup logos: AvLogo, StudioLogos, DIS. One caller. An empty queue returns
    // without playing, which is the path used when a movie is not installed.
    static constexpr std::uint32_t logoRva = 0xC8DDB0;
    static constexpr std::uint32_t logoLoopRva = 0xC8DE00;
    static constexpr std::uint32_t logoIncRva = 0xC8DE5C;
    static constexpr std::uint32_t logoCaller = 0xCC86D4;
    static constexpr unsigned logoNameDis = 34;
    static constexpr unsigned logoNameStudio = 41;
    static constexpr unsigned logoNameAvalanche = 48;
    static constexpr const char* logoPrologue =
        "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 81 EC 90 00 00 00";
    static constexpr const char* logoLoopPattern =
        "F3 0F 10 0D ?? ?? ?? ?? 0F 57 C0 8B CE 33 C0 2B CB 74 1C 49 74 12 49 75 22 "
        "F3 0F 10 05 ?? ?? ?? ?? B8 ?? ?? ?? ?? EB 0F B8 ?? ?? ?? ?? EB 05 B8 ?? ?? ?? ?? "
        "0F 28 C1 88 5C 24 0A 53 51 F3 0F 11 04 24 6A 01 50 8D 4C 24 1C E8 ?? ?? ?? ?? "
        "8D 4C 24 0A 51 8D 4C 24 10 E8 ?? ?? ?? ?? 46 83 FE 03 7C 9E";

    // Visibility query setup. Each frustum takes its contribution pop and fade radii
    // (1280x720 pixels) from two static tables; entry 0 is the main view, 1..3 the
    // shadow cascades. Only this code reads the tables.
    static constexpr std::uint32_t detailCullRva = 0xBD495;
    static constexpr const char* detailCullPattern =
        "F3 0F 10 15 ?? ?? ?? ?? F3 0F 10 9C 24 C8 00 00 00 F3 0F 59 15 ?? ?? ?? ?? "
        "8D 48 01 89 8E 30 03 00 00 F3 0F 10 0C 85 ?? ?? ?? ?? F3 0F 10 04 85 ?? ?? ?? ??";
    static constexpr unsigned detailPixelOperand = 0x15, detailPopOperand = 0x27, detailFadeOperand = 0x30;
    static constexpr std::uint32_t detailPixelRva = 0x11C0194;
    static constexpr std::uint32_t detailPopRva = 0x1481F6C, detailFadeRva = 0x1481F5C;
    static constexpr float detailPopTable[4] = {5.f, 5.f, 15.f, 25.f};
    static constexpr float detailFadeTable[4] = {10.f, 5.001f, 15.001f, 25.001f};

    // ExpendablesManager constructor tail: squared pop-in (7800) and pop-out (8000) distances
    // for street props are loaded from shared constants into the manager at +4 and +8.
    // The 8000 constant has other readers, so the option redirects the two operands instead.
    // Window message loop (PeekMessageW until empty) that runs before each frame.
    static constexpr std::uint32_t messageLoopRva = 0xC8DB0, messageLoopReturn = 0xC8DDF;
    static constexpr const char* messageLoopPattern =
        "83 EC 20 53 55 8B 2D ?? ?? ?? ?? 56 8B 35 ?? ?? ?? ?? 57 8B 3D ?? ?? ?? ?? 89 4C 24 10 32 DB 90 "
        "6A 01 6A 00 6A 00 6A 00 8D 44 24 24 50 FF D5 85 C0 75 0D 8B 4C 24 10 E8 ?? ?? ?? ?? 84 C0 75 23 "
        "83 7C 24 18 12 74 12";
    // Its Sleep(1) when no message was waiting.
    static constexpr std::uint32_t messageSleepRva = 0xC8E13, messageSleepReturn = 0xC8E1F;
    static constexpr const char* messageSleepPattern = "84 DB 75 08 6A 01 FF 15 ?? ?? ?? ?? 5F 5E 5D 32 C0 5B 83 C4 20 C3";
    static constexpr std::uint32_t propCtorRva = 0xED71C0;
    static constexpr std::uint32_t propStoreRva = 0xED7455;
    static constexpr const char* propStorePattern =
        "F3 0F 10 05 ?? ?? ?? ?? 8B 4C 24 1C F3 0F 11 46 04 F3 0F 10 05 ?? ?? ?? ?? "
        "89 86 BC 00 00 00 5F F3 0F 11 46 08";
    static constexpr unsigned propPopinOperand = 4, propPopoutOperand = 0x15;
    static constexpr unsigned propPopinField = 4, propPopoutField = 8;
    static constexpr std::uint32_t propPopinRva = 0x1325D9C, propPopoutRva = 0x12C18F8;
    // Game-systems setup: allocates the manager, calls the constructor, stores the pointer.
    static constexpr std::uint32_t propCtorCaller = 0x92032A;
    static constexpr std::uint32_t propGlobalStore = 0x920343;
    static constexpr const char* propGlobalStorePattern = "A3 ?? ?? ?? ??";
    static constexpr std::uint32_t propGlobalRva = 0x16B5218;

    // TypeProperty<CameraReturn>::Get copies the 0x38-byte value out. Delay is the float at +0x20.
    static constexpr std::uint32_t cameraGetRva = 0xF13300;
    static constexpr std::uint32_t cameraGetSlot = 0x1328754;
    static constexpr unsigned cameraDelayOffset = 0x20;
    static constexpr std::uint32_t cameraDelayReaderRva = 0xF038CC;
    static constexpr std::uint32_t cameraDelayNameRva = 0x11BDD78;
    static constexpr const char* cameraGetPattern =
        "83 EC 38 53 8B 5C 24 44 55 56 57 8B E9 85 DB 74 57 83 7D 48 00 75 06 83 7D 4C 00 74 3D "
        "8B 45 4C 8B 4D 48 8D 54 24 50 52 53 8D 54 24 18 52 C6 44 24 5C 00 FF D0 80 7D 0D 00 "
        "8D 7D 10 B9 0E 00 00 00 8B F0 F3 A5";
    static constexpr const char* cameraGetCopyPattern =
        "8B 44 24 4C 8D 75 10 B9 0E 00 00 00 8B F8 F3 A5";
    static constexpr unsigned cameraGetCopy = 0x68;
    static constexpr const char* cameraDelayReaderPattern =
        "68 ?? ?? ?? ?? 57 E8 ?? ?? ?? ?? D9 5E 20 F3 0F 10 46 28 83 C4 0C F3 0F 11 04 24";
};
}
