// SPDX-License-Identifier: GPL-3.0-only
#include "characters/character_model.hpp"
#include "characters/scene_format.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace crabe::di2 {
namespace {
bool stringAtom(const scene::Atom& atom) { return atom.kind == 0x05 || atom.kind == 0x0B || atom.kind == 0x0A || atom.kind == 0x4A; }
// File references: the mesh, single animations and blends. Materials live inside the model bundle.
bool reference(const scene::Scene& s, const scene::Atom& atom) {
    return scene::name(s, atom) == "Filename" && scene::isText(atom) && !lowerPath(scene::text(s, atom)).ends_with(".mtl");
}
std::size_t required(const scene::Scene& s, std::size_t parent, std::string_view name) {
    const auto index = scene::child(s, parent, name);
    if (index == scene::npos) throw std::runtime_error("entity has no " + std::string(name) + " block");
    return index;
}
std::size_t meshAtom(const scene::Scene& s) {
    const auto index = required(s, required(s, 0, "Model"), "Filename");
    if (!scene::isText(s.atoms[index])) throw std::runtime_error("entity names no mesh");
    return index;
}
std::size_t channels(const scene::Scene& s) {
    const auto model = scene::child(s, 0, "Model");
    return model == scene::npos ? scene::npos : scene::child(s, model, "Channels");
}
// Alias (as written) and atom index of every animation, in order.
std::vector<std::pair<std::string, std::size_t>> animations(const scene::Scene& s) {
    std::vector<std::pair<std::string, std::size_t>> result;
    const auto files = scene::child(s, 0, "Files");
    if (files == scene::npos) return result;
    for (const auto index : scene::children(s, files))
        if (scene::name(s, s.atoms[index]) == "File" && scene::isText(s.atoms[index]))
            result.emplace_back(std::string(scene::text(s, s.atoms[index])), index);
    return result;
}
// The mesh path without its extension, which also names its archive.
std::string modelOf(const scene::Scene& entity, std::string_view directory) {
    const auto mesh = joinPath(directory, scene::text(entity, entity.atoms[meshAtom(entity)]));
    return mesh.substr(0, mesh.rfind('.'));
}
scene::Scene identical(const std::string& bytes, std::string_view what) {
    auto decoded = scene::decode(bytes);
    if (scene::encode(decoded) != bytes) throw std::runtime_error("entity does not re-encode identically: " + std::string(what));
    return decoded;
}
std::set<std::string> references(const scene::Scene& s, std::string_view directory) {
    std::set<std::string> result;
    for (const auto& atom : s.atoms) if (reference(s, atom)) result.insert(joinPath(directory, scene::text(s, atom)));
    return result;
}
std::string hex8(std::string_view raw) {
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    for (unsigned char c : raw) { text += digits[c >> 4]; text += digits[c & 15]; }
    return text;
}
std::string unhex8(std::string_view text) {
    std::string raw;
    for (std::size_t i = 0; i + 1 < text.size(); i += 2) raw += static_cast<char>(std::stoi(std::string(text.substr(i, 2)), nullptr, 16));
    return raw;
}
// Private texture key, distinct per namespace and source texture.
std::string textureKey(std::string_view namespaceKey, std::string_view canonical) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const auto part : {std::string_view("LiteralCrab archive texture:"), namespaceKey, std::string_view(":"), canonical})
        for (unsigned char c : part) { hash ^= c; hash *= 1099511628211ull; }
    std::string raw(8, '\0');
    for (unsigned i = 0; i < 8; ++i) raw[i] = static_cast<char>(hash >> (8 * i));
    return raw;
}
bool sameSubtree(const scene::Scene& a, std::size_t ai, const scene::Scene& b, std::size_t bi) {
    const auto aEnd = scene::subtreeEnd(a, ai), bEnd = scene::subtreeEnd(b, bi);
    if (aEnd - ai != bEnd - bi) return false;
    for (std::size_t i = 0; ai + i < aEnd; ++i) {
        const auto& x = a.atoms[ai + i];
        const auto& y = b.atoms[bi + i];
        if (x.depth - a.atoms[ai].depth != y.depth - b.atoms[bi].depth || x.kind != y.kind ||
            scene::name(a, x) != scene::name(b, y) || x.values.size() != y.values.size()) return false;
        for (std::size_t v = 0; v < x.values.size(); ++v)
            if (stringAtom(x) ? a.strings[x.values[v]] != b.strings[y.values[v]] : x.values[v] != y.values[v]) return false;
    }
    return true;
}
std::string entityBytes(NativeCatalog& catalog, const std::map<std::string, ArchiveEntry>& members, const std::string& path) {
    if (const auto* member = catalog.assets().member(path)) {
        std::string bytes;
        if (!catalog.assets().read(*member, bytes)) throw std::runtime_error("cannot read mod resource " + path);
        return bytes;
    }
    const auto found = members.find(path);
    return found == members.end() ? std::string{} : found->second.archive->read(found->second.archive->entries()[found->second.entry]);
}
}

