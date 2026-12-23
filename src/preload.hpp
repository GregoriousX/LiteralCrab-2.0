// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace crabe::di2 {
// Relative names of asset archives the game has opened, in first-use order.
class ArchiveList {
public:
    static constexpr std::size_t maximum = 12000;
    // Accepts lower-case "worlds\\x.zip" style names below assets. Everything else is refused.
    static bool valid(std::string_view name);
    // Strips the assets folder (lower case, trailing backslash) from a full path. Empty if outside.
    static std::string relative(std::string_view fullPath, std::string_view assets);
    bool add(std::string name);
    void parse(std::string_view text);
    std::string text() const;
    const std::vector<std::string>& names() const noexcept { return order; }
private:
    std::vector<std::string> order;
    std::unordered_set<std::string> known;
};
struct WarmResult { unsigned files{}, missing{}, skipped{}; unsigned long long bytes{}; };
// Reads the listed files once so Windows keeps them in its file cache.
WarmResult warmArchives(const std::wstring& assets, const std::vector<std::string>& names,
                        unsigned long long budget, unsigned threads);
// [Startup] PreloadArchives. Install before other CreateFileA import hooks.
void installPreload(HMODULE host);
}
