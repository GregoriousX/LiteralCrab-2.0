// SPDX-License-Identifier: GPL-3.0-only
#include "characters/character_assets.hpp"
#include "characters/lua_data.hpp"
#include "characters/native_catalog.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>

namespace crabe::di2 {
namespace {
std::string lower(std::string_view value) { return lowerPath(value); }
bool safePath(std::string_view path) {
    if (path.empty() || path.front() == '/' || path.back() == '/' || path.find("..") != path.npos ||
        path.find("//") != path.npos) return false;
    return std::all_of(path.begin(), path.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '/' || c == '_' || c == '-' || c == '.';
    });
}
std::uint32_t word(std::string_view data, std::size_t at) {
    if (at > data.size() || data.size() - at < 4) throw std::runtime_error("truncated private texture bundle");
    std::uint32_t value{}; std::memcpy(&value, data.data() + at, 4); return value;
}
std::string textureHash(std::string_view namespaceKey, std::string_view path, std::string_view data) {
    std::uint64_t hash = 14695981039346656037ull;
    const auto update = [&](std::string_view value) { for (unsigned char c : value) { hash ^= c; hash *= 1099511628211ull; } };
    update("LiteralCrab private texture:"); update(namespaceKey); update(path); update(data);
    std::string bytes(8, '\0');
    for (unsigned i = 0; i < 8; ++i) bytes[i] = static_cast<char>(hash >> (i * 8));
    return bytes;
}
std::string hex(std::string_view data) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    for (unsigned char c : data) { result += digits[c >> 4]; result += digits[c & 15]; }
    return result;
}
std::string unhex(std::string_view text) {
    if (text.size() != 16) throw std::runtime_error("private texture filename must contain its 16-digit hash");
    const auto nibble = [](char c) -> unsigned {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        throw std::runtime_error("invalid private texture hash");
    };
    std::string result;
    for (unsigned i = 0; i < 16; i += 2) result += static_cast<char>((nibble(text[i]) << 4) | nibble(text[i + 1]));
    return result;
}
// MATP v2 stores shader names, material names, shader indices and cache keys in
// separate arrays. A malformed shader index reaches an unchecked native pointer
// dereference. Validate metadata before publishing private resources; parameter
// blocks remain opaque because their sizes are supplied by the native shader.
void validateMaterials(std::string_view data) {
    const auto invalid=[] { throw std::runtime_error("invalid private MATP v2 metadata"); };
    if (data.size()<20 || word(data,4)!=2) invalid();
    const auto materials=word(data,12), shaders=word(data,16);
    if (materials>65535 || shaders>65535 || materials>data.size()/2 || shaders>data.size()/2) invalid();
    std::size_t at=20;
    // Shipped bundles may leave a material unnamed (PIR_Tia_Dalma); shader
    // names select native shaders and must be present.
    const auto strings=[&](unsigned count,bool allowEmpty) {
        for (unsigned i=0;i<count;++i) {
            const auto end=data.find('\0',at);
            if (end==data.npos || (end==at && !allowEmpty) || end-at>255) invalid();
            for (auto p=at;p<end;++p) if (static_cast<unsigned char>(data[p])<32 ||
                static_cast<unsigned char>(data[p])>126) invalid();
            at=end+1;
        }
    };
    strings(shaders,false);
    at=(at+3)&~std::size_t(3);
    if (at>data.size() || data.size()-at<4 || word(data,at)!=materials) invalid();
    at+=4;strings(materials,true);at=(at+1)&~std::size_t(1);
    if (at>data.size() || materials*2ull>data.size()-at) invalid();
    for (unsigned i=0;i<materials;++i) {
        const auto p=at+i*2;
        const unsigned shader=static_cast<unsigned char>(data[p]) |
            (static_cast<unsigned char>(data[p+1])<<8);
        if (shader>=shaders) invalid();
    }
    at=(at+materials*2ull+3)&~std::size_t(3);
    if (at>data.size() || materials*4ull>data.size()-at) invalid();
    at=(at+materials*4ull+15)&~std::size_t(15);
    if (at>data.size() || (materials && at==data.size())) invalid();
}
// textures/<16 digits>[_label].dds is the friendly spelling of the game's textures/<16 digits>.tbody.
std::string textureName(const std::string& path) {
    if (!path.starts_with("textures/") || !path.ends_with(".dds")) return path;
    const auto digits = path.substr(9, 16);
    if (path.size() < 29 || digits.find_first_not_of("0123456789abcdef") != digits.npos || (path[25] != '.' && path[25] != '_'))
        throw std::runtime_error("texture files are named textures/<16 digits>.dds, with an optional _label after the digits: " + path);
    return "textures/" + digits + ".tbody";
}
void checkTexture(const std::string& path, std::string_view data) {
    if (data.size() < 128 || data.substr(0, 4) != "DDS " || word(data, 4) != 124 || word(data, 76) != 32) throw std::runtime_error("not a DDS image: " + path);
    auto height = word(data, 12), width = word(data, 16);
    const auto flags = word(data, 80);
    const auto code = data.substr(84, 4);
    const bool blocks = (flags & 4) && (code == "DXT1" || code == "DXT3" || code == "DXT5");
    const bool rgb32 = !(flags & 4) && (flags & 0x40) && !word(data, 84) && word(data, 88) == 32;
    if (!blocks && !rgb32) throw std::runtime_error("save this texture as DXT1, DXT3, DXT5 or uncompressed 32-bit: " + path);
    if (!width || !height || width > 8192 || height > 8192) throw std::runtime_error("unsupported texture size: " + path);
    const auto levels = (std::max)(1u, word(data, 28));
    const auto blockBytes = code == "DXT1" ? 8u : 16u;
    std::size_t remaining = data.size() - 128;
    for (unsigned level = 0; level < levels; ++level) {
        const auto bytes = blocks ? ((width + 3) / 4) * ((height + 3) / 4) * blockBytes : width * height * 4;
        if (remaining < bytes) throw std::runtime_error("the texture file is cut off: " + path);
        remaining -= bytes;
        if (width == 1 && height == 1 && level + 1 < levels)
            throw std::runtime_error("too many texture mipmap levels: " + path);
        width = (std::max)(1u, width / 2);
        height = (std::max)(1u, height / 2);
    }
}
void rebindTextures(std::string& data, const std::map<std::string, std::string>& textures) {
    if (data.size() < 16 || data.substr(0, 4) != "BNDL" || word(data, 4) != 1 || word(data, 8) != data.size())
        throw std::runtime_error("private texture rebinding requires a BNDL v1 / TEXB v3 bundle");
    const auto chunks = word(data, 12);
    if (!chunks || chunks > (data.size()-16)/12) throw std::runtime_error("invalid private TEXB chunk count");
    std::size_t chunk=16;
    bool foundTable{};
    for (unsigned c=0;c<chunks;++c) {
        const auto size=word(data,chunk+8);
        if (size<12 || size>data.size()-chunk) throw std::runtime_error("invalid private TEXB chunk bounds");
        if (data.compare(chunk,4,"TEXB")==0) {
            if (size<20 || word(data,chunk+4)!=3) throw std::runtime_error("private texture rebinding requires TEXB v3");
            foundTable=true;
            const auto count=word(data,chunk+12), names=word(data,chunk+16);
            const auto entries=(chunk+20ull+names+3)&~3ull;
            const auto end=chunk+size;
            if (entries>end || count*12ull>end-entries) throw std::runtime_error("invalid private texture entries");
            for (unsigned i=0;i<count;++i) {
                const auto at=static_cast<std::size_t>(entries+i*12ull);
                // Model material bundles have a nameless TEXB table. Icon
                // bundles carry name offsets in the same 12-byte entries.
                if (names) {
                    const auto name=word(data,at+8);
                    if (name>=names || data.find('\0',chunk+20+name)>=chunk+20ull+names)
                        throw std::runtime_error("invalid private texture name");
                }
                if (const auto found=textures.find(data.substr(at,8));found!=textures.end()) data.replace(at,8,found->second);
            }
        } else if (data.compare(chunk,4,"MATP")==0) {
            validateMaterials(std::string_view(data).substr(chunk,size));
        }
        chunk+=size;
    }
    if (chunk!=data.size() || !foundTable) throw std::runtime_error("invalid private TEXB bundle extent");
}
void alias(ResourceAliases& aliases, std::string from, const std::string& to) {
    for (const auto& [key, value] : aliases) if (key == from) {
        if (value != to) throw std::runtime_error("ambiguous private resource alias: " + from);
        return;
    }
    aliases.emplace_back(std::move(from), to);
}
// Native scripts (.sx) hold a table of string literals. A replacement is appended and its table
// entry redirected, so instructions, indices and the existing strings keep their places.
constexpr std::string_view scriptHeader("SLNG\x0d\x10\0\0\x78\x56\x34\x12", 12);
void putWord(std::string& data, std::size_t at, std::uint32_t value) { std::memcpy(data.data() + at, &value, 4); }
std::string remapScript(std::string data, const ResourceAliases& aliases) {
    if (data.size() < 0x68 || std::string_view(data).substr(0, 12) != scriptHeader ||
        word(data, 12) != data.size()) throw std::runtime_error("unsupported private SLNG script");
    const auto count = word(data, 0x30);
    const auto list = 0x65ull + word(data, 0x64);
    if (!word(data, 0x64) || count > 65535 || list > data.size() || count * 4ull > data.size() - list)
        throw std::runtime_error("invalid private script literal table");
    for (unsigned i = 0; i < count; ++i) {
        const auto at = static_cast<std::size_t>(list + i * 4ull);
        const auto offset = word(data, at);
        if (!offset) continue;
        const auto start = at + 1ull + offset;
        if (start >= data.size()) throw std::runtime_error("invalid private script literal");
        const auto end = data.find('\0', static_cast<std::size_t>(start));
        if (end == data.npos) throw std::runtime_error("unterminated private script literal");
        const auto value = data.substr(static_cast<std::size_t>(start), end - static_cast<std::size_t>(start));
        if (value.find('/') == value.npos && value.find('\\') == value.npos) continue;
        const auto mapped = privateAssetPath(aliases, value);
        if (mapped == value) continue;
        putWord(data, at, static_cast<std::uint32_t>(data.size() - at - 1));
        data += mapped;
        data += '\0';
    }
    putWord(data, 12, static_cast<std::uint32_t>(data.size()));
    return data;
}
// DNA is a plain table in every shipped file and in a hand-written one. Its resource paths are
// redirected here; a file with code in it is served as the author wrote it.
std::string remapDna(std::string data, const ResourceAliases& aliases) {
    try {
        auto globals = data::evaluate(data);
        for (auto& [_, value] : globals.fields) remapAliases(value, aliases);
        std::string text = "-- LiteralCrab private DNA\n";
        for (const auto& [name, value] : globals.fields) text += name + "=" + data::literal(value) + "\n";
        return text;
    } catch (const std::exception&) { return data; }
}
}

