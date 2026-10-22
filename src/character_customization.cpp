// SPDX-License-Identifier: GPL-3.0-only
#include "character_customization.hpp"
#include "mods/zip.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <exception>
#include <string_view>
#include <vector>

namespace crabe::di2 {
namespace {
struct AvatarCustomizationSource { std::string package, bytes; };
std::array<AvatarCustomizationSource, 8> customizationSources;
decltype(mods::LuaApi::loadBuffer) compileCustomization{};
decltype(mods::LuaApi::getTop) customizationTop{};
decltype(mods::LuaApi::setTop) restoreCustomizationTop{};
decltype(mods::LuaApi::toLString) customizationString{};
decltype(mods::LuaApi::pushBoolean) customizationBoolean{};
mods::LogFunction customizationLog{};
SRWLOCK customizationOwnershipLock = SRWLOCK_INIT;
std::vector<std::uint64_t> customizationOwnership;
bool customizationOwnershipCommitted{};
volatile LONG customizationLedgerErrors{};

void customizationLedgerFailure(const char* reason) noexcept {
    if (customizationLog && InterlockedIncrement(&customizationLedgerErrors) <= 16)
        customizationLog("Character customization: ownership request refused (%s).", reason);
}
bool customizationUID(std::string_view text, std::uint32_t& result) noexcept {
    if (text.empty() || text.size() > 10) return false;
    std::uint32_t value{};
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        const unsigned digit = static_cast<unsigned>(c - '0');
        if (value > (static_cast<unsigned>(INT_MAX) - digit) / 10) return false;
        value = value * 10 + digit;
    }
    if (!value) return false;
    result = value;
    return true;
}
int customizationKind(std::string_view name) noexcept {
    if (name == "P" || name == "Prebuilt") return 0;
    if (name == "I" || name == "Items") return 1;
    if (name == "M" || name == "Materials") return 2;
    if (name == "C" || name == "Categories") return 3;
    return -1;
}
bool parseCustomizationPlan(std::string_view text, std::vector<std::uint64_t>& rows) {
    // Longest token is one kind, ':', ten decimal digits and a comma.
    if (text.empty() || text.size() > 4096u * 13u - 1) return false;
    std::vector<std::uint64_t> parsed;
    while (!text.empty()) {
        const auto comma = text.find(',');
        const auto token = text.substr(0, comma);
        if (token.size() < 3 || token[1] != ':' || parsed.size() >= 4096) return false;
        const int kind = customizationKind(token.substr(0, 1));
        std::uint32_t uid{};
        if (kind < 0 || !customizationUID(token.substr(2), uid)) return false;
        parsed.push_back((static_cast<std::uint64_t>(kind) << 32) | uid);
        if (comma == std::string_view::npos) break;
        text.remove_prefix(comma + 1);
        if (text.empty()) return false;
    }
    std::sort(parsed.begin(), parsed.end());
    if (std::adjacent_find(parsed.begin(), parsed.end()) != parsed.end()) return false;
    rows = std::move(parsed);
    return true;
}
bool commitCustomizationPlan(std::string_view text) {
    std::vector<std::uint64_t> parsed;
    if (!parseCustomizationPlan(text, parsed)) {
        customizationLedgerFailure("invalid plan");
        return false;
    }
    AcquireSRWLockExclusive(&customizationOwnershipLock);
    const bool same = !customizationOwnershipCommitted || customizationOwnership == parsed;
    if (!customizationOwnershipCommitted) {
        customizationOwnership = std::move(parsed);
        customizationOwnershipCommitted = true;
    }
    ReleaseSRWLockExclusive(&customizationOwnershipLock);
    if (!same) customizationLedgerFailure("a different plan is already committed");
    return same;
}
bool ownsCustomizationRecord(std::string_view kindName, std::string_view uidText) noexcept {
    const int kind = customizationKind(kindName);
    std::uint32_t uid{};
    if (kind < 0 || !customizationUID(uidText, uid)) {
        customizationLedgerFailure("invalid record query");
        return false;
    }
    const auto key = (static_cast<std::uint64_t>(kind) << 32) | uid;
    AcquireSRWLockShared(&customizationOwnershipLock);
    const bool result = customizationOwnershipCommitted &&
        std::binary_search(customizationOwnership.begin(), customizationOwnership.end(), key);
    ReleaseSRWLockShared(&customizationOwnershipLock);
    return result;
}
int __cdecl commitCharacterCustomization(lua_State* state) {
    bool result = false;
    try {
        std::size_t size{};
        const auto* text = customizationString ? customizationString(state, 1, &size) : nullptr;
        if (text) result = commitCustomizationPlan(std::string_view(text, size));
        else customizationLedgerFailure("missing plan");
    } catch (...) {
        customizationLedgerFailure("plan allocation or validation failure");
    }
    if (!customizationBoolean) return 0;
    customizationBoolean(state, result ? 1 : 0);
    return 1;
}
int __cdecl ownsCharacterCustomization(lua_State* state) {
    bool result = false;
    try {
        std::size_t kindSize{}, uidSize{};
        const auto* kind = customizationString ? customizationString(state, 1, &kindSize) : nullptr;
        const auto* uid = customizationString ? customizationString(state, 2, &uidSize) : nullptr;
        if (kind && uid) result = ownsCustomizationRecord(std::string_view(kind, kindSize), std::string_view(uid, uidSize));
        else customizationLedgerFailure("missing record query");
    } catch (...) {
        customizationLedgerFailure("record query failure");
    }
    if (!customizationBoolean) return 0;
    customizationBoolean(state, result ? 1 : 0);
    return 1;
}

bool samePackage(std::string_view input, std::string_view expected) noexcept {
    if (input.size() != expected.size()) return false;
    for (std::size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != expected[i]) return false;
    }
    return true;
}
int __cdecl originalCharacterCustomization(lua_State* state) {
    if (!compileCustomization || !customizationTop || !restoreCustomizationTop || !customizationString) return 0;
    std::size_t length{};
    const auto* name = customizationString(state, 1, &length);
    if (!name || length > 16) return 0;
    for (const auto& source : customizationSources) {
        if (!samePackage(std::string_view(name, length), source.package) || source.bytes.empty()) continue;
        const int top = customizationTop(state);
        // The caller sets a private environment before executing the original.
        // No game data, database registration or native function is executed here.
        if (!compileCustomization(state, source.bytes.data(), source.bytes.size(),
                "=LiteralCrab installed avatar customization")) return 1;
        restoreCustomizationTop(state, top);
        if (customizationLog) customizationLog("Character customization: installed %s data did not compile; native data retained.",
            source.package.c_str());
        return 0;
    }
    return 0;
}
}
bool bindCharacterCustomization(mods::LuaApi& api, const std::wstring& gameDbDirectory,
                                mods::LogFunction logger) {
    if (!api.loadBuffer || !api.getTop || !api.setTop || !api.toLString || !api.pushBoolean) return false;
    try {
        const std::string_view packages[] = {"core", "cars", "incredibles", "loneranger", "monsters", "pirates", "toybox", "toystory"};
        std::array<AvatarCustomizationSource, 8> sources;
        auto root = gameDbDirectory;
        if (!root.empty() && root.back() != L'/' && root.back() != L'\\') root += L'\\';
        std::size_t total{};
        for (std::size_t index = 0; index < sources.size(); ++index) {
            const auto package = packages[index];
            const std::wstring directory(package.begin(), package.end());
            mods::zip::Archive archive(root + directory + L'\\' + directory + L".zip");
            const auto* member = archive.find("cust_avatar__lua.lua");
            if (!member || !member->size || member->size > (4u << 20)) return false;
            auto bytes = archive.read(*member); // CRC checked by the original ZIP reader.
            total += bytes.size();
            if (bytes.empty() || total > (16u << 20)) return false;
            sources[index] = {std::string(package), std::move(bytes)};
        }
        mods::LibraryFunction adapters[] = {
            {"CharacterCustomization", &originalCharacterCustomization},
            {"CommitCharacterCustomization", &commitCharacterCustomization},
            {"OwnsCharacterCustomization", &ownsCharacterCustomization},
        };
        api.adapters.reserve(api.adapters.size() + 3);
        customizationSources = std::move(sources);
        compileCustomization = api.loadBuffer;
        customizationTop = api.getTop; restoreCustomizationTop = api.setTop;
        customizationString = api.toLString; customizationLog = logger;
        customizationBoolean = api.pushBoolean;
        AcquireSRWLockExclusive(&customizationOwnershipLock);
        customizationOwnership.clear();
        customizationOwnershipCommitted = false;
        ReleaseSRWLockExclusive(&customizationOwnershipLock);
        InterlockedExchange(&customizationLedgerErrors, 0);
        for (auto& adapter : adapters) api.adapters.push_back(std::move(adapter));
        return true;
    } catch (const std::exception& error) {
        if (logger) logger("Character customization: installed avatar data unavailable: %s; native tables retained.", error.what());
        return false;
    }
}
}
