// SPDX-License-Identifier: GPL-3.0-only
#include "car_reactions.hpp"
#include "common.hpp"
#include <cstring>
#include <new>

namespace crabe::di2 {
namespace {
// CarsReactionMonitor registers the same intrusive list node for two messages.
// The second registration overwrites the link to the AI's MunitionImpactActor
// handler. Its pair can then be freed without clearing the AI's back pointer.
struct Handler {
    void* vtable;
    void* pair;
    Handler* next;
    unsigned rules, type;
    unsigned char flags[4];
    unsigned station;
    unsigned char deleteWhenDefunct;
    void* monitor;
};
static_assert(sizeof(Handler) == 0x24 && offsetof(Handler, monitor) == 0x20 &&
              offsetof(Handler, deleteWhenDefunct) == 0x1C);

using Register = void (__thiscall*)(void*, Handler*, const char*, void*);
using Destroy = void (__thiscall*)(Handler*);
Register registerHandler{};
Destroy destroyHandler{};

// Keep a stable address for each pulse handler until the matching component
// destructor, even when the message owner clears its lists first.
struct Pulse {
    Handler handler{};
    Handler* impact{};
    Pulse* next{};
};
SRWLOCK pulseLock = SRWLOCK_INIT;
Pulse* pulses{};

Pulse* detach(Handler* impact) noexcept {
    AcquireSRWLockExclusive(&pulseLock);
    auto** slot = &pulses;
    while (*slot && (*slot)->impact != impact) slot = &(*slot)->next;
    Pulse* found = *slot;
    if (found) *slot = found->next;
    ReleaseSRWLockExclusive(&pulseLock);
    return found;
}

// These two fastcall bridges receive the native thiscall receiver in ECX.
// Never hold the list lock while calling the game's dispatcher.
void __fastcall registerPulse(void* dispatcher, void*, Handler* impact, const char* message, void* owner) {
    Pulse* pulse = detach(impact);
    if (pulse) {
        destroyHandler(&pulse->handler);
        pulse->handler = {};
    } else {
        pulse = new (std::nothrow) Pulse;
        if (!pulse) {
            log("Car reactions: no memory for PulseMadeContact. Impact handler preserved.");
            return;
        }
    }
    pulse->impact = impact;
    // Both messages use the same callback and monitor. List links, station
    // state and deletion policy must start fresh, as in the native constructor.
    pulse->handler.vtable = impact->vtable;
    pulse->handler.rules = impact->rules;
    pulse->handler.type = impact->type;
    pulse->handler.monitor = impact->monitor;
    AcquireSRWLockExclusive(&pulseLock);
    pulse->next = pulses;
    pulses = pulse;
    ReleaseSRWLockExclusive(&pulseLock);
    registerHandler(dispatcher, &pulse->handler, message, owner);
}

void __fastcall destroyImpact(Handler* impact, void*) {
    if (Pulse* pulse = detach(impact)) {
        destroyHandler(&pulse->handler);
        delete pulse;
    }
    destroyHandler(impact);
}

constexpr unsigned pulseCall = 0x8F0258, destroyCall = 0x8E8F47;
constexpr unsigned registerRva = 0x2D0850, destroyRva = 0x2D0820;

bool matchesCarReactions(std::uintptr_t base) {
    // Absolute operands are relocated by the Windows loader.
    const auto pointsTo = [base](unsigned operand, unsigned target) {
        std::uintptr_t address{};
        std::memcpy(&address, reinterpret_cast<const void*>(base + operand), sizeof(address));
        return address == base + target;
    };
    return codeMatches(base + 0x8F0206,
        "8B 6E 04 8D 7E 34 6A 01 8B CF 89 77 20 E8 38 33 9D FF 81 C5 CC 00 00 00 55 "
        "68 ?? ?? ?? ?? 88 5F 14 8B 0D ?? ?? ?? ?? 57 E8 1D 06 9E FF "
        "8B 6E 04 6A 01 8B CF 89 77 20 E8 0E 33 9D FF 81 C5 CC 00 00 00 55 "
        "68 ?? ?? ?? ?? 88 5F 14 8B 0D ?? ?? ?? ?? 57") &&
        pointsTo(0x8F0220, 0x11E2A1C) && pointsTo(0x8F024A, 0x1263ED4) &&
        pointsTo(0x8F0229, 0x1645000) && pointsTo(0x8F0253, 0x1645000) &&
        callsTo(base, pulseCall, registerRva) &&
        codeMatches(base + 0x8EAF0B, "8D 4E 34 C6 44 24 1C 01 E8 08 86 9D FF C7 46 34 ?? ?? ?? ?? 89 5E 54 8D 4E 58") &&
        pointsTo(0x8EAF1B, 0x12926FC) && pointsTo(0x1292708, 0x8F3100) &&
        codeMatches(base + 0x8E8F3F, "8D 4E 34 C6 44 24 10 01 E8 ?? ?? ?? ?? 8D 4E 10") &&
        callsTo(base, destroyCall, destroyRva) &&
        codeMatches(base + registerRva, "8B 44 24 08 50 E8 E6 D7 FF FF 8B 4C 24 0C 50 51 8B 4C 24 0C E8 07 9C FF FF C2 0C 00") &&
        codeMatches(base + destroyRva, "C7 01 ?? ?? ?? ?? E9 65 D2 FF FF");
}

// Only redirect these two calls at startup, before any vehicles exist. Acquire
// write access to both pages before changing either call.
bool patchCalls(std::uintptr_t base) {
    struct Site { unsigned rva; std::uintptr_t destination; DWORD protection{}; };
    Site sites[] = {{destroyCall, reinterpret_cast<std::uintptr_t>(&destroyImpact)},
                    {pulseCall, reinterpret_cast<std::uintptr_t>(&registerPulse)}};
    unsigned writable = 0;
    for (auto& site : sites) {
        if (!VirtualProtect(reinterpret_cast<void*>(base + site.rva), 5, PAGE_EXECUTE_READWRITE, &site.protection)) break;
        ++writable;
    }
    const bool ready = writable == 2;
    if (ready) {
        for (const auto& site : sites) {
            const auto displacement = site.destination - (base + site.rva + 5);
            std::memcpy(reinterpret_cast<void*>(base + site.rva + 1), &displacement, sizeof(displacement));
        }
    }
    while (writable) {
        auto& site = sites[--writable];
        auto* address = reinterpret_cast<void*>(base + site.rva);
        DWORD ignored{};
        if (!VirtualProtect(address, 5, site.protection, &ignored))
            log("Car reactions: page protection restore failed at RVA %X.", site.rva);
        if (ready && !FlushInstructionCache(GetCurrentProcess(), address, 5))
            log("Car reactions: cache flush failed at RVA %X.", site.rva);
    }
    return ready;
}
}

void installCarReactions(HMODULE host) {
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!matchesCarReactions(base)) {
        log("Car reactions: incompatible registration or cleanup code. No changes applied.");
        return;
    }
    registerHandler = reinterpret_cast<Register>(base + registerRva);
    destroyHandler = reinterpret_cast<Destroy>(base + destroyRva);
    if (patchCalls(base))
        log("Car reactions: separate MunitionImpactActor and PulseMadeContact handlers enabled.");
    else
        log("Car reactions: could not access both call sites. No changes applied.");
}
}