void remapAliases(data::Value& value, const ResourceAliases& aliases) {
    if (value.isString()) {
        // Bare words are actor masks, identities and state names; only paths are resources.
        if (value.string.find('/') != std::string::npos || value.string.find('\\') != std::string::npos)
            value.string = privateAssetPath(aliases, value.string);
        return;
    }
    if (!value.isTable()) return;
    for (auto& [_, item] : value.table->fields) remapAliases(item, aliases);
    for (auto& [_, item] : value.table->indices) remapAliases(item, aliases);
}

void addGenerated(mods::AssetIndex& assets, std::string path, std::string bytes) {
    path = lowerPath(path);
    if (assets.member(path)) throw std::runtime_error("a mod already supplies the generated file " + path);
    mods::AssetMember member;
    member.name = std::move(path);
    member.generated = std::make_shared<const std::string>(std::move(bytes));
    const auto place = std::lower_bound(assets.members.begin(), assets.members.end(), member.name,
        [](const mods::AssetMember& item, const std::string& name) { return item.name < name; });
    assets.members.insert(place, std::move(member));
}

std::vector<std::string> bundleShaders(std::string_view data) {
    std::vector<std::string> result;
    if (data.size() < 16 || data.substr(0, 4) != "BNDL") return result;
    std::size_t chunk = 16;
    for (unsigned c = 0, chunks = word(data, 12); c < chunks; ++c) {
        const auto size = word(data, chunk + 8);
        if (size < 12 || size > data.size() - chunk) throw std::runtime_error("invalid material bundle");
        const auto part = data.substr(chunk, size);
        if (part.substr(0, 4) == "MATP") {
            validateMaterials(part);
            std::size_t at = 20;
            for (unsigned i = 0, count = word(part, 16); i < count; ++i) {
                const auto end = part.find('\0', at);
                result.emplace_back(part.substr(at, end - at));
                at = end + 1;
            }
        }
        chunk += size;
    }
    return result;
}
void rebindBundleTextures(std::string& bundle, const std::map<std::string, std::string>& textures) {
    rebindTextures(bundle, textures);
}