namespace {
std::map<std::string, std::array<double, 3>> bindPose(const scene::Scene& s) {
    std::map<std::string, std::array<double, 3>> result;
    for (std::size_t i = 0; i < s.atoms.size(); ++i) {
        if (scene::name(s, s.atoms[i]) != "Influence") continue;
        const auto name = scene::child(s, i, "Name"), matrix = scene::child(s, i, "BindPoseSkinLocalToWorldMatrixInverseData");
        if (name == scene::npos || matrix == scene::npos || !scene::isText(s.atoms[name]) || s.atoms[matrix].values.size() != 16) continue;
        std::array<float, 16> m{};
        for (unsigned k = 0; k < 16; ++k) std::memcpy(&m[k], &s.atoms[matrix].values[k], 4);
        // Inverse bind (world to joint, row vectors): the joint's world position is -t R^T.
        std::array<double, 3> position{};
        for (unsigned axis = 0; axis < 3; ++axis)
            position[axis] = -(double(m[axis * 4]) * m[12] + double(m[axis * 4 + 1]) * m[13] + double(m[axis * 4 + 2]) * m[14]);
        result[lowerPath(scene::text(s, s.atoms[name]))] = position;
    }
    const auto head = result.find("head");
    if (head == result.end() || head->second[1] <= 0) return {};
    const auto height = head->second[1];
    for (auto& [_, position] : result) for (auto& value : position) value /= height;
    return result;
}
}

ModelInfo inspectModel(NativeCatalog& catalog, std::string_view model) {
    ModelInfo info;
    const auto path = lowerPath(model);
    auto members = catalog.modelMembers(path);
    info.mesh = path + ".oct";
    if (const auto bytes = entityBytes(catalog, members, path + ".bent"); !bytes.empty()) {
        const auto entity = scene::decode(bytes);
        info.entity = true;
        info.mesh = modelOf(entity, directoryOf(path)) + ".oct";
        members.merge(catalog.modelMembers(modelOf(entity, directoryOf(path))));
        for (const auto& [alias, _] : animations(entity)) info.aliases.insert(lowerPath(alias));
        info.motions = references(entity, directoryOf(path));
        info.motions.erase(info.mesh);
    }
    // Best effort: an unreadable mesh scene only leaves the skeleton unknown.
    try {
        const auto bytes = entityBytes(catalog, members, info.mesh);
        info.scene = !bytes.empty();
        if (info.scene) {
            const auto mesh = scene::decode(bytes);
            for (const auto& text : mesh.strings) if (text.starts_with("Cntrl_")) info.controls.insert(text);
            info.pose = bindPose(mesh);
        }
    } catch (const std::exception&) { info.controls.clear(); info.pose.clear(); }
    return info;
}

