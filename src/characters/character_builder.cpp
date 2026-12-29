// SPDX-License-Identifier: GPL-3.0-only
#include "characters/character_builder.hpp"
#include "characters/character_export.hpp"
#include "characters/character_model.hpp"
#include "characters/character_mods.hpp"
#include "character_avatar_types.hpp"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <set>
#include <stdexcept>

namespace crabe::di2 {
namespace {
using data::Table;
using data::Value;

std::string lower(std::string_view value) { return lowerPath(value); }
bool same(std::string_view a, std::string_view b) { return lower(a) == lower(b); }
Value text(std::string value) { Value result; result.type = Value::Type::String; result.string = std::move(value); return result; }
Value number(double value) { Value result; result.type = Value::Type::Number; result.number = value; return result; }
Value table() { Value result; result.type = Value::Type::Table; result.table = std::make_shared<Table>(); return result; }
Value copy(const Value& value) {
    if (!value.isTable()) return value;
    auto result = table();
    for (const auto& [key, item] : value.table->fields) result.table->fields[key] = copy(item);
    for (const auto& [key, item] : value.table->indices) result.table->indices[key] = copy(item);
    result.table->flags = value.table->flags;
    return result;
}
bool isList(const Value& value) { return value.isTable() && value.table->fields.empty() && !value.table->indices.empty(); }
// Tables merge by key; lists and plain values replace the native value.
void merge(Table& target, const Table& source) {
    for (const auto& [key, value] : source.fields) {
        auto& slot = target.fields[key];
        if (value.isTable() && slot.isTable() && !isList(value)) merge(*slot.table, *value.table);
        else slot = copy(value);
    }
    for (const auto& [key, value] : source.indices) target.indices[key] = copy(value);
}
Table& child(Table& parent, const char* key) {
    auto& slot = parent.fields[key];
    if (!slot.isTable()) slot = table();
    return *slot.table;
}
std::string string(const Table& root, std::initializer_list<std::string_view> keys) {
    const auto* value = data::path(root, keys);
    return value && value->isString() ? value->string : std::string{};
}
void appendUnique(std::vector<std::string>& list, const std::string& value) {
    if (!value.empty() && std::none_of(list.begin(), list.end(), [&](const auto& old) { return same(old, value); })) list.push_back(value);
}
std::vector<std::string> strings(const Table* row, std::string_view key) {
    std::vector<std::string> result;
    const auto* list = row ? row->table(key) : nullptr;
    if (list) for (const auto& [_, value] : list->indices) if (value.isString()) result.push_back(value.string);
    return result;
}
Value list(const std::vector<std::string>& items) {
    auto result = table();
    for (std::size_t i = 0; i < items.size(); ++i) result.table->indices[static_cast<double>(i + 1)] = text(items[i]);
    return result;
}
std::string withoutExtension(std::string path) {
    const auto dot = path.rfind('.'), slash = path.rfind('/');
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) path.resize(dot);
    return path;
}

const Table& dnaTable(NativeCatalog& catalog, const std::string& path) {
    const auto* dna = catalog.chunk(path).table("DNA");
    if (!dna) throw std::runtime_error("DNA file defines no DNA table: " + path);
    return *dna;
}
// Player avatars carry the avatar gadget, the controller mapping and a tool manager.
bool playerForm(const Table& dna) {
    for (const auto* gadget : {"Avatar", "ControlMapper", "ToolSetManager"}) if (!data::path(dna, {"AgentGadgets", gadget})) return false;
    return true;
}
bool bipedTree(const Table& dna) {
    const auto project = lower(string(dna, {"AgentGadgets", "AnimTree", "AnimTreeProjectFile"}));
    return project == "biped.animtreeproject" || project == "bipednpc.animtreeproject";
}

struct Figure {
    std::string gateway, actor, dnaPath, mask, model;
    const Table* dna{};
};
// A car avatar drives itself: it has the avatar gadget and the controls, but no tools.
bool carForm(const Table& dna) {
    if (lower(string(dna, {"AgentGadgets", "AnimTree", "AnimTreeProjectFile"})) != "car.animtreeproject") return false;
    for (const auto* gadget : {"Avatar", "ControlMapper", "ToyBoxVehicleData"}) if (!data::path(dna, {"AgentGadgets", gadget})) return false;
    return true;
}
std::string carEngineAudio(std::string_view gateway) {
    const auto key = lower(gateway);
    if (key == "av_mcqueen" || key == "av_mcqueeninfinite") return "av_mcqueen_engine";
    if (key == "av_mater") return "av_mater_engine";
    if (key == "av_cars_francesco") return "av_cars_francesco_engine";
    if (key == "av_holly") return "av_holly_engine";
    return {};
}
bool avatarRow(const NativeActor& row) { return row.type == "Avatar" || (row.type == "Vehicle" && row.subType == "AvatarCar"); }
// Copies what the target does not have at all; its own values always stay.
void fillMissing(Table& target, const Table& from) {
    for (const auto& [key, value] : from.fields) {
        const auto found = target.fields.find(key);
        if (found == target.fields.end()) target.fields[key] = copy(value);
        else if (found->second.isTable() && value.isTable() && !isList(value)) fillMissing(*found->second.table, *value.table);
    }
}
Figure stock(NativeCatalog& catalog, std::string_view gateway) {
    const auto* actor = catalog.actorIn("toybox", gateway);
    if (!actor || !avatarRow(*actor) || actor->dna.empty()) throw std::runtime_error("shipped figure has no Toy Box actor: " + std::string(gateway));
    Figure result{std::string(gateway), lower(gateway), actor->dna, {}, {}, &dnaTable(catalog, actor->dna)};
    result.mask = string(*result.dna, {"AgentGadgets", "Identification", "ActorTypeMask"});
    result.model = string(*result.dna, {"AgentGadgets", "EntityInstance", "ModelName"});
    if (result.mask.empty() || result.model.empty() || !(playerForm(*result.dna) || carForm(*result.dna)))
        throw std::runtime_error("shipped figure cannot be a template: " + std::string(gateway));
    return result;
}
// Text key of the hero a figure is: variants and crystal figures use the base hero's.
std::string heroKey(std::string_view gateway) {
    std::string key(gateway);
    for (const std::string_view suffix : {"Infinite", "_Glow", "_Mark42", "_Grey", "_WWII", "_Movie", "_Black", "_Immortal", "_Armor",
        "_Musketeer", "_PrinceAli", "_GloryDays", "_Cursed", "_MarkOne"})
        if (key.ends_with(suffix)) { key.resize(key.size() - suffix.size()); break; }
    return key;
}

// Shipped figures' models, inspected at most once per start.
using StockModels = std::map<std::string, ModelInfo, std::less<>>;

class Builder {
public:
    Builder(NativeCatalog& nativeCatalog, mods::AssetIndex& assetIndex, StockModels& stockModels, CustomFigure& figure, bool allWorlds,
        std::vector<std::string>& log) : catalog(nativeCatalog), assets(assetIndex), models(stockModels), f(figure), g(figure.gameplay),
        everyWorld(allWorlds), messages(log) {}

    void run() {
        checkMaterials();
        resolveSource();
        chooseTemplate();
        chooseBody();
        buildModel();
        if (car) carKit(); else buildTools();
        buildSkills();
        buildDna();
        buildRows();
        if (f.exportAssets) exportFiles();
    }
private:
    NativeCatalog& catalog;
    mods::AssetIndex& assets;
    StockModels& models;
    CustomFigure& f;
    CustomGameplay& g;
    bool everyWorld;
    std::vector<std::string>& messages;

