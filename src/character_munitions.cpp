// SPDX-License-Identifier: GPL-3.0-only
#include "character_munitions.hpp"
#include "mods/zip.hpp"
#include <exception>

namespace crabe::di2 {
namespace {
    std::string stock;
    decltype(mods::LuaApi::loadBuffer) compile = nullptr;
    decltype(mods::LuaApi::getTop) getTop = nullptr;
    decltype(mods::LuaApi::setTop) setTop = nullptr;
    mods::LogFunction log = nullptr;
    int __cdecl originalMunitions(lua_State* state) {
        if (!compile || !getTop || !setTop || stock.empty()) return 0;
        const int top = getTop(state);
        // The caller assigns a private environment before executing this function.
        if (!compile(state, stock.data(), stock.size(), "=LiteralCrab installed Toy Box munitions")) return 1;
        setTop(state, top);
        if (log) log("Character munitions: installed data did not compile; native data retained.");
        return 0;
    }
}
bool bindCharacterMunitions(mods::LuaApi& api, const std::wstring& archivePath, mods::LogFunction logger) {
    if (!api.loadBuffer || !api.getTop || !api.setTop) return false;
    try {
        mods::zip::Archive archive(archivePath);
        const auto* entry = archive.find("munitions_toybox.lua");
        if (!entry || !entry->size || entry->size > (4u << 20)) return false;
        auto data = archive.read(*entry);
        if (data.empty()) return false;
        stock = std::move(data);
        compile = api.loadBuffer; getTop = api.getTop; setTop = api.setTop; log = logger;
        api.adapters.push_back({"CharacterMunitions", &originalMunitions});
        return true;
    } catch (const std::exception& error) {
        if (logger) logger("Character munitions: original data unavailable: %s; native tables retained.", error.what());
        return false;
    }
}
}
