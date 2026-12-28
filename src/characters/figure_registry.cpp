// SPDX-License-Identifier: GPL-3.0-only
// AES primitives adapted from CrabeLoader's application/gateway.cpp (GPL-3.0). The registry's
// category key and row-dependent field IV are validated separately.
#include "characters/figure_registry.hpp"
#include "characters/lua_data.hpp"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <map>
#include <set>
#include <stdexcept>

namespace crabe::di2 {
namespace {
// Shipped figures use 1000001..1000152. The game accepts 1000000..1999999 as characters.
constexpr std::uint32_t firstCustomSku = 1000200, lastCustomSku = 1999999;
constexpr std::uint32_t stockRows = 90, maximumFigures = 64, maximumRows = stockRows + maximumFigures;

std::string lower(std::string_view value) {
    std::string result(value);
    for (auto& ch : result) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return result;
}
bool identifier(std::string_view value) {
    return !value.empty() && value.size() <= 63 &&
        std::all_of(value.begin(), value.end(), [](unsigned char ch) {
            return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
        });
}
bool audioIdentifier(std::string_view value) {
    const auto colon = value.find(':');
    if (colon == std::string_view::npos) return identifier(value);
    return identifier(value.substr(0, colon)) && identifier(value.substr(colon + 1));
}
// Text shown to players: UTF-8 without control characters.
bool label(std::string_view value, std::size_t maximum, bool empty = false) {
    return (empty || !value.empty()) && value.size() <= maximum &&
        std::all_of(value.begin(), value.end(), [](unsigned char ch) { return ch >= 32 && ch != 127; });
}
bool resourcePath(std::string_view value) {
    return !value.empty() && value.size() < 240 && value.front() != '/' && value.find("..") == std::string_view::npos &&
        std::all_of(value.begin(), value.end(), [](unsigned char ch) {
            return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                ch == '_' || ch == '/' || ch == '.' || ch == '-';
        });
}
std::string utf8(std::wstring_view value) {
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) throw std::runtime_error("mod.ini contains invalid characters");
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
    return result;
}

using Fields = std::vector<std::pair<std::string, std::string>>;  // Keys as written.
Fields section(const std::wstring& file, const wchar_t* name) {
    std::vector<wchar_t> buffer(32768);
    const auto count = GetPrivateProfileSectionW(name, buffer.data(), static_cast<DWORD>(buffer.size()), file.c_str());
    if (count >= buffer.size() - 2) throw std::runtime_error("a Character section exceeds 32 KiB");
    Fields fields;
    std::set<std::string> seen;
    for (const wchar_t* entry = buffer.data(); *entry; entry += std::wcslen(entry) + 1) {
        std::wstring_view line(entry);
        if (line.front() == L';' || line.front() == L'#') continue;
        const auto split = line.find(L'=');
        if (split == std::wstring_view::npos) throw std::runtime_error("invalid Character entry: " + utf8(line));
        auto key = line.substr(0, split), value = line.substr(split + 1);
        while (!key.empty() && key.back() == L' ') key.remove_suffix(1);
        while (!value.empty() && value.front() == L' ') value.remove_prefix(1);
        while (!value.empty() && value.back() == L' ') value.remove_suffix(1);
        // Match the normal INI reader's optional surrounding quotes.
        if (value.size() >= 2 && value.front() == value.back() && (value.front() == L'"' || value.front() == L'\'')) {
            value.remove_prefix(1); value.remove_suffix(1);
        }
        auto text = utf8(key);
        if (!seen.insert(lower(text)).second) throw std::runtime_error("duplicate Character key: " + text);
        fields.emplace_back(std::move(text), utf8(value));
    }
    return fields;
}
std::string get(const Fields& fields, std::string_view key, std::string fallback = {}) {
    for (const auto& [name, value] : fields) if (lower(name) == key) return value;
    return fallback;
}
std::vector<std::string> list(const std::string& value) {
    std::vector<std::string> result;
    std::size_t at{};
    while (!value.empty() && at <= value.size()) {
        const auto end = std::min(value.find(',', at), value.size());
        auto item = value.substr(at, end - at);
        while (!item.empty() && item.front() == ' ') item.erase(item.begin());
        while (!item.empty() && item.back() == ' ') item.pop_back();
        if (item.empty()) throw std::runtime_error("empty entry in a list");
        if (std::find(result.begin(), result.end(), item) != result.end()) throw std::runtime_error("duplicate list entry: " + item);
        result.push_back(std::move(item));
        if (result.size() > 64) throw std::runtime_error("at most 64 entries per list");
        at = end + 1;
    }
    return result;
}
double number(const std::string& text, double low, double high, const std::string& what) {
    char* end{};
    const double value = std::strtod(text.c_str(), &end);
    if (text.empty() || end != text.c_str() + text.size() || !std::isfinite(value) || value < low || value > high)
        throw std::runtime_error("invalid number for " + what + ": " + text);
    return value;
}
template<class T> T choice(const Fields& fields, const char* key, std::initializer_list<std::pair<const char*, T>> choices) {
    const auto value = lower(get(fields, key, "auto"));
    for (const auto& [name, result] : choices) if (value == name) return result;
    throw std::runtime_error(std::string("invalid ") + key + " value: " + value);
}

// A mod-relative author file. Links and junctions are refused like private assets.
std::string modFile(const std::wstring& modPath, const std::string& relative, std::size_t limit) {
    if (!resourcePath(relative) || !lower(relative).ends_with(".lua") || relative.front() == '.')
        throw std::runtime_error("author file must be a relative .lua path inside the mod: " + relative);
    std::wstring path = modPath;
    std::size_t at{};
    while (at <= relative.size()) {
        const auto slash = relative.find('/', at);
        const auto part = relative.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
        path += L"\\" + std::wstring(part.begin(), part.end());
        const auto flags = GetFileAttributesW(path.c_str());
        if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("author file missing or behind a link: " + relative);
        if (slash == std::string::npos) break;
        at = slash + 1;
    }
    const auto handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot open author file: " + relative);
    LARGE_INTEGER size{};
    std::string bytes;
    bool ok = GetFileSizeEx(handle, &size) && size.QuadPart >= 0 && static_cast<unsigned long long>(size.QuadPart) <= limit;
    if (ok && size.QuadPart) {
        bytes.resize(static_cast<std::size_t>(size.QuadPart));
        DWORD read{};
        ok = ReadFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr) && read == bytes.size();
    }
    CloseHandle(handle);
    if (!ok) throw std::runtime_error("author file unreadable or larger than " + std::to_string(limit >> 10) + " KiB: " + relative);
    if (bytes.starts_with("\x1bLua") || bytes.find('\0') != std::string::npos)
        throw std::runtime_error("author Lua must be source text, not bytecode: " + relative);
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0, 3);  // UTF-8 byte-order mark from common editors.
    return bytes;
}
// Data-only author table: only the named globals, each a table.
std::string dataFile(const std::wstring& modPath, const std::string& relative, std::initializer_list<std::string_view> allowed) {
    if (relative.empty()) return {};
    auto source = modFile(modPath, relative, 1u << 20);
    data::Globals globals;
    try { globals = data::parseText(source); }
    catch (const std::exception& error) { throw std::runtime_error(relative + " is not a data-only Lua table: " + error.what()); }
    std::string names;
    for (const auto name : allowed) names += (names.empty() ? "" : ", ") + std::string(name);
    for (const auto& [name, value] : globals.fields)
        if (std::find(allowed.begin(), allowed.end(), name) == allowed.end() || !value.isTable())
            throw std::runtime_error(relative + " may only assign the tables " + names + ", not " + name);
    if (globals.fields.empty() || !globals.indices.empty() || !globals.flags.empty())
        throw std::runtime_error(relative + " assigns none of the tables " + names);
    return source;
}