    const NativeActor* sourceRow{};
    Table ownedSource;
    const Table* source{};       // The source character's DNA.
    std::string sourceModel;
    bool player{}, biped{}, ownBody{}, car{}, explicitCarTemplate{};
    Figure base;                 // The template.
    Figure animator;             // Whose animations fill the gaps.
    PlayerModel built;
    Figure kitFigure;            // Whose tools and skills the character uses, when it is a figure.
    const Table* kit{};          // DNA that names the starting tools and sound bank.
    std::vector<std::string> toolFiles, toolActors, munitionIncludes, startTools;
    bool privateMunitions{};
    std::string treeFile;

    void note(const std::string& message) { messages.push_back("Custom character " + f.name + ": " + message); }
    std::string file(const char* suffix) const { return "gamedb/core/" + lower(f.gateway) + suffix + ".lua"; }
    std::string prefix() const { return f.gateway + "_"; }

    // A material names its shader. One the game does not have, such as a shader of Disney Infinity
    // 1.0, must not reach the renderer.
    void checkMaterials() {
        for (const auto& [from, to] : f.assetAliases) if (from.ends_with(".mtb"))
            for (const auto& shader : bundleShaders(catalog.read(to)))
                if (!catalog.exists("shaders/" + shader + ".shd"))
                    throw std::runtime_error(from + " uses a shader this game does not have (" + shader + "), as files of another game do. Remove that model from " +
                        f.assetDirectory + " to use the one of the game");
    }
    // A tool whose object no longer exists in 2.0, such as the blaster of the Zurg boss.
    bool deadTool(const std::string& id) {
        std::string where;
        const auto* row = toolRow("Tools", id, where);
        const auto actor = row && row->isTable() ? splitList(row->table->text("Actor")) : std::vector<std::string>{};
        return !actor.empty() && std::none_of(actor.begin(), actor.end(), [&](const auto& name) { std::string file_; return toolRow("Actors", name, file_) != nullptr; });
    }
    void resolveSource() {
        if (g.sourceDna.empty()) {
            sourceRow = catalog.actor(g.sourceActor);
            if (!sourceRow) throw std::runtime_error("Source actor '" + g.sourceActor + "' is not in the game's actor lists; give Source as a .dnax path instead");
            if (sourceRow->dna.empty()) throw std::runtime_error("Source actor '" + g.sourceActor + "' has no DNA file");
            g.sourceDna = sourceRow->dna;
        }
        try {
            // A DNA file from the author's folder already names private paths. Work with the
            // logical ones here; the finished DNA is redirected as a whole.
            Value value; value.type = Value::Type::Table;
            value.table = std::make_shared<Table>(dnaTable(catalog, customAssetPath(f, g.sourceDna)));
            auto logical = copy(value);
            ResourceAliases back;
            for (const auto& [from, to] : f.assetAliases) back.emplace_back(to, from);
            remapAliases(logical, back);
            ownedSource = std::move(*logical.table);
            source = &ownedSource;
        }
        catch (const std::exception& error) { throw std::runtime_error("cannot use the source DNA " + g.sourceDna + ": " + error.what()); }
        sourceModel = string(*source, {"AgentGadgets", "EntityInstance", "ModelName"});
        if (sourceModel.find('/') == std::string::npos) throw std::runtime_error("the source character has no model of its own");
        car = carForm(*source);
        player = car || playerForm(*source);
        biped = bipedTree(*source);
        const auto model = inspectModel(catalog, customAssetPath(f, sourceModel));
        if (!model.scene) throw std::runtime_error("the source model has no mesh: " + sourceModel);
        // A humanoid on its own animation tree, such as a mission giver, still has the player
        // skeleton, so the player animations drive it.
        if (!car && !biped && bipedSkeleton(model)) {
            biped = true;
            note("the source uses its own animation tree, but its model has the player skeleton");
        }
        if (f.icon.empty()) {
            f.icon = ownIcon();
            if (f.icon.empty()) f.icon = "ui/icons/hud_playericons_default";
        }
        if (!car && !biped) throw std::runtime_error("only cars that have player controls and two-legged characters with the player skeleton can be converted; "
            "this source is neither");
        if (car && !(sourceRow && avatarRow(*sourceRow))) throw std::runtime_error("a car needs its own playable actor as Source, for example av_cars_finn");
        for (const auto* name : {&g.templateFigure, &g.animationTemplate})
            if (!name->empty() && carFigure(*name) != car)
                throw std::runtime_error(car ? "the source is a car, so Template must be one too, for example AV_Holly: " + *name :
                    "the source is no car, so Template must be a two-legged figure, for example AV_Buzz: " + *name);
        explicitCarTemplate = car && (!g.templateFigure.empty() || carFigure(f.baseCharacter));
        if (g.templateFigure.empty() && !(car ? carFigure(f.baseCharacter) : templateFigure(f.baseCharacter))) {
            if (car) {
                g.templateFigure = "AV_Holly";
                note("Template AV_Holly (the default for cars); set Template to override");
            } else nearestTemplate(model);
        }
    }
    // A player model shares most animation files with its class. Any other model takes the figure
    // whose skeleton is closest to its own, because animations are played as they are.
    void nearestTemplate(const ModelInfo& model) {
        std::size_t most{};
        double nearest = 1.0;  // Beyond this offset no shipped skeleton is close.
        std::string byMotion, byRig;
        for (const auto& candidate : stockFigures()) {
            if (!candidate.biped || heroKey(candidate.gateway) != candidate.gateway) continue;
            const auto& other = stockModel(candidate.gateway);
            const auto shared = static_cast<std::size_t>(std::count_if(model.motions.begin(), model.motions.end(),
                [&](const auto& path) { return other.motions.contains(path); }));
            if (shared > most) { most = shared; byMotion = candidate.gateway; }
            const auto distance = rigDistance(model.pose, other.pose);
            if (distance >= 0 && distance < nearest) { nearest = distance; byRig = candidate.gateway; }
        }
        char offset[32]{};
        std::snprintf(offset, sizeof(offset), "%.3f", nearest);
        if (most >= 100) {
            g.templateFigure = byMotion;
            note("Template " + byMotion + " chosen automatically (" + std::to_string(most) + " shared animation files); set Template to override");
        } else if (!byRig.empty()) {
            g.templateFigure = byRig;
            note("Template " + byRig + " chosen automatically (closest skeleton, offset " + offset + "); set Template to override");
        } else {
            g.templateFigure = "AV_MrIncredible";
            note("Template AV_MrIncredible (the default); set Template to override");
        }
    }
    const ModelInfo& stockModel(std::string_view gateway) {
        const auto found = models.find(gateway);
        if (found != models.end()) return found->second;
        ModelInfo info;
        try { info = inspectModel(catalog, stock(catalog, gateway).model); } catch (const std::exception&) { /* Not a candidate. */ }
        return models.emplace(gateway, std::move(info)).first->second;
    }
    // The source's own HUD picture. Unfinished characters name another hero's as a placeholder.
    std::string ownIcon() {
        const auto icon = lower(string(*source, {"AgentGadgets", "Avatar", "iconName"}));
        if (icon.empty() || !catalog.exists(icon + ".mtb")) return {};
        for (const auto& figure : stockFigures()) try {
            const auto* actor = catalog.actorIn("toybox", figure.gateway);
            if (!actor || same(heroKey(figure.gateway), heroKey(sourceRow ? sourceRow->name : std::string{}))) continue;
            if (same(string(dnaTable(catalog, actor->dna), {"AgentGadgets", "Avatar", "iconName"}), icon)) return {};
        } catch (const std::exception&) { /* An unreadable figure claims no picture. */ }
        return icon;
    }
    void chooseTemplate() {
        if (g.templateFigure.empty()) g.templateFigure = f.baseCharacter;
        base = stock(catalog, stockFigure(g.templateFigure)->gateway);
        g.templateFigure = base.gateway;
        if (f.baseCharacter.empty()) f.baseCharacter = base.gateway;
        animator = g.animationTemplate.empty() || same(g.animationTemplate, base.gateway) ? base :
            stock(catalog, stockFigure(g.animationTemplate)->gateway);
    }
    void chooseBody() {
        if (g.body == BodyMode::Source && !player) throw std::runtime_error("Body=Source needs a player character; this source has no player controls");
        ownBody = g.body == BodyMode::Source || (g.body == BodyMode::Auto && player);
        note(ownBody ? "uses its own player body" : base.gateway + "'s player body with the model and voice of " + g.sourceDna);
    }

