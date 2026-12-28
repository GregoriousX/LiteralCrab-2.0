// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace crabe::di2 {
struct AudioNameSize {
    const char* name;
    std::int8_t priority;
    std::uint8_t pad[3];
    std::uint32_t size;
    std::uint32_t largest;
};
static_assert(sizeof(AudioNameSize) == 0x10);

struct AudioGroupMem {
    AudioNameSize project;
    std::uint32_t numGroups;
    const AudioNameSize* group;
};
static_assert(sizeof(AudioGroupMem) == 0x18);

struct AudioHandlerData {
    int action;
    const char* file;
    const char* dir;
    const char* group;
    const char* log;
};

namespace detail {
inline bool hasAudioExt(const char* text, const char* ext) noexcept {
    if (!text || !ext) return false;
    const std::size_t extLen = std::strlen(ext);
    for (const char* p = text; *p; ++p)
        if (_strnicmp(p, ext, extLen) == 0) return true;
    return false;
}

inline const char* normalizeBankName(const char* file, char (&buffer)[64]) noexcept {
    if (!file) return "";
    const char* dot = std::strrchr(file, '.');
    const char* under = std::strrchr(file, '_');
    if (dot && under && under < dot && _stricmp(dot, ".fsb") == 0) {
        const std::size_t suffixLen = static_cast<std::size_t>(dot - (under + 1));
        const char* suffix = under + 1;
        const bool known = (suffixLen == 3 && _strnicmp(suffix, "str", 3) == 0) ||
            (suffixLen == 2 && (_strnicmp(suffix, "tb", 2) == 0 || _strnicmp(suffix, "ps", 2) == 0));
        const std::size_t baseLen = static_cast<std::size_t>(under - file);
        if (known && baseLen + 5 <= sizeof(buffer)) {
            std::memcpy(buffer, file, baseLen);
            std::memcpy(buffer + baseLen, ".fsb", 5);
            return buffer;
        }
    }
    return file;
}
}

// Returns true when the requested .fev (and optional group) or .fsb bank is listed in the
// compiled GroupMem/BankMem tables (so a native rejection indicates genuine low memory, not an
// unlisted mod or shipped file). Returns false when absent from those tables.
inline bool audioEntryListed(const AudioGroupMem* groups, const AudioNameSize* banks,
    const AudioHandlerData* data, bool loadGroup) noexcept {
    if (!data || !data->file || !data->file[0]) return true;
    if (detail::hasAudioExt(data->file, ".fev")) {
        if (!groups) return false;
        for (const AudioGroupMem* gm = groups; gm->project.name; ++gm) {
            if (_stricmp(data->file, gm->project.name) != 0) continue;
            if (loadGroup && gm->numGroups) {
                if (!data->group || !gm->group) return false;
                for (std::uint32_t i = 0; i < gm->numGroups; ++i)
                    if (gm->group[i].name && _stricmp(data->group, gm->group[i].name) == 0) return true;
                return false;
            }
            return true;
        }
        return false;
    }
    if (detail::hasAudioExt(data->file, ".fsb")) {
        if (!banks) return false;
        char normalized[64]{};
        const char* lookup = detail::normalizeBankName(data->file, normalized);
        for (const AudioNameSize* gm = banks; gm->name; ++gm)
            if (_stricmp(lookup, gm->name) == 0) return true;
        return false;
    }
    return true;
}

struct CustomCarEngine {
    std::string requested;
    std::string fallback;
};

inline const char* findCarEngineFallback(const std::vector<CustomCarEngine>& engines,
    const char* requested) noexcept {
    if (!requested || !requested[0]) return nullptr;
    for (const auto& entry : engines)
        if (!entry.requested.empty() && !entry.fallback.empty() &&
            _stricmp(entry.requested.c_str(), requested) == 0)
            return entry.fallback.c_str();
    return nullptr;
}

bool installCustomAudio(HMODULE host);
bool installCustomCarEngines(HMODULE host, std::vector<CustomCarEngine> engines);
}