// Unknown keys are refused. Settings of the Disney Infinity 1.0 loader are only reported, so its mods can be tried.
void checkKeys(const Fields& fields, std::initializer_list<std::string_view> known, const char* where, std::string& old) {
    // Settings of the Disney Infinity 1.0 loader whose job DI2's Lua tool tables do.
    constexpr std::string_view di1Only[] = {"itemcontrolsource", "propcontrolsource", "itemdisplayname", "propdisplayname",
        "abilitydisplayname", "itemweaponsource", "itemtooldna", "itemtoolscript", "itemprojectileradius", "itemprojectilespeed",
        "itemprojectilelifetime", "itemprojectiledamage", "itemprojectilescale"};
    for (const auto& [name, _] : fields) {
        const auto key = lower(name);
        if (std::find(known.begin(), known.end(), key) != known.end()) continue;
        if (std::find(std::begin(di1Only), std::end(di1Only), key) != std::end(di1Only))
        {
            old += (old.empty() ? "" : ", ") + name;
            continue;
        }
        throw std::runtime_error(std::string("unknown ") + where + " key: " + name);
    }
}

CustomGameplay gameplaySection(const std::wstring& file, const std::string& source, std::string& old) {
    const auto fields = section(file, L"Character.Gameplay");
    checkKeys(fields, {"item", "prop", "jumpmode", "powerup", "ability", "ability2", "inventorysource", "inventoryexclude", "tools",
        "skilltree", "audio", "aimoffset", "preloadactors", "preloadincludes", "preloadfiles"}, "Character.Gameplay", old);
    CustomGameplay result;
    if (source.empty()) {
        if (!fields.empty() || !section(file, L"Character.Stats").empty())
            throw std::runtime_error("[Character.Gameplay] and [Character.Stats] need [Character] Source");
        return result;
    }
    // Source names a native actor row, or a DNA file for a character without one.
    if (lower(source).ends_with(".dnax")) {
        if (!resourcePath(source)) throw std::runtime_error("Source must be a relative .dnax path or an actor name");
        result.sourceDna = source;
    } else {
        if (source.empty() || source.size() > 63 || !label(source, 63)) throw std::runtime_error("Source must be a relative .dnax path or an actor name");
        result.sourceActor = source;
    }
    for (unsigned i = 0; i < SlotCount; ++i) {
        result.start[i] = get(fields, lower(toolSettings[i]));
        if (!result.start[i].empty() && !identifier(result.start[i])) throw std::runtime_error(std::string("invalid tool for ") + toolSettings[i]);
    }
    result.inventorySource = get(fields, "inventorysource");
    result.skillTree = get(fields, "skilltree");
    result.audio = get(fields, "audio");
    for (const auto* name : {&result.inventorySource, &result.skillTree})
        if (!name->empty() && !identifier(*name)) throw std::runtime_error("InventorySource, SkillTree and Audio must be names: " + *name);
    if (!result.audio.empty() && !audioIdentifier(result.audio))
        throw std::runtime_error("InventorySource, SkillTree and Audio must be names: " + result.audio);
    result.inventoryExclude = list(get(fields, "inventoryexclude"));
    result.tools = list(get(fields, "tools"));
    for (const auto* names : {&result.inventoryExclude, &result.tools})
        for (const auto& name : *names) if (!identifier(name)) throw std::runtime_error("invalid tool name: " + name);
    for (const auto& name : result.inventoryExclude)
        if (lower(name).ends_with("_none")) throw std::runtime_error("InventoryExclude must keep the empty tool of each group: " + name);
    if (const auto aim = get(fields, "aimoffset"); !aim.empty()) {
        std::array<double, 3> parsed{};
        std::size_t at{};
        for (unsigned i = 0; i < 3; ++i) {
            const auto end = i < 2 ? aim.find(',', at) : aim.size();
            if (end == std::string::npos) throw std::runtime_error("AimOffset needs three numbers");
            auto part = aim.substr(at, end - at);
            while (!part.empty() && part.front() == ' ') part.erase(part.begin());
            while (!part.empty() && part.back() == ' ') part.pop_back();
            parsed[i] = number(part, -10, 10, "AimOffset");
            at = end + 1;
        }
        result.aimOffset = parsed;
    }
    result.preloadActors = list(get(fields, "preloadactors"));
    result.preloadIncludes = list(get(fields, "preloadincludes"));
    result.preloadFiles = list(get(fields, "preloadfiles"));
    for (const auto& file_ : result.preloadFiles) {
        const auto split = file_.find('|');
        const auto kind = file_.substr(0, split);
        bool known{};
        for (const std::string_view name : {"DNA", "Script", "Entity", "Cho", "Audio", "AnimTreeProject", "BehaviorMap", "MaterialBundle", "FlashImg", "AssetFile"})
            known = known || kind == name;
        const auto target = split == std::string::npos ? std::string_view{} : std::string_view(file_).substr(split + 1);
        const auto colon = kind == "Audio" ? target.find(':') : std::string_view::npos;
        const bool validTarget = colon == std::string_view::npos ? resourcePath(target)
            : resourcePath(target.substr(0, colon)) && identifier(target.substr(colon + 1));
        if (split == std::string::npos || !known || !validTarget)
            throw std::runtime_error("PreloadFiles entries are Kind|path, for example Cho|avatarspawn_deathfall: " + file_);
    }
    for (const auto& [name, value] : section(file, L"Character.Stats")) {
        if (!identifier(name)) throw std::runtime_error("invalid stat name: " + name);
        (void)number(value, -100000, 100000, name);
        result.stats.emplace_back(name, value);
    }
    return result;
}

