// SPDX-License-Identifier: GPL-3.0-only
// Exercise production diagnostic wrappers and measured x86 ABI without DI2.
#include "../src/character_combat_trace.cpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace crabe::di2;
namespace {
    using CP = CharacterCombatTraceProfile;
    unsigned fireCalls = 0, impactCalls = 0;
    unsigned teamCalls = 0;
    void* teamSelf = nullptr;
    std::uint32_t teamOwner = 0, teamVictim = 0;
    int teamSplash = 0, teamReverse = 0;
    float* teamDamage = nullptr;
    std::uint32_t teamDamageBits = 0;
    std::uint32_t teamResultBits = 0xBADBEE01;
    void* fireSelf = nullptr;
    bool inWorld = true;
    bool ownerPredicate(std::uint32_t actor) noexcept {
        return inWorld && actor >= 100 && actor <= 103;
    }
    void check(bool value, const char* why) {
        if (!value) { std::printf("FAIL: %s\n", why); std::exit(1); }
    }
    template<class T> void put(void* p, std::size_t offset, T value) {
        std::memcpy(static_cast<unsigned char*>(p) + offset, &value, sizeof value);
    }
    // Native bool specifies AL, with intentionally nonzero upper EAX.
    __declspec(naked) bool __fastcall fakeFireTrue(void*, void*) {
        __asm { mov fireSelf, ecx }
        __asm { inc fireCalls }
        __asm { mov eax, 0xBADBEE01 }
        __asm { ret }
    }
    __declspec(naked) bool __fastcall fakeFireFalse(void*, void*) {
        __asm { mov fireSelf, ecx }
        __asm { inc fireCalls }
        __asm { mov eax, 0xBADBEE00 }
        __asm { ret }
    }
    __declspec(naked) bool __fastcall fakeTeam(void*, void*, std::uint32_t,
        std::uint32_t, int, int, float*) {
        __asm { mov teamSelf, ecx }
        __asm { inc teamCalls }
        __asm { mov eax, [esp + 4] }
        __asm { mov teamOwner, eax }
        __asm { mov eax, [esp + 8] }
        __asm { mov teamVictim, eax }
        __asm { mov eax, [esp + 12] }
        __asm { mov teamSplash, eax }
        __asm { mov eax, [esp + 16] }
        __asm { mov teamReverse, eax }
        __asm { mov eax, [esp + 20] }
        __asm { mov teamDamage, eax }
        __asm { test eax, eax }
        __asm { jz done }
        __asm { mov edx, teamDamageBits }
        __asm { mov [eax], edx }
        __asm { done: mov eax, teamResultBits }
        __asm { ret 20 }
    }
    struct ImpactArgs {
        std::uint32_t munition, kind, victim, shooter, owner, fourCC;
        float damage, expendable;
        int splash;
        CP::Vector intersection, normal, origin;
        std::uint32_t collision;
        const char* message;
    } seen{};
    static_assert(sizeof(ImpactArgs) == 80, "native caller cleans exactly 80 bytes");
    void __cdecl fakeImpact(std::uint32_t munition, std::uint32_t kind,
        std::uint32_t victim, std::uint32_t shooter, std::uint32_t owner,
        std::uint32_t fourCC, float damage, float expendable, int splash,
        CP::Vector intersection, CP::Vector normal, CP::Vector origin,
        std::uint32_t collision, const char* message) {
        ++impactCalls;
        seen = {munition, kind, victim, shooter, owner, fourCC, damage, expendable,
                splash, intersection, normal, origin, collision, message};
    }
    void impact(const ImpactArgs& a) {
        std::uintptr_t before = 0, after = 0;
        __asm { mov before, esp }
        // Call through the public measured type, not directly through the wrapper.
        CP::ImpactFn wrapper = &traceImpact;
        wrapper(a.munition, a.kind, a.victim, a.shooter, a.owner, a.fourCC,
                a.damage, a.expendable, a.splash, a.intersection, a.normal,
                a.origin, a.collision, a.message);
        __asm { mov after, esp }
        check(before == after, "cdecl impact call restores the 80-byte stack frame");
        check(std::memcmp(&a, &seen, sizeof a) == 0, "all impact bytes reach native callee unchanged");
    }
    void seed(unsigned char* image, const CP::Pattern& pattern) {
        const char* p = pattern.bytes;
        auto* out = image + pattern.rva;
        while (*p) {
            while (*p == ' ') ++p;
            if (!*p) break;
            if (p[0] == '?' && p[1] == '?') { *out++ = 0; p += 2; }
            else { char* end = nullptr; *out++ = static_cast<unsigned char>(std::strtoul(p, &end, 16)); p = end; }
        }
    }
}

