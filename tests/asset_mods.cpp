// SPDX-License-Identifier: GPL-3.0-only
// ZIP reading, request-name mapping, on-disk redirects and member reads against a synthetic
// game folder and mods.
#include "mods/asset_mods.hpp"
#include "mods/file_redirect.hpp"
#include "mods/zip.hpp"
#include "minhook/MinHook.h"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace crabe::mods;
namespace fs = std::filesystem;

static int failures = 0;
static void noLog(const char*, ...) {}
static std::vector<std::string> logLines;
static void keepLog(const char* format, ...) {
    char line[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    logLines.emplace_back(line);
}
static DWORD WINAPI foreignAttributes(LPCWSTR) { return 0x1234; }
static std::string readThrough(const fs::path& file) {
    const HANDLE handle = CreateFileA(file.string().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return "<error " + std::to_string(GetLastError()) + ">";
    char bytes[64]{};
    DWORD read{};
    const bool ok = ReadFile(handle, bytes, sizeof(bytes), &read, nullptr);
    CloseHandle(handle);
    return ok ? std::string(bytes, read) : "<read failed>";
}
#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); ++failures; } } while (0)

static void write(const fs::path& file, std::string_view data) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary).write(data.data(), static_cast<std::streamsize>(data.size()));
}
static std::string slurp(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), {});
}
static bool logged(const std::vector<std::string>& messages, std::string_view text) {
    for (const auto& message : messages) if (message.find(text) != std::string::npos) return true;
    std::printf("  missing message: %.*s\n", static_cast<int>(text.size()), text.data());
    return false;
}

// An ordinary ZIP as common tools write it: local headers first, central directory at the end.
struct Item { std::string name; std::uint16_t method; std::string data; std::string stored; };
static void put16(std::string& out, unsigned value) { out += static_cast<char>(value & 0xFF); out += static_cast<char>((value >> 8) & 0xFF); }
static void put32(std::string& out, std::uint32_t value) { put16(out, value & 0xFFFF); put16(out, value >> 16); }
static std::string normalZip(const std::vector<Item>& items) {
    std::string body, directory;
    for (const auto& item : items) {
        const auto crc = zip::crc32(item.data.data(), item.data.size());
        const auto offset = static_cast<std::uint32_t>(body.size());
        put32(body, 0x04034B50); put16(body, 20); put16(body, 0); put16(body, item.method); put16(body, 0); put16(body, 0x5A21);
        put32(body, crc); put32(body, static_cast<std::uint32_t>(item.stored.size())); put32(body, static_cast<std::uint32_t>(item.data.size()));
        put16(body, static_cast<unsigned>(item.name.size())); put16(body, 4); body += item.name; body += std::string("\xFE\xCA\0\0", 4);
        body += item.stored;
        put32(directory, 0x02014B50); put16(directory, 63); put16(directory, 20); put16(directory, 0); put16(directory, item.method);
        put16(directory, 0); put16(directory, 0x5A21); put32(directory, crc); put32(directory, static_cast<std::uint32_t>(item.stored.size()));
        put32(directory, static_cast<std::uint32_t>(item.data.size())); put16(directory, static_cast<unsigned>(item.name.size()));
        put16(directory, 0); put16(directory, 0); put16(directory, 0); put16(directory, 0); put32(directory, 32); put32(directory, offset);
        directory += item.name;
    }
    std::string end;
    put32(end, 0x06054B50); put16(end, 0); put16(end, 0); put16(end, static_cast<unsigned>(items.size())); put16(end, static_cast<unsigned>(items.size()));
    put32(end, static_cast<std::uint32_t>(directory.size())); put32(end, static_cast<std::uint32_t>(body.size())); put16(end, 0);
    return body + directory + end;
}
static std::string member(const zip::Archive& archive, const char* name) {
    const auto* entry = archive.find(name);
    return entry ? archive.read(*entry) : "<missing>";
}
static std::string served(const AssetIndex& index, std::string_view name) {
    const auto* item = index.member(name);
    std::string data;
    return item && index.read(*item, data) ? data : "<none>";
}

