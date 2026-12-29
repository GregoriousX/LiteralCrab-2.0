// SPDX-License-Identifier: GPL-3.0-only
// [Gameplay] CharactersInAnyPlayset. Off unless requested, and only with [Mods] Enabled=1.
//
// Loaders of actor lists and dependency maps are opened on their existing Toy Box branch,
// which also sets the flag the matching unload checks. Avatar validation still applies
// empty-id, ability, car, death and catalogue checks. Only its playset-identity call is
// redirected. Visitors call the normal suffix/fallback logic, then keep the base actor when
// that logic appended the foreign suffix. Native unlock/upgrade/suppression checks remain.
#include "character_freedom.hpp"
#include "character_munitions.hpp"
#include "character_customization.hpp"
#include "character_tools.hpp"
#include "character_particles.hpp"
#include "character_combat_trace.hpp"
#include "character_crash_trace.hpp"
#include "engine_profile.hpp"
#include "character_freedom_policy.hpp"
#include "character_profile.hpp"
#include "common.hpp"
#include "minhook/MinHook.h"
#include <cstring>

namespace crabe::di2 {
namespace {
    bool active = false;
    std::uintptr_t imageBase = 0;
    void* creationTarget = nullptr;
    using VariantFn = void(__thiscall*)(void*, void*);
    VariantFn originalVariant = nullptr;
    using ZoneStringFn = CharacterProfile::ZoneStringFn;
    ZoneStringFn zoneString = nullptr;
    using AssignFn = void(__thiscall*)(void*, const char*);
    AssignFn assignLiteral = nullptr;
    using MatchFn = CharacterProfile::MatchFn;
    MatchFn originalMatch = nullptr;
    using SkuFn = CharacterProfile::SkuFn;
    SkuFn originalSku = nullptr;
    const char*(__cdecl* toLString)(lua_State*, int, std::size_t*) = nullptr;
    void(__cdecl* pushBoolean)(lua_State*, int) = nullptr;

    CharacterPlaysets ownership;
    SRWLOCK ownershipLock = SRWLOCK_INIT;
    unsigned char savedActor[2]{}, savedMaps[2]{}, savedEmpty[2]{}, savedCall[5]{}, savedSkuCall[5]{};
    bool wroteActor = false, wroteMaps = false, wroteEmpty = false, wroteCall = false, wroteSkuCall = false;
    unsigned char savedWheel[5]{};
    bool wroteWheel = false;
    volatile LONG variantEvents = 0;
    CharacterProfile::MessageFn originalMessage = nullptr;
    void* messageTarget = nullptr;
    volatile LONG messageEvents = 0;
    // Last creation key seen by the variant hook; labels the next swap's exception window.
    char lastActor[64] = "unknown";

