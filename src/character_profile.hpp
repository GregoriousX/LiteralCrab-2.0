// SPDX-License-Identifier: GPL-3.0-only
// Measured DisneyInfinity2.exe sites for optional character freedom.
// These addresses belong to this executable only.
#pragma once
#include <cstdint>

namespace crabe::di2 {
struct CharacterProfile {
    static constexpr std::uint32_t wheelCall = 0x8F127E, zoneBool = 0xCB4A70;
    static constexpr std::uint32_t component = 0x37AFB0, carInventory = 0x1262730, worldPlayset = 0x11E0AF8;
    static constexpr const char* wheelAction = "83 EC 18 53 56 8B D9";
    static constexpr const char* wheelActor = "8B 43 0C 8B 40 04 8B 48 04 57 51";
    static constexpr const char* componentPattern = "8B 89 F0 00 00 00 85 C9 74 05 E9";
    static constexpr const char* boolPattern = "83 EC 08 8B 54 24 10 8D 04 24 50";
    // Native matcher returns bool in AL; the rest of EAX is not defined.
    using MatchFn = bool(__thiscall*)(void*, void*, void*, int*);
    using SkuFn = bool(__thiscall*)(void*, int, int*);
    // GetZoneDataString needs the ZoneManager receiver in ECX, plus four stack args.
    using ZoneStringFn = const char*(__thiscall*)(void*, const char*, int, bool, const char*);
    using MessageFn = void(__thiscall*)(void*, const char*, void*, std::uint32_t);
    static constexpr std::uint32_t sendAllMessages = 0x2CDE10;
    static constexpr const char* sendAllPattern = "56 57 8B F9 8B 07 8B 50 0C 6A 00 FF D2 8B 07";
    static constexpr std::uint32_t sendAllReturn = 0x2CDE78;
    static constexpr std::uint32_t swapKickoffMessageCall = 0x6B85F7;
    static constexpr std::uint32_t avatarReadyMessageCall = 0x6BAF71;
    // Both loaders share one gate. The edit is the 32 DB at +0x0C; the paired unload flag is not written.
    static constexpr const char* loadAllPattern =
        "8B 74 24 20 84 C0 75 08 85 F6 74 04 32 DB EB 02 B3 01";
    static constexpr std::uint32_t actorListGate = 0xC83CEA;
    static constexpr std::uint32_t actorListEdit = 0xC83CF6;
    static constexpr std::uint32_t actorFlagSet = 0xC83E14;
    static constexpr const char* actorFlagPattern = "C6 45 54 01";
    static constexpr std::uint32_t unloadActors = 0xC83FF5;
    static constexpr const char* unloadActorsPattern = "80 79 54 00 56 75 62";
    static constexpr std::uint32_t dataMapGate = 0xC83E6A;
    static constexpr std::uint32_t dataMapEdit = 0xC83E76;
    static constexpr std::uint32_t dataMapFlagSet = 0xC83F94;
    static constexpr const char* dataMapFlagPattern = "C6 45 55 01";
    static constexpr std::uint32_t unloadDataMaps = 0xC8413B;
    static constexpr const char* unloadDataMapsPattern = "80 7E 55 00 75 62";
    static constexpr std::uint32_t holodeckPush = 0xC83CE0;
    static constexpr std::uint32_t frontEndPush = 0xC83D0D;
    static constexpr std::uint32_t actorFormat = 0xC83D36;
    static constexpr std::uint32_t dataMapTagPush = 0xC83FA9;

