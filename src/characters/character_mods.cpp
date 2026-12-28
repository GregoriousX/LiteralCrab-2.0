// SPDX-License-Identifier: GPL-3.0-only
#include "characters/character_mods.hpp"
#include "characters/character_assets.hpp"
#include "characters/native_catalog.hpp"
#include "characters/portrait_texture.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <deque>
#include <map>
#include <stdexcept>

namespace crabe::di2 {
namespace {
std::string lower(std::string_view value) { return lowerPath(value); }
std::uint32_t word(const std::string& bytes, std::size_t at) {
    if (at > bytes.size() || bytes.size() - at < 4) throw std::runtime_error("truncated picture bundle");
    std::uint32_t result{};
    std::memcpy(&result, bytes.data() + at, 4);
    return result;
}
void put(std::string& bytes, std::size_t at, std::uint32_t value) { std::memcpy(bytes.data() + at, &value, 4); }
using TextureKey = std::array<char, 8>;
// A one-texture bundle: BNDL v1 around a TEXB v3 table with the texture's key and name.
std::string bundle(std::string_view name, const TextureKey& key) {
    const auto stringsEnd = (36 + name.size() + 1 + 3) & ~std::size_t(3);
    const auto size = (stringsEnd + 12 + 15) & ~std::size_t(15);
    std::string data(size, '\0');
    std::memcpy(data.data(), "BNDL", 4); put(data, 4, 1); put(data, 8, static_cast<std::uint32_t>(size)); put(data, 12, 1);
    std::memcpy(data.data() + 16, "TEXB", 4); put(data, 20, 3); put(data, 24, static_cast<std::uint32_t>(size - 16));
    put(data, 28, 1); put(data, 32, static_cast<std::uint32_t>(name.size() + 1));
    std::memcpy(data.data() + 36, name.data(), name.size());
    std::memcpy(data.data() + stringsEnd, key.data(), key.size());
    return data;
}
std::string texturePath(const TextureKey& key) {
    constexpr char hex[] = "0123456789abcdef";
    std::string name = "textures/";
    for (unsigned char ch : key) { name += hex[ch >> 4]; name += hex[ch & 15]; }
    return name + ".tbody";
}
TextureKey contentKey(std::string_view bytes) {
    std::uint64_t value = 14695981039346656037ull;
    for (unsigned char ch : bytes) { value ^= ch; value *= 1099511628211ull; }
    TextureKey key;
    for (unsigned i = 0; i < 8; ++i) key[i] = static_cast<char>(value >> (i * 8));
    return key;
}
// An image file of the mod for this Icon, or nothing. Authors name it with or without its ending
// and keep it beside mod.ini, in AssetDirectory or in assets, so all of these are looked at.
std::string modImage(NativeCatalog& catalog, const CustomFigure& f, const std::string& icon, std::string& used) {
    const std::array<std::string, 3> endings{".dds", ".png", ".tbody"};
    auto stem = icon;
    std::vector<std::string> order;
    for (const auto& ending : endings) if (icon.ends_with(ending)) { stem.resize(icon.size() - ending.size()); order.push_back(ending); }
    for (const auto& ending : endings) if (order.empty() || ending != order.front()) order.push_back(ending);
    std::vector<std::string> folders{""};
    if (!f.assetDirectory.empty()) folders.push_back(f.assetDirectory + "/");
    folders.push_back("assets/");
    for (const auto& folder : folders) for (const auto& name : {stem, stem.substr(stem.rfind('/') + 1)}) for (const auto& ending : order) {
        const auto relative = folder + name + ending;
        mods::AssetMember file;
        file.file = f.modPath + L"\\" + std::wstring(relative.begin(), relative.end());
        std::replace(file.file.begin(), file.file.end(), L'/', L'\\');
        const auto attributes = GetFileAttributesW(file.file.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) continue;
        std::string bytes;
        if (!catalog.assets().read(file, bytes)) throw std::runtime_error("cannot read the Icon file " + relative);
        used = relative;
        if (bytes.starts_with("\x89PNG")) return pngToDds(bytes);
        if (!bytes.starts_with("DDS ")) throw std::runtime_error("the Icon file is neither a PNG nor a DDS image: " + relative);
        return bytes;
    }
    return {};
}
// The DDS image behind Icon: an image file of the mod, or the texture of a single-picture bundle.
std::string iconImage(NativeCatalog& catalog, const CustomFigure& f, std::string& used) {
    auto icon = lower(f.icon);
    if (icon.empty() || icon.front() == '/' || icon.back() == '/' || icon.find("..") != std::string::npos || icon.find(':') != std::string::npos)
        throw std::runtime_error("Icon must be a picture of the mod or of the game: " + f.icon);
    if (icon.ends_with(".mtb")) icon.resize(icon.size() - 4);
    if (auto image = modImage(catalog, f, icon, used); !image.empty()) return image;
    if (!catalog.exists(customAssetPath(f, icon + ".mtb")) && catalog.exists("ui/icons/" + icon.substr(icon.rfind('/') + 1) + ".mtb"))
        icon = "ui/icons/" + icon.substr(icon.rfind('/') + 1);
    if (!catalog.exists(customAssetPath(f, icon + ".mtb")))
        throw std::runtime_error("Icon not found: " + f.icon + ". The game has no such picture. For your own, put a PNG or DDS file with this name beside mod.ini");
    used = icon;
    const auto data = catalog.read(customAssetPath(f, icon + ".mtb"));
    if (data.size() < 48 || data.compare(0, 4, "BNDL") || word(data, 4) != 1 || word(data, 12) != 1 ||
        data.compare(16, 4, "TEXB") || word(data, 20) != 3 || word(data, 28) != 1) throw std::runtime_error("Icon is not a single picture: " + f.icon);
    const auto nameLength = word(data, 32);
    if (!nameLength || nameLength > 256) throw std::runtime_error("invalid picture name in " + f.icon);
    const auto at = (36u + nameLength + 3u) & ~3u;
    if (at > data.size() || data.size() - at < 12) throw std::runtime_error("truncated picture entry in " + f.icon);
    TextureKey key;
    std::memcpy(key.data(), data.data() + at, 8);
    const auto texture = texturePath(key);
    if (auto bytes = catalog.tryRead(texture)) return std::move(*bytes);
    // Pictures keep their textures in the archive of their own folder.
    const auto folder = directoryOf(icon);
    if (const auto zip = catalog.archive(folder + folder.substr(folder.rfind('/')) + ".zip"))
        if (const auto* entry = zip->find(texture)) return zip->read(*entry);
    throw std::runtime_error("the texture of " + f.icon + " is missing. A renamed .mtb still points to its old texture; a PNG or DDS file is simpler");
}
std::string portalName(const CustomFigure& f) { return lower(f.gateway); }
}

void prepareCustomCharacterPictures(mods::AssetIndex& assets, NativeCatalog& catalog,
    const CustomFigure& f, std::vector<std::string>& messages) {
    std::string used;
    const auto source = iconImage(catalog, f, used);
    struct Picture { std::string folder, name, image; };
    const auto name = portalName(f);
    std::vector<Picture> pictures{
        {"ui/virtualreadercharacters/", name, makePortalPortrait(source, 512, false)},
        {"ui/virtualreadercharacters/", name + "_s", makePortalPortrait(source, 512, true)},
        {"ui/virtualreadercharacters/", name + "_sm", makePortalPortrait(source, 256, false)},
        {"ui/icons/", f.hudIcon.substr(f.hudIcon.rfind('/') + 1), makeHudIcon(source)},
    };
    for (auto& picture : pictures) {
        if (assets.member(picture.folder + picture.name + ".mtb")) continue;  // The author's own picture.
        const auto key = contentKey(picture.image);
        addGenerated(assets, picture.folder + picture.name + ".mtb", bundle(picture.name, key));
        if (!assets.member(texturePath(key))) addGenerated(assets, texturePath(key), std::move(picture.image));
    }
    messages.push_back("Custom character " + f.name + ": pictures made from " + used);
}

namespace {
std::string definitions(const std::vector<CustomFigure>& figures) {
    std::string text = "local figures = {\n";
    for (const auto& f : figures) {
        const auto series = f.series.empty() ? std::string{} : f.series.starts_with('@') ? f.series : "@" + f.gateway + "_series";
        text += "{Gateway=" + mods::luaQuote(f.gateway) + ",name=" + mods::luaQuote(lower(f.name)) + ",sku=" + mods::luaQuote(std::to_string(f.sku)) +
            ",tree=" + mods::luaQuote(f.gameplay.treeName) + ",base=" + mods::luaQuote(lower(f.baseCharacter)) + ",series=" + mods::luaQuote(series) +
            ",description=" + mods::luaQuote(f.description.empty() ? "" : f.gateway + "_description") +
            ",position=" + mods::luaQuote(lower(f.portalPosition)) + "},\n";
    }
    return text + "}\n";
}
}

std::string customCharacterCatalogPatch(const std::vector<CustomFigure>& figures) {
    if (figures.empty()) return {};
    return definitions(figures) + R"lua(
local result, _, log, environment = ...
local data = type(result) == 'table' and rawget(result, 'SourceAvatarData') and result or rawget(environment, 'VirtualReaderData')
local rows = type(data) == 'table' and rawget(data, 'SourceAvatarData')
local locked = type(data) == 'table' and rawget(data, 'IsItemLocked')
if type(rows) ~= 'table' or type(locked) ~= 'function' then log('SKIPPED: the figure list has an unknown layout'); return end
if not LiteralCrab.has('IsCustomFigureReady') then log('SKIPPED: custom figure status unavailable'); return end
local own, names = {}, {}
for _, figure in ipairs(figures) do names[figure.name] = string.lower(figure.Gateway) end
for _, figure in ipairs(figures) do
    local base, taken
    for _, row in ipairs(rows) do
        if string.lower(row.Gateway or '') == figure.base then base = row end
        if row.Gateway == figure.Gateway or tostring(row.sku_id) == figure.sku then taken = true end
    end
    if taken then log('SKIPPED: ' .. figure.Gateway .. ' is already in the list')
    else
        local store = 'LiteralCrab.' .. figure.Gateway
        local row = {
            Gateway = figure.Gateway, sku_id = figure.sku, ProgressionTree = figure.tree, available = true, Version = 2,
            Category = figure.series ~= '' and figure.series or base and base.Category or '@Avengers',
            Items = {}, HexCoins = {}, CostumeCoin = '', Description = figure.description, TrailerURL = '',
            -- Store names must be unique. No store is ever asked for them.
            PCSKU = store, IAP = store, WIN8SKU = store, ANDROIDSKU = store, LiteralCrabFigure = figure.sku,
        }
        -- The list shows rows in table order: first, last, or beside a named figure.
        local at = #rows + 1
        local where, target = string.match(figure.position, '^(%a+):(.+)$')
        if figure.position == 'first' then at = 1
        elseif where then
            local index
            target = names[target] or target
            for i, other in ipairs(rows) do if string.lower(other.Gateway or '') == target then index = i end end
            if index then at = where == 'after' and index + 1 or index
            else log('PortalPosition: no figure named ' .. target .. '; ' .. figure.Gateway .. ' is listed last') end
        end
        table.insert(rows, at, row)
        own[figure.Gateway] = figure.sku
        log('ADDED: ' .. figure.Gateway .. ' as figure ' .. at .. ' of ' .. #rows)
    end
end
-- The game reports a figure without an IGP_ lock as locked. Its registry row decides instead.
rawset(data, 'IsItemLocked', function(self, name, ...)
    local sku = own[name]
    if sku then return not LiteralCrab.IsCustomFigureReady(sku) end
    return locked(self, name, ...)
end)
)lua";
}

std::string customCharacterScreenPatch(const std::vector<CustomFigure>& figures) {
    if (figures.empty()) return {};
    return R"lua(
-- These screens ask the PC store catalogue about a figure first. A custom character is no product,
-- so only the native world check and its registry row decide.
local result, _, log, environment = ...
local screen = result
if type(screen) ~= 'table' or type(rawget(screen, 'IsIGPValid')) ~= 'function' then
    screen = rawget(environment, 'VirtualReader') or rawget(environment, 'Revive')
end
local original = type(screen) == 'table' and rawget(screen, 'IsIGPValid')
if type(original) ~= 'function' or not LiteralCrab.has('IsCustomFigureReady') then log('SKIPPED: no figure check on this screen'); return end
rawset(screen, 'IsIGPValid', function(self, name, ...)
    local game = getfenv(original)
    local data = game.VirtualReaderData
    local rows = type(data) == 'table' and data.SourceAvatarData
    for index = 1, type(rows) == 'table' and #rows or 0 do
        local row = rows[index]
        if row.Gateway == name then
            if row.LiteralCrabFigure and figures[name] then
                return LiteralCrab.IsCustomFigureReady(figures[name]) and game.Player_IsCharacterValid(row.sku_id)
            end
            break
        end
    end
    return original(self, name, ...)
end)
log('ADDED: custom characters skip the store check')
)lua";
}

