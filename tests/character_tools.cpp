// SPDX-License-Identifier: GPL-3.0-only
// Exercise DI2 production tool gates and x86 calling conventions without running DI2.
#include "../src/character_tools.cpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace crabe::di2;
namespace {
    using P = CharacterToolProfile;
    unsigned nativeQueries{}, worldQueries{}, refreshes{};
    bool supportedWorld = true, nativeUnlock = true, reenter = false;
    void* testManager = nullptr;
    const char* testName = "ITEM_PIXARBALL";
    bool ownerPredicate(std::uint32_t actor) noexcept {
        return supportedWorld && actor >= 100 && actor < 104;
    }
    void check(bool ok, const char* message) {
        if (!ok) { std::printf("FAIL: %s\n", message); std::exit(1); }
    }
    template<class T> void put(void* data, std::size_t offset, T value) {
        std::memcpy(static_cast<unsigned char*>(data) + offset, &value, sizeof(value));
    }
    bool __fastcall fakeUnlocked(void*, void*, const char*) {
        ++nativeQueries;
        return false;
    }
    bool __fastcall fakeUnlockedAfterRefresh(void* manager, void*, const char*) {
        ++nativeQueries;
        auto* const* entries = *reinterpret_cast<void* const* const*>(
            static_cast<const unsigned char*>(manager) + P::entries);
        return (static_cast<const unsigned char*>(entries[0])[P::flags] & 4) != 0;
    }
    int __fastcall fakeWorld(void* entry, void*, const void*) {
        ++worldQueries;
        return *reinterpret_cast<const int*>(static_cast<const unsigned char*>(entry) + P::cachedWorld);
    }
    void __fastcall fakeRefresh(void* entry, void*, bool ignoreLock) {
        ++refreshes;
        check(!ignoreLock, "refresh preserves native locks");
        if (reenter) check(!allowCharacterToolUnlocked(testManager, nullptr, testName), "recursive query stays native");
        if (!nativeUnlock) return;
        auto* bytes = static_cast<unsigned char*>(entry);
        bytes[P::flags] |= 4; // native progression/unlock succeeds before zone validation
        const auto* prefixes = *reinterpret_cast<const void* const*>(bytes + P::prefixes);
        if (!allowCharacterToolWorld(entry, nullptr, prefixes)) bytes[P::flags] &= ~4;
    }
    void seedPattern(unsigned char* image, const P::Pattern& pattern) {
        const char* text = pattern.bytes;
        auto* out = image + pattern.rva;
        while (*text) {
            while (*text == ' ') ++text;
            if (!*text) break;
            if (text[0] == '?' && text[1] == '?') { *out++ = 0; text += 2; }
            else { char* end{}; *out++ = static_cast<unsigned char>(std::strtoul(text, &end, 16)); text = end; }
        }
    }
}
int main() {
    std::array<unsigned char, 0x20> manager{};
    std::array<unsigned char, 0x80> tool{};
    std::array<void*, 1> entries{tool.data()};
    int prefixList{};
    put(manager.data(), P::entries, entries.data());
    put(manager.data(), P::count, 1u);
    put(tool.data(), P::name, testName);
    put(tool.data(), P::prefixes, &prefixList);
    put(tool.data(), P::cachedWorld, 0);
    testManager = manager.data();
    toolOwnerAllowed = &ownerPredicate;
    originalToolUnlocked = reinterpret_cast<P::UnlockedFn>(&fakeUnlockedAfterRefresh);
    originalToolWorld = reinterpret_cast<P::WorldFn>(&fakeWorld);
    refreshTool = reinterpret_cast<P::RefreshFn>(&fakeRefresh);
    for (unsigned player = 0; player < 4; ++player) {
        put(tool.data(), P::owner, 100u + player);
        tool[P::flags] = 0;
        const auto previousRefreshes = refreshes;
        const auto previousQueries = nativeQueries;
        check(allowCharacterToolUnlocked(manager.data(), nullptr, testName), "zone-blocked player tool refreshes");
        check(refreshes == previousRefreshes + 1 && nativeQueries == previousQueries + 2,
              "one native refresh followed by a native availability retry");
        check(*reinterpret_cast<const int*>(tool.data() + P::cachedWorld) == 0,
              "native cached zone result is preserved");
        check(tool[P::flags] == 4, "native unlock succeeds without award writes");
    }
    auto rejected = [&](const char* name, const char* message) {
        const auto before = refreshes;
        check(!allowCharacterToolUnlocked(manager.data(), nullptr, name) && refreshes == before, message);
    };
    tool[P::flags] = 1;
    rejected(testName, "suppressed tool remains unavailable");
    tool[P::flags] = 0;
    supportedWorld = false;
    rejected(testName, "Toy Box/frontend or unsupported world stays native");
    supportedWorld = true;
    put(tool.data(), P::owner, 999u);
    rejected(testName, "NPC owner stays native");
    put(tool.data(), P::owner, 100u);
    rejected("OTHER_TOOL", "other inventory entry stays native");
    put(tool.data(), P::cachedWorld, -1);
    rejected(testName, "unchecked zone state stays native");
    put(tool.data(), P::cachedWorld, 0);
    put(tool.data(), P::prefixes, static_cast<void*>(nullptr));
    rejected(testName, "tool without zone filter stays native");
    put(tool.data(), P::prefixes, &prefixList);
    put(manager.data(), P::count, 513u);
    rejected(testName, "malformed inventory count is bounded");
    put(manager.data(), P::count, 1u);
    nativeUnlock = false;
    check(!allowCharacterToolUnlocked(manager.data(), nullptr, testName), "native progression lock stays authoritative");
    check(tool[P::flags] == 0, "locked tool is not awarded or unlocked");
    nativeUnlock = true;
    reenter = true;
    check(allowCharacterToolUnlocked(manager.data(), nullptr, "item_pixarball"), "native refresh recursion guard");
    check(!refreshingTool, "refresh guard resets");
    reenter = false;
    tool[P::flags] = 5;
    check(allowCharacterToolWorld(tool.data(), nullptr, &prefixList) == 0, "unlocked but suppressed remains unavailable");
    tool[P::flags] = 0;
    check(allowCharacterToolWorld(tool.data(), nullptr, &prefixList) == 0, "world filter does not unlock locked tools");
    tool[P::flags] = 4;
    check(allowCharacterToolWorld(tool.data(), nullptr, &prefixList) == 1, "world-only rejection is overridden");
    put(tool.data(), P::cachedWorld, 7);
    check(allowCharacterToolWorld(tool.data(), nullptr, &prefixList) == 7, "positive native result is unchanged");
    put(tool.data(), P::cachedWorld, 0);
    originalToolUnlocked = reinterpret_cast<P::UnlockedFn>(&fakeUnlocked);
    check(!allowCharacterToolUnlocked(nullptr, nullptr, nullptr), "missing inventory falls through safely");
    removeCharacterTools();

    // Fail-closed measured profile, real MinHook trampolines and complete rollback.
    constexpr std::size_t imageSize = 0x184D000;
    auto* image = static_cast<unsigned char*>(VirtualAlloc(nullptr, imageSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    check(image != nullptr, "synthetic executable allocation");
    std::memset(image, 0xCC, imageSize);
    for (const auto& pattern : P::patterns) seedPattern(image, pattern);
    for (const auto& call : P::calls) {
        image[call.site] = 0xE8;
        const auto rel = static_cast<std::int32_t>(call.target - call.site - 5);
        put(image, call.site + 1, rel);
    }
    const auto base = reinterpret_cast<std::uintptr_t>(image);
    check(supportedCharacterTools(base), "synthetic measured profile agrees");
    const auto init = MH_Initialize();
    check(init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED, "MinHook initialized");
    const std::vector<unsigned char> original(image, image + imageSize);
    check(installCharacterTools(base, &ownerPredicate, false), "both verified hooks install");
    removeCharacterTools();
    check(std::memcmp(image, original.data(), imageSize) == 0, "removal restores all executable bytes");
    image[P::unlocked] ^= 1;
    check(!installCharacterTools(base, &ownerPredicate, false), "bad signature refuses installation");
    check(!toolUnlockedTarget && !toolWorldTarget, "failed install leaves no hooks");
    image[P::unlocked] ^= 1;
    image[P::calls[1].site + 1] ^= 1;
    check(!installCharacterTools(base, &ownerPredicate, false), "wrong native caller refuses installation");
    image[P::calls[1].site + 1] ^= 1;
    check(MH_CreateHook(image + P::unlocked, reinterpret_cast<void*>(&fakeUnlocked), nullptr) == MH_OK,
          "prepare second-hook conflict");
    check(!installCharacterTools(base, &ownerPredicate, false), "second-hook failure rolls back first hook");
    check(!toolUnlockedTarget && !toolWorldTarget, "partial install has no retained targets");
    MH_RemoveHook(image + P::unlocked);
    check(std::memcmp(image, original.data(), imageSize) == 0, "partial install restores executable bytes");
    MH_Uninitialize();
    VirtualFree(image, 0, MEM_RELEASE);
    std::puts("PASS: DI2 native tool availability ABI, four player slots, locks, recursion and hook rollback");
}