    void exportFiles() {
        ExportSource files;
        files.model = lower(sourceModel);
        const auto mesh = inspectModel(catalog, files.model).mesh;  // The shipped one, not the author's.
        files.mesh = mesh.substr(0, mesh.rfind('.'));
        files.dna = source;
        files.treeFile = treeFile;
        files.toolFiles = toolFiles;
        if (!car) files.toolFiles.push_back(std::string(sharedToolFile));
        exportCharacterFiles(catalog, f, files, messages);
    }
    void buildModel() {
        // A car keeps its own model and animations: wheels and body differ from car to car.
        const auto mode = car && g.animations == AnimationMode::Auto ? AnimationMode::Source : g.animations == AnimationMode::Auto && !same(animator.gateway, base.gateway) ? AnimationMode::Template : g.animations;
        built = preparePlayerModel(catalog, assets, std::to_string(f.sku), sourceModel, animator.model, mode, f.assetAliases);
        if (built.mode == AnimationMode::Template)
            note("model " + sourceModel + " uses " + animator.gateway + "'s animations (" + std::to_string(built.files) + " files)");
        else if (built.mode == AnimationMode::Complete && built.addedAliases)
            note("model " + sourceModel + " gained " + std::to_string(built.addedAliases) + " animation(s) from " + animator.gateway);
        else if (!f.assetAliases.empty() && built.files) note("model " + sourceModel + " with its own animations and the files of your mod");
        else if (built.channelsDiffer) note("the model keeps its own animation layout; it must supply every player animation itself");
    }

    // A row of any tab in the game's tool files, with the file it lives in.
    const Value* toolRow(const std::string& tab, const std::string& name, std::string& where) {
        std::vector<std::string> files{std::string(sharedToolFile)};
        for (const auto& [_, set] : catalog.tools().sets) appendUnique(files, set.file);
        for (const auto& path : files) {
            const auto* tabs = catalog.chunk(path).table("ToolSetTable");
            const auto* rows = tabs ? tabs->table(tab) : nullptr;
            if (rows) if (const auto* row = rows->field(name)) { where = path; return row; }
        }
        return nullptr;
    }
    const Value* munitionRow(const std::string& tab, const std::string& name) {
        for (const auto* path : {"munitions_core", "munitions_toybox", "munitions_avengers", "munitions_spiderman", "munitions_guardians"}) try {
            const auto* tabs = catalog.chunk("gamedb/core/" + std::string(path) + ".lua").table("MunitionsTable");
            const auto* rows = tabs ? tabs->table(tab) : nullptr;
            if (rows) if (const auto* row = rows->field(name)) return row;
        } catch (const std::exception&) { /* An unreadable table only removes candidates. */ }
        return nullptr;
    }
    // The author's rows: new LCR_ names only, optionally starting from a shipped row (Copy='NAME')
    // without some of its fields (Remove={'Lock'}).
    Value authorRows(const Table& tabs, const char* what, const std::function<const Value*(const std::string&, const std::string&)>& find) {
        auto result = table();
        for (const auto& [tab, rows] : tabs.fields) {
            if (!rows.isTable() || tab == "ToolSet") throw std::runtime_error(std::string("ToolData ") + what + "." + tab + " must be a table of new rows");
            for (const auto& [name, row] : rows.table->fields) {
                if (!row.isTable() || !lower(name).starts_with("lcr_"))
                    throw std::runtime_error("ToolData rows need new names that start with LCR_: " + tab + "." + name);
                auto merged = table();
                if (const auto from = row.table->text("Copy"); !from.empty()) {
                    const auto* native = find(tab, from);
                    if (!native || !native->isTable()) throw std::runtime_error("ToolData copies an unknown row: " + tab + "." + from);
                    merged = copy(*native);
                }
                if (const auto* drop = row.table->field("Remove")) {
                    if (!isList(*drop)) throw std::runtime_error("ToolData Remove must list field names: " + tab + "." + name);
                    for (const auto& field : strings(row.table.get(), "Remove"))
                        if (!merged.table->fields.erase(field)) note("ToolData Remove: " + tab + "." + name + " has no " + field);
                }
                auto changes = copy(row);
                changes.table->fields.erase("Copy");
                changes.table->fields.erase("Remove");
                merge(*merged.table, *changes.table);
                child(*result.table, tab.c_str()).fields[name] = std::move(merged);
            }
        }
        return result;
    }

