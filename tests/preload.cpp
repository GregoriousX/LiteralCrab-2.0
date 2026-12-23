// SPDX-License-Identifier: GPL-3.0-only
#include "preload.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
using namespace crabe::di2;
static int checks{};
static void check(bool ok, const char* message) {
    ++checks;
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
int main() {
    const char* assets = "s:\\game\\assets\\";
    check(ArchiveList::relative("S:\\Game\\Assets/Worlds\\AVG_NYCity.zip", assets) == "worlds\\avg_nycity.zip", "names are normalized");
    check(ArchiveList::relative("s:\\game\\toyboxes\\a.zip", assets).empty(), "other folders are ignored");
    check(ArchiveList::relative("s:\\game\\assets\\music.fsb", assets).empty(), "streams are ignored");
    check(ArchiveList::relative("s:\\game\\assets\\", assets).empty(), "the folder itself is ignored");
    for (const char* bad : {"..\\x.zip", "a\\..\\..\\x.zip", "\\x.zip", "c:x.zip", "a/x.zip", "A.zip", "x.exe", ".zip", ""})
        check(!ArchiveList::valid(bad), "unsafe list entries are refused");
    ArchiveList list;
    list.parse("b\\two.zip\r\na.zip\nb\\two.zip\r\n..\\evil.zip\r\n\r\nlast.zip");
    check(list.names() == std::vector<std::string>({"b\\two.zip", "a.zip", "last.zip"}), "order kept, duplicates and bad lines dropped");
    ArchiveList again;
    again.parse(list.text());
    check(again.names() == list.names(), "the list survives a round trip");
    for (unsigned n = 0; n < ArchiveList::maximum + 10; ++n) again.add("n" + std::to_string(n) + ".zip");
    check(again.names().size() == ArchiveList::maximum, "the list is bounded");

    const auto root = std::filesystem::path(LITERALCRAB_TEST_ROOT) / "preload";
    std::filesystem::create_directories(root / "b");
    const auto write = [&](const char* name, std::size_t size) {
        std::ofstream(root / name, std::ios::binary) << std::string(size, 'x');
    };
    write("b/two.zip", 700000);
    write("a.zip", 1000);
    write("empty.zip", 0);
    const std::vector<std::string> names{"b\\two.zip", "a.zip", "gone.zip", "empty.zip"};
    const auto folder = root.wstring() + L"\\";
    auto result = warmArchives(folder, names, 1 << 20, 4);
    check(result.files == 2 && result.missing == 1 && result.skipped == 1 && result.bytes == 701000, "files are read, missing ones tolerated");
    result = warmArchives(folder, names, 5000, 1);
    check(result.files == 1 && result.bytes == 1000 && result.skipped == 2, "the byte budget is respected");
    result = warmArchives(folder, {}, 5000, 4);
    check(!result.files && !result.bytes, "an empty list does nothing");
    if (const char* game = std::getenv("DI2_EXE")) {
        const auto real = std::filesystem::path(game).parent_path() / "assets";
        result = warmArchives(real.wstring() + L"\\", {"worlds\\avg_nycity.zip", "worlds\\spd_newyork.zip"}, 256ull << 20, 4);
        check(result.files == 2 && result.bytes > (30ull << 20), "installed world archives can be read");
    }
    std::printf("PASS: %d preload checks\n", checks);
}