bool bipedSkeleton(const ModelInfo& model) {
    static constexpr std::string_view joints[] = {"Cntrl_Hips", "Cntrl_Head", "Cntrl_Clavicle_Left", "Cntrl_Clavicle_Right",
        "Cntrl_Elbow_Left", "Cntrl_Elbow_Right", "Cntrl_Hand_Left", "Cntrl_Hand_Right", "Cntrl_Knee_Left", "Cntrl_Knee_Right",
        "Cntrl_Ankle_Left", "Cntrl_Ankle_Right"};
    return std::all_of(std::begin(joints), std::end(joints), [&](auto joint) { return model.controls.contains(std::string(joint)); });
}

double rigDistance(const std::map<std::string, std::array<double, 3>>& a, const std::map<std::string, std::array<double, 3>>& b) {
    static constexpr std::string_view joints[] = {"head", "neck", "spine1", "spine2", "clavicle_left", "clavicle_right",
        "shoulder_left", "shoulder_right", "elbow_left", "elbow_right", "hand_left", "hand_right", "knee_left", "knee_right",
        "ankle_left", "ankle_right", "ball_left", "ball_right"};
    double total{};
    unsigned shared{};
    for (const auto joint : joints) {
        const auto x = a.find(std::string(joint)), y = b.find(std::string(joint));
        if (x == a.end() || y == b.end()) continue;
        double square{};
        for (unsigned axis = 0; axis < 3; ++axis) square += (x->second[axis] - y->second[axis]) * (x->second[axis] - y->second[axis]);
        total += std::sqrt(square);
        ++shared;
    }
    return shared < 8 ? -1 : total / shared;
}