void addCustomCharacterPortal(mods::Index& index, const std::vector<CustomFigure>& figures) {
    if (figures.empty()) return;
    index.addBuiltinPatch({"gateway.lua", "contains:" + std::string(customFigureGatewayMarker())}, "custom_character_registry",
        customFigureGatewayPatch(figures), "{}");
    index.addBuiltinPatch({"presentation/virtualreaderdata.lua"}, "custom_character_list", customCharacterCatalogPatch(figures), "{}");
    std::string known = "local figures = {";
    for (const auto& f : figures) known += "[" + mods::luaQuote(f.gateway) + "]='" + std::to_string(f.sku) + "',";
    known += "}\n";
    index.addBuiltinPatch({"presentation/virtualreader.lua", "presentation/revive.lua"}, "custom_character_screens",
        known + customCharacterScreenPatch(figures), "{}");
}

namespace {
// Everything below is set once at startup and only read afterwards, except the marked state.
struct Label { std::string key, text; };             // key: lowercase
struct Alias { std::string key, native; std::size_t figure; };
struct Names { std::string displayName; std::vector<std::string> heroes; };
std::vector<Label> labels;
std::vector<Alias> aliases;
std::vector<Names> names;
std::vector<std::string> skus;
std::array<std::atomic<bool>, 64> ready{};
decltype(mods::LuaApi::toLString) toLString{};
decltype(mods::LuaApi::pushBoolean) pushBoolean{};

// Finished skill texts. The game keeps the returned pointer for a while, so a text is never
// moved or freed; a new language adds new entries.
SRWLOCK textLock = SRWLOCK_INIT;
std::deque<std::string> texts;
std::map<std::pair<std::size_t, std::string>, const std::string*> composed;

std::size_t figureOf(lua_State* state) {
    std::size_t length{};
    const char* sku = toLString ? toLString(state, 1, &length) : nullptr;
    if (sku) for (std::size_t i = 0; i < skus.size(); ++i) if (skus[i] == std::string_view(sku, length)) return i;
    return skus.size();
}
int __cdecl resetFigures(lua_State*) {
    for (auto& flag : ready) flag.store(false, std::memory_order_relaxed);
    return 0;
}
int __cdecl markFigure(lua_State* state) {
    if (const auto index = figureOf(state); index < skus.size()) ready[index].store(true, std::memory_order_release);
    return 0;
}
int __cdecl figureReady(lua_State* state) {
    const auto index = figureOf(state);
    pushBoolean(state, index < skus.size() && ready[index].load(std::memory_order_acquire));
    return 1;
}
bool startsWith(const char* text, const char* lowercase) noexcept {
    for (; *lowercase; ++text, ++lowercase) if ((*text >= 'A' && *text <= 'Z' ? *text + 32 : *text) != *lowercase) return false;
    return true;
}
template<class T> const T* lookup(const std::vector<T>& items, std::string_view key) {
    const auto found = std::lower_bound(items.begin(), items.end(), key, [](const T& item, std::string_view value) { return item.key < value; });
    return found != items.end() && found->key == key ? &*found : nullptr;
}
}