std::string playsets(const std::string& value) {
    std::string result;
    for (const auto& name : list(value)) {
        const auto key = lower(name);
        if (key == "toybox" || key == "rumpusroom") continue;  // Every figure works in Toy Boxes.
        std::string_view found;
        for (const std::string_view world : {"Avengers", "SpiderMan", "Guardians"}) if (lower(world) == key) found = world;
        if (found.empty()) throw std::runtime_error("Playset entries are ToyBox, Avengers, SpiderMan and Guardians: " + name);
        result += (result.empty() ? "" : ",") + std::string(found);
    }
    return result;
}

void validate(const CustomFigure& figure) {
    if (figure.sku < firstCustomSku || figure.sku > lastCustomSku) throw std::runtime_error("SkuId must be an integer in 1000200..1999999");
    if (!identifier(figure.name)) throw std::runtime_error("Name must be 1..63 letters, digits or _");
    if (!identifier(figure.gateway) || !lower(figure.gateway).starts_with("lcr_"))
        throw std::runtime_error("Gateway must be an identifier that starts with LCR_");
    // The game creates the actor by the registry name, so a different actor could not spawn.
    if (lower(figure.actor) != lower(figure.gateway)) throw std::runtime_error("Actor must match Gateway");
    if (stockFigure(figure.name)) throw std::runtime_error("Name belongs to a shipped figure");
    if (!figure.baseCharacter.empty() && !stockFigure(figure.baseCharacter)) throw std::runtime_error("BaseCharacter must name a shipped figure");
    if (!label(figure.displayName, 255) || !label(figure.description, 1024, true)) throw std::runtime_error("invalid DisplayName or Description");
    if (!label(figure.series, 255, true) || (figure.series.starts_with('@') && !identifier(figure.series.substr(1))))
        throw std::runtime_error("Series must be text or @ followed by a text key");
    if (const auto position = lower(figure.portalPosition); !position.empty() && position != "first" && position != "last") {
        const auto colon = position.find(':');
        const auto where = position.substr(0, colon);
        if (colon == std::string::npos || (where != "after" && where != "before") || !identifier(position.substr(colon + 1)))
            throw std::runtime_error("PortalPosition must be first, last, after:<Gateway or Name> or before:<Gateway or Name>");
    }
}

