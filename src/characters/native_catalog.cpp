// SPDX-License-Identifier: GPL-3.0-only
#include "characters/native_catalog.hpp"
#include <algorithm>
#include <stdexcept>

namespace crabe::di2 {
namespace {
std::vector<std::string> segments(std::string_view path) {
    std::vector<std::string> result;
    std::size_t at{};
    while (at <= path.size()) {
        const auto end = path.find('/', at);
        const auto part = path.substr(at, end == std::string_view::npos ? path.size() - at : end - at);
        if (!part.empty()) result.emplace_back(part);
        if (end == std::string_view::npos) break;
        at = end + 1;
    }
    return result;
}
// Case-insensitive field of a table whose keys the game wrote with varying case.
const data::Value* anyCase(const data::Table& table, std::string_view key) {
    if (const auto* exact = table.field(key)) return exact;
    const auto wanted = lowerPath(key);
    for (const auto& [name, value] : table.fields) if (lowerPath(name) == wanted) return &value;
    return nullptr;
}
std::string parameter(const std::string& parms, std::string_view name) {
    std::size_t at{};
    while (at < parms.size()) {
        const auto end = std::min(parms.find(';', at), parms.size());
        const auto part = std::string_view(parms).substr(at, end - at);
        const auto equals = part.find('=');
        const auto trim = [](std::string_view text) {
            while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
            while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
            return text;
        };
        if (equals != std::string_view::npos && lowerPath(trim(part.substr(0, equals))) == name)
            return std::string(trim(part.substr(equals + 1)));
        at = end + 1;
    }
    return {};
}
}

std::string lowerPath(std::string_view value) {
    std::string result(value);
    for (auto& c : result) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        if (c == '\\') c = '/';
    }
    return result;
}
std::string joinPath(std::string_view directory, std::string_view relative) {
    auto parts = segments(lowerPath(directory));
    for (const auto& part : segments(lowerPath(relative))) {
        if (part == ".") continue;
        if (part == "..") {
            if (parts.empty()) throw std::runtime_error("resource reference escapes the asset tree");
            parts.pop_back();
        } else parts.push_back(part);
    }
    std::string result;
    for (const auto& part : parts) result += (result.empty() ? "" : "/") + part;
    return result;
}
std::string relativePath(std::string_view directory, std::string_view target) {
    const auto from = segments(lowerPath(directory)), to = segments(lowerPath(target));
    std::size_t common{};
    while (common < from.size() && common + 1 < to.size() && from[common] == to[common]) ++common;
    std::string result;
    for (auto i = common; i < from.size(); ++i) result += "../";
    for (auto i = common; i < to.size(); ++i) result += to[i] + (i + 1 < to.size() ? "/" : "");
    return result;
}
std::string directoryOf(std::string_view path) {
    const auto slash = path.rfind('/');
    return std::string(path.substr(0, slash == std::string_view::npos ? 0 : slash));
}
std::vector<std::string> splitList(std::string_view text) {
    std::vector<std::string> result;
    std::size_t at{};
    while (at < text.size()) {
        const auto end = std::min(text.find_first_of(", ", at), text.size());
        if (end > at) result.emplace_back(text.substr(at, end - at));
        at = end + 1;
    }
    return result;
}

const ToolInfo* ToolIndex::tool(std::string_view id) const {
    const auto found = tools.find(lowerPath(id));
    return found == tools.end() ? nullptr : &found->second;
}
const ToolSetInfo* ToolIndex::set(std::string_view name) const {
    const auto found = sets.find(lowerPath(name));
    return found == sets.end() ? nullptr : &found->second;
}
std::vector<std::string> ToolIndex::expand(const ToolSetInfo& source) const {
    std::vector<std::string> result;
    for (const auto& slot : source.slots) {
        if (slot.starts_with('+')) {
            // The game adds an unknown set name as a tool of that name.
            if (const auto* shared = set(slot.substr(1))) {
                for (const auto& id : shared->slots) if (!id.starts_with('+') && !id.starts_with('-')) result.push_back(id);
            } else result.push_back(slot.substr(1));
        } else if (slot.starts_with('-')) {
            const auto removed = std::find(result.begin(), result.end(), slot.substr(1));
            if (removed != result.end()) result.erase(removed);
        } else result.push_back(slot);
    }
    return result;
}