void setCustomCharacters(const std::vector<CustomFigure>& figures) {
    labels.clear(); aliases.clear(); names.clear(); skus.clear(); texts.clear(); composed.clear();
    resetFigures(nullptr);
    for (const auto& f : figures) {
        if (skus.size() == ready.size()) break;
        const auto key = lower(f.gateway);
        labels.push_back({key, f.displayName});
        labels.push_back({"igp_" + key, f.displayName});
        labels.push_back({lower(f.gameplay.treeName), f.displayName});  // Title of the skill tree screen.
        if (!f.description.empty()) labels.push_back({key + "_description", f.description});
        if (!f.series.empty() && !f.series.starts_with('@')) labels.push_back({key + "_series", f.series});
        for (const auto& text : f.texts) labels.push_back({lower(text.key), text.text});
        for (const auto& [own, native] : f.skillTexts) aliases.push_back({lower(own), native, names.size()});
        names.push_back({f.displayName, f.heroKeys});
        skus.push_back(std::to_string(f.sku));
    }
    std::stable_sort(labels.begin(), labels.end(), [](const Label& a, const Label& b) { return a.key < b.key; });
    std::stable_sort(aliases.begin(), aliases.end(), [](const Alias& a, const Alias& b) { return a.key < b.key; });
}

void addCustomCharacterAdapters(mods::LuaApi& api) {
    if (skus.empty() || !api.toLString || !api.pushBoolean) return;
    toLString = api.toLString;
    pushBoolean = api.pushBoolean;
    api.adapters.push_back({"ResetCustomFigures", &resetFigures});
    api.adapters.push_back({"MarkCustomFigureReady", &markFigure});
    api.adapters.push_back({"IsCustomFigureReady", &figureReady});
}

