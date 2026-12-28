// SPDX-License-Identifier: GPL-3.0-only
// Allows .fev projects, groups and .fsb banks absent from the compiled BUILD_CONSUMER
// GroupMem/BankMem tables (such as shipped trn_clu.fev or custom character audio mods) to
// load using the engine's non-consumer heap-reserve check (Heap->TotalFree() >= mHeapReserve).
#include "custom_audio.hpp"
#include "custom_audio_profile.hpp"
#include "common.hpp"
#include "minhook/MinHook.h"
#include <atomic>

namespace crabe::di2 {
namespace {
    using EnoughReserveFn = bool(__thiscall*)(void*, const AudioHandlerData*, bool, std::int8_t*);
    using TotalFreeFn = std::uint32_t(__thiscall*)(void*);
    using StartEngineFn = bool(__thiscall*)(void*, const char*);

    bool active = false;
    bool engineActive = false;
    EnoughReserveFn originalEnoughReserve = nullptr;
    TotalFreeFn totalFreeFn = nullptr;
    StartEngineFn originalStartEngine = nullptr;
    const AudioGroupMem* groupMemTable = nullptr;
    const AudioNameSize* bankMemTable = nullptr;
    std::vector<CustomCarEngine> carEngines;
    std::atomic<unsigned> loggedEvents{};
    std::atomic<unsigned> loggedEngines{};
    constexpr unsigned maxLoggedEvents = 64;

    bool absolute(std::uintptr_t base, std::uint32_t rva, std::uint32_t target) noexcept {
        const auto address = base + rva;
        return readable(reinterpret_cast<void*>(address), 4) &&
            *reinterpret_cast<const std::uint32_t*>(address) == static_cast<std::uint32_t>(base + target);
    }

    bool supported(std::uintptr_t base) noexcept {
        using P = CustomAudioProfile;
        if (!codeMatches(base + P::enoughReserve, P::enoughReservePrologue) ||
            !codeMatches(base + P::fevExtPush, "68") || !absolute(base, P::fevExtPush + 1, P::fevExt) ||
            !codeMatches(base + P::fsbExtPush, "68") || !absolute(base, P::fsbExtPush + 1, P::fsbExt) ||
            !codeMatches(base + P::groupMemCheck, P::groupMemPattern) ||
            !absolute(base, P::groupMemCheck + 2, P::groupMemTable) ||
            !absolute(base, P::groupMemCheck + 8, P::groupMemTable) ||
            !codeMatches(base + P::bankMemCheck, P::bankMemPattern) ||
            !absolute(base, P::bankMemCheck + 2, P::bankMemTable) ||
            !absolute(base, P::bankMemCheck + 8, P::bankMemTable) ||
            !codeMatches(base + P::heapCheckFev, P::heapCheckFevPattern) ||
            !codeMatches(base + P::heapCheckFsb, P::heapCheckFsbPattern) ||
            !codeMatches(base + P::notFoundReturn, P::notFoundPattern) ||
            !codeMatches(base + P::totalFree, P::totalFreePattern))
            return false;
        for (const auto site : P::totalFreeCalls)
            if (!callsTo(base, site, P::totalFree)) return false;
        for (const auto caller : P::enoughReserveCallers)
            if (!callsTo(base, caller, P::enoughReserve)) return false;
        return true;
    }

