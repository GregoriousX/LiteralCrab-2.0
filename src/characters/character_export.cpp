// SPDX-License-Identifier: GPL-3.0-only
#include "characters/character_export.hpp"
#include "characters/lua_data.hpp"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace crabe::di2 {
namespace {
namespace fs = std::filesystem;
std::uint32_t word(std::string_view data, std::size_t at) {
    if (at > data.size() || data.size() - at < 4) throw std::runtime_error("truncated material bundle");
    std::uint32_t value{};
    std::memcpy(&value, data.data() + at, 4);
    return value;
}
void write(const fs::path& root, const std::string& name, std::string_view bytes) {
    const auto path = root / fs::path(name);
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!file.flush()) throw std::runtime_error("cannot write " + name);
}
std::string describe(std::string_view dds) {
    if (dds.size() < 128 || dds.substr(0, 4) != "DDS ") return "unknown format";
    const auto kind = word(dds, 84) ? std::string(dds.substr(84, 4)) : std::to_string(word(dds, 88)) + "-bit";
    return std::to_string(word(dds, 16)) + "x" + std::to_string(word(dds, 12)) + ", " + kind + ", " +
        (word(dds, 28) > 1 ? std::to_string(word(dds, 28)) + " mipmap levels" : "no mipmaps");
}
std::string tables(const data::Globals& globals) {
    std::string text;
    for (const auto& [name, value] : globals.fields) text += name + " = " + data::pretty(value) + "\n";
    return text;
}
constexpr const char* guide =
    "Files of the character your mod starts from, written by LiteralCrab.\n"
    "\n"
    "To change a texture:\n"
    "  1. Make a folder named files in your mod.\n"
    "  2. Copy the texture there under the same path: files/textures/<name>.dds\n"
    "  3. Edit the copy. Save it as DDS in the same size and format, with mipmaps.\n"
    "  4. Add AssetDirectory=files to [Character] in mod.ini and restart the game.\n"
    "\n"
    "Copy only what you changed. Everything else keeps coming from the game.\n"
    "The files in data are for reading: they show the names you can use in ToolData, SkillData and\n"
    "DNA files. The game does not load them from here.\n"
    "\n"
    "Delete this folder to export again. Do not publish these files: they belong to the game.\n"
    "Guide: docs/custom-characters.md\n";
}

std::vector<std::string> bundleTextures(std::string_view data) {
    std::vector<std::string> result;
    if (data.size() < 16 || data.substr(0, 4) != "BNDL") throw std::runtime_error("not a material bundle");
    std::size_t chunk = 16;
    for (unsigned c = 0, chunks = word(data, 12); c < chunks; ++c) {
        const auto size = word(data, chunk + 8);
        if (size < 12 || size > data.size() - chunk) throw std::runtime_error("invalid material bundle");
        if (data.substr(chunk, 4) == "TEXB" && size >= 20) {
            const auto count = word(data, chunk + 12), names = word(data, chunk + 16);
            const auto entries = (chunk + 20ull + names + 3) & ~3ull;
            if (entries > chunk + size || count * 12ull > chunk + size - entries) throw std::runtime_error("invalid texture table");
            constexpr char digits[] = "0123456789abcdef";
            for (unsigned i = 0; i < count; ++i) {
                std::string key;
                for (unsigned k = 0; k < 8; ++k) {
                    const auto byte = static_cast<unsigned char>(data[static_cast<std::size_t>(entries) + i * 12ull + k]);
                    key += digits[byte >> 4];
                    key += digits[byte & 15];
                }
                if (std::find(result.begin(), result.end(), key) == result.end()) result.push_back(std::move(key));
            }
        }
        chunk += size;
    }
    return result;
}

void exportCharacterFiles(NativeCatalog& catalog, const CustomFigure& f, const ExportSource& source, std::vector<std::string>& messages) {
    const auto say = [&](const std::string& text) { messages.push_back("Custom character " + f.name + ": " + text); };
    const auto root = fs::path(f.modPath) / "exported";
    std::error_code ignored;
    if (fs::exists(root, ignored)) { say("ExportAssets: the folder exported is already there; delete it to export again"); return; }
    try {
        fs::create_directories(root);
        std::string list = guide;
        std::size_t files{}, textures{};
        // The mesh with its buffers and materials. Not the entity: a copy of it would replace the
        // player animations the loader adds.
        auto members = catalog.modelMembers(source.model);
        members.merge(catalog.modelMembers(source.mesh));
        std::vector<std::string> keys;
        list += "\nModel files:\n";
        for (const auto& [name, entry] : members) {
            if (!name.starts_with(source.mesh) || name.ends_with(".bent")) continue;
            const auto rest = std::string_view(name).substr(source.mesh.size());
            if (rest.empty() || (rest[0] != '.' && rest[0] != '_') || rest.find('/') != std::string_view::npos) continue;
            const auto bytes = entry.archive->read(entry.archive->entries()[entry.entry]);
            write(root, name, bytes);
            list += "  " + name + "\n";
            ++files;
            if (name.ends_with(".mtb")) for (auto& key : bundleTextures(bytes)) if (std::find(keys.begin(), keys.end(), key) == keys.end()) keys.push_back(std::move(key));
        }
        list += "\nTextures:\n";
        for (const auto& key : keys) {
            const auto stored = "textures/" + key + ".tbody";
            std::optional<std::string> bytes;
            if (const auto found = members.find(stored); found != members.end())
                bytes = found->second.archive->read(found->second.archive->entries()[found->second.entry]);
            else bytes = catalog.tryRead(stored);
            if (!bytes) { list += "  textures/" + key + ".dds  (not found)\n"; continue; }
            write(root, "textures/" + key + ".dds", *bytes);
            list += "  textures/" + key + ".dds  " + describe(*bytes) + "\n";
            ++textures;
        }
        if (source.dna) {
            data::Value dna;
            dna.type = data::Value::Type::Table;
            dna.table = std::make_shared<data::Table>(*source.dna);
            write(root, "data/dna.lua", "-- For reading: DNA of the source character.\nDNA = " + data::pretty(dna) + "\n");
        }
        if (!source.treeFile.empty())
            write(root, "data/skills.lua", "-- For reading: " + source.treeFile + "\n" + tables(catalog.chunk(source.treeFile)));
        std::string tools;
        for (const auto& file : source.toolFiles) tools += "-- For reading: " + file + "\n" + tables(catalog.chunk(file)) + "\n";
        if (!tools.empty()) write(root, "data/tools.lua", tools);
        write(root, "READ ME.txt", list);
        say("ExportAssets: wrote " + std::to_string(files) + " model file(s), " + std::to_string(textures) + " texture(s) and the data tables to the folder exported");
    } catch (const std::exception& error) { say(std::string("ExportAssets failed: ") + error.what()); }
}
}