NativeCatalog::NativeCatalog(const mods::AssetIndex& assets, std::wstring gameAssets) : index(assets), root(std::move(gameAssets)) {}

std::shared_ptr<const mods::zip::Archive> NativeCatalog::archive(std::string_view path) {
    const auto key = lowerPath(path);
    if (const auto found = archives.find(key); found != archives.end()) return found->second;
    std::shared_ptr<const mods::zip::Archive> result;
    if (!root.empty()) try {
        result = std::make_shared<const mods::zip::Archive>(root + L"/" + std::wstring(key.begin(), key.end()));
    } catch (const std::exception&) { /* Absent or unsupported: remembered as missing. */ }
    archives.emplace(key, result);
    return result;
}

std::optional<std::string> NativeCatalog::tryRead(std::string_view requested) {
    const auto name = lowerPath(requested);
    if (const auto* member = index.member(name)) {
        std::string bytes;
        if (!index.read(*member, bytes)) throw std::runtime_error("cannot read mod resource " + name);
        return bytes;
    }
    // Shared textures are stored by the first byte of their name: textures/8a.zip.
    if (name.starts_with("textures/") && name.size() > 11)
        if (const auto zip = archive(name.substr(0, 11) + ".zip"))
            if (const auto* entry = zip->find(name)) return zip->read(*entry);
    for (auto slash = name.rfind('/'); slash != std::string::npos && slash; slash = name.rfind('/', slash - 1)) {
        const auto directory = name.substr(0, slash);
        const auto leaf = directory.substr(directory.rfind('/') + 1);
        if (const auto zip = archive(directory + '/' + leaf + ".zip")) {
            if (const auto* entry = zip->find(name.substr(slash + 1))) return zip->read(*entry);
            if (const auto* entry = zip->find(name)) return zip->read(*entry);
        }
    }
    // Variants have an archive of their own: characters/avg_sif/avg_sifmg.zip.
    if (const auto dot = name.rfind('.'), slash = name.rfind('/'); dot != std::string::npos && slash != std::string::npos && dot > slash)
        if (const auto zip = archive(name.substr(0, dot) + ".zip"))
            if (const auto* entry = zip->find(name.substr(slash + 1))) return zip->read(*entry);
    // Startup archives hold resources with their full names (core tables, the figure registry).
    for (const auto* startup : {"startup2.zip", "startup.zip", "startup3.zip"})
        if (const auto zip = archive(startup))
            if (const auto* entry = zip->find(name)) return zip->read(*entry);
    return std::nullopt;
}
std::string NativeCatalog::read(std::string_view name) {
    if (auto bytes = tryRead(name)) return std::move(*bytes);
    throw std::runtime_error("resource not found: " + lowerPath(name));
}
bool NativeCatalog::exists(std::string_view name) {
    try { return tryRead(name).has_value(); } catch (const std::exception&) { return false; }
}

const data::Globals& NativeCatalog::chunk(std::string_view name) {
    const auto key = lowerPath(name);
    if (const auto found = chunks.find(key); found != chunks.end()) return found->second;
    auto globals = data::evaluate(read(key));
    return chunks.emplace(key, std::move(globals)).first->second;
}

const NativeActor* NativeCatalog::actorIn(std::string_view world, std::string_view name) {
    if (!actorRows) {
        actorRows.emplace();
        std::vector<std::string_view> lists(std::begin(worldNames), std::end(worldNames));
        lists.push_back("common");
        for (const auto list : lists) {
            const data::Table* records{};
            try {
                const auto* value = data::path(chunk("gamedb/core/" + std::string(list) + "_actors.lua"), {"Data", "Records"});
                records = value && value->isTable() ? value->table.get() : nullptr;
            } catch (const std::exception&) { continue; }  // An unreadable list only removes candidates.
            if (!records) continue;
            for (const auto& [_, row] : records->indices) {
                if (!row.isTable()) continue;
                NativeActor item{row.table->text("Name"), row.table->text("Type"), row.table->text("SubType"), {},
                    row.table->text("Parms"), std::string(list)};
                if (item.name.empty()) continue;
                item.dna = parameter(item.parms, "dnafile");
                actorRows->push_back(std::move(item));
            }
        }
    }
    const auto key = lowerPath(name);
    for (const auto& item : *actorRows)
        if ((world.empty() || item.list == world) && lowerPath(item.name) == key) return &item;
    return nullptr;
}
const NativeActor* NativeCatalog::actor(std::string_view name) { return actorIn({}, name); }