constexpr std::array<uint8_t, 16> kKey = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
const uint8_t kSbox[256] = {
    0x63,0x7C,0x77,0x7B,0xF2,0x6B,0x6F,0xC5,0x30,0x01,0x67,0x2B,0xFE,0xD7,0xAB,0x76,
    0xCA,0x82,0xC9,0x7D,0xFA,0x59,0x47,0xF0,0xAD,0xD4,0xA2,0xAF,0x9C,0xA4,0x72,0xC0,
    0xB7,0xFD,0x93,0x26,0x36,0x3F,0xF7,0xCC,0x34,0xA5,0xE5,0xF1,0x71,0xD8,0x31,0x15,
    0x04,0xC7,0x23,0xC3,0x18,0x96,0x05,0x9A,0x07,0x12,0x80,0xE2,0xEB,0x27,0xB2,0x75,
    0x09,0x83,0x2C,0x1A,0x1B,0x6E,0x5A,0xA0,0x52,0x3B,0xD6,0xB3,0x29,0xE3,0x2F,0x84,
    0x53,0xD1,0x00,0xED,0x20,0xFC,0xB1,0x5B,0x6A,0xCB,0xBE,0x39,0x4A,0x4C,0x58,0xCF,
    0xD0,0xEF,0xAA,0xFB,0x43,0x4D,0x33,0x85,0x45,0xF9,0x02,0x7F,0x50,0x3C,0x9F,0xA8,
    0x51,0xA3,0x40,0x8F,0x92,0x9D,0x38,0xF5,0xBC,0xB6,0xDA,0x21,0x10,0xFF,0xF3,0xD2,
    0xCD,0x0C,0x13,0xEC,0x5F,0x97,0x44,0x17,0xC4,0xA7,0x7E,0x3D,0x64,0x5D,0x19,0x73,
    0x60,0x81,0x4F,0xDC,0x22,0x2A,0x90,0x88,0x46,0xEE,0xB8,0x14,0xDE,0x5E,0x0B,0xDB,
    0xE0,0x32,0x3A,0x0A,0x49,0x06,0x24,0x5C,0xC2,0xD3,0xAC,0x62,0x91,0x95,0xE4,0x79,
    0xE7,0xC8,0x37,0x6D,0x8D,0xD5,0x4E,0xA9,0x6C,0x56,0xF4,0xEA,0x65,0x7A,0xAE,0x08,
    0xBA,0x78,0x25,0x2E,0x1C,0xA6,0xB4,0xC6,0xE8,0xDD,0x74,0x1F,0x4B,0xBD,0x8B,0x8A,
    0x70,0x3E,0xB5,0x66,0x48,0x03,0xF6,0x0E,0x61,0x35,0x57,0xB9,0x86,0xC1,0x1D,0x9E,
    0xE1,0xF8,0x98,0x11,0x69,0xD9,0x8E,0x94,0x9B,0x1E,0x87,0xE9,0xCE,0x55,0x28,0xDF,
    0x8C,0xA1,0x89,0x0D,0xBF,0xE6,0x42,0x68,0x41,0x99,0x2D,0x0F,0xB0,0x54,0xBB,0x16
};
const uint8_t kRcon[10] = {0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1B,0x36};

// Doubling in GF(2^8): a shift, then the field's reduction polynomial when
// the high bit carried out.
uint8_t xtime(uint8_t a)
{
    return static_cast<uint8_t>((a << 1) ^ ((a & 0x80) ? 0x1B : 0x00));
}

