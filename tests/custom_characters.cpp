// SPDX-License-Identifier: GPL-3.0-only
// Custom characters from their manifest to the data the game loads. Part one uses synthetic
// input. Part two builds real characters from an installed game (DI2_EXE) and runs the game's own
// registry, actor, dependency and portal scripts with the generated patches. It only reads the
// game's files.
#include "characters/character_assets.hpp"
#include "characters/character_builder.hpp"
#include "characters/character_export.hpp"
#include "characters/character_mods.hpp"
#include "character_freedom_data.hpp"
#include "characters/character_model.hpp"
#include "characters/lua_data.hpp"
#include "characters/native_catalog.hpp"
#include "characters/portrait_texture.hpp"
#include "characters/scene_format.hpp"
#include "mods/lua_mods.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <windows.h>
extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

using namespace crabe::di2;
namespace mods = crabe::mods;
namespace fs = std::filesystem;

static int failures = 0, checks = 0;
#define CHECK(condition) do { ++checks; if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); ++failures; } } while (0)

static std::string logText;
static void capture(const char* format, ...) {
    char line[4096];
    va_list args;
    va_start(args, format);
    vsnprintf_s(line, _TRUNCATE, format, args);
    va_end(args);
    logText += line;
    logText += '\n';
}
static void write(const fs::path& path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
static bool contains(const std::vector<std::string>& messages, std::string_view text) {
    for (const auto& message : messages) if (message.find(text) != std::string::npos) return true;
    return false;
}
static void show(const std::vector<std::string>& messages) { for (const auto& message : messages) std::printf("    %s\n", message.c_str()); }

// Written by an ordinary image program: 5x3 with transparency, and 4x4 with a palette.
static const char PNG_RGBA[] = "\x89""\x50""\x4e""\x47""\x0d""\x0a""\x1a""\x0a""\x00""\x00""\x00""\x0d""\x49""\x48""\x44""\x52""\x00""\x00""\x00""\x05""\x00""\x00""\x00""\x03""\x08""\x06""\x00""\x00""\x00""\x5b""\x36""\xc5""\xf8""\x00""\x00""\x00""\x22""\x49""\x44""\x41""\x54""\x78""\xda""\x63""\x64""\x38""\xc1""\xc0""\xc0""\xf5""\x86""\xe1""\x3f""\xd7""\x1b""\x06""\x06""\x18""\x66""\x31""\x62""\x48""\x61""\xe0""\x62""\x60""\x40""\xc1""\x58""\x05""\x01""\x54""\xc0""\x07""\x25""\x88""\x8f""\x41""\xe7""\x00""\x00""\x00""\x00""\x49""\x45""\x4e""\x44""\xae""\x42""\x60""\x82""";
static constexpr std::size_t PNG_RGBA_SIZE = 91;
static const char PNG_PAL[] = "\x89""\x50""\x4e""\x47""\x0d""\x0a""\x1a""\x0a""\x00""\x00""\x00""\x0d""\x49""\x48""\x44""\x52""\x00""\x00""\x00""\x04""\x00""\x00""\x00""\x04""\x01""\x03""\x00""\x00""\x00""\x93""\x3f""\x0c""\x3d""\x00""\x00""\x00""\x03""\x50""\x4c""\x54""\x45""\xfa""\x00""\x0a""\xff""\xfc""\x22""\xc2""\x00""\x00""\x00""\x0b""\x49""\x44""\x41""\x54""\x78""\x9c""\x63""\x60""\x80""\x00""\x00""\x00""\x08""\x00""\x01""\xb7""\x58""\x73""\x95""\x00""\x00""\x00""\x00""\x49""\x45""\x4e""\x44""\xae""\x42""\x60""\x82""";
static constexpr std::size_t PNG_PAL_SIZE = 83;
static const fs::path root = fs::path(LITERALCRAB_TEST_ROOT) / "custom-characters";
struct Loaded { mods::Index index; std::vector<CustomFigure> figures; std::vector<std::string> messages; };
static Loaded load(const std::function<void(const fs::path&)>& make) {
    fs::remove_all(root);
    fs::create_directories(root);
    make(root);
    Loaded result;
    result.index = mods::Index::load(root.wstring(), result.messages);
    result.figures = loadCustomFigures(result.index.mods, result.messages);
    return result;
}
static std::string manifest(std::string_view body) { return "[Mod]\nName=Test\nEnabled=1\n\n[Character]\n" + std::string(body); }



static void manifestTests() {
    auto loaded = load([](const fs::path& folder) {
        write(folder / "a/mod.ini", manifest("Name=Zurg\nSource=av_zurg\nDisplayName=Emperor Zurg\nPlayset=ToyBox,avengers\nPortalPosition=after:AV_Buzz\n"
            "\n[Character.Gameplay]\nItem=ITEM_BLASTER\nAimOffset=-0.5, 2.1, 0\nTools=ITEM_PISTOL,PROP_CAPE\nAudio=TB_Modes:BRV_Bears\n"
            "PreloadFiles=Audio|tb_modes:brv_bears,Audio|in2_witch_brave.dlg,Audio|witch_str.fsb\n\n[Character.Stats]\nhealth=300\n\n[Character.Text]\nLCR_Zurg_Rage=Rage\n"));
        write(folder / "b/mod.ini", manifest("Name=LCR_Sif\nSource=characters/avg_sifmg.dnax\nSkuId=1000900\n"));
    });
    CHECK(loaded.figures.size() == 2);
    if (loaded.figures.size() == 2) {
        const auto& a = loaded.figures[0];
        CHECK(a.gateway == "LCR_Zurg" && a.actor == "LCR_Zurg" && a.displayName == "Emperor Zurg" && a.playset == "Avengers");
        CHECK(a.sku == defaultFigureSku("zurg") && a.sku >= 1000200 && a.sku <= 1999999 && a.hudIcon == "ui/icons/hud_playericons_lcr_zurg");
        CHECK(a.gameplay.sourceActor == "av_zurg" && a.gameplay.start[SlotItem] == "ITEM_BLASTER" && a.gameplay.tools.size() == 2);
        CHECK(a.gameplay.audio == "TB_Modes:BRV_Bears" && a.gameplay.preloadFiles.size() == 3);
        CHECK(a.gameplay.aimOffset && (*a.gameplay.aimOffset)[1] == 2.1 && a.gameplay.stats.size() == 1 && a.gameplay.stats[0].first == "health");
        CHECK(a.texts.size() == 1 && a.texts[0].key == "LCR_Zurg_Rage");
        const auto& b = loaded.figures[1];
        CHECK(b.gateway == "LCR_Sif" && b.sku == 1000900 && b.gameplay.sourceDna == "characters/avg_sifmg.dnax" && b.displayName == "LCR_Sif");
    }
    // One mistake each. The message must name it, and a valid neighbour is unaffected.
    const std::pair<const char*, const char*> mistakes[] = {
        {"Source=av_zurg\n", "Name must be"}, {"Name=Has Space\nSource=av_zurg\n", "Name must be"},
        {"Name=AVG_Thor\nSource=av_zurg\n", "shipped figure"}, {"Name=X\n", "Source must name"},
        {"Name=X\nSource=../evil.dnax\n", "relative .dnax"}, {"Name=X\nSource=av_zurg\nSkuId=1000108\n", "1000200..1999999"},
        {"Name=X\nSource=av_zurg\nSkuId=12\n", "1000200..1999999"}, {"Name=X\nSource=av_zurg\nGateway=Zurg\n", "starts with LCR_"},
        {"Name=X\nSource=av_zurg\nActor=LCR_Other\n", "Actor must match"}, {"Name=X\nSource=av_zurg\nTemplate=NBC_JackSkellington_Sandy\n", "must name a shipped figure"},
        {"Name=X\nSource=av_zurg\nPlayset=Cars\n", "Playset entries"}, {"Name=X\nSource=av_zurg\nBody=maybe\n", "invalid body"},
        {"Name=X\nSource=av_zurg\nPortalPosition=middle\n", "PortalPosition"}, {"Name=X\nSource=av_zurg\nAssetDirectory=assets\n", "outside the global"},
        {"Name=X\nSource=av_zurg\nDNA=missing.lua\n", "missing"}, {"Name=X\nSource=av_zurg\nDNA=../x.lua\n", "inside the mod"},
        {"Name=X\nSource=av_zurg\nName=Y\n", "duplicate Character key"},
        {"Name=X\nSource=av_zurg\n[Character.Gameplay]\nItm=1\n", "unknown Character.Gameplay key"},
        {"Name=X\nSource=av_zurg\n[Character.Gameplay]\nInventoryExclude=ITEM_NONE\n", "empty tool"},
        {"Name=X\nSource=av_zurg\n[Character.Gameplay]\nAimOffset=1,2\n", "three numbers"},
        {"Name=X\nSource=av_zurg\n[Character.Gameplay]\nAimOffset=1,2,99\n", "invalid number"},
        {"Name=X\nSource=av_zurg\n[Character.Gameplay]\nPreloadFiles=nothing\n", "Kind|path"},
        {"Name=X\nSource=av_zurg\n[Character.Gameplay]\nAudio=TB_Modes:bad!\n", "InventorySource, SkillTree and Audio"},
        {"Name=X\nSource=av_zurg\n[Character.Gameplay]\nPreloadFiles=Audio|tb_modes:bad!\n", "Kind|path"},
        {"Name=X\nSource=av_zurg\n[Character.Stats]\nhealth=lots\n", "invalid number"},
        {"Name=X\nSource=av_zurg\n[Character.Text]\nHello=1\n", "must start with LCR_"},
    };
    for (const auto& [body, reason] : mistakes) {
        loaded = load([&, text = std::string(body)](const fs::path& folder) {
            write(folder / "bad/mod.ini", manifest(text));
            write(folder / "good/mod.ini", manifest("Name=Good\nSource=av_zurg\n"));
        });
        const bool ok = loaded.figures.size() == 1 && loaded.figures[0].name == "Good" && contains(loaded.messages, "REJECTED") && contains(loaded.messages, reason);
        CHECK(ok);
        if (!ok) { std::printf("  for: %s\n", body); show(loaded.messages); }
    }
    loaded = load([](const fs::path& folder) {
        write(folder / "a/mod.ini", manifest("Name=Same\nSource=av_zurg\n"));
        write(folder / "b/mod.ini", manifest("Name=same\nSource=avg_thor\nSkuId=1000901\n"));
        write(folder / "off/mod.ini", "[Mod]\nEnabled=0\n[Character]\nName=Off\nSource=av_zurg\n");
        write(folder / "plain/mod.ini", "[Mod]\nEnabled=1\n");
        write(folder / "z/mod.ini", manifest("Name=Zed\nSource=av_zurg\nWings=2\nAnimationDonors=Ship:PIR_DavyJones\n"));
    });
    CHECK(loaded.figures.size() == 2 && contains(loaded.messages, "duplicate SkuId, Name or Gateway"));
    CHECK(contains(loaded.messages, "unknown Character key ignored: Wings") && contains(loaded.messages, "AnimationDonors is not needed"));
    // Author tables: data only, known globals only.
    const std::pair<const char*, const char*> tables[] = {
        {"DNA = {A = {1, 2}}\nRemove = {'A.B'}\n", ""}, {"DNA = {A = print()}\n", "data-only"}, {"Other = {}\n", "may only assign"},
        {"DNA = 5\n", "may only assign"}, {"-- nothing\n", "assigns none"}, {"\x1bLuaQ", "source text"}, {"\xEF\xBB\xBF" "DNA = {}\n", ""},
    };
    for (const auto& [text, reason] : tables) {
        loaded = load([&, body = std::string(text)](const fs::path& folder) {
            write(folder / "t/mod.ini", manifest("Name=T\nSource=av_zurg\nDNA=lua/t.lua\n"));
            write(folder / "t/lua/t.lua", body);
        });
        CHECK(*reason ? loaded.figures.empty() && contains(loaded.messages, reason) : loaded.figures.size() == 1);
    }
    // Display text keeps letters outside ASCII.
    loaded = load([](const fs::path& folder) {
        const std::wstring text = L"\xFEFF[Mod]\r\nEnabled=1\r\n[Character]\r\nName=Pl\r\nSource=av_zurg\r\nDisplayName=\x017B\x00F3\x0142w\r\n";
        write(folder / "pl/mod.ini", std::string_view(reinterpret_cast<const char*>(text.data()), text.size() * 2));
    });
    CHECK(loaded.figures.size() == 1 && loaded.figures[0].displayName == "\xC5\xBB\xC3\xB3\xC5\x82w");
}

static lua_State* reference() {
    lua_State* state = luaL_newstate();
    luaL_openlibs(state);
    return state;
}
static int append(lua_State*, const void* data, std::size_t size, void* out) {
    static_cast<std::string*>(out)->append(static_cast<const char*>(data), size);
    return 0;
}
static void dataTests() {
    // Compiled and source tables give the same values, and the written literal reads back equal.
    const std::string source = "T = {a = 1, ['b c'] = 'x\\n\"', [3] = true, 5, 6, nested = {deep = {-0.25, 1e30}}, flag = false}\nU = 'text'\n";
    lua_State* state = reference();
    std::string binary;
    CHECK(luaL_loadbuffer(state, source.data(), source.size(), "=t") == 0 && lua_dump(state, &append, &binary) == 0);
    const auto a = data::evaluate(source), b = data::evaluate(binary);
    CHECK(data::literal(*a.field("T")) == data::literal(*b.field("T")) && a.text("U") == "text" && b.text("U") == "text");
    CHECK(data::literal(*data::evaluate("T=" + data::literal(*a.field("T"))).field("T")) == data::literal(*a.field("T")));
    for (const char* code : {"T = f()", "T = 1 + 2", "for i = 1, 2 do end", "T = {", "T = other"}) {
        bool refused = false;
        try { (void)data::evaluate(code); } catch (const std::exception&) { refused = true; }
        CHECK(refused);
    }
    lua_close(state);

    // Registry fields: one encoding per row, never the plain text.
    CHECK(encryptFigureString("id", 1) != encryptFigureString("id", 2) && encryptFigureString("id", 1).size() == 16);
    CHECK(encryptFigureNumber(1000900, 91).size() == 16 && customFigureGatewayMarker().size() == 16);
    CHECK(stockFigures().size() == 90 && templateFigure("av_buzz") && !templateFigure("AV_McQueen") && !templateFigure("nobody"));

    {
        mods::AssetIndex index;
        ResourceAliases aliases;
        const auto mount = [&](const char* folder, const char* data) {
            write(root / folder / "sound/shared.fev", data);
            preparePrivateAssetDirectory(index, (root / "game").wstring(), root.wstring(), folder, folder, aliases);
        };
        mount("first", "FEV");
        mount("second", "FEV");
        bool rejected = false;
        try { mount("third", "different"); } catch (const std::runtime_error&) { rejected = true; }
        CHECK(rejected && index.members.size() == 1 && index.redirects.size() == 1);
        CHECK(index.members[0].generated && *index.members[0].generated == "FEV");
    }
    // Pictures: legacy DDS in, one level of A8R8G8B8 out.
    std::string dds(128 + 8 * 8 * 4, '\xff');
    const auto word = [&](std::size_t at, std::uint32_t value) { std::memcpy(dds.data() + at, &value, 4); };
    std::memset(dds.data(), 0, 128);
    dds.replace(0, 4, "DDS "); word(4, 124); word(8, 0x1007); word(12, 8); word(16, 8); word(76, 32); word(80, 0x41); word(88, 32);
    word(92, 0xFF0000); word(96, 0xFF00); word(100, 0xFF); word(104, 0xFF000000);
    const auto accepted = [&](const std::string& image) {
        write(root / "dds/textures/0123456789abcdef.dds", image);
        mods::AssetIndex index;
        ResourceAliases aliases;
        try { preparePrivateAssetDirectory(index, (root / "game").wstring(), root.wstring(), "dds", "test", aliases); }
        catch (const std::runtime_error&) {
            CHECK(index.members.empty() && index.redirects.empty() && aliases.empty());
            return false;
        }
        return true;
    };
    CHECK(accepted(dds) && !accepted(dds.substr(0, 128)));
    word(88, 0);
    CHECK(!accepted(dds.substr(0, 128)));
    word(80, 4); word(28, 4); dds.replace(84, 4, "DXT1");
    CHECK(!accepted(dds.substr(0, 160)) && !accepted(dds.substr(0, 183)) && accepted(dds.substr(0, 184)));
    word(28, 5);
    CHECK(!accepted(dds));
    word(28, 4); dds.replace(84, 4, "DXT5");
    CHECK(!accepted(dds.substr(0, 239)) && accepted(dds.substr(0, 240)));
    word(80, 0x41); word(28, 0); word(84, 0); word(88, 32);
    const auto alpha = [](const std::string& image, unsigned size, unsigned x, unsigned y) { return static_cast<unsigned char>(image[128 + (y * size + x) * 4 + 3]); };
    const auto portrait = makePortalPortrait(dds, 512, false), hud = makeHudIcon(dds), outline = makePortalPortrait(dds, 512, true);
    CHECK(portrait.size() == 128 + 512 * 512 * 4 && alpha(portrait, 512, 256, 300) == 255 && alpha(portrait, 512, 5, 300) == 0 && alpha(portrait, 512, 256, 508) == 0);
    CHECK(hud.size() == 128 + 128 * 128 * 4 && alpha(hud, 128, 64, 60) == 255 && alpha(hud, 128, 3, 60) == 0 && alpha(hud, 128, 64, 125) == 0);
    CHECK(outline.size() == portrait.size() && outline != portrait);

    // Reference paths.
    CHECK(joinPath("characters/a", "../B/c.oct") == "characters/b/c.oct" && relativePath("characters/a", "characters/b/c.oct") == "../b/c.oct");
    bool escaped = false;
    try { (void)joinPath("a", "../../x"); } catch (const std::exception&) { escaped = true; }
    CHECK(escaped && splitList("A,B , C").size() == 3);
}

static const char* shipped(void* context, const char* key) {
    ++*static_cast<int*>(context);
    if (!std::strcmp(key, "PRG_NFR_Test_desc")) return "Nick Fury hits harder. Nick Fury!";
    if (!std::strcmp(key, "SPD_NickFury")) return "Nick Fury";
    return nullptr;
}
static void textTests() {
    CustomFigure f;
    f.sku = 1000900; f.name = "Zurg"; f.gateway = f.actor = "LCR_Zurg"; f.displayName = "Zurg"; f.description = "Evil"; f.series = "Villains";
    f.texts = {{"LCR_Zurg_Extra", "Extra"}};
    f.heroKeys = {"SPD_NickFury"};
    f.gameplay.treeName = "LCR_Zurg_Skills";
    f.skillTexts = {{"LCR_Zurg_PRG_NFR_Test_desc", "PRG_NFR_Test_desc"}, {"LCR_Zurg_PRG_None", "PRG_None"}};
    setCustomCharacters({f});
    int calls = 0;
    const auto text = [&](const char* key) { const char* value = customCharacterText(key, &shipped, &calls); return std::string(value ? value : "<none>"); };
    CHECK(text("LCR_Zurg") == "Zurg" && text("@lcr_zurg") == "Zurg" && text("IGP_LCR_ZURG") == "Zurg" && text("@LCR_Zurg_Skills") == "Zurg");
    CHECK(text("LCR_Zurg_description") == "Evil" && text("LCR_Zurg_series") == "Villains" && text("LCR_Zurg_Extra") == "Extra");
    CHECK(calls == 0);
    CHECK(text("LCR_Zurg_PRG_NFR_Test_desc") == "Zurg hits harder. Zurg!" && calls == 2);
    CHECK(customCharacterText("lcr_zurg_prg_nfr_test_desc", &shipped, &calls) == customCharacterText("LCR_Zurg_PRG_NFR_Test_desc", &shipped, &calls));
    CHECK(text("LCR_Zurg_PRG_None") == "<none>" && text("LCR_Unknown") == "<none>" && text("AVG_Thor") == "<none>" && text("") == "<none>");
    CHECK(!customCharacterText(nullptr, &shipped, &calls));
    setCustomCharacters({});
    CHECK(text("LCR_Zurg") == "<none>");
}

// Part two: an installed game.
static std::wstring gameAssets() {
    const char* executable = std::getenv("DI2_EXE");
    if (!executable) return {};
    const auto assets = fs::path(executable).parent_path() / "assets";
    return fs::exists(assets / "characters/characters.zip") ? assets.wstring() : std::wstring{};
}
static bool execute(lua_State* state, const std::string& source) {
    const bool ok = luaL_dostring(state, source.c_str()) == 0;
    if (!ok) std::printf("  error: %s\n", lua_tostring(state, -1));
    lua_settop(state, 0);
    return ok;
}
static bool evaluate(lua_State* state, const std::string& expression) {
    const bool ok = luaL_dostring(state, ("return " + expression).c_str()) == 0;
    if (!ok) std::printf("  check error: %s\n", lua_tostring(state, -1));
    const bool result = ok && lua_toboolean(state, -1);
    lua_settop(state, 0);
    return result;
}
static bool runChunk(lua_State* state, const std::string& bytes, const char* name) {
    const bool ok = mods::loadBuffer(state, bytes.data(), bytes.size(), name) == 0 && lua_pcall(state, 0, 0, 0) == 0;
    if (!ok) std::printf("  load error: %s\n", lua_tostring(state, -1));
    lua_settop(state, 0);
    return ok;
}
static std::string file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}
static mods::LuaApi luaApi() {
    mods::LuaApi api{};
    api.loadBuffer = &luaL_loadbuffer; api.getTop = &lua_gettop; api.setTop = &lua_settop; api.pushValue = &lua_pushvalue;
    api.insert = &lua_insert; api.pushClosure = &lua_pushcclosure; api.pcall = &lua_pcall; api.toLString = &lua_tolstring;
    api.pushBoolean = &lua_pushboolean;
    static lua_State* libraries = reference();
    for (const char* library : {"_G", "table", "string", "math"}) {
        lua_getglobal(libraries, library);
        const std::string prefix = std::strcmp(library, "_G") ? std::string(library) + "." : "";
        for (lua_pushnil(libraries); lua_next(libraries, -2); lua_pop(libraries, 1))
            if (lua_type(libraries, -2) == LUA_TSTRING && lua_iscfunction(libraries, -1))
                api.library.push_back({prefix + lua_tostring(libraries, -2), lua_tocfunction(libraries, -1)});
        lua_pop(libraries, 1);
    }
    return api;
}