int main() {
    std::string text;
    for (int index = 0; index < 20; ++index) text += "PS3 buttons! ";
    const unsigned char deflated[] = {0x0b,0x08,0x36,0x56,0x48,0x2a,0x2d,0x29,0xc9,0xcf,0x2b,0x56,0x54,0x08,0x18,0x99,0x1c,0x00};
    const std::string compressed(reinterpret_cast<const char*>(deflated), sizeof(deflated));
    CHECK(zip::crc32(text.data(), text.size()) == 0x10532e65);
    CHECK(zip::inflate(compressed, 260) == text);
    bool threw = false;
    try { zip::inflate("\xff\xff\xff", 10); } catch (const std::exception&) { threw = true; }
    CHECK(threw);

    const fs::path root = fs::path(LITERALCRAB_TEST_ROOT) / (L"literalcrab-assets-" + std::to_wstring(GetCurrentProcessId()));

    // Ordinary deflated and stored members read back; damaged data is refused.
    write(root / "normal.zip", normalZip({{"Dir/", 0, "", ""}, {"Dir/Deflated.txt", 8, text, compressed}, {"stored.bin", 0, "xyz", "xyz"}}));
    {
        zip::Archive normal((root / "normal.zip").wstring());
        CHECK(normal.entries().size() == 3 && normal.entries()[0].directory());
        CHECK(member(normal, "dir\\deflated.TXT") == text && member(normal, "stored.bin") == "xyz");
        CHECK(!normal.find("Deflated.txt"));
    }
    auto damaged = normalZip({{"a.bin", 0, "abc", "abd"}});
    write(root / "damaged.zip", damaged);
    threw = false;
    try { zip::Archive archive((root / "damaged.zip").wstring()); member(archive, "a.bin"); } catch (const std::exception&) { threw = true; }
    CHECK(threw);

    // Names.
    char path[maxAssetPath];
    auto length = assetPath(std::string_view("S:\\Games\\DI\\assets\\UI\\ui.zip"), path);
    CHECK(std::string_view(path, length) == "ui/ui.zip");
    length = assetPath(std::wstring_view(L".\\ASSETS\\fmv\\Intro.bik"), path);
    CHECK(std::string_view(path, length) == "fmv/intro.bik");
    CHECK(!assetPath(std::string_view("C:\\Game\\mods\\m\\assets\\ui\\ui.zip"), path));
    CHECK(!assetPath(std::string_view("C:\\Game\\LiteralCrab.ini"), path));
    CHECK(!assetPath(std::wstring_view(L"C:\\Gam\u00e9\\assets\\x.zip"), path));
    length = requestName("Textures\\MSSansSerif_12.MTB", path);
    CHECK(std::string_view(path, length) == "textures/mssansserif_12.mtb");
    CHECK(memberName("ui/textures/0389b6b276ccc3af.tbody") == "textures/0389b6b276ccc3af.tbody");
    CHECK(memberName("ui/controllerbuttons.mtb") == "ui/controllerbuttons.mtb");

    // A synthetic game and mods.
    const auto game = root / "game" / "assets";
    write(game / "ui" / "ui.zip", normalZip({{"controllerbuttons.mtb", 0, "xbox layout", "xbox layout"}}));
    write(game / "ui" / "icons" / "icons.zip", normalZip({{"icon.mtb", 0, "old", "old"}}));
    write(game / "fmv" / "intro.bik", "original video");
    write(game / "fmv" / "outro.bik", "original outro");
    const auto mods = root / "mods";
    // The PS3 button layout: a package with an assets tree, plus loose files.
    write(mods / "ps3" / "ui.zip", normalZip({{"assets/", 0, "", ""}, {"assets/UI/", 0, "", ""},
        {"assets/UI/ControllerButtons.mtb", 8, text, compressed}, {"assets/ui/textures/AAA.tbody", 0, "ps3 A", "ps3 A"},
        {"assets/fmv/outro.bik", 0, "packed outro", "packed outro"}, {"readme.txt", 0, "hi", "hi"}}));
    write(mods / "ps3" / "assets" / "fmv" / "intro.bik", "modded video");
    // A whole replacement archive, ordinary ZIP: served member by member.
    write(mods / "ps3" / "assets" / "ui" / "icons" / "icons.zip",
        normalZip({{"icon.mtb", 8, text, compressed}, {"textures/bbb.tbody", 0, "icon B", "icon B"}}));
    write(mods / "second" / "assets" / "ui" / "controllerbuttons.mtb", "second layout");
    write(mods / "second" / "assets" / "other" / "textures" / "aaa.tbody", "second A");
    write(mods / "second" / "assets" / "brand" / "new.lua", "return 1");
    write(mods / "third" / "notes.txt", "nothing usable");
    const std::vector<Mod> list = {
        {"ps3", "PS3 Buttons", (mods / "ps3").wstring(), 0},
        {"second", "Second", (mods / "second").wstring(), 0},
        {"third", "Third", (mods / "third").wstring(), 0},
    };
    std::vector<std::string> messages;
    auto index = AssetIndex::build(game.wstring(), (mods / ".cache").wstring(), list, messages);
    for (const auto& message : messages) std::printf("  %s\n", message.c_str());
    CHECK(logged(messages, "Mod ps3: ui.zip: 1 file(s) outside an assets folder ignored."));
    CHECK(logged(messages, "Mod second: assets/ui/controllerbuttons.mtb ignored; ps3 already replaces it."));
    CHECK(logged(messages, "Mod second: assets/other/textures/aaa.tbody ignored; ps3 already replaces it."));
    CHECK(logged(messages, "Mod ps3: 5 asset file(s)."));
    CHECK(logged(messages, "Mod second: 1 asset file(s)."));
    CHECK(logged(messages, "Mod third: no scripts or usable asset files found."));

    // Requests by name, never touching the game's archives.
    CHECK(index.members.size() == 5);
    CHECK(served(index, "ui/controllerbuttons.mtb") == text);
    CHECK(served(index, "textures/aaa.tbody") == "ps3 A");
    CHECK(served(index, "ui/icons/icon.mtb") == text);
    CHECK(served(index, "textures/bbb.tbody") == "icon B");
    CHECK(served(index, "brand/new.lua") == "return 1");
    CHECK(!index.member("ui/ui.zip") && !index.member("ui/icons/icons.zip"));
    // Files the game opens from disk are redirected; a packaged one is extracted once.
    CHECK(index.redirects.size() == 2);
    const auto* intro = index.find("fmv/intro.bik");
    CHECK(intro && slurp(*intro) == "modded video");
    const auto* outro = index.find("fmv/outro.bik");
    CHECK(outro && slurp(*outro) == "packed outro" && outro->find(L".cache") != std::wstring::npos);
    if (outro) {
        const auto extracted = fs::last_write_time(*outro);
        Sleep(20);
        messages.clear();
        index = AssetIndex::build(game.wstring(), (mods / ".cache").wstring(), list, messages);
        CHECK(index.find("fmv/outro.bik") && fs::last_write_time(*index.find("fmv/outro.bik")) == extracted);
    }
    // A loose file edited while the game runs is read fresh on the next request.
    write(mods / "second" / "assets" / "brand" / "new.lua", "return 2");
    CHECK(served(index, "brand/new.lua") == "return 2");

    // The runtime lookups the hooks use.
    const auto expectedIntro = *index.find("fmv/intro.bik");
    setAssetIndexForTest(std::move(index));
    const auto* found = redirectedAsset("C:\\Program Files\\Game\\assets\\FMV\\Intro.bik");
    CHECK(found && *found == expectedIntro);
    CHECK(redirectedAsset(L"assets\\fmv\\outro.bik") != nullptr);
    CHECK(!redirectedAsset("assets\\ui\\ui.zip") && !redirectedAsset(static_cast<const char*>(nullptr)));
    std::string data;
    CHECK(readAssetMember("UI\\ControllerButtons.mtb", data) && data == text);
    CHECK(readAssetMember("Textures/AAA.tbody", data) && data == "ps3 A");
    CHECK(!readAssetMember("ui/other.mtb", data) && !readAssetMember(nullptr, data));
    setAssetIndexForTest({});

    // Exercise the real Windows interception against this synthetic game only.
    CHECK(MH_Initialize() == MH_OK);
    auto runtime = AssetIndex::build(game.wstring(), (mods / ".cache").wstring(), list, messages);
    CHECK(installFileRedirect(std::move(runtime), &noLog, false));
    const auto gameIntro = game / "fmv/intro.bik";
    HANDLE opened = CreateFileW(gameIntro.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(opened != INVALID_HANDLE_VALUE);
    char bytes[32]{}; DWORD read{};
    if (opened != INVALID_HANDLE_VALUE) {
        CHECK(ReadFile(opened, bytes, sizeof(bytes), &read, nullptr) && std::string_view(bytes, read) == "modded video");
        CloseHandle(opened);
    }
    opened = CreateFileA(gameIntro.string().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(opened != INVALID_HANDLE_VALUE);
    if (opened != INVALID_HANDLE_VALUE) {
        CHECK(ReadFile(opened, bytes, sizeof(bytes), &read, nullptr) && std::string_view(bytes, read) == "modded video");
        CloseHandle(opened);
    }
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    CHECK(GetFileAttributesExW(gameIntro.c_str(), GetFileExInfoStandard, &attributes) && attributes.nFileSizeLow == 12);
    for (const DWORD access : {DWORD(GENERIC_READ), DWORD(GENERIC_READ | FILE_WRITE_ATTRIBUTES)}) {
        opened = CreateFileW(gameIntro.c_str(), access, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
        CHECK(opened != INVALID_HANDLE_VALUE);
        if (opened != INVALID_HANDLE_VALUE) {
            CHECK(ReadFile(opened, bytes, sizeof(bytes), &read, nullptr) && std::string_view(bytes, read) == "original video");
            CloseHandle(opened);
        }
    }
    opened = CreateFileW(gameIntro.c_str(), GENERIC_READ | FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(opened != INVALID_HANDLE_VALUE);
    if (opened != INVALID_HANDLE_VALUE) {
        CHECK(ReadFile(opened, bytes, sizeof(bytes), &read, nullptr) && std::string_view(bytes, read) == "original video");
        CloseHandle(opened);
    }
    opened = CreateFileW(gameIntro.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(opened != INVALID_HANDLE_VALUE);
    if (opened != INVALID_HANDLE_VALUE) {
        CHECK(ReadFile(opened, bytes, sizeof(bytes), &read, nullptr) && std::string_view(bytes, read) == "original video");
        CloseHandle(opened);
    }
    setAssetIndexForTest({});
    CHECK(slurp(gameIntro) == "original video");
    MH_Uninitialize();

    // Files the game does not have. Types it keeps loose become visible to Windows reads, also
    // from a package; everything else is served by name only and never fills the cache folder.
    const auto added = root / "added", addedCache = root / "added-cache";
    write(added / "voices" / "assets" / "sound" / "dialog" / "plk" / "intro.fsb", "polish voice");
    write(added / "voices" / "assets" / "sound" / "dialog" / "plk2.name", "names");
    write(added / "voices" / "pack.zip", normalZip({{"assets/sound/new.fev", 0, "packed bank", "packed bank"},
        {"assets/characters/new/textures/ccc.tbody", 0, "new texture", "new texture"},
        {"assets/characters/new.dnax", 0, "\xEF\xBB\xBF" "DNA = {}", "\xEF\xBB\xBF" "DNA = {}"},
        {"assets/characters/raw.oct", 0, "\xEF\xBB\xBFraw", "\xEF\xBB\xBFraw"}}));
    write(added / "voices" / "assets" / "brand" / "bom.lua", "\xEF\xBB\xBFreturn 3");
    const std::vector<Mod> addedList = {{"voices", "Voices", (added / "voices").wstring(), 0}};
    messages.clear();
    auto extra = AssetIndex::build(game.wstring(), addedCache.wstring(), addedList, messages);
    CHECK(logged(messages, "Mod voices: 7 asset file(s)."));
    CHECK(extra.redirects.size() == 3 && extra.find("sound/dialog/plk/intro.fsb") && extra.find("sound/new.fev"));
    CHECK(!extra.find("characters/new/textures/ccc.tbody") && !fs::exists(addedCache / "assets" / "characters"));
    CHECK(served(extra, "textures/ccc.tbody") == "new texture" && served(extra, "sound/new.fev") == "packed bank");
    // Lua text loses its byte-order mark; other formats keep their exact bytes.
    CHECK(served(extra, "brand/bom.lua") == "return 3" && served(extra, "characters/new.dnax") == "DNA = {}");
    CHECK(served(extra, "characters/raw.oct") == "\xEF\xBB\xBFraw");
    // A directory is a complete path component, not a file or a longer name.
    CHECK(extra.hasDirectory("sound") && extra.hasDirectory("sound/dialog") && extra.hasDirectory("sound/dialog/plk"));
    CHECK(!extra.hasDirectory("sound/dialog/pl") && !extra.hasDirectory("sound/dialog/plk2") && !extra.hasDirectory(""));
    CHECK(!extra.hasDirectory("sound/dialog/plk/intro.fsb") && !extra.hasDirectory("sound/") && !extra.hasDirectory("characters"));

    CHECK(MH_Initialize() == MH_OK);
    CHECK(installFileRedirect(std::move(extra), &keepLog, false));
    const auto voice = game / "sound" / "dialog" / "plk" / "intro.fsb";
    CHECK(readThrough(voice) == "polish voice" && readThrough(game / "sound" / "new.fev") == "packed bank");
    CHECK(readThrough(game / "sound" / "absent.fsb") == "<error 3>");  // Native result and error.
    CHECK(!fs::exists(voice.parent_path() / "absent"));
    const auto folder = (game / "sound" / "dialog" / "plk").string();
    SetLastError(1234);
    CHECK(GetFileAttributesA(folder.c_str()) == FILE_ATTRIBUTE_DIRECTORY && GetLastError() == 1234);
    CHECK(GetFileAttributesW((game / "sound" / "dialog" / "plk").wstring().append(L"\\").c_str()) == FILE_ATTRIBUTE_DIRECTORY);
    CHECK(GetFileAttributesExA(folder.c_str(), GetFileExInfoStandard, &attributes) && attributes.dwFileAttributes == FILE_ATTRIBUTE_DIRECTORY);
    CHECK(GetFileAttributesA((game / "sound" / "dialog" / "other").string().c_str()) == INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW(voice.c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesA((game / "fmv").string().c_str()) & FILE_ATTRIBUTE_DIRECTORY);  // Real folder, native answer.
    CHECK(logLines.empty());
    // Creating a file never lands in a mod.
    opened = CreateFileW(voice.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    CHECK(opened == INVALID_HANDLE_VALUE && slurp(added / "voices" / "assets" / "sound" / "dialog" / "plk" / "intro.fsb") == "polish voice");
    setAssetIndexForTest({});
    MH_Uninitialize();

    // A replacement removed while the game runs: the original is used and the reason logged.
    CHECK(MH_Initialize() == MH_OK);
    write(added / "gone" / "assets" / "fmv" / "intro.bik", "temporary");
    auto gone = AssetIndex::build(game.wstring(), addedCache.wstring(), {{"gone", "Gone", (added / "gone").wstring(), 0}}, messages);
    CHECK(installFileRedirect(std::move(gone), &keepLog, false));
    CHECK(readThrough(gameIntro) == "temporary");
    fs::remove(added / "gone" / "assets" / "fmv" / "intro.bik");
    CHECK(readThrough(gameIntro) == "original video");
    CHECK(GetFileAttributesW(gameIntro.c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(logLines.size() == 1 && logLines[0].find("Win32 2") != std::string::npos);
    setAssetIndexForTest({});
    MH_Uninitialize();

    // Another module already hooked one of the functions: that hook survives the refusal.
    CHECK(MH_Initialize() == MH_OK);
    auto* attributesTarget = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetFileAttributesW"));
    void* foreign{};
    CHECK(MH_CreateHook(attributesTarget, reinterpret_cast<void*>(&foreignAttributes), &foreign) == MH_OK && MH_EnableHook(attributesTarget) == MH_OK);
    auto refused = AssetIndex::build(game.wstring(), addedCache.wstring(), addedList, messages);
    logLines.clear();
    CHECK(!installFileRedirect(std::move(refused), &keepLog, false) && logLines.size() == 1);
    CHECK(GetFileAttributesW(L"LiteralCrab-foreign-hook") == 0x1234);
    CHECK(readThrough(voice) == "<error 3>");
    CHECK(MH_RemoveHook(attributesTarget) == MH_OK);
    setAssetIndexForTest({});
    MH_Uninitialize();

    if (failures) return 1;
    std::puts("PASS: ZIP reading, request names, redirects and member reads");
    return 0;
}