PlayerModel preparePlayerModel(NativeCatalog& catalog, mods::AssetIndex& assets, std::string_view namespaceKey,
    std::string_view sourceModel, std::string_view templateModel, AnimationMode mode, ResourceAliases& aliases) {
    PlayerModel result;
    // An author's own textures or mesh files need a private model to appear on, whatever its animations.
    const bool edited = !aliases.empty();
    if (mode == AnimationMode::Source && !edited) return result;
    const auto source = lowerPath(sourceModel), sourceDirectory = directoryOf(source);
    const auto prefix = "characters/literalcrab/assets/" + std::string(namespaceKey) + "/";
    const auto entityName = prefix + source + ".bent";
    // An author's entity (AssetDirectory) is completed in place like a shipped one.
    const bool authored = assets.member(entityName) != nullptr;
    auto sourceMembers = catalog.modelMembers(source);
    std::string sourceBytes;
    if (authored) {
        if (!assets.read(*assets.member(entityName), sourceBytes)) throw std::runtime_error("cannot read " + entityName);
    } else sourceBytes = entityBytes(catalog, sourceMembers, source + ".bent");
    std::optional<scene::Scene> entity;
    if (!sourceBytes.empty()) entity = identical(sourceBytes, source + ".bent");
    // An entity can use a mesh from another character's folder.
    if (entity) sourceMembers.merge(catalog.modelMembers(modelOf(*entity, sourceDirectory)));
    if (mode == AnimationMode::Complete && !entity) throw std::runtime_error("Animations=Complete needs a source entity (BENT): " + source);
    if (templateModel.empty()) throw std::runtime_error("player animations need a template model");
    const auto donorPath = lowerPath(templateModel), donorDirectory = directoryOf(donorPath);
    if (donorPath == source && !edited) return result;
    const auto donorMembers = catalog.modelMembers(donorPath);
    const auto donorBytes = entityBytes(catalog, donorMembers, donorPath + ".bent");
    if (donorBytes.empty()) throw std::runtime_error("template entity not found: " + donorPath + ".bent");
    const auto donor = identical(donorBytes, donorPath + ".bent");
    const auto donorAnimations = animations(donor);
    std::set<std::string> present;
    if (entity) for (const auto& [alias, _] : animations(*entity)) present.insert(lowerPath(alias));
    const bool sameChannels = entity && channels(*entity) != scene::npos && channels(donor) != scene::npos &&
        sameSubtree(*entity, channels(*entity), donor, channels(donor));
    result.channelsDiffer = entity && !sameChannels;
    if (mode == AnimationMode::Source) {
        if (!entity) throw std::runtime_error("Animations=source needs a source entity (BENT): " + source);
    } else if (mode == AnimationMode::Auto) {
        // Enemies share the channels but animate their own fighting style with a few player
        // aliases. Only an entity with at least half of the template's aliases is a player's.
        const auto shared = static_cast<std::size_t>(std::count_if(donorAnimations.begin(), donorAnimations.end(),
            [&](const auto& item) { return present.contains(lowerPath(item.first)); }));
        if (authored && !sameChannels) return result;  // An author's own layout stays as supplied.
        mode = sameChannels && (authored || shared * 2 >= donorAnimations.size()) ? AnimationMode::Complete : AnimationMode::Template;
    } else if (mode == AnimationMode::Complete && !sameChannels)
        throw std::runtime_error("Animations=Complete needs an entity with the player channels; use Animations=Template");
    const auto retarget = [&](scene::Scene& s, scene::Atom& atom, std::string_view from) {
        scene::setText(s, atom, relativePath(sourceDirectory, joinPath(from, scene::text(s, atom))));
    };
    scene::Scene built;
    if (mode != AnimationMode::Template) {
        built = *entity;
        const auto files = scene::child(built, 0, "Files");
        if (files == scene::npos) throw std::runtime_error("entity has no Files block");
        std::vector<scene::Atom> appended;
        for (const auto& [alias, index] : donorAnimations) {
            if (mode == AnimationMode::Source) break;
            if (!present.insert(lowerPath(alias)).second) continue;
            const auto depth = built.atoms[files].depth + 1 - donor.atoms[index].depth;
            for (auto at = index, end = scene::subtreeEnd(donor, index); at < end; ++at) {
                auto atom = donor.atoms[at];
                atom.depth = static_cast<std::uint16_t>(atom.depth + depth);
                atom.name = scene::intern(built, donor.strings[atom.name]);
                if (stringAtom(atom)) for (auto& value : atom.values) value = scene::intern(built, donor.strings[value]);
                if (reference(built, atom)) retarget(built, atom, donorDirectory);
                appended.push_back(std::move(atom));
            }
            ++result.addedAliases;
        }
        // Nothing missing: the stock or authored entity stays in use as it is.
        if (!result.addedAliases && !edited) return result;
        built.atoms.insert(built.atoms.begin() + static_cast<std::ptrdiff_t>(scene::subtreeEnd(built, files)), appended.begin(), appended.end());
    } else {
        // The template keeps its channels and animations; only its mesh becomes the source's.
        const auto mesh = entity ? modelOf(*entity, sourceDirectory) + ".oct" : source + ".oct";
        built = donor;
        const auto index = meshAtom(built);
        for (std::size_t i = 0; i < built.atoms.size(); ++i)
            if (i != index && reference(built, built.atoms[i])) retarget(built, built.atoms[i], donorDirectory);
        scene::setText(built, built.atoms[index], relativePath(sourceDirectory, mesh));
        result.addedAliases = donorAnimations.size();
    }
    const auto bent = scene::encode(built);
    (void)identical(bent, "generated entity");

    // Every file the entity reaches, plus the source mesh's own sidecars.
    const auto locate = [&](const std::string& canonical) -> std::optional<mods::AssetMember> {
        // An author's AssetDirectory file (for example a custom mesh) is already mounted privately.
        if (const auto* own = assets.member(prefix + canonical)) return *own;
        if (const auto* replaced = assets.member(canonical)) return *replaced;
        for (const auto* list : std::initializer_list<const std::map<std::string, ArchiveEntry>*>{&sourceMembers, &donorMembers})
            if (const auto found = list->find(canonical); found != list->end()) {
                mods::AssetMember member;
                member.package = found->second.archive; member.entry = found->second.entry;
                return member;
            }
        return std::nullopt;
    };
    std::set<std::string> needed = references(built, sourceDirectory);
    std::vector<std::string> pending(needed.begin(), needed.end());
    while (!pending.empty()) {
        const auto path = pending.back(); pending.pop_back();
        if (!path.ends_with(".banm")) continue;
        const auto member = locate(path);
        if (!member) continue;  // Reported below.
        std::string bytes;
        if (!assets.read(*member, bytes)) throw std::runtime_error("cannot read " + path);
        for (const auto& child : references(scene::decode(bytes), directoryOf(path)))
            if (needed.insert(child).second) pending.push_back(child);
    }
    // A reference the author's or the shipped entity left unresolved keeps its previous behaviour.
    std::set<std::string> tolerated;
    if (entity) tolerated = references(*entity, sourceDirectory);
    // The mesh's own files share its name: x.oct, x.mtb, x_0.vbuf. Other models can live in the
    // same archive and are not copied.
    const auto stem = modelOf(built, sourceDirectory);
    tolerated.erase(stem + ".oct");
    if (!authored) for (const auto& [path, _] : sourceMembers)
        if ((path.starts_with(stem) && !path.ends_with(".bent")) || path.starts_with("textures/")) needed.insert(path);
    std::map<std::string, std::string> textures;
    for (const auto& path : needed)
        if (path.starts_with("textures/") && path.ends_with(".tbody") && path.size() == 31)
            textures.emplace(unhex8(path.substr(9, 16)), textureKey(namespaceKey, path));
    // Textures the author replaced: the model's materials point at the private copies.
    for (const auto& [from, to] : aliases)
        if (from.starts_with("textures/") && from.size() == 31 && to.size() == 31) textures[unhex8(from.substr(9, 16))] = unhex8(to.substr(9, 16));
    std::vector<mods::AssetMember> members;
    std::vector<std::string> missing;
    for (const auto& path : needed) {
        auto member = locate(path);
        if (!member) { if (!tolerated.contains(path)) missing.push_back(path); continue; }
        const auto target = path.starts_with("textures/") && textures.contains(unhex8(path.substr(9, 16)))
            ? "textures/" + hex8(textures.at(unhex8(path.substr(9, 16)))) + ".tbody" : prefix + path;
        if (assets.member(target)) continue;  // An author's private file of the same name wins.
        if (path.ends_with(".mtb")) {
            std::string bytes;
            if (!assets.read(*member, bytes)) throw std::runtime_error("cannot read " + path);
            if (bytes.find("TEXB") != std::string::npos) rebindBundleTextures(bytes, textures);
            member = mods::AssetMember{};
            member->generated = std::make_shared<const std::string>(std::move(bytes));
        }
        member->name = target;
        members.push_back(std::move(*member));
    }
    if (!missing.empty())
        throw std::runtime_error(std::to_string(missing.size()) + " file(s) referenced by the player entity are missing, first: " + missing.front());
    if (members.size() > 4096) throw std::runtime_error("player entity exceeds 4096 files");
    const auto generated = std::make_shared<const std::string>(bent);
    if (!authored) {
        mods::AssetMember item;
        item.name = entityName;
        item.generated = generated;
        members.push_back(std::move(item));
    }
    // Aliases are checked before anything is published.
    auto updated = aliases;
    for (const auto& [from, to] : {std::pair{source, prefix + source}, std::pair{source + ".bent", entityName}}) {
        const auto found = std::find_if(updated.begin(), updated.end(), [&](const auto& a) { return a.first == from; });
        if (found != updated.end() && found->second != to) throw std::runtime_error("private model alias conflict: " + from);
        if (found == updated.end()) updated.emplace_back(from, to);
    }
    result.files = members.size() + (authored ? 1 : 0);
    result.mode = mode;
    if (authored) {
        // Replace the mounted entity's bytes; its unchanged disk file is no longer served.
        for (auto& member : assets.members)
            if (member.name == entityName) { member = mods::AssetMember{}; member.name = entityName; member.generated = generated; }
        std::erase_if(assets.redirects, [&](const mods::AssetRedirect& redirect) { return redirect.path == entityName; });
    }
    for (auto& member : members) assets.members.push_back(std::move(member));
    std::sort(assets.members.begin(), assets.members.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    aliases = std::move(updated);
    return result;
}
}