std::string privateAssetPath(const ResourceAliases& aliases, std::string_view logical) {
    const auto split = logical.find('|');
    const auto prefix = split == logical.npos ? std::string_view{} : logical.substr(0, split + 1);
    const auto path = logical.substr(prefix.size());
    const auto key = lower(path);
    for (const auto& [from, to] : aliases) if (from == key) return std::string(prefix) + to;
    return std::string(logical);
}

std::string customAssetPath(const CustomFigure& f, std::string_view logical) {
    return privateAssetPath(f.assetAliases, logical);
}

void preparePrivateAssetDirectory(mods::AssetIndex& assets, const std::wstring& gameAssets, const std::wstring& modPath,
    std::string_view directory, std::string_view namespaceKey, ResourceAliases& aliases) {
    namespace fs = std::filesystem;
    if (!safePath(namespaceKey) || lower(namespaceKey) != namespaceKey || namespaceKey == "." ||
        namespaceKey.starts_with("./") || namespaceKey.ends_with("/.") || namespaceKey.find("/./") != namespaceKey.npos)
        throw std::runtime_error("invalid private resource namespace");
    if (modPath.empty() || !safePath(lower(directory))) throw std::runtime_error("invalid private asset folder");
    auto root = fs::path(modPath);
    // Reject junctions/symlinks in any directory component, including
    // intermediate ones above the actual mounted folder.
    for (const auto& component : fs::path(directory)) {
        root /= component;
        const auto flags = GetFileAttributesW(root.c_str());
        if (flags == INVALID_FILE_ATTRIBUTES || !(flags & FILE_ATTRIBUTE_DIRECTORY) || (flags & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("private asset folder missing or traverses a reparse point");
    }
    const auto prefix = "characters/literalcrab/assets/" + std::string(namespaceKey) + "/";
    std::map<std::string, std::string> files;
    std::set<std::string> normalized;
    std::map<std::string, std::wstring> renamed;  // Stored name -> the author's file.
    std::size_t bytes{};
    for (const auto& file : fs::recursive_directory_iterator(root)) {
        const auto flags = GetFileAttributesW(file.path().c_str());
        if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("private assets cannot contain reparse points");
        if (file.is_directory()) continue;
        const auto relative = lower(file.path().lexically_relative(root).generic_string());
        if (!safePath(relative) || prefix.size() + relative.size() >= mods::maxChunkName - 32)
            throw std::runtime_error("invalid or too long private resource path");
        mods::AssetMember source; source.file = file.path().wstring(); source.name = relative;
        std::string data;
        if (!assets.read(source, data)) throw std::runtime_error("cannot read private resource: " + relative);
        // The read normalizes text (a UTF-8 BOM); such a file is never served from disk as is.
        if (file.file_size() != data.size()) normalized.insert(relative);
        bytes += data.size();
        if (files.size() >= 4096 || bytes > (512ull << 20)) throw std::runtime_error("private asset folder exceeds 4096 files or 512 MiB");
        const auto stored = textureName(relative);
        if (stored.starts_with("textures/")) checkTexture(relative, data);
        if (stored != relative) renamed[stored] = file.path().wstring();
        if (!files.emplace(stored, std::move(data)).second) throw std::runtime_error("duplicate private resource path: " + relative);
    }
    if (files.empty()) throw std::runtime_error("private asset folder is empty");
    // Audio banks and dialogue tables have a fixed engine root under assets/sound/.
    const auto isAudioAsset = [](std::string_view path) {
        if (!path.starts_with("sound/")) return false;
        for (const std::string_view ext : {".fev", ".fsb", ".dlg", ".name"})
            if (path.ends_with(ext)) return true;
        return false;
    };
    ResourceAliases prepared;
    std::map<std::string, std::string> textures;
    for (const auto& [path, data] : files) {
        auto target = isAudioAsset(path) ? path : prefix + path;
        if (path.ends_with(".tbody")) {
            const auto leaf = path.substr(path.rfind('/') + 1);
            const auto sourceHash = unhex(leaf.substr(0, leaf.size() - 6));
            const auto privateHash = textureHash(namespaceKey, path, data);
            const auto [found, added] = textures.emplace(sourceHash, privateHash);
            if (!added && found->second != privateHash) throw std::runtime_error("ambiguous private texture hash");
            target = "textures/" + hex(privateHash) + ".tbody";
        }
        if (target != path) {
            alias(prepared, path, target);
            const auto dot = path.rfind('.'), slash = path.rfind('/');
            if (!path.ends_with(".tbody") && dot != path.npos && (slash == path.npos || dot > slash))
                alias(prepared, path.substr(0, dot), target.substr(0, target.rfind('.')));
        }
    }
    std::vector<mods::AssetMember> pending;
    std::vector<mods::AssetRedirect> disk;
    for (auto& [path, data] : files) {
        const auto target = privateAssetPath(prepared, path);
        if (isAudioAsset(path)) {
            if (fs::exists(fs::path(gameAssets) / path))
                throw std::runtime_error("sound file already shipped by the game: " + path +
                    ". Use a unique name or put an intentional global override under assets/sound/");
            if (const auto* existing = assets.member(target); existing && existing->generated && *existing->generated == data)
                continue; // Identical shared bank already mounted by another figure.
            if (assets.member(target) || assets.find(target))
                throw std::runtime_error("another mod supplies this sound file: " + path + ". Use a unique name");
        } else if (assets.member(target) || assets.find(target)) throw std::runtime_error("private resource namespace already claimed: " + target);
        const auto original = data;
        if (path.ends_with(".dnax")) data = remapDna(std::move(data), prepared);
        if (path.ends_with(".sx")) data = remapScript(std::move(data), prepared);
        if (path.ends_with(".mtb")) rebindTextures(data, textures);
        // Opaque resources (including native model sidecars and audio
        // banks) can also be opened by Windows instead of the member
        // loader. Redirect only unchanged bytes to their own mod file.
        if (data == original && !normalized.contains(path)) disk.push_back({target, renamed.contains(path) ? renamed.at(path) : (root / fs::path(path)).wstring()});
        mods::AssetMember member; member.name = target;
        member.generated = std::make_shared<const std::string>(std::move(data));
        pending.push_back(std::move(member));
    }
    // All input validation and transformations succeed before publish.
    assets.members.reserve(assets.members.size() + pending.size());
    assets.redirects.reserve(assets.redirects.size() + disk.size());
    for (auto& member : pending) assets.members.push_back(std::move(member));
    for (auto& redirect : disk) assets.redirects.push_back(std::move(redirect));
    std::sort(assets.members.begin(), assets.members.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    std::sort(assets.redirects.begin(), assets.redirects.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
    aliases = std::move(prepared);
}

}