    void buildTools() {
        const auto& index = catalog.tools();
        for (auto& id : g.start) if (!id.empty() && index.tool(id) && deadTool(id)) {
            note(id + " has no parts left in 2.0 and is ignored; the character keeps its usual starting tool");
            id.clear();
        }
        const ToolSetInfo* set{};
        // Whose kit: InventorySource, the source's own, or the template's.
        if (!g.inventorySource.empty()) {
            if (stockFigure(g.inventorySource)) {
                kitFigure = stock(catalog, stockFigure(g.inventorySource)->gateway);
                kit = kitFigure.dna;
            } else {
                set = index.set(g.inventorySource);
                if (!set) throw std::runtime_error("InventorySource is neither a shipped figure nor a tool set: " + g.inventorySource);
                kit = base.dna;
                for (const auto& figure : stockFigures()) if (figure.biped) try {
                    auto candidate = stock(catalog, figure.gateway);
                    if (!same(string(*candidate.dna, {"AgentGadgets", "ToolSetManager", "ToolSet"}), set->name)) continue;
                    kitFigure = std::move(candidate);
                    kit = kitFigure.dna;
                    break;
                } catch (const std::exception&) { /* Not a usable figure. */ }
            }
        } else if (ownBody && index.set(string(*source, {"AgentGadgets", "ToolSetManager", "ToolSet"}))) kit = source;
        else { kitFigure = base; kit = base.dna; }
        if (!set) set = index.set(string(*kit, {"AgentGadgets", "ToolSetManager", "ToolSet"}));
        if (!set) throw std::runtime_error("the character has no usable tool set; set InventorySource to a shipped figure");

        // Start from that set, without the excluded tools.
        std::vector<std::string> slots, carried;
        const auto excluded = [&](const std::string& id) {
            return std::any_of(g.inventoryExclude.begin(), g.inventoryExclude.end(), [&](const auto& name) { return same(name, id); });
        };
        std::set<std::string> removed;
        const auto carry = [&](const std::string& id) {
            if (excluded(id)) { removed.insert(lower(id)); return false; }
            carried.push_back(id);
            return true;
        };
        // A set may take a tool out of the shared sets before it: "-PROP_SWORDPACK".
        const auto drop = [&](const std::string& id) {
            slots.push_back("-" + id);
            std::erase_if(carried, [&](const auto& old) { return same(old, id); });
        };
        for (const auto& slot : set->slots) {
            const auto* shared = slot.starts_with('+') ? index.set(slot.substr(1)) : nullptr;
            if (shared && same(shared->file, sharedToolFile)) {
                // Shared sets are always loaded, so they stay a reference.
                slots.push_back(slot);
                for (const auto& id : shared->slots) if (!carry(id)) drop(id);
            } else if (shared) {
                for (const auto& id : shared->slots) if (carry(id)) slots.push_back(id);
            } else if (slot.starts_with('-')) drop(slot.substr(1));
            else if (carry(slot)) slots.push_back(slot);
        }
        for (const auto& name : g.inventoryExclude)
            if (!removed.contains(lower(name))) throw std::runtime_error("InventoryExclude names a tool the character does not have: " + name);

        // The author's own tools.
        auto file_ = table();
        std::map<std::string, std::pair<std::string, const Table*>> own;  // id -> name, row
        Value munitions = table();
        std::vector<std::string> copied;
        if (!g.toolOverlay.empty()) {
            const auto globals = data::parseText(g.toolOverlay);
            if (const auto* tabs = globals.table("ToolSetTable")) {
                file_ = authorRows(*tabs, "ToolSetTable", [&](const std::string& tab, const std::string& name) {
                    std::string where;
                    const auto* row = toolRow(tab, name, where);
                    if (row && !same(where, sharedToolFile)) appendUnique(copied, where);
                    return row;
                });
                if (const auto* tools = file_.table->table("Tools"))
                    for (const auto& [name, row] : tools->fields) own.emplace(lower(name), std::pair{name, row.table.get()});
            }
            if (const auto* tabs = globals.table("MunitionsTable")) {
                munitions = authorRows(*tabs, "MunitionsTable", [&](const std::string& tab, const std::string& name) {
                    if (tab.starts_with("MuniType_")) appendUnique(munitionIncludes, lower(name));
                    return munitionRow(tab, name);
                });
                privateMunitions = true;
            }
        }
        const auto groupOf = [&](const std::string& id) -> std::string {
            if (const auto found = own.find(lower(id)); found != own.end()) return found->second.second->text("GroupName");
            const auto* tool = index.tool(id);
            return tool ? tool->group : std::string{};
        };
        const auto autoEquip = [&](const std::string& id) -> std::vector<std::string> {
            if (const auto found = own.find(lower(id)); found != own.end()) return splitList(found->second.second->text("AutoEquip"));
            std::string where;
            const auto* tool = index.tool(id);
            const auto* row = tool ? toolRow("Tools", tool->id, where) : nullptr;
            return row && row->isTable() ? splitList(row->table->text("AutoEquip")) : std::vector<std::string>{};
        };
        const std::function<void(const std::string&)> give = [&](const std::string& id) {
            if (std::any_of(carried.begin(), carried.end(), [&](const auto& old) { return same(old, id); })) return;
            const auto group = groupOf(id);
            if (group.empty()) throw std::runtime_error(own.contains(lower(id)) ?
                "ToolData tool " + id + " has no GroupName; copy a shipped tool or set it" : "the game has no tool named " + id);
            // Every group starts with its empty tool, which the shared set of that group brings.
            if (std::none_of(carried.begin(), carried.end(), [&](const auto& old) { return groupOf(old) == group; })) {
                for (const auto& [name, shared] : {std::pair{"Items", "AvatarSharedItems"}, std::pair{"Props", "AvatarSharedProps"},
                    std::pair{"Mode", "AvatarSharedJumpModes"}, std::pair{"Powerups", "AvatarSharedPowerups"},
                    std::pair{"Abilities", "AvatarSharedAbilities"}, std::pair{"Abilities2", "AvatarSharedAbilities2"}})
                    if (group == name) if (const auto* tools = index.set(shared)) {
                        slots.push_back("+" + tools->name);
                        carried.insert(carried.end(), tools->slots.begin(), tools->slots.end());
                    }
                if (std::any_of(carried.begin(), carried.end(), [&](const auto& old) { return same(old, id); })) return;
            }
            const auto* tool = index.tool(id);
            const auto name = own.contains(lower(id)) ? own.at(lower(id)).first : tool->id;
            slots.push_back(name);
            carried.push_back(name);
            for (const auto& next : autoEquip(name)) give(next);  // Drawn automatically, so it must be there.
        };
        for (const auto& [_, entry] : own) give(entry.first);
        for (const auto& id : g.tools) give(id);
        for (const auto& id : g.start) if (!id.empty()) give(id);

        // Starting tools: the kit's order, with the manifest's choice in place of the same group.
        std::array<bool, SlotCount> placed{};
        for (unsigned i = 1; i <= SlotCount; ++i) {
            auto id = string(*kit, {"AgentGadgets", "ToolSetManager", "AutoStartTool" + std::to_string(i)});
            if (id.empty()) continue;
            const auto group = groupOf(id);
            unsigned slot = 0;
            while (slot < SlotCount && group != toolGroups[slot]) ++slot;
            if (slot == SlotCount || placed[slot]) continue;
            if (!g.start[slot].empty()) id = g.start[slot];
            if (std::none_of(carried.begin(), carried.end(), [&](const auto& old) { return same(old, id); })) continue;
            placed[slot] = true;
            startTools.push_back(id);
        }
        for (unsigned slot = 0; slot < SlotCount; ++slot) {
            if (g.start[slot].empty()) continue;
            if (groupOf(g.start[slot]) != toolGroups[slot])
                throw std::runtime_error(g.start[slot] + " belongs to the group " + groupOf(g.start[slot]) + ", so it cannot be the " + toolSettings[slot]);
            if (!placed[slot]) startTools.push_back(g.start[slot]);
        }
        if (startTools.empty()) throw std::runtime_error("the character would start without any tool; set Item or Prop");

        // Files and actors those tools need.
        toolFiles = copied;
        for (const auto& id : carried) if (const auto* tool = index.tool(id)) {
            if (same(tool->file, sharedToolFile)) continue;
            appendUnique(toolFiles, tool->file);
            for (const auto& key : tool->actors) appendUnique(toolActors, lower(key));
        }
        // Shared tools the figure starts with, or adds, bring their actors as well.
        for (const auto& id : startTools) if (const auto* tool = index.tool(id)) for (const auto& key : tool->actors) appendUnique(toolActors, lower(key));
        for (const auto& id : g.tools) if (const auto* tool = index.tool(id)) for (const auto& key : tool->actors) appendUnique(toolActors, lower(key));
        for (const auto& [_, entry] : own) for (const auto& id : splitList(entry.second->text("Actor"))) {
            const auto* actors = file_.table->table("Actors");
            const auto* row = actors ? actors->table(id) : nullptr;
            std::string where;
            if (!row) if (const auto* native = toolRow("Actors", id, where); native && native->isTable()) {
                row = native->table.get();
                if (!same(where, sharedToolFile)) appendUnique(toolFiles, where);
            }
            if (!row) throw std::runtime_error("ToolData names an unknown tool actor: " + id);
            appendUnique(toolActors, lower(row->text("CreationKey")));
        }

        g.toolSet = f.gateway;
        auto entries = table();
        for (std::size_t i = 0; i < slots.size(); ++i) entries.table->fields["Slot" + std::to_string(i)] = text(slots[i]);
        child(*file_.table, "ToolSet").fields[g.toolSet] = std::move(entries);
        addGenerated(assets, file("_toolset"), "-- LiteralCrab: tools of " + f.name + "\nToolSetTable=" + data::literal(file_) + "\n");
        if (privateMunitions)
            addGenerated(assets, file("_munitions"), "-- LiteralCrab: munitions of " + f.name + "\nMunitionsTable=" + data::literal(munitions) + "\n");
        std::string started;
        for (const auto& id : startTools) started += (started.empty() ? "" : ", ") + id;
        note("tools of " + set->name + (own.empty() ? "" : " and " + std::to_string(own.size()) + " own tool(s)") + "; starts with " + started);
    }