// Multiplication in GF(2^8), by doubling and adding. Only used for the small
// MixColumns constants, so the loop is short.
uint8_t mul(uint8_t a, uint8_t b)
{
    uint8_t r = 0;
    while (b) {
        if (b & 1)
            r ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return r;
}

using RoundKeys = std::array<std::array<uint8_t, 16>, 11>;

// FIPS-197 key schedule: 44 words derived from the 128-bit key, regrouped as
// eleven round keys.
RoundKeys expandKey()
{
    uint8_t w[44][4];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            w[i][j] = kKey[i * 4 + j];

    for (int i = 4; i < 44; ++i) {
        uint8_t t[4] = { w[i - 1][0], w[i - 1][1], w[i - 1][2], w[i - 1][3] };
        if (i % 4 == 0) {
            uint8_t tmp = t[0];
            t[0] = kSbox[t[1]];
            t[1] = kSbox[t[2]];
            t[2] = kSbox[t[3]];
            t[3] = kSbox[tmp];
            t[0] ^= kRcon[i / 4 - 1];
        }
        for (int j = 0; j < 4; ++j)
            w[i][j] = w[i - 4][j] ^ t[j];
    }

    RoundKeys rk{};
    for (int r = 0; r < 11; ++r)
        for (int c = 0; c < 4; ++c)
            for (int j = 0; j < 4; ++j)
                rk[r][c * 4 + j] = w[r * 4 + c][j];
    return rk;
}

// The schedule, expanded once. The key never varies, so neither does this.
const RoundKeys& roundKeys()
{
    static const RoundKeys rk = expandKey();
    return rk;
}

// One AES-128 block, encrypted in place. Encryption only -- nothing here ever
// needs to read a slot back.
void encryptBlock(uint8_t s[16])
{
    const RoundKeys& rk = roundKeys();

    for (int i = 0; i < 16; ++i)
        s[i] ^= rk[0][i];

    for (int round = 1; round <= 10; ++round) {
        for (int i = 0; i < 16; ++i)
            s[i] = kSbox[s[i]];

        // ShiftRows on the column-major state of FIPS-197.
        uint8_t t[16];
        for (int i = 0; i < 16; ++i)
            t[i] = s[(i + (i % 4) * 4) % 16];
        std::memcpy(s, t, 16);

        if (round != 10) {
            for (int c = 0; c < 4; ++c) {
                uint8_t* col = s + c * 4;
                uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
                col[0] = static_cast<uint8_t>(mul(a0, 2) ^ mul(a1, 3) ^ a2 ^ a3);
                col[1] = static_cast<uint8_t>(a0 ^ mul(a1, 2) ^ mul(a2, 3) ^ a3);
                col[2] = static_cast<uint8_t>(a0 ^ a1 ^ mul(a2, 2) ^ mul(a3, 3));
                col[3] = static_cast<uint8_t>(mul(a0, 3) ^ a1 ^ a2 ^ mul(a3, 2));
            }
        }

        for (int i = 0; i < 16; ++i)
            s[i] ^= rk[round][i];
    }
}

std::string encryptTagged(std::uint8_t tag, std::string_view payload, std::uint32_t row, bool category = false) {
    std::string data(1, static_cast<char>(tag));
    data.append(payload);
    const auto pad = static_cast<char>(16 - data.size() % 16);
    data.append(static_cast<unsigned char>(pad), pad);
    std::uint8_t previous[16]{};
    if (!category) {
        constexpr char iv[] = "0123456789012345";
        for (unsigned i = 0; i < 16; ++i)
            previous[i] = static_cast<std::uint8_t>(iv[i]) ^ static_cast<std::uint8_t>(row >> ((i % 4) * 8));
    }
    for (std::size_t offset = 0; offset < data.size(); offset += 16) {
        std::uint8_t block[16];
        for (unsigned i = 0; i < 16; ++i) block[i] = static_cast<std::uint8_t>(data[offset + i]) ^ previous[i];
        encryptBlock(block);
        std::memcpy(previous, block, 16);
        std::memcpy(data.data() + offset, block, 16);
    }
    return data;
}
}

