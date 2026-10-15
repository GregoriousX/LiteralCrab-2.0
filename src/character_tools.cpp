// SPDX-License-Identifier: GPL-3.0-only
#include "character_tools.hpp"
#include "character_tool_profile.hpp"
#include "common.hpp"
#include "minhook/MinHook.h"
#include <cstring>

namespace crabe::di2 {
namespace {
    using ToolProfile = CharacterToolProfile;
    ToolProfile::UnlockedFn originalToolUnlocked = nullptr;
    ToolProfile::WorldFn originalToolWorld = nullptr;
    ToolProfile::RefreshFn refreshTool = nullptr;
    CharacterToolOwnerPredicate toolOwnerAllowed = nullptr;
    void* toolUnlockedTarget = nullptr;
    void* toolWorldTarget = nullptr;
    bool toolTrace = false;
    volatile LONG toolEvents = 0;
    thread_local bool refreshingTool = false;

    bool supportedCharacterTools(std::uintptr_t base) noexcept {
        for (const auto& pattern : ToolProfile::patterns)
            if (!codeMatches(base + pattern.rva, pattern.bytes)) return false;
        for (const auto& call : ToolProfile::calls)
            if (!callsTo(base, call.site, call.target)) return false;
        return true;
    }
    bool allowedToolOwner(void* entry) noexcept {
        __try {
            return entry && toolOwnerAllowed &&
                toolOwnerAllowed(*reinterpret_cast<const std::uint32_t*>(
                    static_cast<const unsigned char*>(entry) + ToolProfile::owner));
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    bool sameToolName(const char* first, const char* second) noexcept {
        if (!first || !second) return false;
        // Names come from native data; cap a malformed/modded name before comparison.
        __try {
            for (std::size_t i = 0; i < 128; ++i) {
                auto a = static_cast<unsigned char>(first[i]);
                auto b = static_cast<unsigned char>(second[i]);
                if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
                if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
                if (a != b) return false;
                if (!a) return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
        return false;
    }
    void* zoneBlockedCharacterTool(void* manager, const char* name) noexcept {
        if (!manager || !name) return nullptr;
        __try {
            const auto* data = static_cast<const unsigned char*>(manager);
            const auto count = *reinterpret_cast<const unsigned*>(data + ToolProfile::count);
            auto* const* entries = *reinterpret_cast<void* const* const*>(data + ToolProfile::entries);
            if (!entries || count > 512) return nullptr;
            for (unsigned i = 0; i < count; ++i) {
                auto* entry = static_cast<unsigned char*>(entries[i]);
                if (!entry || (entry[ToolProfile::flags] & 5) != 0 ||
                    !*reinterpret_cast<const void* const*>(entry + ToolProfile::prefixes) ||
                    *reinterpret_cast<const int*>(entry + ToolProfile::cachedWorld) != 0) continue;
                const auto* candidate = *reinterpret_cast<const char* const*>(entry + ToolProfile::name);
                if (sameToolName(candidate, name) && allowedToolOwner(entry)) return entry;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
        return nullptr;
    }
    int __fastcall allowCharacterToolWorld(void* entry, void*, const void* prefixes) {
        const int result = originalToolWorld(entry, prefixes);
        if (result || !prefixes) return result;
        bool eligible = false;
        __try {
            // Native GetTool has already checked progression/unlock before this call.
            // Preserve suppression, award flags, cached zone result and all tool rules.
            eligible = (static_cast<const unsigned char*>(entry)[ToolProfile::flags] & 5) == 4;
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (!eligible || !allowedToolOwner(entry)) return result;
        if (toolTrace && InterlockedIncrement(&toolEvents) <= 64)
            log("Character freedom: unlocked player tool admitted across its level prefix filter.");
        return 1;
    }
    bool __fastcall allowCharacterToolUnlocked(void* manager, void*, const char* name) {
        bool result = originalToolUnlocked(manager, name);
        if (result || refreshingTool || !refreshTool) return result;
        if (void* entry = zoneBlockedCharacterTool(manager, name)) {
            // Inventory can be constructed before the actor becomes a registered player.
            // Re-run the native checks at its natural availability query, without awarding.
            struct RefreshGuard {
                RefreshGuard() { refreshingTool = true; }
                ~RefreshGuard() { refreshingTool = false; }
            } guard;
            refreshTool(entry, false);
            result = originalToolUnlocked(manager, name);
            if (toolTrace && InterlockedIncrement(&toolEvents) <= 64)
                log("Character freedom: player tool availability recalculated; unlocked=%d.", result);
        }
        return result;
    }
}

bool installCharacterTools(std::uintptr_t base, CharacterToolOwnerPredicate owner, bool trace) {
    if (toolUnlockedTarget || toolWorldTarget || !owner || !supportedCharacterTools(base)) return false;
    toolOwnerAllowed = owner;
    toolTrace = trace;
    toolEvents = 0;
    refreshTool = reinterpret_cast<ToolProfile::RefreshFn>(base + ToolProfile::refresh);
    auto* world = reinterpret_cast<void*>(base + ToolProfile::world);
    auto* unlocked = reinterpret_cast<void*>(base + ToolProfile::unlocked);
    if (MH_CreateHook(world, reinterpret_cast<void*>(&allowCharacterToolWorld),
                      reinterpret_cast<void**>(&originalToolWorld)) != MH_OK) {
        removeCharacterTools(); return false;
    }
    toolWorldTarget = world;
    if (MH_CreateHook(unlocked, reinterpret_cast<void*>(&allowCharacterToolUnlocked),
                      reinterpret_cast<void**>(&originalToolUnlocked)) != MH_OK) {
        removeCharacterTools(); return false;
    }
    toolUnlockedTarget = unlocked;
    if (MH_EnableHook(world) != MH_OK || MH_EnableHook(unlocked) != MH_OK) {
        removeCharacterTools(); return false;
    }
    log("Character freedom: native player tool zone checks and cached availability enabled.");
    return true;
}

void removeCharacterTools() {
    if (toolUnlockedTarget) {
        MH_DisableHook(toolUnlockedTarget);
        MH_RemoveHook(toolUnlockedTarget);
    }
    if (toolWorldTarget) {
        MH_DisableHook(toolWorldTarget);
        MH_RemoveHook(toolWorldTarget);
    }
    toolUnlockedTarget = toolWorldTarget = nullptr;
    originalToolUnlocked = nullptr;
    originalToolWorld = nullptr;
    refreshTool = nullptr;
    toolOwnerAllowed = nullptr;
    toolTrace = false;
}
}
