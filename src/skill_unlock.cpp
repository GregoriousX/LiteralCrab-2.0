// SPDX-License-Identifier: GPL-3.0-only
#include "skill_unlock.hpp"
#include "common.hpp"
#include "skill_unlock_profile.hpp"
#include "minhook/MinHook.h"
#include <cstring>

namespace crabe::di2 {
namespace {
using P = SkillUnlockProfile;
// Native layouts, as far as they are used.
struct Upgrade { char opaque[0x44]; float requiredLevel; };
struct Cell { Upgrade* upgrade; int bit; };
struct Row { void* opaque; Cell** cells; unsigned count; };
struct Grid { char opaque[0x108]; Row** rows; unsigned count; };
struct Progression { unsigned avatar; unsigned opaque; Grid* grid; int level; unsigned char bits[8]; };
static_assert(sizeof(void*) != 4 || (offsetof(Progression, bits) == 0x10 && offsetof(Grid, count) == 0x10C));

using UpdateFn = void(__cdecl*)(Progression*, float);
using UnlockAllFn = void(__thiscall*)(Progression*);
using SetBitFn = void(__thiscall*)(Progression*, unsigned, bool);
using PlayerOfFn = int(__thiscall*)(void*, unsigned);
using PlaySoundFn = void*(__cdecl*)(void*, const char*);
UpdateFn originalUpdate{};
UnlockAllFn unlockAll{};
SetBitFn setBit{};
PlayerOfFn playerOf{};
PlaySoundFn playSound{};
void** players{};
unsigned key{};
bool held[4]{};

bool keyDown() {
    if (!(GetAsyncKeyState(static_cast<int>(key)) & 0x8000)) return false;
    DWORD process{};
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

void unlockSkills(Progression* data) {
    unsigned char before[8];
    std::memcpy(before, data->bits, sizeof before);
    unlockAll(data);
    // The native effect also marks the skill resets as used. Give back the ones that were not.
    for (unsigned y = 0; y < data->grid->count; ++y) {
        const auto* row = data->grid->rows[y];
        for (unsigned x = 0; row && x < row->count; ++x) {
            const auto* cell = row->cells[x];
            if (!cell || !cell->upgrade || cell->bit < 0 || cell->bit >= 64 || !(cell->upgrade->requiredLevel > 0)) continue;
            const auto bit = static_cast<unsigned>(cell->bit);
            if (!(before[bit / 8] >> (bit % 8) & 1)) setBit(data, bit, false);
        }
    }
}

// The game thread, once per frame and avatar.
void __cdecl update(Progression* data, float seconds) {
    originalUpdate(data, seconds);
    if (!data || !data->grid || !players || !*players) return;
    const int player = playerOf(*players, data->avatar);
    if (player < 0 || player >= static_cast<int>(std::size(held))) return;
    const bool down = keyDown(), pressed = down && !held[player];
    held[player] = down;
    if (!pressed) return;
    unlockSkills(data);
    void* sound[4]{};
    playSound(sound, "cash_register");
    log("Skill unlock: every skill of player %d's character is unlocked; level %d.", player + 1, data->level);
}

bool supported(std::uintptr_t base) {
    return codeMatches(base + P::update, P::updatePattern) && codeMatches(base + P::unlockAll, P::unlockAllPattern) &&
        codeMatches(base + P::setBit, P::setBitPattern) && codeMatches(base + P::playerOf, P::playerOfPattern) &&
        codeMatches(base + P::resetCheck, P::resetCheckPattern) && codeMatches(base + P::playSound, P::playSoundPattern) &&
        callsTo(base, P::unlockAllCaller, P::unlockAll) && callsTo(base, P::setBitCaller, P::setBit) &&
        callsTo(base, P::playerOfCaller, P::playerOf) && callsTo(base, P::playSoundCaller, P::playSound) &&
        codeMatches(base + P::playersInsn, "8B 0D");
}
}

unsigned skillUnlockKey(std::wstring_view name) noexcept {
    const auto upper = [](wchar_t ch) { return ch >= L'a' && ch <= L'z' ? static_cast<wchar_t>(ch - 32) : ch; };
    if (name.size() == 1) {
        const auto ch = upper(name[0]);
        return (ch >= L'A' && ch <= L'Z') || (ch >= L'1' && ch <= L'9') ? static_cast<unsigned>(ch) : 0;
    }
    if (name.size() < 2 || name.size() > 3 || upper(name[0]) != L'F' || name[1] == L'0') return 0;
    unsigned number{};
    for (const auto ch : name.substr(1)) {
        if (ch < L'0' || ch > L'9') return 0;
        number = number * 10 + (ch - L'0');
    }
    return number <= 12 ? VK_F1 + number - 1 : 0;
}

void installSkillUnlock(HMODULE host, std::wstring_view name) {
    if (name.empty() || name == L"0" || (name.size() == 3 && !_wcsnicmp(name.data(), L"off", 3)) || originalUpdate) return;
    key = skillUnlockKey(name);
    if (!key) { log("Skill unlock: UnlockSkillsKey must be off, F1 to F12, a letter or a digit from 1 to 9. Option ignored."); return; }
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!supported(base)) { log("Skill unlock unavailable: this build of the game differs."); return; }
    unlockAll = reinterpret_cast<UnlockAllFn>(base + P::unlockAll);
    setBit = reinterpret_cast<SetBitFn>(base + P::setBit);
    playerOf = reinterpret_cast<PlayerOfFn>(base + P::playerOf);
    playSound = reinterpret_cast<PlaySoundFn>(base + P::playSound);
    players = reinterpret_cast<void**>(base + P::players);
    auto* target = reinterpret_cast<void*>(base + P::update);
    void* trampoline{};
    if (MH_CreateHook(target, reinterpret_cast<void*>(&update), &trampoline) != MH_OK) { log("Skill unlock unavailable: the hook was refused."); return; }
    originalUpdate = reinterpret_cast<UpdateFn>(trampoline);
    if (MH_EnableHook(target) != MH_OK) {
        MH_RemoveHook(target);
        originalUpdate = nullptr;
        log("Skill unlock unavailable: the hook was refused.");
        return;
    }
    log("Skill unlock: press %s%u in the game to unlock every skill of the current character.", key >= VK_F1 && key <= VK_F12 ? "F" : "key code ",
        key >= VK_F1 && key <= VK_F12 ? key - VK_F1 + 1 : key);
}
}