    // Cars have no tool set. Their weapons come with pickups and the skill tree.
    void carKit() {
        kitFigure = base;
        kit = source;
        if (!explicitCarTemplate && sourceRow) g.engineAudio = carEngineAudio(sourceRow->name);
        if (g.engineAudio.empty()) g.engineAudio = carEngineAudio(base.gateway);
        const bool asked = !g.inventorySource.empty() || !g.inventoryExclude.empty() || !g.tools.empty() || !g.toolOverlay.empty() || g.aimOffset ||
            std::any_of(g.start.begin(), g.start.end(), [](const auto& name) { return !name.empty(); });
        note(asked ? "cars have no tools: Item, Prop, Ability, Tools, Inventory, AimOffset and ToolData settings are ignored" : "a car, without tools");
    }
    void buildSkills() {
        std::string name = g.skillTree;
        std::string hero = kitFigure.gateway;
        if (hero.empty() && stockFigure(g.sourceActor)) hero = stockFigure(g.sourceActor)->gateway;
        if (const auto* figure = name.empty() ? nullptr : stockFigure(name)) {
            hero = figure->gateway;
            name = string(*stock(catalog, hero).dna, {"AgentGadgets", "Progression", "FileName"});
        } else if (name.empty()) {
            name = string(kitFigure.dna ? *kitFigure.dna : *source, {"AgentGadgets", "Progression", "FileName"});
            if (name.empty()) name = string(*base.dna, {"AgentGadgets", "Progression", "FileName"});
        }
        const auto path = "gamedb/core/" + lower(name) + ".lua";
        if (!catalog.exists(path)) throw std::runtime_error("the game has no skill tree named " + name);
        treeFile = path;
        const auto* native = catalog.chunk(path).table("ProgressionTable");
        if (!native || !native->table("ProgressionGrid") || !native->table("Upgrades")) throw std::runtime_error("unsupported skill tree: " + name);
        Value nativeValue; nativeValue.type = Value::Type::Table; nativeValue.table = std::make_shared<Table>(*native);
        auto tree = copy(nativeValue);
        if (!g.skillOverlay.empty()) {
            const auto globals = data::parseText(g.skillOverlay);
            merge(*tree.table, *globals.table("ProgressionTable"));
        }
        auto& upgrades = child(*tree.table, "Upgrades");
        auto& values = child(*tree.table, "BaseValues");
        auto& grid = child(*tree.table, "ProgressionGrid");
        applyStats(values, grid);

        // The game finds upgrades by name across every loaded tree, so a private tree needs its
        // own names. Names from the always loaded common file stay as they are.
        const auto rename = [&](Table& rows) {
            std::map<std::string, Value> renamed;
            for (auto& [key, row] : rows.fields) renamed[prefix() + key] = std::move(row);
            rows.fields = std::move(renamed);
        };
        std::set<std::string> upgradeNames, valueNames;
        for (const auto& [key, _] : upgrades.fields) upgradeNames.insert(key);
        for (const auto& [key, _] : values.fields) valueNames.insert(key);
        const auto refer = [&](Value& value, const std::set<std::string>& names) {
            if (value.isString() && names.contains(value.string)) value.string = prefix() + value.string;
        };
        for (auto& [_, cell] : grid.fields) if (cell.isTable())
            if (const auto found = cell.table->fields.find("Upgrade"); found != cell.table->fields.end()) refer(found->second, upgradeNames);
        for (auto& [_, value] : child(grid, "BaseValueList").fields) refer(value, valueNames);
        for (auto& [_, bit] : child(*tree.table, "BitMap").fields) if (bit.isTable())
            if (const auto found = bit.table->fields.find("Upgrade"); found != bit.table->fields.end()) refer(found->second, upgradeNames);
        for (auto& [_, upgrade] : upgrades.fields) if (upgrade.isTable()) {
            auto& row = upgrade.table->fields;
            // The centre tile shows the hero.
            if (const auto icon = row.find("UpgradeIcon"); icon != row.end() && lower(icon->second.string).starts_with("hud_playericons_"))
                icon->second.string = f.hudIcon.substr(f.hudIcon.rfind('/') + 1);
            // Shipped texts name their hero. Private keys let the text lookup put the new name there.
            for (const auto* field : {"UpgradeName", "Description"}) {
                const auto found = row.find(field);
                if (found == row.end() || !found->second.isString() || found->second.string.empty() || lower(found->second.string).starts_with("lcr_")) continue;
                const auto key = prefix() + found->second.string;
                if (std::none_of(f.skillTexts.begin(), f.skillTexts.end(), [&](const auto& item) { return item.first == key; }))
                    f.skillTexts.emplace_back(key, found->second.string);
                found->second.string = key;
            }
        }
        rename(upgrades);
        rename(values);
        g.treeName = f.gateway + "_Skills";
        for (const auto& owner : {hero, base.gateway}) if (!owner.empty()) appendUnique(f.heroKeys, heroKey(owner));
        tree.table->fields["Name"] = text(g.treeName);
        addGenerated(assets, "gamedb/core/" + lower(g.treeName) + ".lua",
            "-- LiteralCrab: skill tree of " + f.name + "\nProgressionTable=" + data::literal(tree) + "\n");
        note("skill tree of " + name + (g.stats.empty() ? "" : " with " + std::to_string(g.stats.size()) + " changed stat(s)"));
    }
    // [Character.Stats]: base values by attribute name, where the tree starts from.
    void applyStats(Table& values, Table& grid) {
        const auto split = [](const std::string& list) {
            std::vector<std::string> parts;
            for (std::size_t at = 0; at <= list.size();) {
                const auto end = std::min(list.find(',', at), list.size());
                auto part = list.substr(at, end - at);
                while (!part.empty() && part.front() == ' ') part.erase(part.begin());
                while (!part.empty() && part.back() == ' ') part.pop_back();
                parts.push_back(part);
                at = end + 1;
            }
            return parts;
        };
        const auto* common = catalog.chunk("gamedb/core/commonupgrades.lua").table("ProgressionTable");
        const auto* shared = common ? common->table("BaseValues") : nullptr;
        auto& used = child(grid, "BaseValueList");
        for (const auto& [attribute, value] : g.stats) {
            bool changed{};
            for (auto& [slot, reference] : used.fields) {
                if (!reference.isString()) continue;
                auto found = values.fields.find(reference.string);
                if (found == values.fields.end()) {
                    // A value of the common file is shared by every figure: change a copy.
                    const auto* native = shared ? shared->field(reference.string) : nullptr;
                    if (!native || !native->isTable()) continue;
                    const auto names = split(native->table->text("AttributeName"));
                    if (std::none_of(names.begin(), names.end(), [&](const auto& name) { return same(name, attribute); })) continue;
                    found = values.fields.emplace(reference.string, copy(*native)).first;
                }
                if (!found->second.isTable()) continue;
                auto& row = *found->second.table;
                const auto names = split(row.text("AttributeName"));
                const auto at = std::find_if(names.begin(), names.end(), [&](const auto& name) { return same(name, attribute); });
                if (at == names.end()) continue;
                const auto position = static_cast<std::size_t>(at - names.begin());
                auto& current = row.fields["Value"];
                if (current.isString()) {
                    auto parts = split(current.string);
                    parts.resize(std::max(parts.size(), names.size()), "0");
                    parts[position] = value;
                    current.string.clear();
                    for (const auto& part : parts) current.string += (current.string.empty() ? "" : ",") + part;
                } else current = number(std::strtod(value.c_str(), nullptr));
                changed = true;
            }
            if (changed) continue;
            // Not a starting value of this tree yet. Accept only attributes the game knows.
            if (!knownAttribute(attribute)) throw std::runtime_error("[Character.Stats] names an attribute no shipped skill tree uses: " + attribute);
            auto row = table();
            row.table->fields["AttributeName"] = text(attribute);
            row.table->fields["Value"] = number(std::strtod(value.c_str(), nullptr));
            const auto name = "STAT_" + attribute;
            values.fields[name] = std::move(row);
            unsigned slot = 0;
            while (used.fields.contains("BaseValue" + std::to_string(slot))) ++slot;
            used.fields["BaseValue" + std::to_string(slot)] = text(name);
        }
    }
    bool knownAttribute(const std::string& attribute) {
        std::vector<std::string> files{"gamedb/core/commonupgrades.lua"};
        for (const auto& figure : stockFigures()) if (figure.biped || carFigure(figure.gateway)) try {
            files.push_back("gamedb/core/" + lower(string(*stock(catalog, figure.gateway).dna, {"AgentGadgets", "Progression", "FileName"})) + ".lua");
        } catch (const std::exception&) { /* No tree. */ }
        for (const auto& path : files) try {
            const auto* tree = catalog.chunk(path).table("ProgressionTable");
            for (const auto* tab : {"BaseValues", "Upgrades"}) if (const auto* rows = tree ? tree->table(tab) : nullptr)
                for (const auto& [_, row] : rows->fields) if (row.isTable())
                    for (const auto& name : splitList(row.table->text("AttributeName"))) if (same(name, attribute)) return true;
        } catch (const std::exception&) { /* An unreadable tree names nothing. */ }
        return false;
    }

