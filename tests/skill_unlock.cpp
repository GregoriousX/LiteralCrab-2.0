// SPDX-License-Identifier: GPL-3.0-only
// The unlock key against stand-ins for the game's progression functions.
#include <windows.h>
static bool pressedF5;
static SHORT fakeKey(int key) { return pressedF5 && key == VK_F5 ? SHORT(0x8000) : 0; }
static DWORD fakeFocus(HWND, DWORD* pid) { *pid = GetCurrentProcessId(); return 1; }
#define GetAsyncKeyState fakeKey
#define GetWindowThreadProcessId fakeFocus
#include "../src/skill_unlock.cpp"
#undef GetWindowThreadProcessId
#undef GetAsyncKeyState
#include <cstdio>

using namespace crabe::di2;
static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static int updates = 0, sounds = 0, unlocks = 0;
static void __cdecl fakeUpdate(Progression*, float) { ++updates; }
static void __fastcall fakeSetBit(Progression* data, void*, unsigned bit, bool on) {
    if (on) data->bits[bit / 8] |= 1 << (bit % 8); else data->bits[bit / 8] &= ~(1 << (bit % 8));
}
static void __fastcall fakeUnlock(Progression* data, void*) {
    ++unlocks;
    data->level = 20;
    for (unsigned y = 0; y < data->grid->count; ++y) if (const auto* row = data->grid->rows[y])
        for (unsigned x = 0; x < row->count; ++x) if (const auto* cell = row->cells[x]; cell && cell->upgrade && cell->bit != -1) fakeSetBit(data, nullptr, cell->bit, true);
}
static int __fastcall fakePlayer(void*, void*, unsigned avatar) { return avatar == 7 ? 0 : avatar == 8 ? 1 : -1; }
static void* __cdecl fakeSound(void* out, const char*) { ++sounds; return out; }

int main() {
    CHECK(skillUnlockKey(L"F5") == VK_F5 && skillUnlockKey(L"f12") == VK_F12 && skillUnlockKey(L"k") == 'K' && skillUnlockKey(L"7") == '7');
    for (const auto* bad : {L"", L"0", L"F0", L"F13", L"F05", L"F", L"F1x", L"Ctrl", L"-"}) CHECK(skillUnlockKey(bad) == (std::wstring_view(bad) == L"F" ? 'F' : 0u));

    for (const auto* off : {L"", L"0", L"off", L"Off"}) installSkillUnlock(nullptr, off);  // Nothing is read or hooked.
    installSkillUnlock(nullptr, L"Enter"); // Not a usable key.
    CHECK(!originalUpdate && !key);

    // A tree with two skills, a start tile without a bit, a gap and two resets, one already used.
    Upgrade skill{}, reset{};
    reset.requiredLevel = 10;
    Cell a{&skill, 1}, b{&skill, 33}, start{&skill, -1}, used{&reset, 4}, unused{&reset, 37}, empty{nullptr, 5};
    Cell* first[] = {&a, nullptr, &start, &used};
    Cell* second[] = {&b, &unused, &empty};
    Row rowA{nullptr, first, 4}, rowB{nullptr, second, 3};
    Row* rows[] = {&rowA, nullptr, &rowB};
    Grid grid{};
    grid.rows = rows; grid.count = 3;
    Progression data{7, 0, &grid, 3, {}};
    data.bits[0] = 1 << 4;
    originalUpdate = &fakeUpdate;
    unlockAll = reinterpret_cast<UnlockAllFn>(&fakeUnlock);
    setBit = reinterpret_cast<SetBitFn>(&fakeSetBit);
    playerOf = reinterpret_cast<PlayerOfFn>(&fakePlayer);
    playSound = &fakeSound;
    void* list = &grid;
    players = &list;
    unlockSkills(&data);
    CHECK(data.level == 20 && data.bits[0] == ((1 << 1) | (1 << 4)) && data.bits[4] == (1 << 1));
    // Without the key, and for avatars that are no player, only the original runs.
    key = VK_F24;
    update(&data, 0.1f);
    Progression other{9, 0, &grid, 3, {}};
    update(&other, 0.1f);
    update(nullptr, 0.1f);
    CHECK(updates == 3 && unlocks == 1 && sounds == 0 && other.level == 3);

    key = VK_F5;
    data.level = 3;
    pressedF5 = true;
    update(&other, 0.1f); // NPC
    other.avatar = 8;
    update(&other, 0.1f); // P2 updates first
    update(&data, 0.1f);
    update(&other, 0.1f);
    update(&data, 0.1f);
    CHECK(data.level == 20 && other.level == 3 && unlocks == 2 && sounds == 1);
    pressedF5 = false;
    update(&data, 0.1f);
    pressedF5 = true;
    update(&data, 0.1f);
    CHECK(unlocks == 3 && sounds == 2);

    if (const char* path = std::getenv("DI2_EXE"); path && *path) {
        HMODULE image = LoadLibraryExA(path, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        CHECK(image != nullptr);
        const auto base = reinterpret_cast<std::uintptr_t>(image) & ~std::uintptr_t(3);
        CHECK(supported(base));
        if (image) FreeLibrary(image);
    } else std::puts("SKIP: set DI2_EXE to check the installed game");
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
