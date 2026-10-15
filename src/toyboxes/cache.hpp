// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <string>
#include <string_view>
#include <cwctype>
namespace crabe::toyboxes {
// Cache writers/cleaners must never traverse a junction or symbolic link.
inline bool safeCachePath(std::wstring_view path) {
    if (path.size() < 3 || path[1] != L':' || (path[2] != L'\\' && path[2] != L'/')) return false;
    for (std::size_t at = 3; at <= path.size();) {
        auto end = path.find_first_of(L"\\/", at);
        if (end == std::wstring_view::npos) end = path.size();
        const auto part = path.substr(at, end-at);
        if (part == L".." || part == L"." || (!part.empty() && (part.back()==L'.' || part.back()==L' '))) return false;
        auto stem = std::wstring(part.substr(0, part.find(L'.')));
        for (auto& c : stem) c = static_cast<wchar_t>(towupper(c));
        if (stem == L"CON" || stem == L"PRN" || stem == L"AUX" || stem == L"NUL" ||
            (stem.size()==4 && (stem.substr(0,3)==L"COM" || stem.substr(0,3)==L"LPT") && stem[3]>=L'1' && stem[3]<=L'9')) return false;
        const auto prefix = std::wstring(path.substr(0,end));
        const auto attributes = GetFileAttributesW(prefix.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        if (attributes == INVALID_FILE_ATTRIBUTES && GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_PATH_NOT_FOUND) return false;
        if (end==path.size()) break;
        at=end+1;
    }
    return true;
}
}