    void buildDna() {
        Value native; native.type = Value::Type::Table; native.table = std::make_shared<Table>(ownBody ? *source : *base.dna);
        auto dna = copy(native);
        auto& root = *dna.table;
        auto& gadgets = child(root, "AgentGadgets");
        auto& identity = child(gadgets, "Identification");
        const auto sourceText = [&](std::initializer_list<std::string_view> keys) { return string(*source, keys); };
        if (!ownBody) {
            // The template's body with the source's looks and voice.
            auto& entity = child(gadgets, "EntityInstance");
            entity.fields["ModelName"] = text(sourceModel);
            if (const auto* node = data::path(*source, {"AgentGadgets", "EntityInstance", "RootNode"})) entity.fields["RootNode"] = copy(*node);
            if (const auto dialog = sourceText({"AgentGadgets", "Identification", "DialogID"}); !dialog.empty()) identity.fields["DialogID"] = text(dialog);
            // Broken pieces: the source's, or the template's like shipped figures that have none.
            const auto pieces = sourceText({"AgentGadgets", "DynamicExploder", "dynexp_pieceFile"});
            if (!pieces.empty() && catalog.exists(customAssetPath(f, pieces) + ".oct")) {
                auto& exploder = child(gadgets, "DynamicExploder");
                const auto piece = [](const std::string& key) {
                    return key.starts_with("dynexp_piece") || (key.starts_with("dynexp_control") && key.size() > 14);
                };
                std::erase_if(exploder.fields, [&](const auto& item) { return piece(item.first); });
                for (const auto& [key, value] : data::path(*source, {"AgentGadgets", "DynamicExploder"})->table->fields)
                    if (piece(key)) exploder.fields[key] = copy(value);
            }
            for (const auto* key : {"ActorScaleMedian", "ActorScaleDeviation"}) if (const auto* value = source->field(key)) root.fields[key] = copy(*value);
        } else {
            // The controls only drive actor types the game lists as playable.
            const auto mask = identity.text("ActorTypeMask");
            if (avatarTypeSchema.find("mask=\"" + mask + "\"") == std::string_view::npos) {
                identity.fields["ActorTypeMask"] = text(base.mask);
                note("actor type '" + mask + "' is not playable; the private copy uses " + base.mask);
            }
        }
        identity.fields["Name"] = text(f.gateway);
        // Unfinished cars lack the breaking apart, damage and dialog parts of the finished ones.
        if (car) fillMissing(root, *base.dna);
        // Weapon and combat sounds belong to the tools' owner.
        if (const auto bank = !g.audio.empty() ? g.audio : string(*kit, {"AgentGadgets", "Identification", "LoadAudio"}); !bank.empty())
            identity.fields["LoadAudio"] = text(bank);
        if (!car) {
            auto& tools = gadgets.fields["ToolSetManager"] = table();
            tools.table->fields["ToolSet"] = text(g.toolSet);
            for (std::size_t i = 0; i < startTools.size(); ++i) tools.table->fields["AutoStartTool" + std::to_string(i + 1)] = text(startTools[i]);
        }
        auto& progression = gadgets.fields["Progression"] = table();
        progression.table->fields["FileName"] = text(g.treeName);
        child(gadgets, "Avatar").fields["iconName"] = text(f.hudIcon);
        // Timing overrides describe the animations in use.
        auto& tree = child(gadgets, "AnimTree");
        const auto overrides = animationOverrides();
        if (overrides.empty()) tree.fields.erase("OverrideFile"); else tree.fields["OverrideFile"] = text(overrides);
        // Vehicle pads of the story play sets act only for characters with this gadget. Every 2.0
        // figure has it; the pads keep their own locks.
        if (!car && !data::path(root, {"AgentGadgets", "SummonMount"}))
            if (const auto* mounts = data::path(*stock(catalog, "AVG_CaptainAmerica").dna, {"AgentGadgets", "SummonMount"})) gadgets.fields["SummonMount"] = copy(*mounts);
        if (g.aimOffset && !car) {
            auto offset = table();
            for (unsigned i = 0; i < 3; ++i) offset.table->indices[i + 1.0] = number((*g.aimOffset)[i]);
            child(gadgets, "TargetMode").fields["TargetingNormalOffset"] = std::move(offset);
        }
        if (!g.dnaOverlay.empty()) {
            const auto globals = data::parseText(g.dnaOverlay);
            if (const auto* changes = globals.table("DNA")) merge(root, *changes);
            if (const auto* paths = globals.table("Remove")) for (const auto& [_, path] : paths->indices) {
                if (!path.isString() || path.string.empty()) throw std::runtime_error("Remove must list dotted DNA paths");
                auto* node = &root;
                std::size_t at{};
                for (auto dot = path.string.find('.'); node && dot != std::string::npos; at = dot + 1, dot = path.string.find('.', at)) {
                    const auto found = node->fields.find(path.string.substr(at, dot - at));
                    node = found != node->fields.end() && found->second.isTable() ? found->second.table.get() : nullptr;
                }
                if (!node || !node->fields.erase(path.string.substr(at))) note("Remove: the DNA has no " + path.string);
            }
            note("author DNA changes applied");
        }
        remapAliases(dna, f.assetAliases);
        g.dnaPath = "characters/literalcrab/" + lower(f.gateway) + ".dnax";
        addGenerated(assets, g.dnaPath, "-- " + customDnaMarker(f) + "\nDNA=" + data::literal(dna) + "\n");
    }
    std::string animationOverrides() {
        if (built.mode == AnimationMode::Template) return string(*animator.dna, {"AgentGadgets", "AnimTree", "OverrideFile"});
        return string(*source, {"AgentGadgets", "AnimTree", "OverrideFile"});
    }