int main() {
    allowed = &ownerPredicate;
    originalFire = reinterpret_cast<CP::FireFn>(&fakeFireTrue);
    originalImpact = &fakeImpact;
    originalTeam = reinterpret_cast<CP::TeamFn>(&fakeTeam);
    std::array<unsigned char, CP::target + 4> melee{};
    for (unsigned i = 0; i < 4; ++i) {
        put(melee.data(), CP::owner, 100u + i);
        put(melee.data(), CP::shooter, 201u);
        const auto previous = fireCalls;
        check(traceFire(melee.data(), nullptr), "native true AL result preserved");
        check(fireCalls == previous + 1 && fireSelf == melee.data(), "one native fire with original receiver");
    }
    originalFire = reinterpret_cast<CP::FireFn>(&fakeFireFalse);
    check(!traceFire(melee.data(), nullptr), "native false AL result preserved despite upper EAX");
    check(fireEvents == 5, "four local owners and native failure are observed");
    put(melee.data(), CP::owner, 999u);
    put(melee.data(), CP::shooter, 999u);
    const auto beforeNpc = fireCalls;
    check(!traceFire(melee.data(), nullptr) && fireCalls == beforeNpc + 1 && fireEvents == 5,
          "NPC fire remains native and does not spend diagnostic budget");
    put(melee.data(), CP::owner, 100u);
    inWorld = false;
    check(!traceFire(melee.data(), nullptr) && fireEvents == 5, "unsupported world has no trace");
    inWorld = true;
    int receiver = 42;
    float damage = 12.5f;
    std::uintptr_t teamBefore = 0, teamAfter = 0;
    __asm { mov teamBefore, esp }
    check(traceTeam(&receiver, nullptr, 100, 999, 0x12340000, 0x34560000, &damage),
          "team true AL result preserved despite upper EAX");
    __asm { mov teamAfter, esp }
    check(teamBefore == teamAfter, "team thiscall ret14 preserves stack balance");
    check(teamSelf == &receiver && teamOwner == 100 && teamVictim == 999 &&
          teamSplash == 0x12340000 && teamReverse == 0x34560000 && teamDamage == &damage,
          "team receiver and all five argument slots are forwarded unchanged");
    check(damage == 0.0f && teamCalls == 1 && teamEvents == 1,
          "native same-team zero-damage mutation is preserved");
    teamResultBits = 0xBADBEE00;
    teamDamageBits = 0x40E80000; // native test mutation 7.25f
    check(!traceTeam(&receiver, nullptr, 100, 999, 1, 0, &damage) && damage == 7.25f,
          "native rejection and nonzero native damage mutation remain authoritative");
    const auto previousTeamEvents = teamEvents;
    check(!traceTeam(&receiver, nullptr, 999, 100, 0, 0, &damage) && teamEvents == previousTeamEvents,
          "NPC-owned team checks do not consume player diagnostic budget");
    inWorld = false;
    traceTeam(&receiver, nullptr, 100, 999, 0, 0, &damage);
    check(teamEvents == previousTeamEvents, "unsupported-world team checks remain unobserved");
    inWorld = true;
    traceTeam(&receiver, nullptr, 100, 999, 0, 0, nullptr);
    check(teamDamage == nullptr, "unreadable damage pointer is forwarded unchanged");
    // Invalid metadata never prevents the original call.
    check(!traceFire(nullptr, nullptr) && fireSelf == nullptr, "unreadable metadata still forwards native receiver");

    ImpactArgs args{0x10203040u, 0x65656C6Du, 999u, 200u, 100u,
                    0x74687270u, 1.25f, -2.5f, 0x12340001,
                    {3.5f, -4.25f, 5.0f}, {6.5f, 7.25f, -8.0f},
                    {-9.75f, 10.25f, 11.5f}, 0xAABBCCDDu, "BoxMadeContact"};
    impact(args);
    check(impactCalls == 1 && impactEvents == 1, "local player's impact contact observed");
    args.owner = 999; args.shooter = 101;
    impact(args);
    check(impactEvents == 2, "assigned shooter may own helper projectile");
    args.shooter = 999;
    impact(args);
    check(impactEvents == 2 && impactCalls == 3, "NPC impact is forwarded without tracing");
    args.owner = 100;
    inWorld = false;
    impact(args);
    check(impactEvents == 2, "unsupported world impact remains unobserved");
    inWorld = true;
    fireEvents = impactEvents = teamEvents = 127;
    const auto previousFire = fireCalls, previousImpact = impactCalls;
    const auto previousTeam = teamCalls;
    for (unsigned i = 0; i < 3; ++i) {
        traceFire(melee.data(), nullptr); impact(args);
        traceTeam(&receiver, nullptr, 100, 999, 0, 0, &damage);
    }
    check(fireEvents == 128 && impactEvents == 128 && teamEvents == 128,
          "all three diagnostic counters stop at independent bounded budgets");
    check(fireCalls == previousFire + 3 && impactCalls == previousImpact + 3,
          "native calls continue after diagnostic budgets end");
    check(teamCalls == previousTeam + 3, "native team checks continue beyond diagnostic budget");
    removeCharacterCombatTrace();

    constexpr std::size_t imageSize = 0x184D000;
    auto* image = static_cast<unsigned char*>(VirtualAlloc(nullptr, imageSize,
        MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    check(image != nullptr, "synthetic executable allocation");
    std::memset(image, 0xCC, imageSize);
    for (const auto& p : CP::patterns) seed(image, p);
    for (const auto& c : CP::calls) {
        image[c.site] = 0xE8;
        put(image, c.site + 1, static_cast<std::int32_t>(c.target - c.site - 5));
    }
    const std::vector<unsigned char> original(image, image + imageSize);
    const auto base = reinterpret_cast<std::uintptr_t>(image);
    const auto initialized = MH_Initialize();
    check(initialized == MH_OK || initialized == MH_ERROR_ALREADY_INITIALIZED, "MinHook initialization");
    check(installCharacterCombatTrace(base, &ownerPredicate), "verified passive hooks install");
    removeCharacterCombatTrace();
    check(std::memcmp(image, original.data(), imageSize) == 0, "removal restores all native bytes");
    image[CP::meleeFire] ^= 1;
    check(!installCharacterCombatTrace(base, &ownerPredicate), "invalid native signature refuses hooks");
    image[CP::meleeFire] ^= 1;
    image[CP::calls[2].site + 1] ^= 1;
    check(!installCharacterCombatTrace(base, &ownerPredicate), "wrong native impact call refuses hooks");
    image[CP::calls[2].site + 1] ^= 1;
    check(MH_CreateHook(image + CP::sendImpact, reinterpret_cast<void*>(&fakeImpact), nullptr) == MH_OK,
          "prepare second hook conflict");
    check(!installCharacterCombatTrace(base, &ownerPredicate), "second hook failure rolls first hook back");
    check(!fireTarget && !impactTarget && !teamTarget && !originalFire && !originalImpact && !originalTeam && !allowed,
          "partial installation retains no hooks or predicates");
    MH_RemoveHook(image + CP::sendImpact);
    check(std::memcmp(image, original.data(), imageSize) == 0, "partial install restores all native bytes");
    image[CP::checkTeam] ^= 1;
    check(!installCharacterCombatTrace(base, &ownerPredicate), "invalid team signature refuses all hooks");
    image[CP::checkTeam] ^= 1;
    image[CP::calls[4].site + 1] ^= 1;
    check(!installCharacterCombatTrace(base, &ownerPredicate), "wrong native team call refuses all hooks");
    image[CP::calls[4].site + 1] ^= 1;
    check(MH_CreateHook(image + CP::checkTeam, reinterpret_cast<void*>(&fakeTeam), nullptr) == MH_OK,
          "prepare third hook conflict");
    check(!installCharacterCombatTrace(base, &ownerPredicate), "third hook failure rolls first two hooks back");
    check(!fireTarget && !impactTarget && !teamTarget && !originalFire && !originalImpact && !originalTeam && !allowed,
          "third-hook rollback retains no hooks or native pointers");
    MH_RemoveHook(image + CP::checkTeam);
    check(std::memcmp(image, original.data(), imageSize) == 0, "third-hook rollback restores all native bytes");
    MH_Uninitialize();
    VirtualFree(image, 0, MEM_RELEASE);
    std::puts("PASS: DI2 passive combat trace AL ABI, full 80-byte forwarding, team ret14 and native mutation, player scope, bounds and three-hook rollback");
    // MSVC's inline-assembly main does not synthesize the usual implicit zero.
    // Keep success explicit; every ABI assertion above still fails immediately.
    return 0;
}
