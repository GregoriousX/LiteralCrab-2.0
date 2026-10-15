// SPDX-License-Identifier: GPL-3.0-only
// Exercise supplemental DI2 particles without loading or running the game.
#include "../src/character_particles.cpp"
#include "mods/zip.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>

using namespace crabe::di2;
namespace {
using D = CharacterParticleDirectory;
void check(bool ok, const char* message) {
    if (!ok) { std::printf("FAIL: %s\n", message); std::exit(1); }
}
template<class T> void put(void* target, std::size_t offset, T value) {
    std::memcpy(static_cast<unsigned char*>(target) + offset, &value, sizeof(value));
}
std::vector<unsigned char> fixture() {
    constexpr unsigned body = 0x1000, curves = 10;
    std::vector<unsigned char> bytes(body + curves * 8 + 2 * (16 + 8 + 8 + 12 + 8) + 24);
    const auto footer = bytes.size() - 24;
    put(bytes.data(), footer, std::uint16_t(0x123));
    put(bytes.data(), footer + 2, std::uint16_t(43));
    put(bytes.data(), footer + 4, body);
    put(bytes.data(), footer + 8, body);
    put(bytes.data(), footer + 12, std::uint16_t(curves));
    std::size_t position = body + curves * 8;
    for (unsigned kind = 0; kind < 5; ++kind) {
        put(bytes.data(), footer + 14 + kind * 2, std::uint16_t(2));
        for (unsigned i = 0; i < 2; ++i) {
            const unsigned offset = (kind * 2 + i) * 0x180;
            put(bytes.data(), position, offset); put(bytes.data(), position + 4, 100u + i);
            if (kind == 0 || kind == 3) {
                put(bytes.data(), position + (kind == 0 ? 10 : 8), std::uint16_t(0));
                bytes[offset + (kind == 0 ? 0x10D : 0x30)] = 2;
            }
            if (kind == 0 || kind == 2 || kind == 3) {
                const unsigned start = kind == 0 ? 0x110 : kind == 3 ? 0x3C : 0;
                const unsigned count = kind == 2 ? 6 : 2;
                for (unsigned ref = 0; ref < count; ++ref)
                    put(bytes.data(), offset + start + ref * 2, std::uint16_t(ref == 0 ? 2 : ref == 1 ? 7 : 0xFFFF));
            }
            position += D::stride[kind];
        }
    }
    for (unsigned i = 0; i < curves; ++i) put(bytes.data(), body + i * 8, 0xAB000000u + i);
    return bytes;
}
unsigned imports{}, loads{}, finds{};
bool cached{}, failImport{};
std::vector<unsigned char> payload;
alignas(CRITICAL_SECTION) std::array<unsigned char, 0x300> database{};
void* thread = database.data();
std::uint16_t curveCount{};
std::array<unsigned char, 0x20> materials{};
int worldHandle{}, supplementHandle{};
std::vector<void*> releases;
bool __cdecl fakeImport(void* data, unsigned size, void* bundle) {
    ++imports;
    auto* section = reinterpret_cast<CRITICAL_SECTION*>(database.data() + P::criticalSection);
    check(section->RecursionCount == 1, "duplicate checks and native import share the native particle lock");
    EnterCriticalSection(section);
    check(section->RecursionCount == 2, "native import can recursively lock the same particle critical section");
    LeaveCriticalSection(section);
    check(bundle == materials.data(), "native material bundle preserved");
    D view;
    check(view.parse(data, size), "native import receives v43 data");
    check(view.curves == 2 && view.count[0] == 1 && view.count[4] == 1,
        "native duplicates removed and retained curves compacted");
    return !failImport;
}
void* __fastcall fakeFind(void* map, void*, unsigned id) {
    ++finds;
    bool mapped = false;
    for (unsigned offset : P::maps) if (map == database.data() + P::database + offset) mapped = true;
    check(mapped, "correct thiscall database map for all five kinds");
    return id == 100 ? &worldHandle : nullptr;
}
void* __cdecl fakeLoad(const char* name, unsigned flags) {
    ++loads;
    check(flags == 0, "native particle loader flags preserved");
    if (!_stricmp(name, "particles/rumpusroom")) {
        if (cached || !particleSupplementImport) return &supplementHandle;
        payload = fixture();
        return importCharacterParticles(payload.data(), static_cast<unsigned>(payload.size()), materials.data()) ? &supplementHandle : nullptr;
    }
    return &worldHandle;
}
void __cdecl fakeUnload(void* library) { releases.push_back(library); }
void seedPattern(unsigned char* image, const P::Pattern& pattern) {
    const char* text = pattern.bytes;
    auto* out = image + pattern.rva;
    while (*text) {
        while (*text == ' ') ++text;
        if (!*text) break;
        if (*text == '?') { *out++ = 0; text += 2; }
        else { char* end{}; *out++ = static_cast<unsigned char>(std::strtoul(text, &end, 16)); text = end; }
    }
}
void actualArchives() {
    const char* executable = std::getenv("DI2_EXE");
    const auto path = std::filesystem::path(executable && executable[0] ? executable : "DisneyInfinity2.exe")
        .parent_path() / "assets" / "particles";
    if (!std::filesystem::exists(path)) { std::puts("SKIP: installed particle archives unavailable"); return; }
    std::set<std::pair<unsigned, unsigned>> native;
    for (const auto* name : {L"universal", L"avg_nycity", L"rumpusroom"}) {
        crabe::mods::zip::Archive archive((path / (std::wstring(name) + L".zip")).wstring());
        std::string member;
        for (auto c : std::wstring(name)) member += static_cast<char>(c);
        member += ".particledata";
        const auto* entry = archive.find(member);
        check(entry != nullptr, "installed particle member exists");
        auto bytes = archive.read(*entry);
        D view;
        check(view.parse(bytes.data(), bytes.size()), "installed DI2 v43 particle format");
        if (std::wstring(name) != L"rumpusroom") {
            for (unsigned kind = 0; kind < 5; ++kind) for (unsigned i = 0; i < view.count[kind]; ++i)
                native.emplace(kind, D::read<unsigned>(view.row(kind, i) + 4));
            continue;
        }
        const auto original = bytes;
        const auto originalCurves = view.curves;
        // DynamicProjectile for Perry's hat names this emitter. The particle
        // subsystem uses case-insensitive BKDR (131), unlike other hash APIs.
        unsigned perrySwoosh = 0;
        for (const auto c : std::string("perryhat_swoosh")) perrySwoosh = perrySwoosh * 131u + static_cast<unsigned char>(c);
        check(perrySwoosh == 0x2D591611 && !native.contains({2, perrySwoosh}),
            "Perry wind emitter is absent from universal and Avengers libraries");
        const auto keep = [&native](unsigned kind, unsigned id, unsigned, const unsigned char*) { return !native.contains({kind, id}); };
        check(prepareCharacterParticleDirectory(bytes.data(), bytes.size(), keep), "real Toy Box supplement validates and compacts");
        check(view.parse(bytes.data(), bytes.size()) && view.curves < originalCurves && view.count[1] > 0,
            "real Toy Box contains missing effects and reuses existing native definitions");
        check(bytes.size() == original.size(), "real particle buffer range retained");
        for (unsigned kind = 0; kind < 5; ++kind) for (unsigned i = 0; i < view.count[kind]; ++i)
            check(!native.contains({kind, D::read<unsigned>(view.row(kind, i) + 4)}), "no native IDs replaced");
        bool perryRetained = false;
        for (unsigned i = 0; i < view.count[2]; ++i)
            if (D::read<unsigned>(view.row(2, i) + 4) == perrySwoosh) perryRetained = true;
        check(perryRetained, "Perry hat wind emitter survives production filtering");
        std::printf("Installed Toy Box supplement: particles=%u effects=%u emitters=%u flares=%u arrays=%u curves=%u/%u\n",
            view.count[0], view.count[1], view.count[2], view.count[3], view.count[4], view.curves, originalCurves);
    }
}
}
int main() {
    const auto keep = [](unsigned, unsigned id, unsigned, const unsigned char*) { return id != 100; };
    auto bytes = fixture();
    D view;
    check(view.parse(bytes.data(), bytes.size()), "synthetic v43 directory");
    auto malformed = bytes;
    put(malformed.data(), 0x180 + 0x110, std::uint16_t(15));
    const auto badBefore = malformed;
    check(!prepareCharacterParticleDirectory(malformed.data(), malformed.size(), keep) && malformed == badBefore,
        "invalid retained curve rejected without mutation");
    check(prepareCharacterParticleDirectory(bytes.data(), bytes.size(), keep), "five-kind directory filtering");
    check(view.parse(bytes.data(), bytes.size()) && view.curves == 2, "two retained envelopes");
    for (unsigned kind = 0; kind < 5; ++kind) check(view.count[kind] == 1 && D::read<unsigned>(view.row(kind, 0) + 4) == 101,
        "right aligned directory counts and IDs");
    check(D::read<unsigned>(bytes.data() + view.envelopes) == 0xAB000002u &&
        D::read<unsigned>(bytes.data() + view.envelopes + 8) == 0xAB000007u, "envelope values preserved");
    for (unsigned kind : {0u, 2u, 3u}) {
        const auto offset = D::read<unsigned>(view.row(kind, 0));
        unsigned start{}, count{};
        check(view.curveRange(kind, offset, start, count), "retained recipe curve bounds");
        check(D::read<std::uint16_t>(bytes.data() + offset + start) == 0 &&
            D::read<std::uint16_t>(bytes.data() + offset + start + 2) == 1, "particle emitter and flare curves remapped");
    }
    for (unsigned length : {0u, 23u, 24u}) check(!view.parse(bytes.data(), length), "short malformed footer refused");
    auto wrongVersion = fixture(); wrongVersion[wrongVersion.size() - 22] = 12;
    check(!view.parse(wrongVersion.data(), wrongVersion.size()), "DI1 v12 data refused");

    particleThread = &thread; particleCurves = &curveCount;
    auto* section = reinterpret_cast<CRITICAL_SECTION*>(database.data() + P::criticalSection);
    InitializeCriticalSection(section);
    particleLoad = &fakeLoad; particleImport = &fakeImport; particleUnload = &fakeUnload;
    particleFind = reinterpret_cast<P::Find>(&fakeFind);
    put(materials.data(), 0x10, 1u);
    particleBase = 0x400000;
    check(loadCharacterParticlesFrom(1, "particles/avg_nycity", 0) == &worldHandle && !particleWorld,
        "arbitrary resource caller does not load supplement");
    loadCharacterParticlesFrom(particleBase + P::worldLoadReturn, "particles/rumpusroom", 0);
    check(!particleWorld, "native Toy Box does not supplement itself");
    // Restore ordinary caller test's fixture counter; genuine zone load below.
    imports = loads = finds = 0;
    loadCharacterParticlesFrom(particleBase + P::worldLoadReturn, "particles/avg_nycity", 0);
    check(particleWorld == &worldHandle && particleSupplement == &supplementHandle && imports == 1 && finds > 0,
        "world load imports only missing Toy Box particle types");
    unloadCharacterParticlesFrom(1, &worldHandle);
    check(releases.size() == 2 && releases[0] == &supplementHandle && releases[1] == &worldHandle,
        "supplement queued through same deferred release as native world");
    cached = true; releases.clear();
    loadCharacterParticlesFrom(particleBase + P::worldLoadReturn, "particles/spd_newyork", 0);
    check(!particleSupplement, "cached native library remains unowned");
    unloadCharacterParticlesFrom(1, &worldHandle);
    check(releases.size() == 1 && releases[0] == &worldHandle, "cached native library is never released");
    cached = false; releases.clear();
    loadCharacterParticlesFrom(particleBase + P::worldLoadReturn, "particles/gog_knowhere", 0);
    unloadCharacterParticlesFrom(particleBase + P::unloadAllReturn, &worldHandle);
    check(releases.size() == 1 && !particleWorld && !particleSupplement, "UnloadAll keeps its native next-node iteration");
    curveCount = 29998; payload = fixture(); const auto before = payload;
    particleSupplementImport = true;
    const auto previousImports = imports;
    check(!importCharacterParticles(payload.data(), static_cast<unsigned>(payload.size()), materials.data()) && payload == before && imports == previousImports,
        "curve limit rejection preserves source and never calls native import");
    particleSupplementImport = false;
    check(section->RecursionCount == 0, "curve budget refusal releases the native particle lock");
    DeleteCriticalSection(section);
    particleBase = 0; particleThread = nullptr; particleCurves = nullptr;

    constexpr std::size_t imageSize = 0x184D000;
    auto* image = static_cast<unsigned char*>(VirtualAlloc(nullptr, imageSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    check(image != nullptr, "synthetic executable allocation"); std::memset(image, 0xCC, imageSize);
    for (const auto& pattern : P::patterns) seedPattern(image, pattern);
    for (const auto& call : P::calls) {
        image[call.site] = 0xE8;
        put(image, call.site + 1, static_cast<std::int32_t>(call.target - call.site - 5));
    }
    const auto base = reinterpret_cast<std::uintptr_t>(image);
    put(image, P::import + 2, reinterpret_cast<void**>(base + P::threadGlobal));
    put(image, 0x29F379, reinterpret_cast<const std::uint16_t*>(base + P::curvesGlobal));
    check(particleProfileSupported(base), "ASLR profile and native caller checks");
    const auto init = MH_Initialize();
    check(init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED, "MinHook initialized");
    const std::vector<unsigned char> original(image, image + imageSize);
    check(installCharacterParticles(base, false), "three native hooks installed");
    removeCharacterParticles();
    check(std::memcmp(image, original.data(), imageSize) == 0, "complete hook removal restores executable");
    image[P::load] ^= 1;
    check(!installCharacterParticles(base, false) && !particleBase, "signature mismatch leaves hooks untouched");
    image[P::load] ^= 1;
    check(MH_CreateHook(image + P::unload, reinterpret_cast<void*>(&fakeUnload), nullptr) == MH_OK, "prepare third hook conflict");
    check(!installCharacterParticles(base, false) && !particleBase && !particleTargets[0] && !particleTargets[1],
        "third hook conflict rolls back first two hooks");
    MH_RemoveHook(image + P::unload);
    check(std::memcmp(image, original.data(), imageSize) == 0, "partial install restores executable");
    MH_Uninitialize(); VirtualFree(image, 0, MEM_RELEASE);
    actualArchives();
    std::puts("PASS: DI2 particle format, curves, native ABI, ownership, deferred release and hook rollback");
}
