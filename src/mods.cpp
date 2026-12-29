// SPDX-License-Identifier: GPL-3.0-only
// DI2 profile for LiteralCrab's engine-neutral Lua and asset mod loader.
#include "mods.hpp"
#include "common.hpp"
#include "mod_profile.hpp"
#include "engine_profile.hpp"
#include "asset_loader.hpp"
#include "toybox_limits.hpp"
#include "toybox_audio.hpp"
#include "footsteps.hpp"
#include "car_reactions.hpp"
#include "custom_audio.hpp"
#include "city_view.hpp"
#include "draw_distance.hpp"
#include "toybox_share.hpp"
#include "character_freedom.hpp"
#include "character_freedom_data.hpp"
#include "character_profile.hpp"
#include "characters/character_mods.hpp"
#include "characters/custom_characters.hpp"
#include "mods/file_redirect.hpp"
#include "mods/lua_mods.hpp"
#include "minhook/MinHook.h"
#include <cwchar>
#include <exception>

namespace crabe::di2 {
namespace {
    bool readLibrary(std::uintptr_t base, const ModLibrary& library, mods::LuaApi& api) {
        struct Entry { const char* name; mods::LuaCFunction function; };
        const auto* entries = reinterpret_cast<const Entry*>(base + library.rva);
        if (!readable(entries, sizeof(Entry) * (library.count + 1)) ||
            entries[library.count].name || entries[library.count].function) return false;
        for (unsigned index = 0; index < library.count; ++index) {
            const auto name = reinterpret_cast<std::uintptr_t>(entries[index].name);
            const auto function = reinterpret_cast<std::uintptr_t>(entries[index].function);
            // All four library tables live in the measured PC image; functions
            // are in its code section, and names must be short printable strings.
            if (name < base || name > base + GameProfile::sizeOfImage - 32 ||
                function < base + 0x1000 || function >= base + 0x1120000 ||
                !readable(entries[index].name, 32) || !readable(reinterpret_cast<void*>(function), 1)) return false;
            unsigned length{};
            while (length < 32 && entries[index].name[length] > ' ' && entries[index].name[length] < 127) ++length;
            if (!length || length == 32 || entries[index].name[length]) return false;
            api.library.push_back({std::string(library.prefix) + std::string(entries[index].name, length), entries[index].function});
        }
        return true;
    }
    template<class T> void bind(T& slot, std::uintptr_t address) { slot = reinterpret_cast<T>(address); }
}
bool installMods(HMODULE host) {
    if (!config().mods && config().toyBoxLimitScale == 1 && !toyBoxShareActive()) {
        if (config().charactersInAnyPlayset)
            log("Character freedom: requested, but [Mods] Enabled=0; playset gates unchanged.");
        else
            log("Mods: disabled by configuration.");
        return true;
    }
    if (!config().mods && config().charactersInAnyPlayset)
        log("Character freedom: requested, but [Mods] Enabled=0; playset gates unchanged.");
    try {
        std::vector<std::string> messages;
        const auto root = std::wstring(pluginDirectory()) + L"mods";
        auto index = config().mods ? mods::Index::load(root, messages) : mods::Index{};
        for (const auto& mod : index.mods)
            for (const auto& feature : mod.engine)
                log("Mod %s: engine feature %s is unavailable in DI2; request ignored.", mod.folder.c_str(), feature.c_str());
        wchar_t executable[32768]{};
        const auto length = GetModuleFileNameW(host, executable, 32768);
        const wchar_t* slash = length && length < 32768 ? wcsrchr(executable, L'\\') : nullptr;
        std::vector<CustomFigure> figures;
        if (!index.mods.empty() && slash) {
            const auto gameAssets = std::wstring(executable, static_cast<std::size_t>(slash - executable)) + L"\\assets";
            auto assets = mods::AssetIndex::build(gameAssets, root + L"\\.cache", index.mods, messages);
            figures = prepareCustomCharacterMods(host, index, assets, gameAssets, config().charactersInAnyPlayset, messages);
            const auto redirects = assets.redirects.size(), members = assets.members.size();
            if (!assets.empty()) {
                if (!mods::installFileRedirect(std::move(assets), &log, config().modTrace))
                    log("Mods: disk redirects unavailable; original disk files retained.");
                if (members && !installAssetLoader(host, &mods::readAssetMember, config().modTrace)) {
                    log("Mods: archive members unavailable; original archive files retained.");
                    figures.clear();  // Their files could not be served.
                }
                log("Mods: indexed %zu disk redirect(s) and %zu archive member(s).", redirects, members);
            }
        }
        for (const auto& message : messages) log("%s", message.c_str());
        index.disabledBuiltins = disabledBuiltinLabels();
        for (const auto& label : index.disabledBuiltins)
            log("Mods: diagnostic DisableBuiltin skips built-in patch '%s'.", label.c_str());
        if (config().mods && !builtinDisabled("car_reactions")) installCarReactions(host);
        if (config().mods && !builtinDisabled("custom_audio")) installCustomAudio(host);
        if (config().mods && !builtinDisabled("footsteps")) installFootsteps(host);
        if (config().mods && config().charactersInAnyPlayset) installCharacterFreedom(host);
        addToyBoxLimits(index, config().toyBoxLimitScale);
        if (config().mods) addToyBoxCarAudio(index);
        addCityView(index, config().mods, config().showWholeCity);
        const float moving = config().mods && !builtinDisabled("traffic_distance") &&
            installTrafficDistance(host, config().trafficDistance) ? config().trafficDistance : 0.f;
        const float parked = config().mods && !builtinDisabled("parked_car_distance") ? config().parkedCarDistance : 0.f;
        addTrafficDistance(index, moving);
        addParkedCarDistance(index, parked);
        if ((moving || parked) && !builtinDisabled("traffic_fade")) installTrafficFade(host, moving, parked);
        bool shareMenus = false;
        if (toyBoxShareActive()) {
            const auto before = index.scripts.size();
            index.addBuiltinPatch({"presentation/toyboxselectmenu.lua"}, "toybox_share",
                std::string(toyBoxShareMenuPatch), "{}");
            index.addBuiltinPatch({"presentation/playsetselectmenu.lua"}, "toybox_share_playset",
                std::string(toyBoxSharePlaysetPatch), "{}");
            index.addBuiltinPatch({"presentation/ugctarget.lua"}, "toybox_share_categories",
                std::string(toyBoxShareCategoriesPatch), "{}");
            index.addBuiltinPatch({"presentation/gameload.lua", "presentation/gamesaveloadugcbase.lua"}, "toybox_share_catalogue",
                std::string(toyBoxShareCataloguePatch), "{}");
            shareMenus = index.scripts.size() == before + 4;
        }
        installCustomCharacters(host, index, figures);
        if (config().mods && !builtinDisabled("custom_audio") && !figures.empty()) {
            std::vector<CustomCarEngine> carEngines;
            for (const auto& figure : figures)
                if (!figure.gameplay.engineAudio.empty() && !figure.actor.empty())
                    carEngines.push_back({figure.actor + "_engine", figure.gameplay.engineAudio});
            installCustomCarEngines(host, std::move(carEngines));
        }
        if (characterFreedomActive()) {
            addCharacterFreedomPatches(index);
            addVisitorAudio(index);
        }
        if (config().toyBoxLimitScale > 1)
            log("Toy Box: LimitScale %.3f requested; waiting for the native limit table. Gameplay validation pending.",
                config().toyBoxLimitScale);
        if (index.empty()) { log("Mods: no script targets; Lua loader untouched."); return true; }
        const auto base = reinterpret_cast<std::uintptr_t>(host);
        for (const auto& function : luaFunctions)
            if (!codeMatches(base + function.rva, function.pattern) || !callsTo(base, function.caller, function.rva)) {
                log("Mods: Lua signature differs at RVA 0x%X; scripts unchanged.", function.rva);
                removeCharacterFreedom();
                return false;
            }
        mods::LuaApi api{};
        bind(api.getTop, base + luaFunctions[1].rva);
        bind(api.setTop, base + luaFunctions[2].rva);
        bind(api.pushValue, base + luaFunctions[3].rva);
        bind(api.insert, base + luaFunctions[4].rva);
        bind(api.pushClosure, base + luaFunctions[5].rva);
        bind(api.pcall, base + luaFunctions[6].rva);
        bind(api.toLString, base + luaFunctions[7].rva);
        for (const auto& library : modLibraries)
            if (!readLibrary(base, library, api)) {
                log("Mods: Lua library table differs; scripts unchanged.");
                removeCharacterFreedom();
                return false;
            }
        auto* target = reinterpret_cast<void*>(base + luaFunctions[0].rva);
        void* original{};
        auto status = MH_CreateHook(target, reinterpret_cast<void*>(&mods::loadBuffer), &original);
        if (status != MH_OK) {
            log("Mods: Lua hook refused: %s.", MH_StatusToString(status));
            removeCharacterFreedom();
            return false;
        }
        bind(api.loadBuffer, reinterpret_cast<std::uintptr_t>(original));
        if (shareMenus) {
            bindToyBoxCatalogue(api);
            api.adapters.push_back({"ToyBoxes",&toyBoxCatalogue});
        }
        if (!figures.empty()) {
            bind(api.pushBoolean, base + CharacterProfile::pushBoolean);  // Checked before the figures were prepared.
            addCustomCharacterAdapters(api);
        }
        if (characterFreedomActive()) addCharacterFreedomAdapters(api, base);
        const auto count = index.mods.size(), targets = index.targets.size() + index.contents.size();
        if (!mods::configure(api, std::move(index), &log, config().modTrace)) {
            MH_RemoveHook(target);
            removeCharacterFreedom();
            return false;
        }
        status = MH_EnableHook(target);
        if (status != MH_OK) {
            MH_RemoveHook(target);
            removeCharacterFreedom();
            log("Mods: Lua hook refused: %s.", MH_StatusToString(status));
            return false;
        }
        log("Mods: %zu mod(s); %zu script target(s); DI2 Lua 5.1 interception ready.", count, targets);
        return true;
    } catch (const std::exception& failure) {
        removeCharacterFreedom();
        log("Mods: initialization failed: %s.", failure.what());
        return false;
    }
}
}