// Everything the game would load for a prepared character must exist and agree with itself.
static void inspect(const CustomFigure& f, const mods::AssetIndex& index, const std::wstring& assets) {
    NativeCatalog catalog(index, assets);
    const auto& g = f.gameplay;
    const auto* dna = catalog.chunk(g.dnaPath).table("DNA");
    CHECK(dna && !g.rows.empty() && g.rows[0].world == "toybox");
    if (!dna) return;
    const auto text = [&](std::initializer_list<std::string_view> path) { const auto* value = data::path(*dna, path); return value && value->isString() ? value->string : std::string{}; };
    CHECK(text({"AgentGadgets", "Identification", "Name"}) == f.gateway && text({"AgentGadgets", "ToolSetManager", "ToolSet"}) == f.gateway);
    CHECK(text({"AgentGadgets", "Progression", "FileName"}) == g.treeName && text({"AgentGadgets", "Avatar", "iconName"}) == f.hudIcon);
    for (const auto* gadget : {"Avatar", "ControlMapper", "Health", "SummonMount", "AnimTree", "DynamicExploder"}) CHECK(data::path(*dna, {"AgentGadgets", gadget}));
    // Models with every animation and every file.
    const auto model = lowerPath(text({"AgentGadgets", "EntityInstance", "ModelName"}));
    const auto entity = catalog.tryRead(model + ".bent");
    CHECK(entity.has_value());
    if (entity) {
        const auto scene = scene::decode(*entity);
        CHECK(scene::encode(scene) == *entity);
        std::size_t missing = 0, references = 0;
        const auto members = catalog.modelMembers(model);
        for (const auto& atom : scene.atoms) if (scene::name(scene, atom) == "Filename" && scene::isText(atom)) {
            ++references;
            const auto path = joinPath(directoryOf(model), scene::text(scene, atom));
            if (!index.member(path) && !members.contains(path)) { if (!missing++) std::printf("  missing %s\n", path.c_str()); }
        }
        CHECK(references > 250 && missing == 0);
        const auto info = inspectModel(catalog, model);
        for (const auto* alias : {"walkrun", "stance", "land", "push_button", "igp_start", "igp_loop"}) CHECK(info.aliases.contains(alias));
    }
    if (const auto* bundle = index.member(model + ".mtb")) {
        std::string bytes;
        CHECK(index.read(*bundle, bytes) && bytes.starts_with("BNDL"));
    }
    // Rows.
    std::set<std::string> toolFiles{std::string(sharedToolFile)};
    for (const auto& row : g.rows) {
        const auto actor = data::parseText("A=" + row.actorLua), needs = data::parseText("D=" + row.dependencyLua);
        CHECK(actor.table("A")->text("Name") == lowerPath(f.actor) && actor.table("A")->text("Type") == "Avatar" &&
            actor.table("A")->text("Parms") == "DNAFile=" + g.dnaPath);
        bool ownDna = false, ownModel = false, ownTree = false, ownTools = false;
        for (const auto& [_, value] : needs.table("D")->table("Files")->indices) {
            const auto item = lowerPath(value.string);
            const auto bar = item.find('|');
            const auto kind = item.substr(0, bar);
            auto path = item.substr(bar + 1);
            path = path.substr(0, path.find('|'));
            bool exists = true;
            if (kind == "dna") { exists = catalog.exists(path + ".dnax"); ownDna = ownDna || path + ".dnax" == g.dnaPath; }
            else if (kind == "entity") { exists = catalog.exists(path + ".bent") || catalog.exists(path + ".oct"); ownModel = ownModel || path == model; }
            else if (kind == "flashimg") exists = catalog.exists(path + ".mtb");
            else if (kind == "script") exists = catalog.exists(path + ".sx");
            else if (kind == "gamedb") {
                exists = catalog.exists(path);
                if (item.ends_with("|toolset")) toolFiles.insert(path);
                ownTree = ownTree || path == "gamedb/core/" + lowerPath(g.treeName) + ".lua";
                ownTools = ownTools || path == "gamedb/core/" + lowerPath(f.gateway) + "_toolset.lua";
            }
            else if (kind == "fibersafefilecache") exists = catalog.exists(path);
            CHECK(exists);
            if (!exists) std::printf("  %s: %s\n", f.name.c_str(), item.c_str());
        }
        CHECK(ownDna && ownModel && ownTree && ownTools);
        for (const auto& [_, value] : needs.table("D")->table("Includes")->indices) {
            const auto bar = value.string.rfind('|');
            const bool known = catalog.mapped(row.world, value.string.substr(bar + 1), value.string.substr(0, bar));
            CHECK(known);
            if (!known) std::printf("  %s: %s\n", f.name.c_str(), value.string.c_str());
        }
    }
    // Tools: every slot is defined by a loaded file, and every group starts with its empty tool.
    const auto& tools = catalog.tools();
    const auto& privateTabs = *catalog.chunk("gamedb/core/" + lowerPath(f.gateway) + "_toolset.lua").table("ToolSetTable");
    const auto& slots = privateTabs.table("ToolSet")->table(f.gateway)->fields;
    std::vector<std::string> carried;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto found = slots.find("Slot" + std::to_string(i));
        CHECK(found != slots.end());
        if (found == slots.end()) return;
        const auto& slot = found->second.string;
        if (slot.starts_with('-')) { std::erase(carried, slot.substr(1)); continue; }
        if (!slot.starts_with('+')) { carried.push_back(slot); continue; }
        const auto* shared = tools.set(slot.substr(1));
        CHECK(shared && shared->file == sharedToolFile);
        if (shared) carried.insert(carried.end(), shared->slots.begin(), shared->slots.end());
    }
    std::map<std::string, std::string> groups;
    std::set<std::string> unique;
    for (const auto& id : carried) {
        const auto* tool = tools.tool(id);
        const auto* own = privateTabs.table("Tools") ? privateTabs.table("Tools")->table(id) : nullptr;
        const bool ok = (own || (tool && toolFiles.contains(tool->file))) && unique.insert(lowerPath(id)).second;
        CHECK(ok);
        if (!ok) std::printf("  %s: tool %s from %s\n", f.name.c_str(), id.c_str(), tool ? tool->file.c_str() : "nowhere");
        groups.try_emplace(own ? own->text("GroupName") : tool ? tool->group : "", id);
    }
    CHECK(groups.size() <= SlotCount);
    for (const auto& [group, id] : groups) {
        CHECK(id.ends_with("_NONE"));
        if (!id.ends_with("_NONE")) std::printf("  %s: group %s starts with %s\n", f.name.c_str(), group.c_str(), id.c_str());
    }
    const auto* manager = data::path(*dna, {"AgentGadgets", "ToolSetManager"});
    CHECK(manager && manager->table->text("AutoStartTool1").size());
    for (const auto& [key, value] : manager->table->fields) if (key.starts_with("AutoStartTool")) CHECK(unique.contains(lowerPath(value.string)));
    // Skill tree: private names, resolved references, bits as in the shipped tree.
    const auto& tree = *catalog.chunk("gamedb/core/" + lowerPath(g.treeName) + ".lua").table("ProgressionTable");
    const auto& common = *catalog.chunk("gamedb/core/commonupgrades.lua").table("ProgressionTable");
    CHECK(tree.text("Name") == g.treeName && tree.table("BitMap")->fields.size() >= 30);
    for (const auto* tab : {"Upgrades", "BaseValues"}) for (const auto& [key, _] : tree.table(tab)->fields) CHECK(key.starts_with(f.gateway + "_"));
    const auto resolved = [&](const char* tab, const std::string& name) { return tree.table(tab)->field(name) || common.table(tab)->field(name); };
    for (const auto& [key, cell] : tree.table("ProgressionGrid")->fields) if (key.starts_with("X") && cell.isTable()) CHECK(resolved("Upgrades", cell.table->text("Upgrade")));
    for (const auto& [_, bit] : tree.table("BitMap")->fields) if (bit.isTable() && !bit.table->text("Upgrade").empty()) CHECK(resolved("Upgrades", bit.table->text("Upgrade")));
    for (const auto& [_, value] : tree.table("ProgressionGrid")->table("BaseValueList")->fields) CHECK(resolved("BaseValues", value.string));
    // Pictures.
    const auto name = lowerPath(f.gateway);
    for (const auto& path : {"ui/virtualreadercharacters/" + name + ".mtb", "ui/virtualreadercharacters/" + name + "_s.mtb",
        "ui/virtualreadercharacters/" + name + "_sm.mtb", f.hudIcon + ".mtb"}) CHECK(index.member(path));
}