    bool __fastcall hookEnoughReserve(void* self, void*, const AudioHandlerData* data, bool loadGroup, std::int8_t* priority) {
        if (originalEnoughReserve && originalEnoughReserve(self, data, loadGroup, priority))
            return true;
        __try {
            if (!self || !data || !data->file || !totalFreeFn) return false;
            // Listed entries failed because the audio heap could not fit their measured size.
            if (audioEntryListed(groupMemTable, bankMemTable, data, loadGroup)) return false;
            if (priority && readable(priority, 1)) *priority = 0;
            const auto* bytes = static_cast<const unsigned char*>(self);
            if (!readable(bytes + CustomAudioProfile::heapOffset, sizeof(void*)) ||
                !readable(bytes + CustomAudioProfile::heapReserveOffset, sizeof(std::uint32_t)))
                return false;
            void* heap = *reinterpret_cast<void* const*>(bytes + CustomAudioProfile::heapOffset);
            const auto reserve = *reinterpret_cast<const std::uint32_t*>(bytes + CustomAudioProfile::heapReserveOffset);
            if (!heap || !readable(heap, sizeof(void*))) return false;
            const auto freeBytes = totalFreeFn(heap);
            const bool allowed = freeBytes >= reserve;
            if (loggedEvents.fetch_add(1, std::memory_order_relaxed) < maxLoggedEvents) {
                const char* group = loadGroup && data->group ? data->group : "";
                if (*group)
                    log("Custom audio: %s unlisted bank '%s:%s' (free=%u, reserve=%u).",
                        allowed ? "allowed" : "refused", data->file, group, freeBytes, reserve);
                else
                    log("Custom audio: %s unlisted bank '%s' (free=%u, reserve=%u).",
                        allowed ? "allowed" : "refused", data->file, freeBytes, reserve);
            }
            return allowed;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    bool startEngineSupported(std::uintptr_t base) noexcept {
        using P = CustomAudioProfile;
        return codeMatches(base + P::startEngine, P::startEnginePrologue) &&
            codeMatches(base + P::startEngineTail, P::startEngineTailPattern) &&
            callsTo(base, P::startEngineCall, P::startEngine) &&
            codeMatches(base + P::startEngineTailJump, P::startEngineTailJumpPattern);
    }

    bool __fastcall hookStartEngine(void* self, void*, const char* engineName) {
        if (originalStartEngine && originalStartEngine(self, engineName))
            return true;
        __try {
            if (!self || !engineName || !engineName[0] || !originalStartEngine) return false;
            const auto* bytes = static_cast<const unsigned char*>(self);
            if (!readable(bytes + CustomAudioProfile::engineHandleOffset, sizeof(std::int32_t)))
                return false;
            // Only fall back when no engine handle is active; already-running engines stay untouched.
            if (*reinterpret_cast<const std::int32_t*>(bytes + CustomAudioProfile::engineHandleOffset) != -1)
                return false;
            const char* fallback = findCarEngineFallback(carEngines, engineName);
            if (!fallback) return false;
            const bool ok = originalStartEngine(self, fallback);
            if (loggedEngines.fetch_add(1, std::memory_order_relaxed) < maxLoggedEvents)
                log("Custom audio: car engine '%s' fell back to '%s' (%s).",
                    engineName, fallback, ok ? "started" : "failed");
            return ok;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }
}

bool installCustomAudio(HMODULE host) {
    if (active) return true;
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!supported(base)) {
        log("Custom audio: EnoughReserve signature differs; unlisted audio banks stay blocked.");
        return false;
    }
    groupMemTable = reinterpret_cast<const AudioGroupMem*>(base + CustomAudioProfile::groupMemTable);
    bankMemTable = reinterpret_cast<const AudioNameSize*>(base + CustomAudioProfile::bankMemTable);
    totalFreeFn = reinterpret_cast<TotalFreeFn>(base + CustomAudioProfile::totalFree);
    auto* target = reinterpret_cast<void*>(base + CustomAudioProfile::enoughReserve);
    if (MH_CreateHook(target, reinterpret_cast<void*>(&hookEnoughReserve),
                      reinterpret_cast<void**>(&originalEnoughReserve)) != MH_OK || !originalEnoughReserve) {
        MH_RemoveHook(target);
        originalEnoughReserve = nullptr;
        log("Custom audio: EnoughReserve hook refused; unlisted audio banks stay blocked.");
        return false;
    }
    if (MH_EnableHook(target) != MH_OK) {
        MH_RemoveHook(target);
        originalEnoughReserve = nullptr;
        log("Custom audio: EnoughReserve hook could not be enabled; unlisted audio banks stay blocked.");
        return false;
    }
    active = true;
    log("Custom audio: heap-reserve fallback enabled for unlisted .fev/.fsb banks.");
    return true;
}

bool installCustomCarEngines(HMODULE host, std::vector<CustomCarEngine> engines) {
    if (engines.empty()) return true;
    if (engineActive) return true;
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!startEngineSupported(base)) {
        log("Custom audio: StartEngine signature differs; custom car engines use native lookup.");
        return false;
    }
    carEngines = std::move(engines);
    auto* target = reinterpret_cast<void*>(base + CustomAudioProfile::startEngine);
    if (MH_CreateHook(target, reinterpret_cast<void*>(&hookStartEngine),
                      reinterpret_cast<void**>(&originalStartEngine)) != MH_OK || !originalStartEngine) {
        MH_RemoveHook(target);
        originalStartEngine = nullptr;
        carEngines.clear();
        log("Custom audio: StartEngine hook refused; custom car engines use native lookup.");
        return false;
    }
    if (MH_EnableHook(target) != MH_OK) {
        MH_RemoveHook(target);
        originalStartEngine = nullptr;
        carEngines.clear();
        log("Custom audio: StartEngine hook could not be enabled; custom car engines use native lookup.");
        return false;
    }
    engineActive = true;
    log("Custom audio: engine fallback enabled for %zu custom car(s).", carEngines.size());
    return true;
}
}