    // Characters with no story home must reach the same admission call as story avatars.
    // The matcher itself stays intact for the travel dialog.
    // Toy Box Games (Brave, Stitch, Asgard, Kyln) enter the RumpusRoom branch and check
    // IsValidSKU before returning; redirecting only this call site opens all categories
    // while preserving car restrictions and Power Disc SKU checks.
    static constexpr std::uint32_t isAvatarValid = 0x9AEF80;
    static constexpr std::uint32_t avatarValidCall = 0x737034;
    static constexpr std::uint32_t skirmishPush = 0x9AF0D7;
    static constexpr std::uint32_t skirmishString = 0x127F210;
    static constexpr std::uint32_t skuCallSite = 0x9AF0E5;
    static constexpr const char* skuCallPattern = "6A 00 57 8B CE E8 ?? ?? ?? ?? 84 C0 75 24";
    static constexpr std::uint32_t skuCall = 0x9AF0EA;
    static constexpr std::uint32_t isValidSku = 0x99B540;
    // The push at +9 is an image address. The loader relocates it, so the bytes are not fixed.
    static constexpr const char* isValidSkuPrologue =
        "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 53 8B 5C";
    static constexpr std::uint32_t isValidSkuScope = 0x113C518;
    static constexpr std::uint32_t isValidSkuReturnA = 0x99B5EE;
    static constexpr std::uint32_t isValidSkuReturnB = 0x99B652;
    static constexpr const char* ret8 = "C2 08 00";
    static constexpr std::uint32_t powerDiscSkuCall = 0x9BB847;
    static constexpr std::uint32_t sessionFlag = 0x9AF125;
    static constexpr const char* sessionFlagPattern = "C6 86 C3 00 00 00 01";
    static constexpr std::uint32_t emptyPlayset = 0x9AF18D;
    static constexpr const char* emptyPlaysetPattern = "83 79 F4 00 75 36";
    static constexpr std::uint32_t emptyPlaysetJump = emptyPlayset + 4;
    static constexpr std::uint32_t admissionArguments = 0x9AF1C9;
    static constexpr std::uint32_t matchCall = 0x9AF1DA;
    static constexpr std::uint32_t avatarValidReturn = 0x9AF206;
    static constexpr const char* ret14 = "C2 14 00";
    static constexpr std::uint32_t isMatchingPlaysets = 0x9A7F50;
    // The push at +9 is an image address. The loader relocates it, so the bytes are not fixed.
    static constexpr const char* matchPrologue = "6A FF 64 A1 00 00 00 00 68 ?? ?? ?? ?? 50 8B 44";
    static constexpr std::uint32_t matchScope = 0x1100B20;
    static constexpr std::uint32_t matchReturn = 0x9A8247;
    static constexpr const char* ret0C = "C2 0C 00";
    static constexpr std::uint32_t travelCall = 0x9C0C15;

    static constexpr std::uint32_t creationKey = 0xCB92A0;
    // The push at +9 is an image address. The loader relocates it, so the bytes are not fixed.
    static constexpr const char* creationKeyPattern = "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89";
    static constexpr std::uint32_t creationScope = 0x1106F48;
    static constexpr std::uint32_t creationReturn = 0xCB9367;
    static constexpr const char* ret4 = "C2 04 00";
    static constexpr std::uint32_t creationCallers[] = {0x6B8544, 0x6BAA6C, 0xCBF0C2};
    static constexpr std::uint32_t zoneManagerInsn = 0xCB92B5;
    static constexpr std::uint32_t zoneManagerGlobal = 0x16877CC;
    static constexpr std::uint32_t masterZone = 0xCB92BB;
    static constexpr const char* masterZonePattern = "8B 81 68 01 00 00";
    static constexpr std::uint32_t suffixPush = 0xCB92C8;
    static constexpr std::uint32_t suffixString = 0x12A0ED0;
    static constexpr std::uint32_t zoneStringCall = 0xCB92CC;
    static constexpr std::uint32_t fallbackCall = 0xCB9347;
    static constexpr std::uint32_t fallbackPush = 0xCB9343;
    static constexpr std::uint32_t fallbackString = 0x1300378;
    static constexpr std::uint32_t assignCall = 0xCB9353;
    static constexpr std::uint32_t zoneString = 0xCB4C30;
    static constexpr const char* zoneStringPattern =
        "83 EC 08 8B 54 24 10 8D 04 24 50 8B 44 24 10 6A 04 52 50 C7 44 24 10 00";
    static constexpr std::uint32_t zoneStringReturn = 0xCB4C99;
    static constexpr const char* ret10 = "C2 10 00";
    static constexpr std::uint32_t assignLiteral = 0x18D50;
    static constexpr const char* assignPattern = "8B 54 24 04 57 8B F9 85 D2 75 0F 33";
    static constexpr std::uint32_t assignReturn = 0x18D67;

    static constexpr std::uint32_t pushBoolean = 0x69CA0;
    static constexpr const char* pushBooleanPattern = "8B 44 24 04 8B 48 08 33 D2 39 54 24 08 C7 41 04";
};
}
