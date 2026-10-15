// SPDX-License-Identifier: GPL-3.0-only
#include "character_combat_trace.hpp"
#include "character_combat_trace_profile.hpp"
#include "common.hpp"
#include "minhook/MinHook.h"

namespace crabe::di2 {
namespace {
    using P = CharacterCombatTraceProfile;
    P::FireFn originalFire = nullptr;
    P::ImpactFn originalImpact = nullptr;
    P::TeamFn originalTeam = nullptr;
    CharacterCombatOwnerPredicate allowed = nullptr;
    void* fireTarget = nullptr;
    void* impactTarget = nullptr;
    void* teamTarget = nullptr;
    volatile LONG fireEvents = 0, impactEvents = 0, teamEvents = 0;

    bool eligible(std::uint32_t owner, std::uint32_t shooter) noexcept {
        return allowed && ((owner && allowed(owner)) || (shooter && allowed(shooter)));
    }
    bool meleeOwner(void* self, std::uint32_t* owner, std::uint32_t* shooter) noexcept {
        __try {
            if (!readable(self, P::target + sizeof(std::uint32_t))) return false;
            auto* data = static_cast<const unsigned char*>(self);
            *owner = *reinterpret_cast<const std::uint32_t*>(data + P::owner);
            *shooter = *reinterpret_cast<const std::uint32_t*>(data + P::shooter);
            return eligible(*owner, *shooter);
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    bool __fastcall traceFire(void* self, void*) {
        std::uint32_t owner = 0, shooter = 0;
        const bool trace = fireEvents < 128 && meleeOwner(self, &owner, &shooter) &&
            InterlockedIncrement(&fireEvents) <= 128;
        const bool result = originalFire(self);
        if (trace) log("Character combat: MELEE FIRE owner=0x%08X shooter=0x%08X fired=%d.",
                       owner, shooter, result);
        return result;
    }
    bool damageValue(const float* damage, float* value) noexcept {
        __try {
            if (!readable(damage, sizeof(float))) return false;
            *value = *damage;
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    bool __fastcall traceTeam(void* self, void*, std::uint32_t owner,
        std::uint32_t victim, int splash, int reverse, float* damage) {
        float before = 0, after = 0;
        const bool trace = teamEvents < 128 && allowed && allowed(owner) &&
            InterlockedIncrement(&teamEvents) <= 128;
        const bool beforeValid = trace && damageValue(damage, &before);
        const bool result = originalTeam(self, owner, victim, splash, reverse, damage);
        const bool afterValid = trace && damageValue(damage, &after);
        if (trace) log("Character combat: TEAM CHECK owner=0x%08X victim=0x%08X splash=%d reverse=%d allowed=%d incoming=%.3f outgoing=%.3f damage_readable=%d.",
            owner, victim, splash & 0xFF, reverse & 0xFF, result, before, after, beforeValid && afterValid);
        return result;
    }
    void __cdecl traceImpact(std::uint32_t munition, std::uint32_t kind,
        std::uint32_t victim, std::uint32_t shooter, std::uint32_t owner,
        std::uint32_t fourCC, float damage, float expendable, int splash,
        P::Vector intersection, P::Vector normal, P::Vector origin,
        std::uint32_t collision, const char* message) {
        if (impactEvents < 128 && eligible(owner, shooter) &&
            InterlockedIncrement(&impactEvents) <= 128) {
            // Hex avoids interpreting untrusted bytes as log text. This is contact
            // before the native team/damage/reaction checks, not proof of damage.
            log("Character combat: IMPACT CONTACT owner=0x%08X shooter=0x%08X victim=0x%08X fourCC=0x%08X kind=0x%08X damage=%.3f splash=%d.",
                owner, shooter, victim, fourCC, kind, damage, splash & 0xFF);
        }
        originalImpact(munition, kind, victim, shooter, owner, fourCC, damage,
                       expendable, splash, intersection, normal, origin, collision, message);
    }
}

bool installCharacterCombatTrace(std::uintptr_t base, CharacterCombatOwnerPredicate owner) {
    if (!base || !owner || fireTarget || impactTarget || teamTarget) return false;
    for (const auto& p : P::patterns)
        if (!codeMatches(base + p.rva, p.bytes)) return false;
    for (const auto& c : P::calls)
        if (!callsTo(base, c.site, c.target)) return false;
    allowed = owner;
    fireEvents = impactEvents = teamEvents = 0;
    auto* fire = reinterpret_cast<void*>(base + P::meleeFire);
    auto* impact = reinterpret_cast<void*>(base + P::sendImpact);
    auto* team = reinterpret_cast<void*>(base + P::checkTeam);
    if (MH_CreateHook(fire, reinterpret_cast<void*>(&traceFire),
                      reinterpret_cast<void**>(&originalFire)) != MH_OK) {
        removeCharacterCombatTrace(); return false;
    }
    fireTarget = fire;
    if (MH_CreateHook(impact, reinterpret_cast<void*>(&traceImpact),
                      reinterpret_cast<void**>(&originalImpact)) != MH_OK) {
        removeCharacterCombatTrace(); return false;
    }
    impactTarget = impact;
    if (MH_CreateHook(team, reinterpret_cast<void*>(&traceTeam),
                      reinterpret_cast<void**>(&originalTeam)) != MH_OK) {
        removeCharacterCombatTrace(); return false;
    }
    teamTarget = team;
    if (MH_EnableHook(fire) != MH_OK || MH_EnableHook(impact) != MH_OK || MH_EnableHook(team) != MH_OK) {
        removeCharacterCombatTrace(); return false;
    }
    log("Character combat: passive local-player trace enabled (128 melee fires, 128 impact contacts and 128 native team checks); native results and damage unchanged.");
    return true;
}

void removeCharacterCombatTrace() {
    if (fireTarget) { MH_DisableHook(fireTarget); MH_RemoveHook(fireTarget); }
    if (impactTarget) { MH_DisableHook(impactTarget); MH_RemoveHook(impactTarget); }
    if (teamTarget) { MH_DisableHook(teamTarget); MH_RemoveHook(teamTarget); }
    fireTarget = impactTarget = teamTarget = nullptr;
    originalFire = nullptr;
    originalImpact = nullptr;
    originalTeam = nullptr;
    allowed = nullptr;
}
}
