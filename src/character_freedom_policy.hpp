// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace crabe::di2 {
// Ownership used only to choose an actor variant. It is never written back into the game's lists.
class CharacterPlaysets {
    struct Entry { std::string avatar, playset; };
    static std::string lower(std::string_view value) {
        std::string result(value);
        for (auto& letter : result) if (letter >= 'A' && letter <= 'Z') letter += 'a' - 'A';
        return result;
    }
    // Playset and crystal records share the base creation key. One trailing marker of each kind.
    static std::string canonicalAvatar(std::string_view value) {
        auto result = lower(value);
        if (result.size() >= 3 && result.ends_with("_ps")) result.resize(result.size() - 3);
        if (result.size() >= 5 && result.ends_with("_glow")) result.resize(result.size() - 5);
        if (result.size() >= 8 && result.ends_with("infinite")) result.resize(result.size() - 8);
        return result;
    }
    static bool neutral(std::string_view playset) {
        return playset.empty() || playset == "toybox" || playset == "rumpusroom" || playset == "holodecks" ||
            playset == "core" || playset == "miscellaneous";
    }
    std::vector<Entry> entries;
public:
    bool registered(std::string_view avatar) const {
        const auto name = canonicalAvatar(avatar);
        if (name.empty()) return false;
        for (const auto& entry : entries) if (entry.avatar == name) return true;
        return false;
    }
    bool homeIs(std::string_view avatar, std::string_view playset) const {
        const auto name = canonicalAvatar(avatar);
        const auto home = lower(playset);
        if (name.empty()) return false;
        for (const auto& entry : entries) if (entry.avatar == name) return entry.playset == home;
        return false;
    }
    void add(std::string_view playset, std::string_view avatars) {
        const auto home = lower(playset);
        if (home.empty()) return;
        while (!avatars.empty()) {
            const auto comma = avatars.find(',');
            auto name = avatars.substr(0, comma);
            while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
            while (!name.empty() && name.back() == ' ') name.remove_suffix(1);
            const auto canonical = canonicalAvatar(name);
            if (!canonical.empty()) {
                bool found = false;
                for (auto& entry : entries) if (entry.avatar == canonical) {
                    // A story home replaces Toy Box or another neutral list, whatever loaded first.
                    // A second story home does not replace the first.
                    if (neutral(entry.playset) && !neutral(home)) entry.playset = home;
                    found = true;
                    break;
                }
                if (!found) entries.push_back({canonical, home});
            }
            if (comma == std::string_view::npos) break;
            avatars.remove_prefix(comma + 1);
        }
    }
    // False for Toy Box, holodecks, core and any actor this table does not know.
    bool foreign(std::string_view avatar, std::string_view playset) const {
        const auto name = canonicalAvatar(avatar);
        const auto current = lower(playset);
        if (name.empty() || neutral(current)) return false;
        for (const auto& entry : entries) if (entry.avatar == name) return current != entry.playset;
        return false;
    }
    // The engine appended exactly the zone suffix. A fallback name must not match.
    static bool suffixed(std::string_view base, std::string_view result, std::string_view suffix) {
        return !base.empty() && !suffix.empty() && result.size() == base.size() + suffix.size() &&
            result.substr(0, base.size()) == base && result.substr(base.size()) == suffix;
    }
};
}