const data::Table* NativeCatalog::map(std::string_view world) {
    try {
        const auto* value = data::path(chunk("gamedb/core/" + std::string(world) + "datamap.lua"), {"DataMap"});
        return value && value->isTable() ? value->table.get() : nullptr;
    } catch (const std::exception&) { return nullptr; }
}
const data::Table* NativeCatalog::dependencies(std::string_view world, std::string_view name) {
    const auto* rows = map(world);
    const auto* actors = rows ? rows->table("Actor") : nullptr;
    const auto* row = actors ? anyCase(*actors, name) : nullptr;
    return row && row->isTable() ? row->table.get() : nullptr;
}
bool NativeCatalog::mapped(std::string_view world, std::string_view group, std::string_view name) {
    for (const auto from : {world, std::string_view("core")}) {
        const auto* rows = map(from);
        const auto* entries = rows ? rows->table(group) : nullptr;
        if (entries && anyCase(*entries, name)) return true;
    }
    return false;
}

const ToolIndex& NativeCatalog::tools() {
    if (toolIndex) return *toolIndex;
    ToolIndex result;
    std::vector<std::string> files{std::string(sharedToolFile)};
    if (const auto zip = archive("gamedb/core/core.zip"))
        for (const auto& entry : zip->entries())
            if (const auto name = lowerPath(entry.name); name.ends_with("_toolset.lua")) files.push_back("gamedb/core/" + name);
    std::map<std::string, std::string> creationKeys;
    struct Pending { std::string key, actors; };
    std::vector<Pending> pending;
    for (const auto& file : files) {
        const data::Table* tabs{};
        try { tabs = chunk(file).table("ToolSetTable"); } catch (const std::exception&) { continue; }
        if (!tabs) continue;
        if (const auto* rows = tabs->table("Actors"))
            for (const auto& [name, row] : rows->fields)
                if (row.isTable()) creationKeys.try_emplace(lowerPath(name), row.table->text("CreationKey"));
        if (const auto* rows = tabs->table("Tools"))
            for (const auto& [name, row] : rows->fields) {
                if (!row.isTable()) continue;
                const auto [slot, added] = result.tools.try_emplace(lowerPath(name), ToolInfo{name, row.table->text("GroupName"), file, {}});
                if (added) pending.push_back({slot->first, row.table->text("Actor")});
            }
        if (const auto* rows = tabs->table("ToolSet"))
            for (const auto& [name, row] : rows->fields) {
                if (!row.isTable()) continue;
                ToolSetInfo set{name, file, {}};
                std::map<int, std::string> slots;
                for (const auto& [slot, value] : row.table->fields)
                    if (slot.starts_with("Slot") && value.isString()) slots[std::atoi(slot.c_str() + 4)] = value.string;
                for (auto& [_, value] : slots) set.slots.push_back(std::move(value));
                result.sets.try_emplace(lowerPath(name), std::move(set));
            }
    }
    for (const auto& [key, actors] : pending)
        for (const auto& id : splitList(actors))
            if (const auto found = creationKeys.find(lowerPath(id)); found != creationKeys.end() && !found->second.empty())
                result.tools.at(key).actors.push_back(found->second);
    toolIndex = std::move(result);
    return *toolIndex;
}

void NativeCatalog::addMembers(std::map<std::string, ArchiveEntry>& result, const std::string& path) {
    const auto zip = archive(path);
    if (!zip) return;
    const auto directory = directoryOf(path);
    for (std::size_t i = 0; i < zip->entries().size(); ++i) {
        const auto& entry = zip->entries()[i];
        if (entry.directory()) continue;
        const auto name = lowerPath(entry.name);
        const auto canonical = name.starts_with("characters/") || name.starts_with("textures/") ? name : directory + '/' + name;
        result.try_emplace(canonical, ArchiveEntry{zip, i});
    }
}
std::map<std::string, ArchiveEntry> NativeCatalog::modelMembers(std::string_view model) {
    std::map<std::string, ArchiveEntry> result;
    const auto path = lowerPath(model), directory = directoryOf(path);
    addMembers(result, path + ".zip");
    if (!directory.empty()) addMembers(result, directory + '/' + directory.substr(directory.rfind('/') + 1) + ".zip");
    return result;
}
}