    bool writeCode(void* address, const void* bytes, std::size_t size, unsigned char* saved) noexcept {
        DWORD old = 0;
        if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &old)) return false;
        std::memcpy(saved, address, size);
        std::memcpy(address, bytes, size);
        DWORD ignored = 0;
        VirtualProtect(address, size, old, &ignored);
        FlushInstructionCache(GetCurrentProcess(), address, size);
        return true;
    }
    void restoreCode(std::uintptr_t address, const unsigned char* saved, std::size_t size) noexcept {
        DWORD old = 0;
        auto* target = reinterpret_cast<void*>(address);
        if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &old)) return;
        std::memcpy(target, saved, size);
        DWORD ignored = 0;
        VirtualProtect(target, size, old, &ignored);
        FlushInstructionCache(GetCurrentProcess(), target, size);
    }
    void restorePatches() noexcept {
        if (!imageBase) return;
        if (wroteWheel) restoreCode(imageBase + CharacterProfile::wheelCall, savedWheel, sizeof(savedWheel));
        wroteWheel = false;
        if (wroteSkuCall) restoreCode(imageBase + CharacterProfile::skuCall, savedSkuCall, sizeof(savedSkuCall));
        if (wroteCall) restoreCode(imageBase + CharacterProfile::matchCall, savedCall, sizeof(savedCall));
        if (wroteEmpty) restoreCode(imageBase + CharacterProfile::emptyPlaysetJump, savedEmpty, sizeof(savedEmpty));
        if (wroteMaps) restoreCode(imageBase + CharacterProfile::dataMapEdit, savedMaps, sizeof(savedMaps));
        if (wroteActor) restoreCode(imageBase + CharacterProfile::actorListEdit, savedActor, sizeof(savedActor));
        wroteSkuCall = wroteCall = wroteEmpty = wroteMaps = wroteActor = false;
    }
    void clearCalls() noexcept {
        originalVariant = nullptr;
        zoneString = nullptr;
        assignLiteral = nullptr;
        originalMatch = nullptr;
        originalSku = nullptr;
        creationTarget = nullptr;
        imageBase = 0;
        originalMessage = nullptr;
        messageTarget = nullptr;
    }

    bool copyText(const char* text, char* out, std::size_t cap) noexcept {
        if (!text || cap < 2) return false;
        for (std::size_t index = 0; index + 1 < cap; ++index) {
            if (!readable(text + index, 1)) return false;
            out[index] = text[index];
            if (!text[index]) return true;
        }
        return false;
    }
    bool copyGenie(void* object, char* out, std::size_t cap) noexcept {
        __try {
            if (!readable(object, sizeof(char*))) return false;
            return copyText(*static_cast<const char* const*>(object), out, cap);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }
    const char* creationMessage(const char* name) noexcept {
        __try {
            if (!name || (name[0] != 'A' && name[0] != 'C' && name[0] != 'I')) return nullptr;
            if (!std::strcmp(name, "IGPSwapKickoff")) return "IGPSwapKickoff";
            if (!std::strcmp(name, "CreationComplete")) return "CreationComplete";
            if (!std::strcmp(name, "AvatarReady")) return "AvatarReady";
            if (!std::strcmp(name, "AvatarSpawnChoFinished")) return "AvatarSpawnChoFinished";
            return nullptr;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    }
    void __fastcall traceCreationMessage(void* self, void*, const char* name, void* data, std::uint32_t sender) {
        const auto* event = creationMessage(name);
        const bool trace = event && messageEvents < 256 && InterlockedIncrement(&messageEvents) <= 256;
        if (trace) log("Character swap: BEGIN %s; actor=0x%08X.", event, sender);
        // Every swap, whichever creation route it takes (Cars avatars included).
        if (event && !std::strcmp(event, "IGPSwapKickoff")) armCharacterCrashTrace(lastActor, true);
        if (originalMessage) originalMessage(self, name, data, sender);
        if (trace) log("Character swap: END %s; actor=0x%08X.", event, sender);
    }
    void installCreationTrace(std::uintptr_t base) {
        using P = CharacterProfile;
        if (!codeMatches(base + P::sendAllMessages, P::sendAllPattern) ||
            !codeMatches(base + P::sendAllReturn, P::ret0C) ||
            !callsTo(base, P::swapKickoffMessageCall, P::sendAllMessages) ||
            !callsTo(base, P::avatarReadyMessageCall, P::sendAllMessages)) {
            log("Character swap: message trace signature differs; diagnostics unavailable.");
            return;
        }
        auto* target = reinterpret_cast<void*>(base + P::sendAllMessages);
        const auto status = MH_CreateHook(target, reinterpret_cast<void*>(&traceCreationMessage),
                                         reinterpret_cast<void**>(&originalMessage));
        if (status != MH_OK || !originalMessage) {
            if (status == MH_OK) MH_RemoveHook(target);
            originalMessage = nullptr;
            log("Character swap: message trace hook refused; diagnostics unavailable.");
            return;
        }
        if (MH_EnableHook(target) != MH_OK) {
            MH_RemoveHook(target);
            originalMessage = nullptr;
            log("Character swap: message trace could not be enabled; diagnostics unavailable.");
            return;
        }
        messageTarget = target;
        messageEvents = 0;
        log("Character swap: read-only creation message trace enabled (256 events); completion and input states unchanged.");
    }
    struct ZoneView { char playset[96]; char suffix[32]; bool havePlayset; bool haveSuffix; };
    bool readZone(ZoneView* out) noexcept {
        __try {
            out->havePlayset = out->haveSuffix = false;
            out->playset[0] = out->suffix[0] = '\0';
            if (!imageBase || !zoneString) return false;
            auto* slot = reinterpret_cast<unsigned char**>(imageBase + CharacterProfile::zoneManagerGlobal);
            if (!readable(slot, sizeof(void*))) return false;
            auto* manager = *slot;
            if (!manager || !readable(manager + 0x168, sizeof(int))) return false;
            const int zone = *reinterpret_cast<const int*>(manager + 0x168);
            const char* playset = zoneString(manager, "PlaysetProperties", zone, false, nullptr);
            out->havePlayset = copyText(playset, out->playset, sizeof(out->playset));
            const char* suffix = zoneString(manager, "avatarSuffix", zone, false, nullptr);
            out->haveSuffix = copyText(suffix, out->suffix, sizeof(out->suffix));
            return out->havePlayset;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    bool playerToolOwner(std::uint32_t actor) noexcept {
        if (!active || !actor || !imageBase) return false;
        ZoneView zone{};
        if (!readZone(&zone) || (_stricmp(zone.playset,"Avengers") &&
            _stricmp(zone.playset,"Guardians") && _stricmp(zone.playset,"SpiderMan"))) return false;
        __try {
            // The native Players::SetAvatar path establishes this association only
            // for a player-controllable actor; no unassigned helper/NPC qualifies.
            const auto* slot = reinterpret_cast<unsigned char* const*>(imageBase + 0x16877C4);
            if (!readable(slot,sizeof(void*)) || !*slot || !readable(*slot,0xEC)) return false;
            const auto* rows = *reinterpret_cast<unsigned char* const*>(*slot + 0xE8);
            if (!readable(rows,4*0x48)) return false;
            for (unsigned i=0;i<4;++i) {
                const auto* row=rows+0x48*i;
                if (*reinterpret_cast<const std::uint32_t*>(row+0xC)==1 &&
                    *reinterpret_cast<const std::uint32_t*>(row+0x40)==actor) return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
        return false;
    }

    // Only the tool selection action sees the override. Keep all other zone checks intact.
    bool __fastcall wheelZone(void* manager, unsigned char* action, const char* key, int zone, int flags, int fallback) {
        using Query = bool(__thiscall*)(void*, const char*, int, int, int);
        using Component = void*(__thiscall*)(void*, const char*);
        using P = CharacterProfile;
        if (!reinterpret_cast<Query>(imageBase + P::zoneBool)(manager, key, zone, flags, fallback)) return false;
        __try {
            auto* owner = *reinterpret_cast<unsigned char**>(action + 0xC);
            if (!owner) return true;
            auto* actor = *reinterpret_cast<unsigned char**>(owner + 4);
            if (!actor || !playerToolOwner(*reinterpret_cast<std::uint32_t*>(actor + 4))) return true;
            return !reinterpret_cast<Component>(imageBase + P::component)(
                actor, reinterpret_cast<const char*>(imageBase + P::carInventory));
        } __except (EXCEPTION_EXECUTE_HANDLER) { return true; }
    }

    __declspec(naked) void wheelThunk() {
        __asm {
            mov edx, ebx
            jmp wheelZone
        }
    }

    // ecx is the avatar flow. The replaced call passes the avatar playset, the current playset
    // and the reason pointer. A mismatch here becomes admission and marks the session valid.
    bool __fastcall admitAnyPlayset(void* self, void*, void* playset, void* current, int* locked) {
        if (originalMatch) {
            const bool matched = originalMatch(self, playset, current, locked);
            if (matched) return matched;
        }
        if (locked) *locked = 0;
        if (readable(self, 0xC4)) static_cast<unsigned char*>(self)[0xC3] = 1;
        return 1;
    }

    // Toy Box Games (Brave, Stitch, Asgard, Kyln) gate avatars by world SKU (Disney=3, Marvel=2)
    // in IsAvatarValid's RumpusRoom branch. Returning true here reaches the native valid path
    // while keeping earlier car/ability/death checks and Power Disc SKU checks intact.
    bool __fastcall admitAnySku(void* self, void*, int characterId, int* reason) {
        if (originalSku && originalSku(self, characterId, reason)) return true;
        if (reason) *reason = 0;
        return true;
    }

    void __fastcall chooseAvatarVariant(void* self, void*, void* io) {
        char base[192]{};
        const bool haveBase = copyGenie(io, base, sizeof(base));
        if (active && haveBase && config().traceCharacterFreedom) {
            std::strncpy(lastActor, base, sizeof(lastActor) - 1);
            lastActor[sizeof(lastActor) - 1] = '\0';
        }
        if (originalVariant) originalVariant(self, io);
        if (!active || !haveBase || !base[0]) return;
        char result[192]{};
        if (!copyGenie(io, result, sizeof(result)) || !result[0]) return;
        ZoneView zone{};
        if (!readZone(&zone)) return;
        bool visitor = false;
        AcquireSRWLockShared(&ownershipLock);
        try { visitor = ownership.foreign(base, zone.playset); }
        catch (...) { visitor = false; }
        ReleaseSRWLockShared(&ownershipLock);
        const bool keepBase = visitor && zone.haveSuffix && CharacterPlaysets::suffixed(base, result, zone.suffix);
        if (keepBase && assignLiteral) assignLiteral(io, base);
        if (config().traceCharacterFreedom && variantEvents < 256 && InterlockedIncrement(&variantEvents) <= 256) {
            log("Character freedom: actor base=%s; native=%s; selected=%s; world=%s; visitor=%d.",
                base, result, keepBase ? base : result, zone.playset, visitor ? 1 : 0);
        }
    }

    int __cdecl registerPlaysetAvatars(lua_State* state) {
        if (!toLString) return 0;
        std::size_t nameSize = 0, listSize = 0;
        const auto* name = toLString(state, 1, &nameSize);
        const auto* list = toLString(state, 2, &listSize);
        if (!name || !list || !nameSize || nameSize > 64 || !listSize || listSize > 8192 ||
            std::memchr(name, '\0', nameSize) || std::memchr(list, '\0', listSize)) return 0;
        AcquireSRWLockExclusive(&ownershipLock);
        try { ownership.add({name, nameSize}, {list, listSize}); }
        catch (...) { ReleaseSRWLockExclusive(&ownershipLock); return 0; }
        ReleaseSRWLockExclusive(&ownershipLock);
        return 0;
    }
    int __cdecl isRegisteredAvatar(lua_State* state) {
        bool known = false;
        if (toLString) {
            std::size_t size = 0;
            const auto* name = toLString(state, 1, &size);
            if (name && size && size <= 256 && !std::memchr(name, '\0', size)) {
                AcquireSRWLockShared(&ownershipLock);
                try { known = ownership.registered({name, size}); }
                catch (...) { known = false; }
                ReleaseSRWLockShared(&ownershipLock);
            }
        }
        if (pushBoolean) pushBoolean(state, known);
        return pushBoolean ? 1 : 0;
    }

    bool absolute(std::uintptr_t base, std::uint32_t rva, std::uint32_t target) noexcept {
        const auto address = base + rva;
        return readable(reinterpret_cast<void*>(address), 4) &&
            *reinterpret_cast<const std::uint32_t*>(address) == static_cast<std::uint32_t>(base + target);
    }
    bool supported(std::uintptr_t base) noexcept {
        using P = CharacterProfile;
        const bool gates = codeMatches(base + P::actorListGate, P::loadAllPattern) &&
            codeMatches(base + P::dataMapGate, P::loadAllPattern) &&
            codeMatches(base + P::unloadActors, P::unloadActorsPattern) &&
            codeMatches(base + P::unloadDataMaps, P::unloadDataMapsPattern) &&
            codeMatches(base + P::actorFlagSet, P::actorFlagPattern) &&
            codeMatches(base + P::dataMapFlagSet, P::dataMapFlagPattern);
        const bool admission = callsTo(base, P::avatarValidCall, P::isAvatarValid) &&
            callsTo(base, P::skuCall, P::isValidSku) &&
            callsTo(base, P::powerDiscSkuCall, P::isValidSku) &&
            callsTo(base, P::matchCall, P::isMatchingPlaysets) &&
            callsTo(base, P::travelCall, P::isMatchingPlaysets) &&
            codeMatches(base + P::skirmishPush, "68") &&
            absolute(base, P::skirmishPush + 1, P::skirmishString) &&
            codeMatches(base + P::skuCallSite, P::skuCallPattern) &&
            codeMatches(base + P::isValidSku, P::isValidSkuPrologue) &&
            absolute(base, P::isValidSku + 9, P::isValidSkuScope) &&
            codeMatches(base + P::isValidSkuReturnA, P::ret8) &&
            codeMatches(base + P::isValidSkuReturnB, P::ret8) &&
            codeMatches(base + P::sessionFlag, P::sessionFlagPattern) &&
            codeMatches(base + P::emptyPlayset, P::emptyPlaysetPattern) &&
            codeMatches(base + P::avatarValidReturn, P::ret14) &&
            codeMatches(base + P::isMatchingPlaysets, P::matchPrologue) &&
            codeMatches(base + P::matchReturn, P::ret0C);
        bool callers = callsTo(base, P::zoneStringCall, P::zoneString) &&
            callsTo(base, P::fallbackCall, P::zoneString) &&
            callsTo(base, P::assignCall, P::assignLiteral);
        for (const auto caller : P::creationCallers) callers = callers && callsTo(base, caller, P::creationKey);
        const bool variant = codeMatches(base + P::creationKey, P::creationKeyPattern) &&
            codeMatches(base + P::creationReturn, P::ret4) &&
            codeMatches(base + P::masterZone, P::masterZonePattern) &&
            codeMatches(base + P::zoneString, P::zoneStringPattern) &&
            codeMatches(base + P::zoneStringReturn, P::ret10) &&
            codeMatches(base + P::assignLiteral, P::assignPattern) &&
            codeMatches(base + P::assignReturn, P::ret4) &&
            codeMatches(base + P::zoneManagerInsn, "8B 0D") && absolute(base, P::zoneManagerInsn + 2, P::zoneManagerGlobal) &&
            absolute(base, P::isMatchingPlaysets + 9, P::matchScope) &&
            absolute(base, P::creationKey + 9, P::creationScope) &&
            absolute(base, P::suffixPush, P::suffixString) && absolute(base, P::fallbackPush, P::fallbackString);
        return gates && admission && callers && variant;
    }
}

bool characterFreedomActive() noexcept { return active; }

bool installCharacterFreedom(HMODULE host) {
    if (!config().charactersInAnyPlayset) return true;
    if (active) return true;
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!supported(base)) {
        log("Character freedom: a required signature differs at load base 0x%X; playset gates unchanged.",
            static_cast<unsigned>(base));
        return false;
    }
    imageBase = base;
    zoneString = reinterpret_cast<ZoneStringFn>(base + CharacterProfile::zoneString);
    assignLiteral = reinterpret_cast<AssignFn>(base + CharacterProfile::assignLiteral);
    originalMatch = reinterpret_cast<MatchFn>(base + CharacterProfile::isMatchingPlaysets);
    originalSku = reinterpret_cast<SkuFn>(base + CharacterProfile::isValidSku);
    auto* target = reinterpret_cast<void*>(base + CharacterProfile::creationKey);
    if (MH_CreateHook(target, reinterpret_cast<void*>(&chooseAvatarVariant),
                      reinterpret_cast<void**>(&originalVariant)) != MH_OK || !originalVariant) {
        MH_RemoveHook(target);
        clearCalls();
        log("Character freedom: avatar variant hook refused; playset gates unchanged.");
        return false;
    }
    creationTarget = target;
    const unsigned char force[] = {0xB3, 0x01};
    // Diagnostic only: keep the native current-playset actor lists and dependency maps.
    const bool loadAll = !builtinDisabled("character_load_all");
    if (!loadAll) log("Character freedom: loading every actor list and dependency map skipped by DisableBuiltin.");
    wroteActor = loadAll && writeCode(reinterpret_cast<void*>(base + CharacterProfile::actorListEdit), force, 2, savedActor);
    wroteMaps = loadAll && wroteActor &&
        writeCode(reinterpret_cast<void*>(base + CharacterProfile::dataMapEdit), force, 2, savedMaps);
    // Skip the rejection for a blank avatarPlayset, not for an empty avatar ID.
    // Earlier required-avatar/ability, car and death checks still run. Both Genie strings
    // are constructed before this branch and still follow the original cleanup path.
    const unsigned char admitBlank[] = {0xEB, static_cast<unsigned char>(
        CharacterProfile::admissionArguments - (CharacterProfile::emptyPlaysetJump + 2))};
    // Diagnostic only: keep the native playset admission code.
    const bool admission = !builtinDisabled("character_admission");
    if (!admission) log("Character freedom: playset admission patches skipped by DisableBuiltin.");
    wroteEmpty = admission && (wroteMaps || !loadAll) &&
        writeCode(reinterpret_cast<void*>(base + CharacterProfile::emptyPlaysetJump), admitBlank, sizeof(admitBlank), savedEmpty);
    unsigned char call[5] = {0xE8};
    const auto site = base + CharacterProfile::matchCall;
    const auto relative = static_cast<std::int32_t>(
        reinterpret_cast<std::uintptr_t>(&admitAnyPlayset) - (site + 5));
    std::memcpy(call + 1, &relative, 4);
    wroteCall = admission && wroteEmpty && writeCode(reinterpret_cast<void*>(site), call, 5, savedCall);
    unsigned char skuPatch[5] = {0xE8};
    const auto skuSite = base + CharacterProfile::skuCall;
    const auto skuRelative = static_cast<std::int32_t>(
        reinterpret_cast<std::uintptr_t>(&admitAnySku) - (skuSite + 5));
    std::memcpy(skuPatch + 1, &skuRelative, 4);
    wroteSkuCall = admission && wroteCall && writeCode(reinterpret_cast<void*>(skuSite), skuPatch, 5, savedSkuCall);
    const bool admitted = wroteSkuCall || (!admission && (wroteMaps || !loadAll));
    // Diagnostic only: leave the native avatar-variant choice unhooked.
    const bool variantHook = !builtinDisabled("character_variant");
    if (!variantHook) log("Character freedom: avatar variant hook skipped by DisableBuiltin.");
    if (!admitted || (variantHook && MH_EnableHook(target) != MH_OK)) {
        restorePatches();
        MH_DisableHook(target);
        MH_RemoveHook(target);
        clearCalls();
        log("Character freedom: install failed; playset gates unchanged.");
        return false;
    }
    active = true;
    const bool playerRowsSupported = codeMatches(base+0xC9F600,"8B 83 E8 00 00 00 8B 44 30 40") &&
        codeMatches(base+0xF197A0,"B8 04 00 00 00 C3");
    using Wheel = CharacterProfile;
    if (admission && playerRowsSupported && !builtinDisabled("character_tools") &&
        codeMatches(base+0x8F1255, Wheel::wheelAction) && codeMatches(base+0x8F131A, Wheel::wheelActor) &&
        absolute(base, 0x8F1276, Wheel::worldPlayset) && absolute(base, 0x7335E3, Wheel::carInventory) &&
        callsTo(base, Wheel::wheelCall, Wheel::zoneBool) && callsTo(base, 0x7335E9, Wheel::component) &&
        codeMatches(base+Wheel::zoneBool, Wheel::boolPattern) && codeMatches(base+Wheel::component, Wheel::componentPattern)) {
        const auto wheel = base + Wheel::wheelCall;
        const auto offset = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&wheelThunk) - (wheel + 5));
        std::memcpy(call + 1, &offset, 4);
        wroteWheel = writeCode(reinterpret_cast<void*>(wheel), call, 5, savedWheel);
    }
    log("Character freedom: car weapon wheel override %s.", wroteWheel ? "installed" : "inactive");
    if (builtinDisabled("character_tools"))
        log("Character freedom: native tool compatibility skipped by DisableBuiltin.");
    else if (!playerRowsSupported ||
        !installCharacterTools(base,&playerToolOwner,config().modTrace))
        log("Character freedom: native tool compatibility unavailable; character admission remains enabled.");
    if (builtinDisabled("character_particles"))
        log("Character freedom: particle supplement skipped by DisableBuiltin.");
    else if (!installCharacterParticles(base, config().modTrace))
        log("Character freedom: particle supplement unavailable; character admission remains enabled.");
    // Release behavior installs no diagnostic hooks or exception handlers.
    if (config().traceCharacterFreedom) {
        installCreationTrace(base);
        if (!installCharacterCrashTrace(base, GameProfile::sizeOfImage, &tryLog))
            log("Character freedom: passive visitor exception diagnostics unavailable.");
        else
            log("Character freedom: passive visitor and Crystal/Glow exception diagnostics enabled (45-second selection window); native exception handling retained.");
        if (!playerRowsSupported || !installCharacterCombatTrace(base, &playerToolOwner))
            log("Character freedom: passive combat diagnostics unavailable.");
    }
    log("Character freedom: playset and Toy Box Game admission, actor lists and dependency maps opened; visitor actors keep their Toy Box form.");
    return true;
}

void removeCharacterFreedom() {
    if (!active) return;
    active = false;
    removeCharacterCrashTrace();
    removeCharacterCombatTrace();
    removeCharacterParticles();
    removeCharacterTools();
    if (messageTarget) {
        MH_DisableHook(messageTarget);
        MH_RemoveHook(messageTarget);
    }
    restorePatches();
    if (creationTarget) {
        MH_DisableHook(creationTarget);
        MH_RemoveHook(creationTarget);
    }
    clearCalls();
    log("Character freedom: removed; playset gates restored.");
}

void addCharacterFreedomAdapters(mods::LuaApi& api, std::uintptr_t base) {
    if (builtinDisabled("character_adapters")) {
        log("Character freedom: Lua adapters skipped by DisableBuiltin.");
        return;
    }
    toLString = api.toLString;
    pushBoolean = nullptr;
    if (codeMatches(base + CharacterProfile::pushBoolean, CharacterProfile::pushBooleanPattern)) {
        api.pushBoolean = reinterpret_cast<void(__cdecl*)(lua_State*, int)>(base + CharacterProfile::pushBoolean);
        pushBoolean = api.pushBoolean;
    } else {
        log("Character freedom: lua_pushboolean signature differs; avatar FX registration stays unavailable.");
    }
    if (toLString) api.adapters.push_back({"RegisterPlaysetAvatars", &registerPlaysetAvatars});
    if (toLString && pushBoolean) api.adapters.push_back({"IsRegisteredAvatar", &isRegisteredAvatar});
    wchar_t hostPath[32768]{};
    const auto length = GetModuleFileNameW(reinterpret_cast<HMODULE>(base), hostPath, 32768);
    if (length && length < 32768) {
        std::wstring path(hostPath, length);
        const auto slash = path.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            bindCharacterMunitions(api, path.substr(0, slash + 1) + L"assets\\gamedb\\core\\core.zip", &log);
            bindCharacterCustomization(api, path.substr(0, slash + 1) + L"assets\\gamedb", &log);
        }
    }
}
}