const std::vector<StockFigure>& stockFigures() {
    // The registry in its shipped order. biped: has a Toy Box actor, a tool set and a complete
    // player animation list, so it can serve as a template. Cars and the unfinished ones cannot.
    static const std::vector<StockFigure> figures = {
        {"AVG_CaptainAmerica", 1000100, true}, {"AVG_Hulk", 1000101, true}, {"AVG_IronMan", 1000102, true},
        {"AVG_Thor", 1000103, true}, {"GOG_Groot", 1000104, true}, {"GOG_RocketRaccoon", 1000105, true},
        {"GOG_StarLord", 1000106, true}, {"SPD_Spiderman", 1000107, true}, {"SPD_NickFury", 1000108, true},
        {"AVG_BlackWidow", 1000109, true}, {"AVG_Hawkeye", 1000110, true}, {"GOG_Drax", 1000111, true},
        {"GOG_Gamora", 1000112, true}, {"SPD_IronFist", 1000113, true}, {"SPD_Nova", 1000114, true},
        {"SPD_Venom", 1000115, true}, {"TB_DonaldDuck", 1000116, true}, {"AL_Aladdin", 1000117, true},
        {"LAS_Stitch", 1000118, true}, {"BRV_Merida", 1000119, true}, {"TB_Tinkerbell", 1000120, true},
        {"MAL_Maleficent", 1000121, true}, {"BHS_Hiro", 1000122, true}, {"BHS_Baymax", 1000123, true},
        {"AVG_Loki", 1000124, true}, {"GOG_Ronan", 1000125, true}, {"SPD_GreenGoblin", 1000126, true},
        {"AVG_Falcon", 1000127, true}, {"GOG_Yondu", 1000128, true}, {"AL_Jasmine", 1000129, true},
        {"AVG_IronMan_Mark42", 1000130, true}, {"AVG_Hulk_Grey", 1000131, true}, {"AVG_CaptainAmerica_WWII", 1000132, true},
        {"AVG_Falcon_Movie", 1000133, true}, {"SPD_Spiderman_Black", 1000134, true}, {"SPD_IronFist_Immortal", 1000135, true},
        {"GOG_Gamora_Armor", 1000136, true}, {"TB_DonaldDuck_Musketeer", 1000137, true}, {"AL_Aladdin_PrinceAli", 1000138, true},
        {"AV_MrIncredible_GloryDays", 1000139, true}, {"PIR_JackSparrow_Cursed", 1000140, true}, {"NBC_JackSkellington_Sandy", 1000141, false},
        {"AVG_AntMan", 1000142, false}, {"AVG_IronPatriot", 1000143, true}, {"AVG_CaptainMarvel", 1000144, false},
        {"AVG_Sif", 1000145, false}, {"SPD_WhiteTiger", 1000146, false}, {"AVG_WinterSoldier", 1000147, true},
        {"BHS_Baymax_MarkOne", 1000148, true}, {"TRN_Sam", 1000150, true}, {"TRN_Quorra", 1000151, true},
        {"TRN_Clu", 1000152, true}, {"AV_Buzz", 1000008, true}, {"AV_Woody", 1000016, true},
        {"AV_Jessie", 1000009, true}, {"LR_LoneRanger", 1000004, true}, {"LR_Tonto", 1000005, true},
        {"AV_McQueen", 1000006, false}, {"AV_Mater", 1000017, false}, {"AV_Cars_Francesco", 1000020, false},
        {"AV_Holly", 1000007, false}, {"PIR_JackSparrow", 1000003, true}, {"PIR_Barbossa", 1000012, true},
        {"PIR_DavyJones", 1000013, true}, {"AV_MrIncredible", 1000001, true}, {"AV_ElastiGirl", 1000011, true},
        {"AV_Dash", 1000018, true}, {"AV_Violet", 1000019, true}, {"AV_Syndrome", 1000015, true},
        {"MU_Sully", 1000002, true}, {"MU_Mike", 1000010, true}, {"MU_Randall", 1000014, true},
        {"TB_MickeyMouse", 1000021, true}, {"NBC_JackSkellington", 1000022, true}, {"TAN_Rapunzel", 1000023, true},
        {"FRO_Anna", 1000024, true}, {"FRO_Elsa", 1000025, true}, {"WR_Ralph", 1000028, true},
        {"WR_Vanellope", 1000029, true}, {"PNF_Perry", 1000027, true}, {"PNF_Phineas", 1000026, true},
        {"AV_MrIncredibleInfinite", 1000030, true}, {"PIR_JackSparrowInfinite", 1000031, true}, {"MU_SullyInfinite", 1000032, true},
        {"AV_McQueenInfinite", 1000033, false}, {"LR_LoneRangerInfinite", 1000034, true}, {"AV_BuzzInfinite", 1000035, true},
        {"PNF_PerryInfinite", 1000036, true}, {"TB_MickeyMouseInfinite", 1000037, true}, {"AV_Buzz_Glow", 1000038, true}
    };
    return figures;
}
const StockFigure* stockFigure(std::string_view gateway) {
    const auto key = lower(gateway);
    for (const auto& figure : stockFigures()) if (lower(figure.gateway) == key) return &figure;
    return nullptr;
}
bool templateFigure(std::string_view gateway) {
    const auto* figure = stockFigure(gateway);
    return figure && figure->biped;
}

bool carFigure(std::string_view gateway) {
    for (const std::string_view name : {"AV_McQueen", "AV_Mater", "AV_Cars_Francesco", "AV_Holly", "AV_McQueenInfinite"})
        if (lower(name) == lower(gateway)) return true;
    return false;
}