    void buildRows() {
        // The character's rows start as a copy of the figure whose body it uses.
        const bool ownRow = ownBody && sourceRow && avatarRow(*sourceRow) && catalog.dependencies("toybox", sourceRow->name);
        const auto& bodyName = ownRow ? sourceRow->name : base.actor;
        std::vector<std::string> worlds{"toybox"};
        if (car) {
            // The native car exclusion check matches the exact gateway playset, even in Toy Boxes.
            if (!f.playset.empty()) note("Playset ignored for cars. Use CharactersInAnyPlayset for story worlds");
            f.playset = "Cars";
        } else if (!everyWorld) {
            for (const auto& world : splitList(f.playset)) worlds.push_back(lower(world));
        }
        const auto& dna = *catalog.chunk(g.dnaPath).table("DNA");
        for (const auto& world : worlds) {
            const NativeActor* row{};
            const Table* needs{};
            for (const auto& name : {bodyName, bodyName + "_ps"}) {
                row = catalog.actorIn(world, name);
                needs = row ? catalog.dependencies(world, name) : nullptr;
                if (needs) break;
            }
            if (!needs) {
                if (world == "toybox") throw std::runtime_error("no Toy Box rows to copy for " + bodyName);
                note("no rows to copy in the " + world + " play set; set [Gameplay] CharactersInAnyPlayset=1 to use the character there");
                continue;
            }
            const auto& body = dnaTable(catalog, row->dna);
            std::vector<std::string> files, includes;
            std::set<std::string> dropped{"dna|" + lower(withoutExtension(row->dna)), "entity|" + lower(string(body, {"AgentGadgets", "EntityInstance", "ModelName"})),
                "entity|" + lower(string(body, {"AgentGadgets", "DynamicExploder", "dynexp_pieceFile"}))};
            appendUnique(files, "DNA|" + withoutExtension(g.dnaPath));
            appendUnique(files, "Entity|" + string(dna, {"AgentGadgets", "EntityInstance", "ModelName"}));
            if (const auto pieces = string(dna, {"AgentGadgets", "DynamicExploder", "dynexp_pieceFile"}); !pieces.empty()) appendUnique(files, "Entity|" + pieces);
            const auto take = [&](const Table* from, bool effectsOnly) {
                for (const auto& item : strings(from, "Files")) {
                    const auto key = lower(item);
                    if (dropped.contains(key) || (key.starts_with("gamedb|") && (key.ends_with("|progression") || key.ends_with("|toolset")))) continue;
                    if (effectsOnly && !key.starts_with("cho|") && !key.starts_with("materialbundle|")) continue;
                    appendUnique(files, item);
                }
                for (const auto& item : strings(from, "Includes")) {
                    const auto bar = item.rfind('|');
                    if (bar == std::string::npos) continue;
                    const auto kind = item.substr(bar + 1);
                    if ((effectsOnly && kind != "Munition") || !catalog.mapped(world, kind, item.substr(0, bar))) continue;
                    appendUnique(includes, item);
                }
            };
            take(needs, false);
            // Effects and hits the animations name: the source's own and the borrowed ones.
            if (sourceRow && built.mode != AnimationMode::Template) take(catalog.dependencies(sourceRow->list, sourceRow->name), true);
            if (built.mode != AnimationMode::Source) take(catalog.dependencies("toybox", animator.actor), true);
            if (kitFigure.dna) take(catalog.dependencies("toybox", kitFigure.actor), true);
            if (car) carParts(files, includes, world);
            for (const auto& key : toolActors)
                if (catalog.mapped(world, "Actor", key)) appendUnique(includes, key + "|Actor");
                else note("tool actor " + key + " is unavailable in " + world);
            for (const auto& name : munitionIncludes) if (catalog.mapped(world, "Munition", name)) appendUnique(includes, name + "|Munition");
            for (const auto& name : g.preloadActors) {
                if (!catalog.mapped(world, "Actor", name)) throw std::runtime_error("PreloadActors names an unknown actor: " + name);
                appendUnique(includes, lower(name) + "|Actor");
            }
            for (const auto& name : g.preloadIncludes) {
                if (!catalog.mapped(world, "Include", name)) throw std::runtime_error("PreloadIncludes names an unknown group: " + name);
                appendUnique(includes, lower(name) + "|Include");
            }
            if (const auto overrides = string(dna, {"AgentGadgets", "AnimTree", "OverrideFile"}); !overrides.empty() && catalog.exists(overrides))
                appendUnique(files, "FiberSafeFileCache|" + lower(overrides));
            appendUnique(files, "FlashImg|" + f.hudIcon);
            // Preload the active audio bank (especially when overridden or borrowed from another kit)
            // and the source's own voice bank when different.
            const auto dnaAudio = string(dna, {"AgentGadgets", "Identification", "LoadAudio"});
            if (!dnaAudio.empty() && soundBank(dnaAudio)) appendUnique(files, formatSoundBank(dnaAudio));
            if (const auto voice = sourceVoiceBank(); !voice.empty() && !same(voice, dnaAudio) && soundBank(voice))
                appendUnique(files, formatSoundBank(voice));
            for (auto item : g.preloadFiles) {
                const auto bar = item.find('|');
                const auto kind = lower(item.substr(0, bar));
                // 1.0 wrote choreographies with their folders, 2.0 by name.
                if (kind == "cho" && lower(item).starts_with("cho|choreographies/")) item = "Cho|" + item.substr(item.rfind('/') + 1);
                if (kind == "audio") {
                    std::string formatted;
                    if (!audioPreload(item.substr(bar + 1), formatted)) {
                        if (world == "toybox") note("PreloadFiles: the game has no sound bank " + item.substr(bar + 1) + "; ignored");
                        continue;
                    }
                    appendUnique(files, formatted);
                    continue;
                }
                appendUnique(files, customAssetPath(f, item));
            }
            appendUnique(files, "GameDB|gamedb/core/" + lower(g.treeName) + ".lua|1|progression");
            for (const auto& path : toolFiles) appendUnique(files, "GameDB|" + path + "|1|toolset");
            if (!car) appendUnique(files, "GameDB|" + file("_toolset") + "|1|toolset");
            if (privateMunitions) appendUnique(files, "GameDB|" + file("_munitions") + "|1|munitions");

            auto actor = table();
            actor.table->fields["Name"] = text(lower(f.actor));
            actor.table->fields["Type"] = text(car ? row->type : "Avatar");
            if (!row->subType.empty()) actor.table->fields["SubType"] = text(row->subType);
            // modelDef would dress the figure in the copied figure's outfit.
            actor.table->fields["Parms"] = text("DNAFile=" + g.dnaPath + (car ? paint(row->parms) : ""));
            auto dependencies = table();
            dependencies.table->fields["Files"] = list(files);
            dependencies.table->fields["Includes"] = list(includes);
            g.rows.push_back({world, data::literal(actor), data::literal(dependencies)});
        }
    }
    // What the finished template car loads and an unfinished one lacks: weapons, trailer, tow chain.
    void carParts(std::vector<std::string>& files, std::vector<std::string>& includes, const std::string& world) {
        const auto* needs = catalog.dependencies("toybox", base.actor);
        for (const auto& item : strings(needs, "Files")) if (lower(item).starts_with("cho|") && lower(item).find("lights_") == std::string::npos) appendUnique(files, item);
        for (const auto& item : strings(needs, "Includes")) {
            const auto bar = item.rfind('|');
            if (bar != std::string::npos && catalog.mapped(world, item.substr(bar + 1), item.substr(0, bar))) appendUnique(includes, item);
        }
        if (same(g.engineAudio, "av_mater_engine")) appendUnique(files, "Audio|cars_mater_monster.fev");
    }
    // McQueen's paint is part of his actor row.
    static std::string paint(const std::string& parms) {
        const auto at = parms.find("modelDef=");
        return at == std::string::npos ? std::string{} : "; " + parms.substr(at, parms.find(';', at) - at) + ";";
    }
    bool audioFileExists(const std::string& relative) {
        const auto key = lower(relative);
        if (assets.find(key) || assets.member(key)) return true;
        std::wstring file_ = catalog.gameAssets() + L"\\" + std::wstring(key.begin(), key.end());
        std::replace(file_.begin(), file_.end(), L'/', L'\\');
        const auto attributes = GetFileAttributesW(file_.c_str());
        return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
    }
    static std::pair<std::string, std::string> splitSoundBank(const std::string& spec) {
        const auto colon = spec.find(':');
        auto project = lower(colon == std::string::npos ? spec : spec.substr(0, colon));
        auto group = colon == std::string::npos ? std::string{} : lower(spec.substr(colon + 1));
        if (project.ends_with(".fev")) project.resize(project.size() - 4);
        return {std::move(project), std::move(group)};
    }
    static std::string formatSoundBank(const std::string& spec) {
        const auto [project, group] = splitSoundBank(spec);
        return group.empty() ? "Audio|" + project + ".fev" : "Audio|" + project + ".fev:" + group;
    }
    bool soundBank(const std::string& spec) {
        const auto [project, _] = splitSoundBank(spec);
        return !project.empty() && audioFileExists("sound/" + project + ".fev");
    }
    bool audioPreload(const std::string& spec, std::string& formatted) {
        const auto key = lower(spec);
        if (key.find(':') != std::string::npos) {
            if (!soundBank(key)) return false;
            formatted = formatSoundBank(key);
            return true;
        }
        if (key.ends_with(".dlg")) {
            if (!audioFileExists("sound/dialog/" + key) && !audioFileExists("sound/" + key)) return false;
            formatted = "Audio|" + key;
            return true;
        }
        if (key.ends_with(".fsb")) {
            const auto stem = key.substr(0, key.size() - 4);
            bool found = audioFileExists("sound/" + key) || audioFileExists("sound/dialog/enu/" + key);
            for (const std::string_view suffix : {"_str", "_tb", "_ps"})
                found = found || audioFileExists("sound/dialog/enu/" + stem + std::string(suffix) + ".fsb") ||
                    audioFileExists("sound/" + stem + std::string(suffix) + ".fsb");
            if (!found) {
                const auto suffixMatch = [&](std::string_view path) {
                    if (!path.starts_with("sound/dialog/") || !path.ends_with(".fsb")) return false;
                    const auto slash = path.rfind('/');
                    const auto leaf = path.substr(slash + 1);
                    if (leaf == key) return true;
                    for (const std::string_view suffix : {"_str", "_tb", "_ps"})
                        if (leaf == stem + std::string(suffix) + ".fsb") return true;
                    return false;
                };
                for (const auto& r : assets.redirects) if (suffixMatch(r.path)) { found = true; break; }
                for (const auto& m : assets.members) if (!found && suffixMatch(m.name)) { found = true; break; }
            }
            if (!found) return false;
            formatted = "Audio|" + key;
            return true;
        }
        if (!soundBank(key)) return false;
        formatted = formatSoundBank(key);
        return true;
    }
    // Some shipped NPC/cut DNAs omit LoadAudio (or store a boolean) even though a matching .fev exists.
    std::string sourceVoiceBank() {
        if (const auto explicitBank = string(*source, {"AgentGadgets", "Identification", "LoadAudio"}); !explicitBank.empty())
            return explicitBank;
        auto stem = lower(withoutExtension(g.sourceDna));
        if (const auto slash = stem.rfind('/'); slash != std::string::npos) stem.erase(0, slash + 1);
        std::vector<std::string> candidates;
        const auto add = [&](std::string name) {
            if (!name.empty() && std::find(candidates.begin(), candidates.end(), name) == candidates.end())
                candidates.push_back(std::move(name));
        };
        add(stem);
        if (stem.ends_with("mg") && stem.size() > 2) add(stem.substr(0, stem.size() - 2));
        if (stem.ends_with("_npc") && stem.size() > 4) add(stem.substr(0, stem.size() - 4));
        if (stem.ends_with("npc") && stem.size() > 3) add(stem.substr(0, stem.size() - 3));
        const auto first = stem.find('_');
        const auto second = first != std::string::npos ? stem.find('_', first + 1) : std::string::npos;
        if (second != std::string::npos && stem.find('_', second + 1) == std::string::npos)
            add(stem.substr(0, second) + stem.substr(second + 1));
        add(stem + "mg");
        if (second != std::string::npos) add(stem.substr(0, second));
        for (const auto& name : candidates) if (soundBank(name)) return name;
        return {};
    }
};

constexpr std::string_view actorPatch = R"lua(
local first, _, log, environment = ...
local data = type(first) == 'table' and first or rawget(environment, 'Data')
local records = type(data) == 'table' and rawget(data, 'Type') == 'ActorList' and rawget(data, 'Records')
if type(records) ~= 'table' then return end
for _, figure in ipairs(figures) do
    local taken = false
    for _, row in pairs(records) do
        if type(row) == 'table' and type(row.Name) == 'string' and string.lower(row.Name) == figure.row.Name then taken = true end
    end
    if taken then log('SKIPPED: actor ' .. figure.row.Name .. ' already exists')
    else
        records[#records + 1] = figure.row
        log('ADDED: actor ' .. figure.row.Name)
    end
end
)lua";
constexpr std::string_view dependencyPatch = R"lua(
local first, _, log, environment = ...
local map = type(first) == 'table' and (rawget(first, 'DataMap') or first) or rawget(environment, 'DataMap')
local actors = type(map) == 'table' and rawget(map, 'Actor')
if type(actors) ~= 'table' then return end
for _, figure in ipairs(figures) do
    if rawget(actors, figure.name) ~= nil then log('SKIPPED: dependencies of ' .. figure.name .. ' already exist')
    else
        rawset(actors, figure.name, figure.row)
        log('ADDED: dependencies of ' .. figure.name)
    end
end
)lua";
}

