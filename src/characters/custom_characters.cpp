// SPDX-License-Identifier: GPL-3.0-only
#include "characters/custom_characters.hpp"
#include "characters/character_assets.hpp"
#include "characters/character_mods.hpp"
#include "characters/character_builder.hpp"
#include "characters/text_lookup_profile.hpp"
#include "character_profile.hpp"
#include "common.hpp"
#include "minhook/MinHook.h"

namespace crabe::di2 {
namespace {
using LookupFn = const char*(__thiscall*)(void*, const char*, bool, bool);
LookupFn originalLookup{};
struct LookupCall { void* self; bool secondary; };
const char* nativeText(void* context, const char* key) {
    const auto* call = static_cast<const LookupCall*>(context);
    return originalLookup(call->self, key, call->secondary, false);
}
const char* __fastcall lookupText(void* self, void*, const char* key, bool secondary, bool returnKey) {
    LookupCall call{self, secondary};
    if (const auto* text = customCharacterText(key, &nativeText, &call)) return text;
    return originalLookup(self, key, secondary, returnKey);
}
bool lookupSupported(std::uintptr_t base) {
    using P = TextLookupProfile;
    bool ok = codeMatches(base + P::lookup, P::pattern) && codeMatches(base + P::lookupEnd, P::endPattern);
    for (const auto caller : P::callers) ok = ok && callsTo(base, caller, P::lookup);
    return ok;
}
bool installLookup(std::uintptr_t base) {
    if (originalLookup) return true;
    auto* target = reinterpret_cast<void*>(base + TextLookupProfile::lookup);
    void* trampoline{};
    if (MH_CreateHook(target, reinterpret_cast<void*>(&lookupText), &trampoline) != MH_OK) return false;
    originalLookup = reinterpret_cast<LookupFn>(trampoline);
    if (MH_EnableHook(target) == MH_OK) return true;
    MH_RemoveHook(target);
    originalLookup = nullptr;
    return false;
}
}

std::vector<CustomFigure> prepareCustomCharacterMods(HMODULE host, const mods::Index& index, mods::AssetIndex& assets,
    const std::wstring& gameAssets, bool everyWorld, std::vector<std::string>& messages) {
    auto figures = loadCustomFigures(index.mods, messages);
    if (figures.empty()) return figures;
    const auto base = reinterpret_cast<std::uintptr_t>(host);
    if (!lookupSupported(base) || !codeMatches(base + CharacterProfile::pushBoolean, CharacterProfile::pushBooleanPattern)) {
        messages.push_back("Custom characters unavailable: this build of the game differs.");
        figures.clear();
        return figures;
    }
    const auto started = GetTickCount64();
    prepareCustomAssetDirectories(assets, figures, messages);
    prepareCustomCharacters(assets, gameAssets, everyWorld, figures, messages);
    prepareCustomCharacterPictures(assets, gameAssets, figures, messages);
    messages.push_back("Custom characters: " + std::to_string(figures.size()) + " prepared in " + std::to_string(GetTickCount64() - started) + " ms.");
    return figures;
}

void installCustomCharacters(HMODULE host, mods::Index& index, std::vector<CustomFigure>& figures) {
    if (figures.empty()) return;
    setCustomCharacters(figures);
    if (!installLookup(reinterpret_cast<std::uintptr_t>(host))) {
        log("Custom characters unavailable: the text hook was refused.");
        figures.clear();
        setCustomCharacters(figures);
        return;
    }
    addCustomCharacterPortal(index, figures);
    addCustomCharacterPatches(index, figures);
}
}