static void gameTests() {
    const auto assets = gameAssets();
    if (assets.empty()) { std::printf("SKIP: set DI2_EXE to test with the installed game\n"); return; }
    const auto prepare = [&](Loaded& loaded, bool everyWorld) {
        mods::AssetIndex index;
        prepareCustomCharacters(index, assets, everyWorld, loaded.figures, loaded.messages);
        return index;
    };
    // One manifest per kind of source, all loaded together like a player's mod folder.
    struct Case { const char* name; const char* body; };
    const Case cases[] = {
        {"cut", "Source=av_zurg\nTemplate=AV_Buzz\n"},                 // A cut 1.0 character without tools or skills.
        {"giver", "Source=avg_sifmg\n"},                              // A mission giver.
        {"hidden", "Source=avg_captainmarvel\n"},                      // An unfinished playable character.
        {"enemy", "Source=cowboy_1\nTemplate=LR_LoneRanger\n"},       // An enemy.
        {"file", "Source=characters/pnf_ferb.dnax\nTemplate=PNF_Phineas\n"},  // DNA without an actor and a mesh without an entity.
        {"other", "Source=pir_tia_dalma\nTemplate=PIR_Barbossa\nAnimationTemplate=FRO_Elsa\n"},
        {"stock", "Source=gog_yondu\n[Character.Gameplay]\nInventorySource=SPD_NickFury\nSkillTree=AVG_Hawkeye\n"},
    };
    auto loaded = load([&](const fs::path& folder) {
        for (const auto& item : cases) write(folder / item.name / "mod.ini", manifest(std::string("Name=T") + item.name + "\n" + item.body));
        write(folder / "reject/mod.ini", manifest("Name=Rejected\nSource=av_zurg\nTemplate=AV_Buzz\nIcon=missing.png\n"));
        write(folder / "reject/files/unused.bin", "private");
    });
    auto index = prepare(loaded, true);
    CHECK(loaded.figures.size() == std::size(cases));
    CHECK(contains(loaded.messages, "Rejected: REJECTED picture"));
    CHECK(!index.member("characters/literalcrab/assets/" + std::to_string(defaultFigureSku("Rejected")) + "/unused.bin"));
    if (loaded.figures.size() != std::size(cases)) show(loaded.messages);
    for (const auto& f : loaded.figures) inspect(f, index, assets);
    CHECK(contains(loaded.messages, "Template AVG_BlackWidow chosen automatically (closest skeleton"));
    CHECK(std::is_sorted(index.members.begin(), index.members.end(), [](const auto& a, const auto& b) { return a.name < b.name; }));

    // The game's own registry, actor list and dependency map with the patches.
    setCustomCharacters(loaded.figures);
    auto api = luaApi();
    addCustomCharacterAdapters(api);
    mods::Index patches;
    addCustomCharacterPortal(patches, loaded.figures);
    addCustomCharacterPatches(patches, loaded.figures);
    addCharacterFreedomPatches(patches);  // Runs together with the built-in patches.
    CHECK(mods::configure(api, std::move(patches), &capture, false));
    NativeCatalog native(index, assets);
    lua_State* state = reference();
    const auto count = std::to_string(std::size(cases));
    CHECK(runChunk(state, native.read("gateway.lua"), ""));
    const auto category = mods::luaQuote(customFigureGatewayMarker());
    CHECK(evaluate(state, "#_G[" + category + "] == 90 + " + count));
    const auto cell = [&](unsigned row, const char* field) { return "_G[" + category + "][" + std::to_string(row) + "][" + mods::luaQuote(encryptFigureString(field, row)) + "]"; };
    CHECK(evaluate(state, cell(1, "name") + " == " + mods::luaQuote(encryptFigureString("AVG_CaptainAmerica", 1))));
    CHECK(evaluate(state, cell(48, "id") + " == " + mods::luaQuote(encryptFigureNumber(1000147, 48))));
    for (const auto& figure : stockFigures()) {
        const auto row = static_cast<unsigned>(&figure - stockFigures().data()) + 1;
        CHECK(evaluate(state, cell(row, "name") + " == " + mods::luaQuote(encryptFigureString(figure.gateway, row)) + " and " +
            cell(row, "id") + " == " + mods::luaQuote(encryptFigureNumber(figure.sku, row))));
    }
    for (unsigned i = 0; i < loaded.figures.size(); ++i) {
        const auto row = 91 + i;
        CHECK(evaluate(state, cell(row, "id") + " == " + mods::luaQuote(encryptFigureNumber(loaded.figures[i].sku, row)) + " and " +
            cell(row, "name") + " == " + mods::luaQuote(encryptFigureString(loaded.figures[i].gateway, row)) + " and " +
            cell(row, "playset") + " == nil and " + cell(row, "version") + " == " + mods::luaQuote(encryptFigureNumber(2, row))));
    }
    lua_close(state);
    state = reference();
    CHECK(runChunk(state, native.read("gamedb/core/toybox_actors.lua"), "@GameDB/Core/toybox_actors.lua"));
    CHECK(runChunk(state, native.read("gamedb/core/toyboxdatamap.lua"), "@GameDB/Core/toyboxDataMap.lua"));
    CHECK(execute(state, "names = {} for _, row in ipairs(Data.Records) do names[row.Name] = (names[row.Name] or 0) + 1 end"));
    for (const auto& f : loaded.figures) {
        const auto key = lowerPath(f.actor);
        CHECK(evaluate(state, "names['" + key + "'] == 1 and DataMap.Actor['" + key + "'].Files[1] == 'DNA|characters/literalcrab/" + key + "'"));
    }
    CHECK(evaluate(state, "names.avg_thor == 1 and #DataMap.Actor.avg_thor.Files > 3"));
    lua_close(state);
    // Private DNA, tools and skills compile and run in the game's Lua as they are.
    for (const auto& f : loaded.figures) {
        state = reference();
        CHECK(runChunk(state, native.read(f.gameplay.dnaPath), ("@" + f.gameplay.dnaPath).c_str()));
        CHECK(evaluate(state, "DNA.AgentGadgets.Identification.Name == '" + f.gateway + "'"));
        CHECK(runChunk(state, native.read("gamedb/core/" + lowerPath(f.gateway) + "_toolset.lua"), "") && evaluate(state, "ToolSetTable.ToolSet." + f.gateway + ".Slot0 ~= nil"));
        CHECK(runChunk(state, native.read("gamedb/core/" + lowerPath(f.gameplay.treeName) + ".lua"), "") && evaluate(state, "ProgressionTable.Name == '" + f.gameplay.treeName + "'"));
        lua_close(state);
    }

    // The portal scripts, when local little-endian copies exist (.agent/characters/le.py).
    const auto fixtures = fs::path(LITERALCRAB_TEST_ROOT) / "installed";
    if (!fs::exists(fixtures / "virtualreaderdata-le.lua") || !fs::exists(fixtures / "virtualreader-le.lua") || !fs::exists(fixtures / "revive-le.lua"))
        std::printf("SKIP: portal scripts not in %s\n", fixtures.string().c_str());
    // Third pass: together with a mod that lists a shipped figure and patches the same screens.
    else for (const int pass : {0, 1, 2}) {
        const bool withFigures = pass > 0;
        // The same scripts without any patch first: every shipped row must come out the same.
        if (withFigures) {
            mods::Index again;
            if (pass == 2) {
                const auto folder = fs::path(LITERALCRAB_TEST_ROOT) / "custom-characters-shared";
                fs::remove_all(folder);
                write(folder / "other/mod.ini", "[Mod]\nName=Other\nEnabled=1\n[Patch]\nPresentation/VirtualReaderData.lua=figure.lua\n"
                    "Presentation/VirtualReader.lua=screens.lua\nPresentation/Revive.lua=screens.lua\n");
                write(folder / "other/figure.lua", R"lua(
                    local result, _, _, environment = ...
                    local data = type(result) == 'table' and result or rawget(environment, 'VirtualReaderData')
                    local rows, locked = data.SourceAvatarData, data.IsItemLocked
                    rows[#rows + 1] = {Gateway = 'AVG_WinterSoldier', sku_id = '1000147', ProgressionTree = 'IN2_AVG_WinterSoldier', Category = '@Avengers',
                        available = true, Version = 2, Items = {}, HexCoins = {}, CostumeCoin = '', Description = '', TrailerURL = '', PCSKU = 'Other',
                        IAP = 'Other', WIN8SKU = 'Other', ANDROIDSKU = 'Other', LiteralCrabFigure = true}
                    rawset(data, 'IsItemLocked', function(self, name, ...) if name == 'AVG_WinterSoldier' then return false end return locked(self, name, ...) end)
                )lua");
                write(folder / "other/screens.lua", R"lua(
                    local screen = ...
                    local original = rawget(screen, 'IsIGPValid')
                    rawset(screen, 'IsIGPValid', function(self, name, ...) if name == 'AVG_WinterSoldier' then return true end return original(self, name, ...) end)
                )lua");
                std::vector<std::string> notes;
                again = mods::Index::load(folder.wstring(), notes);
                CHECK(again.mods.size() == 1);
                setCustomCharacters(loaded.figures);  // Forgets what the previous pass registered.
            }
            addCustomCharacterPortal(again, loaded.figures);
            addCharacterFreedomPatches(again);
            CHECK(mods::configure(api, std::move(again), &capture, false));
        } else CHECK(mods::configure(api, mods::Index{}, &capture, false));
        state = reference();
        CHECK(execute(state, R"lua(
            platform = 'TARGET_WIN32'; build = 'CONSUMER'; world = 'ToyBox'; dead = {}; print = function() end
            function Lock_IsLocked(name) return not (name == 'IGP_AVG_Hawkeye' or name == 'IGP_AV_MrIncredible') end
            function UI_IsProductInCatalog(sku) assert(type(sku) ~= 'string' or not string.find(sku, 'LiteralCrab', 1, true), 'store asked')
                return type(sku) == 'string' and string.find(sku, 'CHA', 1, true) ~= nil end
            function Player_IsCharacterValid(sku) return world == 'ToyBox' or (tonumber(sku) or 0) >= 1000100 end
            function UI_IsWorldAPlayset() return world ~= 'ToyBox' end
            function UI_GetZoneMgrString() return world end
            function Players_IsCharacterDead(player, sku) return dead[tostring(sku)] == true end
            function Players_ChangeAvatar(player, gateway, store, lock, sku, revived) changed = {player, gateway, lock, sku, revived} end
            package.preload.AvaHelpers = function() return {
                clone = function(row) local copy = {} for key, value in pairs(row) do copy[key] = value end return copy end,
                splitToTable = function(text, separator) local out = {}
                    for word in string.gmatch(text, '[^' .. separator .. ']+') do out[#out + 1] = word end return out end} end
            package.preload.BaseMenu = function() return {} end
            package.preload.InfinityHelpers = function() return {} end
            package.preload.KeyMap = function() return {} end
            package.preload.Screen = function() return {ScreenDefinition = {}} end
            package.preload.ClassFactory = function() return {CreateClass = function(name, parent)
                return setmetatable({superClass = function() return parent end}, {__index = parent}) end} end
            function dump(value) if type(value) ~= 'table' then return type(value) .. ':' .. tostring(value) end
                local keys = {} for key in pairs(value) do keys[#keys + 1] = tostring(key) end table.sort(keys)
                local out = {} for _, key in ipairs(keys) do local item = value[key] if item == nil then item = value[tonumber(key)] end
                    out[#out + 1] = key .. '=' .. dump(item) end return '{' .. table.concat(out, ',') .. '}' end
            function open(class, where, filter)
                world = where
                return setmetatable({InstanceData = {playerNum = 0, handle = 1}, MenuOptions = {}, curCharFilter = filter,
                    IsCharacterSample = function() return false end, IsSampleCharacter = function() return false end,
                    CallFlashFunction = function() end, UpdatePortrait = function() end, ItemChanged = function() end,
                    RequestExit = function() end, ShowUpSell = function() upsell = true end}, {__index = class})
            end
            function listed(screen, name) local count = 0
                for _, option in ipairs(screen.MenuOptions) do if option == name then count = count + 1 end end return count end
            function collection(where, filter) local screen = open(VirtualReader, where, filter)
                screen.BuildCharacterList(screen) return screen end
        )lua"));
        if (withFigures) CHECK(runChunk(state, native.read("gateway.lua"), ""));  // Marks the figures as registered.
        CHECK(runChunk(state, file(fixtures / "virtualreaderdata-le.lua"), ""));
        CHECK(execute(state, "package.preload.VirtualReaderData = function() return VirtualReaderData end"));
        CHECK(runChunk(state, file(fixtures / "virtualreader-le.lua"), "") && runChunk(state, file(fixtures / "revive-le.lua"), ""));
        static std::string stock;
        CHECK(execute(state, "local out = {} for _, row in ipairs(VirtualReaderData.SourceAvatarData) do if not row.LiteralCrabFigure then out[#out + 1] = dump(row) end end "
            "snapshot = table.concat(out, '\\n')"));
        lua_getglobal(state, "snapshot");
        const std::string snapshot = lua_tostring(state, -1);
        lua_settop(state, 0);
        if (!withFigures) { stock = snapshot; CHECK(stock.size() > 10000 && evaluate(state, "#VirtualReaderData.SourceAvatarData == 71")); lua_close(state); continue; }
        CHECK(snapshot == stock && evaluate(state, "#VirtualReaderData.SourceAvatarData == " + std::to_string(pass == 2 ? 72 : 71) + " + " + count));
        CHECK(execute(state, "portal = collection('ToyBox', 'All_Characters')"));
        CHECK(evaluate(state, "listed(portal, 'AVG_WinterSoldier') == " + std::to_string(pass - 1)));
        CHECK(evaluate(state, "listed(portal, 'AVG_Hawkeye') == 1 and portal:CharacterLocked('AVG_Falcon') == true"));
        for (const auto& f : loaded.figures) {
            const auto name = "'" + f.gateway + "'";
            CHECK(evaluate(state, "listed(portal, " + name + ") == 1 and portal:CharacterLocked(" + name + ") == false"));
            CHECK(evaluate(state, "VirtualReaderData:GetAvatarBySku('" + std::to_string(f.sku) + "').Gateway == " + name));
            CHECK(execute(state, "screen = open(Revive, 'ToyBox', 'All_Characters') screen.IsIGPValid = nil assert(screen:IsIGPValid(" + name + ") == true) "
                "assert(screen:IsAvatarLocked(" + name + ") == false) screen.closeOption, screen.currentPickedChar = 'select', " + name +
                " screen:ExitScreen() assert(changed[2] == " + name + " and changed[4] == '" + std::to_string(f.sku) + "')"));
        }
        // The world's own rule stays, and a figure the registry refused is locked and not offered.
        CHECK(execute(state, "Player_IsCharacterValid = function() return false end"));
        CHECK(evaluate(state, "listed(collection('Guardians', 'All_Characters'), '" + loaded.figures[0].gateway + "') == 0"));
        setCustomCharacters(loaded.figures);  // Forgets that the registry accepted them.
        CHECK(execute(state, "Player_IsCharacterValid = function() return true end"));
        CHECK(evaluate(state, "listed(collection('ToyBox', 'All_Characters'), '" + loaded.figures[0].gateway + "') == 0 and VirtualReaderData:IsItemLocked('" +
            loaded.figures[0].gateway + "', 0) == true"));
        lua_close(state);
    }
    if (logText.find("was not applied") != std::string::npos || logText.find("SKIPPED") != std::string::npos) { ++failures; std::printf("%s", logText.c_str()); }

    // With the maps of every world loaded, no story map may hide a figure's complete Toy Box row.
    {
        mods::Index maps;
        addCharacterFreedomPatches(maps);
        CHECK(mods::configure(luaApi(), std::move(maps), &capture, false));
        for (const auto* world : {"avengers", "spiderman", "guardians"}) for (const char* name : {"", "named"}) {
            state = reference();
            const auto bytes = native.read(std::string("gamedb/core/") + world + "datamap.lua");
            CHECK(luaL_loadbuffer(state, bytes.data(), bytes.size(), "stock") == 0 && lua_pcall(state, 0, 0, 0) == 0);
            CHECK(execute(state, "before = {} for name, row in pairs(DataMap.Actor) do before[name] = #(row.Files or {}) end DataMap = nil"));
            CHECK(runChunk(state, bytes, *name ? (std::string("@GameDB/Core/") + world + "DataMap.lua").c_str() : ""));
            CHECK(execute(state, "removed = {} for name, files in pairs(before) do local row = DataMap.Actor[name] if not row then removed[#removed + 1] = name "
                "else assert(#(row.Files or {}) == files, name) end end"));
            const std::string gone = !std::strcmp(world, "avengers") ? "avg_loki" : !std::strcmp(world, "spiderman") ? "spd_greengoblin" : "";
            CHECK(evaluate(state, gone.empty() ? "#removed == 0" : "#removed == 1 and removed[1] == '" + gone + "' and DataMap.Actor." + gone + "_ps ~= nil"));
            for (const auto& figure : stockFigures()) {
                const auto key = lowerPath(figure.gateway);
                CHECK(evaluate(state, "(function() local row = DataMap.Actor['" + key + "'] if not row then return true end for _, file in ipairs(row.Files) do "
                    "if string.find(file, '|progression', 1, true) then return true end end end)()"));
            }
            lua_close(state);
        }
        for (const auto* figure : {"avg_loki", "spd_greengoblin"}) {
            const auto* row = native.dependencies("toybox", figure);
            CHECK(row && row->table("Files")->indices.size() > 20);
        }
    }

    // Author data: own tools, skills, stats, DNA changes and pictures.
    loaded = load([](const fs::path& folder) {
        write(folder / "own/mod.ini", manifest("Name=Own\nSource=av_zurg\nTemplate=AV_Buzz\nDNA=dna.lua\nToolData=tools.lua\nSkillData=skills.lua\nDNAScript=script.lua\n"
            "[Character.Gameplay]\nItem=LCR_ZURG_BLASTER\nTools=ITEM_PISTOL\nInventoryExclude=ITEM_BUZZ,ITEM_TPGUN\nAudio=SPD_NickFury\nPreloadFiles=Cho|avatarspawn_deathfall\n"
            "[Character.Stats]\nhealth=333\nrunspeed=9\nreviveSpeed=2\n"));
        write(folder / "own/dna.lua", "DNA = {AgentGadgets = {Health = {regenerateRate = 3}, Collision = {Extents = {1, 2, 3}}}}\nRemove = {'AgentGadgets.SplashFX', 'AgentGadgets.Nope.Deep'}\n");
        write(folder / "own/tools.lua", "ToolSetTable = {\n Tools = {LCR_ZURG_BLASTER = {Copy = 'ITEM_NICKFURY_GUN', Actor = 'LCR_ACT_ZURG', AutoEquip = 'LCR_ZURG_BLASTER', UISelectable = 1}},\n"
            " Actors = {LCR_ACT_ZURG = {Copy = 'ACT_NICKFURY_GUN', ToolType = 'LCR_TYPE_ZURG'}},\n ToolType_Gun = {LCR_TYPE_ZURG = {Copy = 'TOOLTYPE_NICKFURY_GUN', Munition = 'LCR_MUNI_ZURG', fireRate = 9}},\n"
            " Munition = {LCR_MUNI_ZURG = {Copy = 'MUNI_NICKFURY_GUNSHOT', MunitionName = 'LCR_SHOT_ZURG'}}}\n"
            "MunitionsTable = {MuniType_SuperSonic = {LCR_SHOT_ZURG = {Copy = 'SUPERSONIC_NICKFURY_GUNSHOT', damage = 50}}}\n");
        write(folder / "own/skills.lua", "ProgressionTable = {Upgrades = {BUZZ_NEW = {Cost = 2, AttributeName = 'health', Value = 5}}}\n");
        write(folder / "own/script.lua", "local _, _, log, environment = ...\nenvironment.DNA.AgentGadgets.Scripted = true\nlog('scripted')\n");
    });
    index = prepare(loaded, true);
    CHECK(loaded.figures.size() == 1);
    if (loaded.figures.empty()) show(loaded.messages);
    else {
        const auto& f = loaded.figures[0];
        inspect(f, index, assets);
        NativeCatalog catalog(index, assets);
        const auto& dna = *catalog.chunk(f.gameplay.dnaPath).table("DNA");
        CHECK(data::path(dna, {"AgentGadgets", "Health", "regenerateRate"})->number == 3 && !data::path(dna, {"AgentGadgets", "SplashFX"}));
        CHECK(data::path(dna, {"AgentGadgets", "Collision", "Extents"})->table->indices.at(1).number == 1 && data::path(dna, {"AgentGadgets", "Collision", "Mass"}));
        CHECK(data::path(dna, {"AgentGadgets", "ToolSetManager", "AutoStartTool1"})->string == "LCR_ZURG_BLASTER");
        CHECK(data::path(dna, {"AgentGadgets", "Identification", "LoadAudio"})->string == "SPD_NickFury");
        CHECK(contains(loaded.messages, "Remove: the DNA has no AgentGadgets.Nope.Deep"));
        const auto& tabs = *catalog.chunk("gamedb/core/lcr_own_toolset.lua").table("ToolSetTable");
        const auto* tool = tabs.table("Tools")->table("LCR_ZURG_BLASTER");
        CHECK(tool->text("Actor") == "LCR_ACT_ZURG" && tool->text("GroupName") == "Items" && tool->text("EquipEvent") == "EQUIP_GUN" && tool->text("Copy").empty());
        CHECK(tabs.table("ToolType_Gun")->table("LCR_TYPE_ZURG")->field("fireRate")->number == 9 && tabs.table("ToolType_Gun")->table("LCR_TYPE_ZURG")->text("Ammo") == "AMMO_NICKFURY");
        const auto& row = f.gameplay.rows[0].dependencyLua;
        for (const auto* need : {"in2_spd_nickfury_toolset.lua|1|toolset", "lcr_own_munitions.lua|1|munitions", "tool_nickfurygun|Actor", "supersonic_nickfury_gunshot|Munition"})
            CHECK(row.find(need) != std::string::npos);
        const auto& shots = *catalog.chunk("gamedb/core/lcr_own_munitions.lua").table("MunitionsTable");
        CHECK(shots.table("MuniType_SuperSonic")->table("LCR_SHOT_ZURG")->field("damage")->number == 50 && shots.table("MuniType_SuperSonic")->table("LCR_SHOT_ZURG")->text("fourCC") == "nfgs");
        const auto& tree = *catalog.chunk("gamedb/core/lcr_own_skills.lua").table("ProgressionTable");
        const auto start = [&](const std::string& attribute) {
            for (const auto& [_, reference] : tree.table("ProgressionGrid")->table("BaseValueList")->fields)
                if (const auto* value = tree.table("BaseValues")->table(reference.string)) if (value->text("AttributeName") == attribute) return value->field("Value")->number;
            return -1.0;
        };
        CHECK(start("health") == 333 && start("runspeed") == 9 && start("reviveSpeed") == 2 && tree.table("Upgrades")->table("LCR_Own_BUZZ_NEW"));
        // The author's script runs on the private copy only.
        mods::Index scripts;
        addCustomCharacterPatches(scripts, loaded.figures);
        CHECK(mods::configure(luaApi(), std::move(scripts), &capture, false));
        for (const auto* name : {"", "@characters/literalcrab/lcr_own.dnax"}) {
            state = reference();
            CHECK(runChunk(state, catalog.read(f.gameplay.dnaPath), name) && evaluate(state, "DNA.AgentGadgets.Scripted == true"));
            lua_close(state);
        }
        state = reference();
        CHECK(runChunk(state, catalog.read("characters/ts_buzz.dnax"), "@characters/ts_buzz.dnax") && evaluate(state, "DNA.AgentGadgets.Scripted == nil"));
        lua_close(state);
    }
    // Mistakes only the game's data can show. Nothing of a rejected character stays behind.
    const std::pair<const char*, const char*> mistakes[] = {
        {"Source=av_zurg\nTemplate=AV_Holly\n", "no car"}, {"Source=av_cars_finn\nTemplate=AV_Buzz\n", "is a car"}, {"Source=spd_buggy\n", "neither"},
        {"Source=characters/cars_finn.dnax\n", "playable actor"},
        {"Source=nobody\n", "not in the game's actor lists"}, {"Source=ts_rex\n", "two-legged"}, {"Source=characters/nothing.dnax\n", "cannot use the source DNA"},
        {"Source=av_zurg\nTemplate=AV_Buzz\nBody=Source\n", "Body=Source"}, {"Source=av_zurg\nTemplate=AV_Buzz\nIcon=ui/icons/not_in_the_game\n", "REJECTED picture"},
        {"Source=av_zurg\nTemplate=AV_Buzz\n[Character.Gameplay]\nItem=ITEM_NOTHING\n", "no tool named"},
        {"Source=av_zurg\nTemplate=AV_Buzz\n[Character.Gameplay]\nItem=PROP_CAPE\n", "cannot be the Item"},
        {"Source=av_zurg\nTemplate=AV_Buzz\n[Character.Gameplay]\nInventoryExclude=ITEM_THOR\n", "does not have"},
        {"Source=av_zurg\nTemplate=AV_Buzz\n[Character.Gameplay]\nInventorySource=Nobody\n", "neither a shipped figure"},
        {"Source=av_zurg\nTemplate=AV_Buzz\n[Character.Gameplay]\nSkillTree=Nothing\n", "no skill tree"},
        {"Source=av_zurg\nTemplate=AV_Buzz\n[Character.Gameplay]\nPreloadActors=nobody\n", "unknown actor"},
        {"Source=av_zurg\nTemplate=AV_Buzz\n[Character.Stats]\ncharm=5\n", "attribute"},
    };
    for (const auto& [body, reason] : mistakes) {
        loaded = load([&, text = std::string(body)](const fs::path& folder) { write(folder / "bad/mod.ini", manifest("Name=Bad\n" + text)); });
        index = prepare(loaded, true);
        const bool ok = loaded.figures.empty() && contains(loaded.messages, reason);
        CHECK(ok);
        if (!ok) { std::printf("  for: %s\n", body); show(loaded.messages); }
        CHECK(index.empty());
    }
    const std::pair<const char*, const char*> toolMistakes[] = {
        {"ToolSetTable = {Tools = {LCR_GUN = {UISelectable = 1}}}\n", "has no GroupName"},
        {"ToolSetTable = {Tools = {LCR_GUN = {Copy = 'ITEM_BLASTER', Remove = 'Lock'}}}\n", "Remove must list"},
        {"ToolSetTable = {Tools = {LCR_GUN = {Copy = 'ITEM_NOTHING'}}}\n", "copies an unknown row"},
        {"ToolSetTable = {Tools = {LCR_GUN = {Copy = 'ITEM_BLASTER', Actor = 'LCR_ACT_NOTHING'}}}\n", "unknown tool actor"},
        {"ToolSetTable = {Tools = {ITEM_BLASTER = {UISelectable = 1}}}\n", "need new names"},
    };
    for (const auto& [tools, reason] : toolMistakes) {
        loaded = load([&, text = std::string(tools)](const fs::path& folder) {
            write(folder / "bad/mod.ini", manifest("Name=Bad\nSource=av_zurg\nTemplate=AV_Buzz\nToolData=tools.lua\n"));
            write(folder / "bad/tools.lua", text);
        });
        index = prepare(loaded, true);
        const bool ok = loaded.figures.empty() && index.members.empty() && contains(loaded.messages, reason);
        CHECK(ok);
        if (!ok) { std::printf("  for: %s", tools); show(loaded.messages); }
    }
    // The first example of docs/custom-characters.md is complete, with and without CharactersInAnyPlayset.
    for (const bool everyWorld : {true, false}) {
        loaded = load([](const fs::path& folder) {
            write(folder / "zurg/mod.ini", R"ini([Mod]
Name=Zurg
Enabled=1

[Character]
Name=Zurg
Source=av_zurg
Template=AV_Buzz
DisplayName=Zurg
Description=Sworn enemy of the Galactic Alliance.
Icon=ui/icons/npc_mg_zurg
PortalPosition=after:AV_Buzz
ToolData=tools.lua

[Character.Gameplay]
Item=LCR_ZURG_BLASTER

[Character.Stats]
health=250
)ini");
            write(folder / "zurg/tools.lua", R"lua(-- Zurg's blaster: private copies of the Toy Box blaster's rows. Only what differs is written here.
-- This file is data. Calls and expressions are refused.
ToolSetTable = {
    Tools = {
        LCR_ZURG_BLASTER = {
            Copy = 'ITEM_BLASTER',
            -- The Toy Box blaster must be unlocked first and stays out of the story play sets.
            Remove = { 'Lock', 'LevelPrefix' },
            Actor = 'LCR_ACT_ZURG_BLASTER',
        },
    },
    Actors = {
        LCR_ACT_ZURG_BLASTER = { Copy = 'ACT_BLASTER', ToolType = 'LCR_TYPE_ZURG_BLASTER' },
    },
    ToolType_Gun = {
        LCR_TYPE_ZURG_BLASTER = { Copy = 'TOOLTYPE_BLASTER', fireRate = 2 },  -- The original fires at 3.
    },
}
)lua");
        });
        index = prepare(loaded, everyWorld);
        CHECK(loaded.figures.size() == 1 && !contains(loaded.messages, "unknown") && !contains(loaded.messages, "unavailable") && !contains(loaded.messages, "has no"));
        if (everyWorld || loaded.figures.empty()) show(loaded.messages);
        if (loaded.figures.empty()) continue;
        const auto& f = loaded.figures[0];
        inspect(f, index, assets);
        NativeCatalog catalog(index, assets);
        const auto& tabs = *catalog.chunk("gamedb/core/lcr_zurg_toolset.lua").table("ToolSetTable");
        const auto* tool = tabs.table("Tools")->table("LCR_ZURG_BLASTER");
        CHECK(tool->text("GroupName") == "Items" && tool->text("ControlContext") == "CONTEXT_GUN,CONTEXT_TARGETMODE" && tool->field("UISelectable"));
        CHECK(!tool->field("Lock") && !tool->field("LevelPrefix") && !tool->field("Copy") && !tool->field("Remove"));
        CHECK(tabs.table("Actors")->table("LCR_ACT_ZURG_BLASTER")->text("CreationKey") == "Tool_Blaster");
        CHECK(tabs.table("ToolType_Gun")->table("LCR_TYPE_ZURG_BLASTER")->field("fireRate")->number == 2);
        CHECK(data::path(*catalog.chunk(f.gameplay.dnaPath).table("DNA"), {"AgentGadgets", "ToolSetManager", "AutoStartTool1"})->string == "LCR_ZURG_BLASTER");
        CHECK(f.gameplay.rows.size() == 1 && f.gameplay.rows[0].dependencyLua.find("tool_blaster|Actor") != std::string::npos);
        const auto& tree = *catalog.chunk("gamedb/core/lcr_zurg_skills.lua").table("ProgressionTable");
        CHECK(tree.table("BaseValues")->table("LCR_Zurg_BUZZ_BASEHEALTH")->field("Value")->number == 250);
    }
    // The code of docs/custom-characters.md: a gun with its own projectile, a changed skill, DNA changes and a script.
    loaded = load([](const fs::path& folder) {
        write(folder / "doc/mod.ini", manifest("Name=Doc\nSource=av_zurg\nTemplate=AV_Buzz\nToolData=tools.lua\nSkillData=skills.lua\nDNA=dna.lua\nDNAScript=script.lua\n"
            "[Character.Gameplay]\nItem=LCR_ZURG_BLASTER\n[Character.Stats]\nhealth=250\nrunspeed=7.5\n[Character.Text]\nLCR_Zurg_Armor=Battle Armor\n"));
        write(folder / "doc/tools.lua", "ToolSetTable = {\n Tools = {LCR_ZURG_BLASTER = {Copy = 'ITEM_BLASTER', Remove = { 'Lock', 'LevelPrefix' }, Actor = 'LCR_ACT_ZURG_BLASTER'}},\n"
            " Actors = {LCR_ACT_ZURG_BLASTER = { Copy = 'ACT_BLASTER', ToolType = 'LCR_TYPE_ZURG_BLASTER' }},\n"
            " ToolType_Gun = {LCR_TYPE_ZURG_BLASTER = { Copy = 'TOOLTYPE_BLASTER', Munition = 'LCR_MUNI_ZURG' }},\n"
            " Munition = {LCR_MUNI_ZURG = { Copy = 'MUNI_BLASTER', MunitionName = 'LCR_SHOT_ZURG' }},\n}\n"
            "MunitionsTable = {\n MuniType_Widget = {LCR_SHOT_ZURG = { Copy = 'WIDGET_BLASTERSHOT', damage = 12 }},\n}\n");
        write(folder / "doc/skills.lua", "ProgressionTable = {Upgrades = {BUZZ_HEALTH1 = {Cost = 1, Value = 75, UpgradeName = 'LCR_Zurg_Armor', Description = 'LCR_Zurg_Armor_desc'}}}\n");
        write(folder / "doc/dna.lua", "DNA = {AgentGadgets = {Health = { regenerateRate = 3 }}}\nRemove = { 'AgentGadgets.SplashFX' }\n");
        write(folder / "doc/script.lua", "local result, options, log, environment = ...\nenvironment.DNA.AgentGadgets.Health.regenerateRate = 4\n");
    });
    index = prepare(loaded, true);
    CHECK(loaded.figures.size() == 1 && !contains(loaded.messages, "has no"));
    if (loaded.figures.empty()) show(loaded.messages);
    else {
        const auto& f = loaded.figures[0];
        inspect(f, index, assets);
        NativeCatalog catalog(index, assets);
        const auto* shot = catalog.chunk("gamedb/core/lcr_doc_munitions.lua").table("MunitionsTable")->table("MuniType_Widget")->table("LCR_SHOT_ZURG");
        CHECK(shot->field("damage")->number == 12 && shot->text("Physics") == "PHYSICS_BLASTERSHOT");
        const auto* upgrade = catalog.chunk("gamedb/core/lcr_doc_skills.lua").table("ProgressionTable")->table("Upgrades")->table("LCR_Doc_BUZZ_HEALTH1");
        CHECK(upgrade->field("Value")->number == 75 && upgrade->text("UpgradeName") == "LCR_Zurg_Armor" && upgrade->text("AttributeName") == "health");
        mods::Index scripts;
        addCustomCharacterPatches(scripts, loaded.figures);
        CHECK(mods::configure(luaApi(), std::move(scripts), &capture, false));
        state = reference();
        CHECK(runChunk(state, catalog.read(f.gameplay.dnaPath), "") && evaluate(state, "DNA.AgentGadgets.Health.regenerateRate == 4 and DNA.AgentGadgets.SplashFX == nil"));
        lua_close(state);
    }
    // An author's way to a new look: export, edit one texture, use it. On a source that lacks
    // player animations, on a complete player, and on one whose animations must stay as they are.
    for (const auto* body : {"Source=av_zurg\nTemplate=AV_Buzz\n", "Source=gog_yondu\n", "Source=gog_yondu\nAnimations=source\n", "Source=avg_sifmg\nTemplate=AVG_BlackWidow\n"}) {
        loaded = load([&](const fs::path& folder) { write(folder / "look/mod.ini", manifest(std::string("Name=Look\nExportAssets=1\n") + body)); });
        index = prepare(loaded, true);
        const auto exported = root / "look/exported";
        CHECK(loaded.figures.size() == 1 && contains(loaded.messages, "ExportAssets: wrote") && fs::exists(exported / "READ ME.txt"));
        if (loaded.figures.empty() || !fs::exists(exported / "textures")) { show(loaded.messages); continue; }
        for (const auto* name : {"dna.lua", "skills.lua", "tools.lua"}) CHECK(data::parseText(file(exported / "data" / name)).fields.size() >= 1);
        std::size_t models = 0;
        for (const auto& item : fs::recursive_directory_iterator(exported / "characters")) if (item.is_regular_file()) { ++models; CHECK(item.path().extension() != ".bent"); }
        CHECK(models >= 4);
        std::vector<fs::path> pictures;
        for (const auto& item : fs::directory_iterator(exported / "textures")) pictures.push_back(item.path());
        CHECK(!pictures.empty());
        const auto digits = pictures.front().stem().string();
        auto pixels = file(pictures.front());
        CHECK(digits.size() == 16 && pixels.starts_with("DDS "));
        pixels.back() = static_cast<char>(pixels.back() ^ 0x55);
        loaded = load([&](const fs::path& folder) {
            write(folder / "look/mod.ini", manifest(std::string("Name=Look\nAssetDirectory=files\n") + body));
            write(folder / "look/files/textures" / (digits + "_body.dds"), pixels);
        });
        index = prepare(loaded, true);
        CHECK(loaded.figures.size() == 1);
        if (loaded.figures.empty()) { show(loaded.messages); continue; }
        const auto& f = loaded.figures[0];
        inspect(f, index, assets);
        NativeCatalog catalog(index, assets);
        const auto model = lowerPath(data::path(*catalog.chunk(f.gameplay.dnaPath).table("DNA"), {"AgentGadgets", "EntityInstance", "ModelName"})->string);
        CHECK(model.starts_with("characters/literalcrab/assets/" + std::to_string(f.sku) + "/"));
        const auto mesh = inspectModel(catalog, model).mesh;
        const auto used = bundleTextures(catalog.read(mesh.substr(0, mesh.rfind('.')) + ".mtb"));
        const auto own = std::count_if(used.begin(), used.end(), [&](const auto& key) { const auto* item = index.member("textures/" + key + ".tbody"); std::string bytes; return item && index.read(*item, bytes) && bytes == pixels; });
        CHECK(own == 1 && std::find(used.begin(), used.end(), digits) == used.end() && used.size() == pictures.size());
        CHECK(!index.member("textures/" + digits + ".tbody"));  // The game's own texture stays.
        for (const auto& key : used) CHECK(catalog.exists("textures/" + key + ".tbody"));
    }
    const std::pair<const char*, const char*> pictures[] = {{"textures/body.dds", "16 digits"}, {"textures/0123456789abcdef.dds", "not a DDS image"}, {"textures/0123456789abcdefbody.dds", "16 digits"}};
    for (const auto& [name, reason] : pictures) {
        loaded = load([&](const fs::path& folder) {
            write(folder / "bad/mod.ini", manifest("Name=Bad\nSource=av_zurg\nTemplate=AV_Buzz\nAssetDirectory=files\n"));
            write(folder / "bad/files" / name, "PNG");
        });
        index = prepare(loaded, true);
        CHECK(loaded.figures.empty() && contains(loaded.messages, reason));
    }
    // The template mod, once enabled, is a complete character.
    loaded = load([](const fs::path& folder) {
        auto text = file(fs::path(LITERALCRAB_SOURCE) / "examples/mods/my-character/mod.ini");
        const auto at = text.find("Enabled=0");
        CHECK(at != std::string::npos);
        if (at != std::string::npos) text.replace(at, 9, "Enabled=1");
        write(folder / "mine/mod.ini", text);
    });
    index = prepare(loaded, true);
    CHECK(loaded.figures.size() == 1 && !contains(loaded.messages, "unknown"));
    if (loaded.figures.size() == 1) inspect(loaded.figures[0], index, assets); else show(loaded.messages);
    // Cars: the unfinished ones, with everything a finished car has.
    const char* cars[] = {"av_cars_finn", "av_cars_luigi", "av_cars_ramone", "av_cars_flo", "av_fillmore", "av_cars_chickhicks", "av_cars_king", "av_cars_carla", "av_cars_shu", "av_mater", "av_mcqueen"};
    loaded = load([&](const fs::path& folder) {
        for (const auto* car : cars) write(folder / car / "mod.ini", manifest(std::string("Name=T_") + car + "\nSource=" + car + "\nTemplate=AV_Holly\n"));
        write(folder / "finn2/mod.ini", manifest("Name=Finn\nSource=av_cars_finn\nIcon=ui/icons/hud_playericons_finn\nPortalPosition=after:AV_Holly\nExportAssets=1\n"
            "[Character.Gameplay]\nItem=ITEM_BLASTER\n[Character.Stats]\nhealth=250\nvehicleJumpHeight=2\n"));
        write(folder / "mater_tpl/mod.ini", manifest("Name=MaterTpl\nSource=av_cars_luigi\nTemplate=AV_Mater\n"));
        write(folder / "mater_own/mod.ini", manifest("Name=MaterOwn\nSource=av_mater\n"));
        write(folder / "mcqueen_tpl/mod.ini", manifest("Name=McQueenTpl\nSource=av_cars_ramone\nTemplate=AV_McQueen\n"));
        write(folder / "francesco_tpl/mod.ini", manifest("Name=FrancescoTpl\nSource=av_cars_flo\nTemplate=AV_Cars_Francesco\n"));
    });
    index = prepare(loaded, true);
    CHECK(loaded.figures.size() == std::size(cars) + 5 && contains(loaded.messages, "cars have no tools") && contains(loaded.messages, "Template AV_Holly (the default"));
    if (loaded.figures.size() != std::size(cars) + 5) show(loaded.messages);
    {
        NativeCatalog catalog(index, assets), shippedCars(mods::AssetIndex{}, assets);
        const auto& holly = *shippedCars.chunk("characters/tb_cars_holly.dnax").table("DNA");
        std::string actors, needs;
        for (const auto& f : loaded.figures) {
            const auto& g = f.gameplay;
            const auto* dna = catalog.chunk(g.dnaPath).table("DNA");
            const auto text = [&](std::initializer_list<std::string_view> path) { const auto* value = data::path(*dna, path); return value && value->isString() ? value->string : std::string{}; };
            CHECK(!data::path(*dna, {"AgentGadgets", "ToolSetManager"}) && !data::path(*dna, {"AgentGadgets", "SummonMount"}));
            for (const auto& [gadget, _] : holly.table("AgentGadgets")->fields) CHECK(dna->table("AgentGadgets")->field(gadget));
            CHECK(text({"AgentGadgets", "Progression", "FileName"}) == g.treeName && text({"AgentGadgets", "Avatar", "iconName"}) == f.hudIcon &&
                text({"AgentGadgets", "AnimTree", "AnimTreeProjectFile"}) == "Car.animtreeproject" && !text({"Components", "CarsWeaponInventory", "defaultWeaponName"}).empty());
            CHECK(f.playset == "Cars" && !g.engineAudio.empty());
            if (f.name == "Finn") CHECK(g.engineAudio == "av_holly_engine");
            if (f.name == "MaterTpl" || f.name == "MaterOwn") CHECK(g.engineAudio == "av_mater_engine");
            if (f.name == "McQueenTpl") CHECK(g.engineAudio == "av_mcqueen_engine");
            if (f.name == "FrancescoTpl") CHECK(g.engineAudio == "av_cars_francesco_engine");
            CHECK(g.rows.size() == 1);
            const auto actor = data::parseText("A=" + g.rows[0].actorLua), row = data::parseText("D=" + g.rows[0].dependencyLua);
            CHECK(actor.table("A")->text("Type") == "Vehicle" && actor.table("A")->text("SubType") == "AvatarCar" && actor.table("A")->text("Parms").starts_with("DNAFile=" + g.dnaPath));
            CHECK((f.name == "T_av_mcqueen") == (actor.table("A")->text("Parms").find("modelDef=Avatar_McQueen_Classic") != std::string::npos));
            std::set<std::string> files, includes;
            for (const auto& [_, value] : row.table("D")->table("Files")->indices) files.insert(lowerPath(value.string));
            for (const auto& [_, value] : row.table("D")->table("Includes")->indices) includes.insert(lowerPath(value.string));
            if (f.name == "MaterTpl" || f.name == "MaterOwn") CHECK(files.contains("audio|cars_mater_monster.fev"));
            const auto model = lowerPath(text({"AgentGadgets", "EntityInstance", "ModelName"}));
            CHECK(files.contains("dna|characters/literalcrab/" + lowerPath(f.gateway)) && files.contains("entity|" + model) && catalog.exists(model + ".bent"));
            CHECK(files.contains("gamedb|gamedb/core/" + lowerPath(g.treeName) + ".lua|1|progression") && files.contains("cho|crs_tow_chain"));
            for (const auto* need : {"vehicle_avatarcar.auto|include", "carweaponincludes|include", "toyboxvehicleinclude|include", "glo_trailer|actor"}) CHECK(includes.contains(need));
            for (const auto& item : files) CHECK(item.find("toolset") == std::string::npos);
            const auto pieces = lowerPath(text({"AgentGadgets", "DynamicExploder", "dynexp_pieceFile"}));
            CHECK(!pieces.empty() && catalog.exists(pieces + ".oct") && files.contains("entity|" + pieces));
            const auto& tree = *catalog.chunk("gamedb/core/" + lowerPath(g.treeName) + ".lua").table("ProgressionTable");
            CHECK(tree.text("Name") == g.treeName &&
                (g.templateFigure == "AV_Holly" ? tree.table("BitMap")->fields.size() == 30 : tree.table("BitMap")->fields.size() >= 20));
            CHECK(index.member("ui/virtualreadercharacters/" + lowerPath(f.gateway) + ".mtb") && index.member(f.hudIcon + ".mtb"));
        }
        // They keep their own looks, sound and handling.
        const auto& finn = *catalog.chunk("characters/literalcrab/lcr_finn.dnax").table("DNA");
        CHECK(data::path(finn, {"AgentGadgets", "EntityInstance", "ModelName"})->string == "characters/Cars_Finn/Cars_Finn" &&
            data::path(finn, {"AgentGadgets", "Identification", "LoadAudio"})->string == "Cars_Finn" && data::path(finn, {"Components", "VehicleSuspension", "WheelRadius"})->string == "0.317" &&
            data::path(finn, {"AgentGadgets", "Identification", "ActorTypeMask"})->string == "AV_Cars_Finn");
        CHECK(fs::exists(root / "finn2/exported/characters/cars_finn/cars_finn.oct") && !fs::is_empty(root / "finn2/exported/textures"));
        // The game's own lists with these rows, together with the play set patches.
        mods::Index carPatches;
        addCustomCharacterPatches(carPatches, loaded.figures);
        addCharacterFreedomPatches(carPatches);
        CHECK(mods::configure(luaApi(), std::move(carPatches), &capture, false));
        state = reference();
        CHECK(runChunk(state, shippedCars.read("gamedb/core/toybox_actors.lua"), "@GameDB/Core/toybox_actors.lua") && runChunk(state, shippedCars.read("gamedb/core/toyboxdatamap.lua"), "@GameDB/Core/toyboxDataMap.lua"));
        CHECK(execute(state, "for _, row in ipairs(Data.Records) do if row.Name == 'lcr_finn' then car = row end if row.Name == 'av_holly' then holly = row end end"));
        CHECK(evaluate(state, "car.Type == holly.Type and car.SubType == holly.SubType and #DataMap.Actor.lcr_finn.Files > 5"));
        lua_close(state);
    }
    loaded = load([](const fs::path& folder) {
        write(folder / "restricted/mod.ini", manifest("Name=Restricted\nSource=av_cars_finn\nTemplate=AV_Holly\nPlayset=Avengers\n"));
    });
    index = prepare(loaded, false);
    CHECK(loaded.figures.size() == 1 && loaded.figures.front().playset == "Cars" &&
        loaded.figures.front().gameplay.rows.size() == 1 && loaded.figures.front().gameplay.rows.front().world == "toybox");
    // An author's own picture, named and placed the ways people do it. A PNG is enough.
    const std::string png(PNG_RGBA, PNG_RGBA_SIZE), paletted(PNG_PAL, PNG_PAL_SIZE);
    const auto pixels = pngToDds(png);
    CHECK(pixels.size() == 128 + 5 * 3 * 4);
    for (unsigned y = 0; y < 3; ++y) for (unsigned x = 0; x < 5; ++x) {
        const auto* p = reinterpret_cast<const unsigned char*>(pixels.data()) + 128 + (y * 5 + x) * 4;
        CHECK(p[3] == (x ? 255 : 0) && (!x || (p[2] == 10 * x + y * 50 && p[1] == 200 - 20 * x && p[0] == y * 100)));
    }
    CHECK(static_cast<unsigned char>(pngToDds(paletted)[128 + 2]) == 250);
    for (std::size_t cut = 0; cut < png.size() - 12; cut += 7) { bool refused = false; try { (void)pngToDds(png.substr(0, cut)); } catch (const std::exception&) { refused = true; } CHECK(refused); }
    struct Place { const char *icon, *file, *extra; bool image; };
    const Place places[] = {
        {"hud_playericons_fnn.png", "hud_playericons_fnn.png", "", true}, {"ui/icons/hud_playericons_fnn", "hud_playericons_fnn.png", "", true},
        {"ui/icons/hud_playericons_fnn", "ui/icons/hud_playericons_fnn.dds", "", true}, {"ui/icons/hud_playericons_fnn", "assets/ui/icons/hud_playericons_fnn.png", "", true},
        {"hud_playericons_fnn", "files/hud_playericons_fnn.dds", "AssetDirectory=files\n", true}, {"face.dds", "face.png", "", true},
        {"UI/Icons/HUD_PlayerIcons_Fnn.mtb", "HUD_PlayerIcons_Fnn.PNG", "", true}, {"hud_playericons_finn", "notes.txt", "", true},
        {"ui/icons/hud_playericons_fnn", "other.png", "", false}, {"face.png", "face.png.txt", "", false},
    };
    for (const auto& place : places) {
        loaded = load([&](const fs::path& folder) {
            write(folder / "icon/mod.ini", manifest(std::string("Name=Fnn\nSource=av_cars_finn\nIcon=") + place.icon + "\n" + place.extra));
            const std::string name = place.file;
            write(folder / "icon" / name, name.ends_with(".dds") ? pixels : png);
        });
        index = prepare(loaded, true);
        const bool ok = (loaded.figures.size() == 1) == place.image && contains(loaded.messages, place.image ? "pictures made from" : "beside mod.ini");
        CHECK(ok);
        if (!ok) { std::printf("  for: %s with %s\n", place.icon, place.file); show(loaded.messages); }
        CHECK(!place.image || index.member("ui/icons/hud_playericons_lcr_fnn.mtb"));
    }
    loaded = load([&](const fs::path& folder) { write(folder / "icon/mod.ini", manifest("Name=Fnn\nSource=av_cars_finn\nIcon=a.png\n")); write(folder / "icon/files/a.png", "GIF89a"); });
    index = prepare(loaded, true);
    CHECK(loaded.figures.empty() && contains(loaded.messages, "neither a PNG nor a DDS"));
    CHECK(index.empty());
    // A mod written for the 1.0 loader: its settings are reported, its private folder is found, its picture used.
    loaded = load([&](const fs::path& folder) {
        write(folder / "old/mod.ini", manifest("SkuId=1000900\nName=LiteralCrab_Zurg\nSource=av_zurg\nTemplate=AV_Buzz\nGateway=LCR_Zurg\nActor=lcr_zurg\nIcon=ui/icons/lcr_zurg_custom\n"
            "[Character.Gameplay]\nItem=ITEM_ZURG_BOSS_BLASTER\nItemDisplayName=Zurg Blaster\nItemProjectileRadius=0.15\nAimOffset=-0.95,2.1,-0.8\n"
            "PreloadFiles=Cho|choreographies/ts_zurgloaded/ts_zurgloaded,Audio|ToyStoryInSpace\n[Character.Audio]\nSpawn=audio/a.wav\n[Character.Voice]\nIdle=audio/b.wav\n"));
        const crabe::mods::zip::Archive icons(assets + L"/ui/icons/icons.zip");
        const auto bundle = icons.read(*icons.find("hud_playericons_finn.mtb"));
        const auto key = bundleTextures(bundle).front();
        write(folder / "old/character-assets/ui/icons/lcr_zurg_custom.mtb", bundle);
        write(folder / "old/character-assets/textures" / (key + ".tbody"), pixels);
    });
    index = prepare(loaded, true);
    CHECK(loaded.figures.size() == 1);
    for (const auto* line : {"ItemDisplayName, ItemProjectileRadius", "[Character.Audio] is not supported", "[Character.Voice] is not supported", "using its folder character-assets",
        "ITEM_ZURG_BOSS_BLASTER has no parts left", "starts with ITEM_BUZZ", "pictures made from ui/icons/lcr_zurg_custom"}) { CHECK(contains(loaded.messages, line)); if (!contains(loaded.messages, line)) std::printf("  missing: %s\n", line); }
    if (loaded.figures.empty()) show(loaded.messages);
    else {
        inspect(loaded.figures[0], index, assets);
        CHECK(loaded.figures[0].gameplay.rows[0].dependencyLua.find("choreographies/") == std::string::npos);
        // The picture is the author's, not the one the bundle's key has in the game.
        std::string bytes;
        const auto shown = bundleTextures(NativeCatalog(index, assets).read("ui/icons/hud_playericons_lcr_zurg.mtb")).front();
        CHECK(index.read(*index.member("textures/" + shown + ".tbody"), bytes) && bytes == makeHudIcon(pixels));
    }
    // Materials with a shader the game lacks never reach it.
    loaded = load([&](const fs::path& folder) {
        write(folder / "shader/mod.ini", manifest("Name=S\nSource=av_zurg\nTemplate=AV_Buzz\n"));
        const crabe::mods::zip::Archive zurg(assets + L"/characters/ts_zurg/ts_zurg.zip");
        auto bundle = zurg.read(*zurg.find("ts_zurg.mtb"));
        const auto name = bundleShaders(bundle).front();
        CHECK(name.size() == 32);
        bundle.replace(bundle.find(name), 4, "zzzz");
        write(folder / "shader/files/characters/ts_zurg/ts_zurg.mtb", bundle);
    });
    index = prepare(loaded, true);
    CHECK(loaded.figures.empty() && contains(loaded.messages, "shader this game does not have"));
    // Without CharactersInAnyPlayset a play set needs rows of its own, copied from its own list.
    loaded = load([](const fs::path& folder) { write(folder / "hero/mod.ini", manifest("Name=Hero\nSource=avg_sifmg\nTemplate=AVG_Thor\nPlayset=Avengers\n")); });
    index = prepare(loaded, false);
    CHECK(loaded.figures.size() == 1 && loaded.figures[0].gameplay.rows.size() == 2);
    if (loaded.figures.size() == 1) inspect(loaded.figures[0], index, assets);

    // A character that is not in the game: DNA, mesh, materials and textures from the mod folder.
    loaded = load([&](const fs::path& folder) {
        write(folder / "new/mod.ini", manifest("Name=New\nSource=characters/lcr_new.dnax\nTemplate=AVG_BlackWidow\nAssetDirectory=files\nIcon=face.dds\n"));
        write(folder / "new/files/characters/lcr_new.dnax", "DNA = {AgentGadgets = {Identification = {ActorTypeMask = 'LCR_New', Name = 'LCR_New'},\n"
            "  EntityInstance = {ModelName = 'characters/lcr_new/avg_sif', RootNode = ''}}}\n");
        const crabe::mods::zip::Archive sif(assets + L"/characters/avg_sif/avg_sif.zip");
        for (const auto& entry : sif.entries()) write(folder / "new/files/characters/lcr_new" / entry.name, sif.read(entry));
        NativeCatalog catalog(crabe::mods::AssetIndex{}, assets);
        write(folder / "new/face.dds", crabe::mods::zip::Archive(assets + L"/ui/icons/icons.zip").read(*crabe::mods::zip::Archive(assets + L"/ui/icons/icons.zip").find("textures/854220db1a09e6ab.tbody")));
    });
    index = prepare(loaded, true);
    CHECK(loaded.figures.size() == 1 && contains(loaded.messages, "pictures made from face.dds"));
    if (loaded.figures.empty()) show(loaded.messages);
    else {
        inspect(loaded.figures[0], index, assets);
        CHECK(index.member("characters/literalcrab/assets/" + std::to_string(loaded.figures[0].sku) + "/characters/lcr_new/avg_sif.oct"));
    }

    // Audio loading: Toy Box Games :group banks, missing/boolean LoadAudio fallbacks, shipped
    // unlisted trn_clu.fev, .dlg/.fsb PreloadFiles and custom sound/ files in AssetDirectory.
    loaded = load([](const fs::path& folder) {
        write(folder / "bear/mod.ini", manifest("Name=Bear\nSource=brv_be_shielded\nTemplate=AVG_Thor\n"
            "[Character.Gameplay]\nPreloadFiles=Audio|IN2_Witch_Brave.DLG,Audio|WITCH_STR.FSB\n"));
        write(folder / "stitch_audio/mod.ini", manifest("Name=StitchAudio\nSource=av_zurg\nTemplate=LAS_Stitch\n"
            "[Character.Gameplay]\nAudio=tb_modes:las_enemies\n"));
        write(folder / "clu/mod.ini", manifest("Name=Clu\nSource=trn_clu\n"));
        write(folder / "zurg_snd/mod.ini", manifest("Name=ZurgSnd\nSource=av_zurg\nTemplate=AV_Buzz\n"));
        write(folder / "tia_snd/mod.ini", manifest("Name=TiaSnd\nSource=pir_tia_dalma\nTemplate=PIR_Barbossa\n"));
        write(folder / "mysterio_snd/mod.ini", manifest("Name=MysterioSnd\nSource=spd_mysterionpc\nTemplate=SPD_Spiderman\n"));
        write(folder / "custom_snd/mod.ini", manifest("Name=CustomSnd\nSource=av_zurg\nTemplate=AV_Buzz\nAssetDirectory=files\n"
            "[Character.Gameplay]\nAudio=lcr_custom_voice\nPreloadFiles=Audio|lcr_custom_voice.dlg,Audio|lcr_custom_voice_str.fsb\n"));
        write(folder / "custom_snd/files/sound/lcr_custom_voice.fev", "FEV");
        write(folder / "custom_snd/files/sound/dialog/lcr_custom_voice.dlg", "DLG");
        write(folder / "custom_snd/files/sound/dialog/enu/lcr_custom_voice_str.fsb", "FSB");
        write(folder / "bad_snd/mod.ini", manifest("Name=BadSnd\nSource=av_zurg\nTemplate=AV_Buzz\nAssetDirectory=files\nIcon=missing.png\n"));
        write(folder / "bad_snd/files/sound/lcr_rolled_back.fev", "FEV");
        write(folder / "shipped_snd/mod.ini", manifest("Name=ShippedSnd\nSource=av_zurg\nAssetDirectory=files\n"));
        write(folder / "shipped_snd/files/sound/tb_modes.fev", "replacement");
    });
    index = prepare(loaded, true);
    CHECK(loaded.figures.size() == 7);
    if (loaded.figures.size() != 7) show(loaded.messages);
    else {
        const auto depOf = [&](const char* name) -> std::string {
            for (const auto& f : loaded.figures) if (f.name == name) return f.gameplay.rows[0].dependencyLua;
            return {};
        };
        for (const auto& f : loaded.figures) inspect(f, index, assets);
        CHECK(depOf("Bear").find("Audio|tb_modes.fev:brv_bears") != std::string::npos);
        CHECK(depOf("Bear").find("Audio|in2_witch_brave.dlg") != std::string::npos);
        CHECK(depOf("Bear").find("Audio|witch_str.fsb") != std::string::npos);
        CHECK(depOf("StitchAudio").find("Audio|tb_modes.fev:las_enemies") != std::string::npos);
        CHECK(depOf("Clu").find("Audio|trn_clu.fev") != std::string::npos);
        CHECK(depOf("ZurgSnd").find("Audio|ts_zurgmg.fev") != std::string::npos);
        CHECK(depOf("TiaSnd").find("Audio|pir_tiadalma.fev") != std::string::npos);
        CHECK(depOf("MysterioSnd").find("Audio|spd_mysterionpc.fev") != std::string::npos);
        CHECK(depOf("CustomSnd").find("Audio|lcr_custom_voice.fev") != std::string::npos);
        CHECK(depOf("CustomSnd").find("Audio|lcr_custom_voice.dlg") != std::string::npos);
        CHECK(depOf("CustomSnd").find("Audio|lcr_custom_voice_str.fsb") != std::string::npos);
        CHECK(index.find("sound/lcr_custom_voice.fev") && index.member("sound/lcr_custom_voice.fev"));
        CHECK(index.find("sound/dialog/lcr_custom_voice.dlg") && index.find("sound/dialog/enu/lcr_custom_voice_str.fsb"));
        CHECK(!index.find("sound/lcr_rolled_back.fev") && !index.member("sound/lcr_rolled_back.fev"));
        CHECK(!index.find("sound/tb_modes.fev") && !index.member("sound/tb_modes.fev"));
        CHECK(contains(loaded.messages, "already shipped by the game: sound/tb_modes.fev"));
    }
}

int main() {
    manifestTests();
    dataTests();
    textTests();
    gameTests();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
