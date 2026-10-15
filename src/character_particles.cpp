// SPDX-License-Identifier: GPL-3.0-only
#include "character_particles.hpp"
#include "character_particle_profile.hpp"
#include "common.hpp"
#include "minhook/MinHook.h"
#include <intrin.h>
#include <vector>

namespace crabe::di2 {
namespace {
using P = CharacterParticleProfile;
P::Load particleLoad{};
P::Import particleImport{};
P::Unload particleUnload{};
P::Find particleFind{};
std::uintptr_t particleBase{};
void** particleThread{};
const std::uint16_t* particleCurves{};
void* particleWorld{};
void* particleSupplement{};
bool particleAttempted{}, particleImported{}, particleDiagnostics{};
thread_local bool particleSupplementImport{};
unsigned particleEvents{};
void* particleTargets[3]{};

struct ParticleDatabaseLock {
    CRITICAL_SECTION* section;
    explicit ParticleDatabaseLock(unsigned char* database) noexcept :
        section(reinterpret_cast<CRITICAL_SECTION*>(database - P::database + P::criticalSection)) {
        EnterCriticalSection(section);
    }
    ~ParticleDatabaseLock() { LeaveCriticalSection(section); }
    ParticleDatabaseLock(const ParticleDatabaseLock&) = delete;
    ParticleDatabaseLock& operator=(const ParticleDatabaseLock&) = delete;
};

void* particleDatabase() noexcept {
    return particleThread && *particleThread ? static_cast<unsigned char*>(*particleThread) + P::database : nullptr;
}
bool particleProfileSupported(std::uintptr_t base) noexcept {
    for (const auto& pattern : P::patterns) if (!codeMatches(base + pattern.rva, pattern.bytes)) return false;
    for (const auto& call : P::calls) if (!callsTo(base, call.site, call.target)) return false;
    // These are relocated absolute operands, not preferred-base addresses.
    return *reinterpret_cast<void***>(base + P::import + 2) == reinterpret_cast<void**>(base + P::threadGlobal) &&
        *reinterpret_cast<const std::uint16_t**>(base + 0x29F379) ==
            reinterpret_cast<const std::uint16_t*>(base + P::curvesGlobal);
}
bool __cdecl importCharacterParticles(void* data, unsigned size, void* materials) {
    if (!particleSupplementImport) return particleImport(data, size, materials);
    CharacterParticleDirectory view;
    auto* database = static_cast<unsigned char*>(particleDatabase());
    if (!database || !materials || !particleCurves || !view.parse(data, size)) {
        log("Character particles: supplemental import refused (format or unavailable manager).");
        return false;
    }
    // Native Import locks this same recursive Windows critical section. Hold it
    // across duplicate lookup and native registration so another loader cannot
    // insert a native definition between those two steps.
    ParticleDatabaseLock lock(database);
    try {
        // Keep the engine-owned source intact on validation/budget refusal.
        std::vector<unsigned char> work(static_cast<unsigned char*>(data), static_cast<unsigned char*>(data) + size);
        const auto materialCount = *reinterpret_cast<const unsigned*>(static_cast<unsigned char*>(materials) + 0x10);
        const auto keep = [database, materialCount](unsigned kind, unsigned id, unsigned, const unsigned char* row) {
            if (kind == 0 || kind == 3) {
                const auto index = CharacterParticleDirectory::read<std::uint16_t>(row + (kind == 0 ? 10 : 8));
                if (index == 0xFFFF || index >= materialCount) return false;
            }
            return particleFind(database + P::maps[kind], id) == nullptr;
        };
        if (!prepareCharacterParticleDirectory(work.data(), work.size(), keep) || !view.parse(work.data(), work.size())) {
            log("Character particles: supplemental import refused (directory or curve references).");
            return false;
        }
        if (unsigned(*particleCurves) + view.curves >= P::curveLimit) {
            log("Character particles: supplemental import refused (curve budget: current=%u added=%u).",
                unsigned(*particleCurves), unsigned(view.curves));
            return false;
        }
        std::memcpy(data, work.data(), size);
        const bool result = particleImport(data, size, materials);
        particleImported = result;
        if (particleEvents++ < 24) log("Character particles: supplemental imported=%d particles=%u effects=%u emitters=%u flares=%u arrays=%u curves=%u.",
            result, view.count[0], view.count[1], view.count[2], view.count[3], view.count[4], view.curves);
        return result;
    } catch (...) {
        log("Character particles: supplemental import refused (allocation).");
        return false;
    }
}
bool particleWorldFile(const char* name) noexcept {
    if (!name) return false;
    for (const auto* world : {"avg_nycity", "avg_wharfcombat", "avg_defendstarktower", "avg_aimfactory",
        "gog_knowhere", "spd_newyork", "spd_sewer_a", "spd_sewer_b", "spd_sewer_c", "spd_lab_intro", "spd_lab_a", "spd_lab_c"}) {
        if (!_strnicmp(name, "particles/", 10) && !_stricmp(name + 10, world)) return true;
    }
    return false;
}
void preloadCharacterParticles() {
    if (particleAttempted || particleSupplement || !particleDatabase()) return;
    particleAttempted = true;
    particleImported = false;
    particleSupplementImport = true;
    void* library = particleLoad("particles/rumpusroom", 0);
    particleSupplementImport = false;
    // Native cached libraries have no new reference. Only queue a library whose
    // fresh filtered import was observed during this load.
    if (library && particleImported) particleSupplement = library;
    if (particleEvents++ < 24) log("Character particles: Toy Box preload available=%d owned=%d.",
        library != nullptr, particleSupplement != nullptr);
}
void* loadCharacterParticlesFrom(std::uintptr_t caller, const char* name, unsigned flags) {
    void* result = particleLoad(name, flags);
    if (caller == particleBase + P::worldLoadReturn && result && !flags && !particleWorld && particleWorldFile(name)) {
        particleWorld = result; particleAttempted = false;
        if (particleDiagnostics && particleEvents++ < 24) log("Character particles: native playset library tracked: %s.", name);
        // The level's own synchronous load path is safe; never perform disk
        // loading from an emitter initialization or rendering callback.
        preloadCharacterParticles();
    }
    return result;
}
void* __cdecl loadCharacterParticles(const char* name, unsigned flags) {
    return loadCharacterParticlesFrom(reinterpret_cast<std::uintptr_t>(_ReturnAddress()), name, flags);
}
void unloadCharacterParticlesFrom(std::uintptr_t caller, void* library) {
    if (library == particleSupplement) particleSupplement = nullptr;
    else if (library == particleWorld) {
        particleWorld = nullptr; particleAttempted = true;
        void* owned = particleSupplement; particleSupplement = nullptr;
        // UnloadAll already owns the iteration and queues every nonpermanent
        // library. Removing its saved next node here would alter that iteration.
        if (owned && caller != particleBase + P::unloadAllReturn) particleUnload(owned);
    }
    particleUnload(library);
}
void __cdecl unloadCharacterParticles(void* library) {
    unloadCharacterParticlesFrom(reinterpret_cast<std::uintptr_t>(_ReturnAddress()), library);
}
bool addParticleHook(unsigned index, unsigned rva, void* callback, void** original) {
    auto* target = reinterpret_cast<void*>(particleBase + rva);
    if (MH_CreateHook(target, callback, original) != MH_OK) return false;
    if (MH_EnableHook(target) != MH_OK) { MH_RemoveHook(target); return false; }
    particleTargets[index] = target;
    return true;
}
}
bool installCharacterParticles(std::uintptr_t base, bool diagnostics) {
    if (particleBase || !particleProfileSupported(base)) return false;
    particleBase = base; particleDiagnostics = diagnostics;
    particleThread = reinterpret_cast<void**>(base + P::threadGlobal);
    particleCurves = reinterpret_cast<const std::uint16_t*>(base + P::curvesGlobal);
    particleFind = reinterpret_cast<P::Find>(base + P::find);
    if (!addParticleHook(0, P::load, reinterpret_cast<void*>(&loadCharacterParticles), reinterpret_cast<void**>(&particleLoad)) ||
        !addParticleHook(1, P::import, reinterpret_cast<void*>(&importCharacterParticles), reinterpret_cast<void**>(&particleImport)) ||
        !addParticleHook(2, P::unload, reinterpret_cast<void*>(&unloadCharacterParticles), reinterpret_cast<void**>(&particleUnload))) {
        removeCharacterParticles();
        return false;
    }
    particleWorld = particleSupplement = nullptr;
    particleAttempted = particleImported = particleSupplementImport = false;
    particleEvents = 0;
    log("Character particles: verified DI2 Toy Box supplement enabled; native definitions retained.");
    return true;
}
void removeCharacterParticles() noexcept {
    if (!particleBase) return;
    if (particleSupplement && particleUnload) particleUnload(particleSupplement);
    particleWorld = particleSupplement = nullptr;
    for (int index = 2; index >= 0; --index) if (particleTargets[index]) {
        MH_DisableHook(particleTargets[index]); MH_RemoveHook(particleTargets[index]); particleTargets[index] = nullptr;
    }
    particleLoad = nullptr; particleImport = nullptr; particleUnload = nullptr; particleFind = nullptr;
    particleThread = nullptr; particleCurves = nullptr;
    particleBase = 0;
}
}