const char* customCharacterText(const char* key, NativeText native, void* context) noexcept {
    if (!key || labels.empty()) return nullptr;
    if (*key == '@') ++key;
    // Every key of a custom character starts with LCR_. Nearly all lookups end here.
    if (!startsWith(key, "lcr_") && !startsWith(key, "igp_lcr_")) return nullptr;
    try {
        const auto name = lower(key);
        if (const auto* label = lookup(labels, name)) return label->text.c_str();
        const auto* alias = lookup(aliases, name);
        if (!alias || !native) return nullptr;
        const char* shipped = native(context, alias->native.c_str());
        if (!shipped) return nullptr;
        std::string text = shipped;
        const auto& figure = names[alias->figure];
        for (const auto& hero : figure.heroes) {
            const char* other = native(context, hero.c_str());
            if (!other || !*other) continue;
            const std::string from = other;
            for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += figure.displayName.size())
                text.replace(at, from.size(), figure.displayName);
        }
        AcquireSRWLockExclusive(&textLock);
        const char* result = nullptr;
        try {
            auto& slot = composed[{static_cast<std::size_t>(alias - aliases.data()), text}];
            if (!slot) { texts.push_back(text); slot = &texts.back(); }
            result = slot->c_str();
        } catch (...) { result = shipped; }
        ReleaseSRWLockExclusive(&textLock);
        return result;
    } catch (...) { return nullptr; }
}
}