std::vector<CustomFigure> loadCustomFigures(const std::vector<mods::Mod>& mods, std::vector<std::string>& messages) {
    std::vector<CustomFigure> result;
    std::set<std::uint32_t> skus;
    std::set<std::string> names;
    for (const auto& mod : mods) {
        try {
            const auto file = mod.path + L"\\mod.ini";
            const auto fields = section(file, L"Character");
            if (fields.empty()) continue;
            if (result.size() >= maximumFigures) throw std::runtime_error("at most 64 custom figures are supported");
            for (const auto& [name, _] : fields) {
                const auto key = lower(name);
                bool known{};
                for (const std::string_view setting : {"skuid", "name", "gateway", "actor", "basecharacter", "displayname", "description",
                    "icon", "playset", "assetdirectory", "source", "template", "body", "animations", "animationtemplate", "dna",
                    "dnascript", "tooldata", "skilldata", "series", "portalposition", "exportassets"}) known = known || key == setting;
                if (key == "animationdonors") messages.push_back("Custom figure " + mod.folder +
                    ": AnimationDonors is not needed; every DI2 template has all shared animations");
                else if (!known) messages.push_back("Custom figure " + mod.folder + ": unknown Character key ignored: " + name);
            }
            CustomFigure figure;
            figure.folder = mod.folder;
            figure.modPath = mod.path;
            figure.name = get(fields, "name");
            if (!identifier(figure.name)) throw std::runtime_error("Name must be 1..63 letters, digits or _");
            const auto skuText = get(fields, "skuid");
            if (skuText.empty()) figure.sku = defaultFigureSku(figure.name);
            else if (skuText.size() != 7 || !std::all_of(skuText.begin(), skuText.end(), [](char ch) { return ch >= '0' && ch <= '9'; }))
                throw std::runtime_error("SkuId must be an integer in 1000200..1999999");
            else figure.sku = static_cast<std::uint32_t>(std::stoul(skuText));
            figure.gateway = get(fields, "gateway", lower(figure.name).starts_with("lcr_") ? figure.name : "LCR_" + figure.name);
            figure.actor = get(fields, "actor", figure.gateway);
            figure.baseCharacter = get(fields, "basecharacter");
            figure.displayName = get(fields, "displayname", figure.name);
            figure.description = get(fields, "description");
            figure.series = get(fields, "series");
            figure.portalPosition = get(fields, "portalposition");
            figure.icon = get(fields, "icon");
            figure.hudIcon = "ui/icons/hud_playericons_" + lower(figure.gateway);
            figure.playset = playsets(get(fields, "playset"));
            const auto source = get(fields, "source");
            if (source.empty()) throw std::runtime_error("Source must name a native actor or a .dnax file");
            std::string old;
            figure.gameplay = gameplaySection(file, source, old);
            if (!old.empty()) messages.push_back("Custom figure " + mod.folder + ": ignored settings of Disney Infinity 1.0: " + old + ". In 2.0 describe a tool in a ToolData file");
            for (const auto* name : {L"Character.Audio", L"Character.Voice"}) if (!section(file, name).empty())
                messages.push_back("Custom figure " + mod.folder + ": [" + utf8(name) + "] is not supported in 2.0 and is ignored");
            auto& gameplay = figure.gameplay;
            gameplay.templateFigure = get(fields, "template");
            gameplay.animationTemplate = get(fields, "animationtemplate");
            for (const auto* name : {&gameplay.templateFigure, &gameplay.animationTemplate})
                if (!name->empty() && !templateFigure(*name) && !carFigure(*name))
                    throw std::runtime_error("Template and AnimationTemplate must name a shipped figure, for example AV_Buzz, or AV_Holly for a car: " + *name);
            gameplay.body = choice<BodyMode>(fields, "body", {{"auto", BodyMode::Auto}, {"source", BodyMode::Source}, {"template", BodyMode::Template}});
            gameplay.animations = choice<AnimationMode>(fields, "animations", {{"auto", AnimationMode::Auto},
                {"source", AnimationMode::Source}, {"complete", AnimationMode::Complete}, {"template", AnimationMode::Template}});
            gameplay.dnaOverlay = dataFile(mod.path, get(fields, "dna"), {"DNA", "Remove"});
            gameplay.toolOverlay = dataFile(mod.path, get(fields, "tooldata"), {"ToolSetTable", "MunitionsTable"});
            gameplay.skillOverlay = dataFile(mod.path, get(fields, "skilldata"), {"ProgressionTable"});
            if (const auto path = get(fields, "dnascript"); !path.empty()) gameplay.dnaScript = modFile(mod.path, path, 4u << 20);
            for (const auto& [key, text] : section(file, L"Character.Text")) {
                if (!identifier(key) || !lower(key).starts_with("lcr_")) throw std::runtime_error("[Character.Text] keys must start with LCR_: " + key);
                if (!label(text, 1024)) throw std::runtime_error("invalid text for " + key);
                figure.texts.push_back({key, text});
            }
            figure.assetDirectory = get(fields, "assetdirectory");
            if (figure.assetDirectory.empty()) for (const auto* name : {"character-assets", "files"}) {
                const std::string folder = name;
                const auto flags = GetFileAttributesW((mod.path + L"\\" + std::wstring(folder.begin(), folder.end())).c_str());
                if (flags == INVALID_FILE_ATTRIBUTES || !(flags & FILE_ATTRIBUTE_DIRECTORY)) continue;
                figure.assetDirectory = folder;
                messages.push_back("Custom figure " + mod.folder + ": using its folder " + folder + " (AssetDirectory is not set)");
                break;
            }
            if (!figure.assetDirectory.empty() && (!resourcePath(figure.assetDirectory) || lower(figure.assetDirectory) == "assets" ||
                lower(figure.assetDirectory).starts_with("assets/") || figure.assetDirectory.front() == '.' || figure.assetDirectory.ends_with('/')))
                throw std::runtime_error("AssetDirectory must be a relative mod folder outside the global assets folder");
            const auto wanted = get(fields, "exportassets", "0");
            if (wanted != "0" && wanted != "1") throw std::runtime_error("ExportAssets must be 0 or 1");
            figure.exportAssets = wanted == "1";
            validate(figure);
            if (skus.contains(figure.sku) || names.contains(lower(figure.name)) || names.contains(lower(figure.gateway)))
                throw std::runtime_error(std::string("duplicate SkuId, Name or Gateway") +
                    (skuText.empty() && skus.contains(figure.sku) ? " (the SkuId made from Name is taken; set SkuId)" : ""));
            // Published only after all checks, so a rejected mod never reserves an identity.
            skus.insert(figure.sku); names.insert(lower(figure.name)); names.insert(lower(figure.gateway));
            messages.push_back("Custom figure " + mod.folder + ": configured " + figure.name + " (SkuId " + std::to_string(figure.sku) + ")");
            result.push_back(std::move(figure));
        } catch (const std::exception& error) {
            messages.push_back("Custom figure " + mod.folder + ": REJECTED: " + error.what());
        }
    }
    return result;
}