std::string customDnaMarker(const CustomFigure& f) { return "LiteralCrabCustomDNA:" + f.name; }

void prepareCustomCharacters(mods::AssetIndex& assets, const std::wstring& gameAssets, bool everyWorld,
    std::vector<CustomFigure>& figures, std::vector<std::string>& messages) {
    if (figures.empty()) return;
    NativeCatalog catalog(assets, gameAssets);
    StockModels models;
    std::erase_if(figures, [&](CustomFigure& f) {
        // A figure that fails half way must leave nothing behind.
        auto members = assets.members;
        auto redirects = assets.redirects;
        bool picture = false;
        try {
            if (!f.assetDirectory.empty()) {
                preparePrivateAssetDirectory(assets, gameAssets, f.modPath, f.assetDirectory, std::to_string(f.sku), f.assetAliases);
                messages.push_back("Custom assets " + f.name + ": " + std::to_string(assets.members.size() - members.size()) + " file(s) mounted privately from its mod folder");
            }
            Builder(catalog, assets, models, f, everyWorld, messages).run();
            picture = true;
            prepareCustomCharacterPictures(assets, catalog, f, messages);
            messages.push_back("Custom character " + f.name + ": ready");
            return false;
        } catch (const std::exception& error) {
            assets.members.swap(members);
            assets.redirects.swap(redirects);
            messages.push_back("Custom character " + f.name + (picture ? ": REJECTED picture: " : ": REJECTED: ") + error.what());
            return true;
        }
    });
}

void addCustomCharacterPatches(mods::Index& index, const std::vector<CustomFigure>& figures) {
    struct World { const char* name; const char* actors; const char* marker; const char* map; const char* mapMarker; };
    // The markers find lists the game loads without a file name; character_freedom_data.cpp uses
    // the same ones.
    constexpr World worlds[] = {
        {"toybox", "toybox_actors.lua", "contains:av_cars_francesco", "toyboxdatamap.lua", "contains:tb_donaldduck.avatar.btx"},
        {"avengers", "avengers_actors.lua", "contains:avg_blackwidow_ps", "avengersdatamap.lua", "contains:Cho|celeb_avengers"},
        {"spiderman", "spiderman_actors.lua", "contains:spd_spiderman_ps", "spidermandatamap.lua", "contains:Cho|celeb_spiderman"},
        {"guardians", "guardians_actors.lua", "contains:gog_starlord_ps", "guardiansdatamap.lua", "contains:Cho|celeb_guardians"},
    };
    for (const auto& world : worlds) {
        std::string actors, dependencies;
        for (const auto& f : figures) for (const auto& row : f.gameplay.rows) if (row.world == world.name) {
            actors += "{row=" + row.actorLua + "},\n";
            dependencies += "{name=" + mods::luaQuote(lower(f.actor)) + ",row=" + row.dependencyLua + "},\n";
        }
        if (actors.empty()) continue;
        index.addBuiltinPatch({world.actors, world.marker}, "custom_character_actors", "local figures={\n" + actors + "}\n" + std::string(actorPatch), "{}");
        index.addBuiltinPatch({world.map, world.mapMarker}, "custom_character_dependencies",
            "local figures={\n" + dependencies + "}\n" + std::string(dependencyPatch), "{}");
    }
    for (const auto& f : figures) if (!f.gameplay.dnaScript.empty())
        index.addBuiltinPatch({f.gameplay.dnaPath, "contains:" + customDnaMarker(f)}, "custom_dna_script_" + f.name, f.gameplay.dnaScript, "{}");
}
}