std::string encryptFigureString(std::string_view value, std::uint32_t row) { return encryptTagged(2, value, row); }
std::string encryptFigureNumber(double value, std::uint32_t row) {
    char bytes[8];
    std::memcpy(bytes, &value, 8);
    return encryptTagged(1, std::string_view(bytes, 8), row);
}
std::string_view customFigureGatewayMarker() {
    static const std::string key = encryptTagged(2, "Category1", 0, true);
    return key;
}

std::string customFigureGatewayPatch(const std::vector<CustomFigure>& figures) {
    if (figures.empty()) return {};
    if (figures.size() > maximumFigures) throw std::runtime_error("too many custom figures");
    for (const auto& figure : figures) validate(figure);
    // A field is encrypted for its row, so every row a figure could take is prepared: the first
    // free one depends on other mods that add rows.
    const auto first = stockRows + 1, last = maximumRows;
    std::string source = R"lua(local _, _, log, environment = ...
if LiteralCrab.has('ResetCustomFigures') then LiteralCrab.ResetCustomFigures() end
local rows = environment[)lua" + mods::luaQuote(customFigureGatewayMarker()) + R"lua(]
if type(rows) ~= 'table' then log('SKIPPED: figure registry not found'); return end
local count = #rows
if count < )lua" + std::to_string(stockRows) + " or count > " + std::to_string(maximumRows) + R"lua( then log('SKIPPED: unexpected figure registry size ' .. count); return end
for index = 1, count do if type(rows[index]) ~= 'table' then log('SKIPPED: unexpected figure registry shape'); return end end
local ids, figures = {}, {}
)lua";
    source += "ids = {\n";
    for (std::uint32_t row = 1; row <= last; ++row) source += mods::luaQuote(encryptFigureString("id", row)) + ",\n";
    source += "}\n";
    for (const auto& figure : figures) {
        source += "figures[#figures+1] = {sku='" + std::to_string(figure.sku) + "', label=" + mods::luaQuote(figure.name) + ", first=" +
            std::to_string(first) + ", ids={\n";
        for (std::uint32_t row = 1; row <= last; ++row) source += mods::luaQuote(encryptFigureNumber(figure.sku, row)) + ",\n";
        source += "}, rows={\n";
        for (std::uint32_t row = first; row <= last; ++row) {
            const auto field = [&](const char* name, const std::string& value) {
                source += "[" + mods::luaQuote(encryptFigureString(name, row)) + "]=" + mods::luaQuote(value) + ",";
            };
            source += "{";
            field("id", encryptFigureNumber(figure.sku, row));
            field("name", encryptFigureString(figure.gateway, row));
            field("displayName", encryptFigureString("IGP_" + figure.gateway, row));
            if (!figure.playset.empty()) field("playset", encryptFigureString(figure.playset, row));
            // Edition and tag layout of the 2.0 figures. ugcFilter and keysum are optional.
            field("sku", encryptFigureNumber(2, row));
            field("version", encryptFigureNumber(2, row));
            source += "},\n";
        }
        source += "}}\n";
    }
    source += R"lua(for _, figure in ipairs(figures) do
    local found, conflict = false, false
    for index = 1, #rows do
        if rows[index][ids[index]] == figure.ids[index] then
            found = true
            for key, value in pairs(figure.rows[index - figure.first + 1] or {[1] = 0}) do
                if rows[index][key] ~= value then conflict = true end
            end
        end
    end
    local index = #rows + 1
    local row = figure.rows[index - figure.first + 1]
    if conflict then
        found = false
        log('SKIPPED: another figure already uses the SkuId of ' .. figure.label)
    elseif found then log('UNCHANGED: ' .. figure.label .. ' is already registered')
    elseif not row then log('SKIPPED: the figure registry is full: ' .. figure.label)
    else
        rows[index] = row
        log('ADDED: ' .. figure.label .. ' as registry row ' .. index)
        found = true
    end
    if found and LiteralCrab.has('MarkCustomFigureReady') then LiteralCrab.MarkCustomFigureReady(figure.sku) end
end
)lua";
    return source;
}

std::uint32_t defaultFigureSku(std::string_view name) {
    std::uint32_t hash = 2166136261u;
    for (const auto ch : lower(name)) { hash ^= static_cast<unsigned char>(ch); hash *= 16777619u; }
    return firstCustomSku + hash % (lastCustomSku - firstCustomSku + 1);
}
}
