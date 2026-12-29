// SPDX-License-Identifier: GPL-3.0-only
// The mod runtime driven by the reference Lua 5.1.5 C API, standing in for the game's loader.
#include "mods/lua_mods.hpp"
#include "toybox_limits.hpp"
#include "toybox_audio.hpp"
#include "city_view.hpp"
#include "toybox_menu.hpp"
#include "character_freedom_data.hpp"
#include "character_munitions.hpp"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

using namespace crabe::mods;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); ++failures; } } while (0)

static std::string logText;
static void capture(const char* format, ...) {
    char line[2048];
    va_list args;
    va_start(args, format);
    vsnprintf_s(line, _TRUNCATE, format, args);
    va_end(args);
    std::printf("  log: %s\n", line);
    logText += line;
    logText += '\n';
}

// A stand-in engine adapter: Award(player, name[, force]) -> player == 2 and force.
static int __cdecl award(lua_State* state) {
    const bool ok = lua_type(state, 1) == LUA_TNUMBER && lua_tonumber(state, 1) == 2 &&
        lua_type(state, 2) == LUA_TSTRING && lua_toboolean(state, 3);
    lua_pushboolean(state, ok);
    return 1;
}

static std::string registeredAvatars;
static int stockMunitionCalls = 0;
static int __cdecl stockMunitions(lua_State* state) {
    ++stockMunitionCalls;
    const char* source =
        "MunitionsTable={DynamicProjectile={DYNPRJ_PNF_PERRY_HAT_PHYSICS={ReturntoSender=1}},"
        "Physics={PERRY_PHYSICS={speed=30}},MuniType_SubSonic={PERRY={damage=15}}}; LeakedStockGlobal=true";
    return luaL_loadstring(state,source)==0 ? 1 : 0;
}
static int __cdecl recordAvatars(lua_State* state) {
    const char* playset = lua_tolstring(state, 1, nullptr);
    const char* name = lua_tolstring(state, 2, nullptr);
    registeredAvatars += playset ? playset : "?";
    registeredAvatars += '=';
    registeredAvatars += name ? name : "?";
    registeredAvatars += ';';
    return 0;
}
static int __cdecl knownAvatar(lua_State* state) {
    const char* name = lua_tolstring(state, 1, nullptr);
    lua_pushboolean(state, name && (std::strcmp(name, "avg_blackwidow") == 0 ||
        std::strcmp(name, "tb_donaldduck") == 0));
    return 1;
}

static int __cdecl knownVisitor(lua_State* state) {
    const char* name = lua_tolstring(state, 1, nullptr);
    lua_pushboolean(state, name && (std::strcmp(name, "tb_donaldduck") == 0 ||
        std::strcmp(name, "pnf_perry") == 0 || std::strcmp(name, "avg_thor") == 0));
    return 1;
}

static int __cdecl catalogueFixture(lua_State* state) {
    if (std::string_view(luaL_checkstring(state,1))=="drag") {
        lua_getglobal(state,"DragY"); lua_getglobal(state,"Inside"); return 2;
    }
    lua_getglobal(state,"NativeRequests");
    const bool scanned=lua_tointeger(state,-1)>0;
    lua_pop(state,1);
    if (!scanned) { lua_newtable(state); return 1; }
    const char* kind=lua_tostring(state,1);
    const char* source=kind && !std::strcmp(kind,"server") ?
        "return {{name='Server Box',slotset=302}}" : "return {{name='Local Box',slotset=301}}";
    if(luaL_loadstring(state,source) || lua_pcall(state,0,1,0)) return 0;
    return 1;
}

static void write(const fs::path& file, std::string_view text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary).write(text.data(), static_cast<std::streamsize>(text.size()));
}

// Loads like the game does, then runs the chunk; returns the pcall status.
static int run(lua_State* state, std::string_view source, const char* name, int results = 1) {
    const int top = lua_gettop(state);
    const int status = loadBuffer(state, source.data(), source.size(), name);
    if (status) return status;
    CHECK(lua_gettop(state) == top + 1);
    return lua_pcall(state, 0, results, 0);
}

static std::string resultString(lua_State* state) {
    std::size_t length{};
    const char* text = lua_tolstring(state, -1, &length);
    return text ? std::string(text, length) : "<nil>";
}

static bool evaluate(lua_State* state, const char* expression) {
    const std::string source = std::string("return ") + expression;
    if (luaL_loadbuffer(state, source.data(), source.size(), "=check") || lua_pcall(state, 0, 1, 0)) {
        std::printf("  check error: %s\n", lua_tostring(state, -1));
        lua_settop(state, 0);
        return false;
    }
    const bool result = lua_toboolean(state, -1) != 0;
    lua_settop(state, 0);
    return result;
}
static int execute(lua_State* state,const char* source) {
    const auto status=luaL_dostring(state,source);
    if(status) std::printf("  execute error: %s\n",lua_tostring(state,-1));
    return status;
}

int main() {
    const fs::path root = fs::path(LITERALCRAB_TEST_ROOT) / (L"literalcrab-luamods-" + std::to_wstring(GetCurrentProcessId()));
    write(root / "demo/mod.ini",
        "[Mod]\nName=Demo\n[Options]\nItem=extra\nCount=2\n"
        "[Override]\nscripts/replaced.lua=replaced.lua\nscripts/broken.lua=broken.lua\n"
        "[Patch]\nscripts/menu.lua=menu.lua\nscripts/menu.lua=menu_second.lua\nscripts/env.lua=env.lua\n"
        "scripts/fails.lua=fails.lua\nscripts/syntax.lua=syntax.lua\nscripts/multi.lua=noop.lua\n"
        "scripts/error.lua=noop.lua\nscripts/compiled.lua=compiled.lua\nreplaced.lua=after_replace.lua\n"
        "contains:UNNAMED_MARKER=unnamed.lua\nscripts/data.lua=data.lua\nscripts/adapter.lua=adapter.lua\n");
    write(root / "demo/adapter.lua",
        "local _, _, log = ...\n"
        "log(string.format('adapter %s %s %s %s', tostring(LiteralCrab.has('Award')), tostring(LiteralCrab.has('Missing')),\n"
        "    tostring(LiteralCrab.has('has')), tostring(LiteralCrab.Award(2, 'ITEM_X', true))))\n"
        "AdapterResult = LiteralCrab.Award(0, 'bad')");
    write(root / "demo/data.lua",
        "local _, options, log = ...\n"
        "local keys = {}\nfor key in pairs(Data) do if type(key) == 'string' and key ~= 'list' then table.insert(keys, key) end end\n"
        "table.sort(keys)\ntable.sort(Data.list)\nlocal sorted = {}\nfor _, value in ipairs(Data.list) do sorted[#sorted + 1] = tostring(value) end\n"
        "log(string.format('keys %s; sorted %s; floor %d; %s', table.concat(keys, ','), table.concat(sorted, ' '),\n"
        "    math.floor(2.7), io == nil and dofile == nil and 'no io' or 'io leaked'))\n"
        "Data.patched = true");
    write(root / "demo/unnamed.lua", "UnnamedPatched = Marker");
    write(root / "demo/replaced.lua", "Replaced = true\nreturn 'mod'");
    write(root / "demo/broken.lua", "return (");
    write(root / "demo/menu.lua",
        "local menu, options, log = ...\nfor i = 1, options.Count do table.insert(menu.items, options.Item) end\nlog('added')");
    write(root / "demo/menu_second.lua", "local menu = ...\nmenu.second = #menu.items");
    write(root / "demo/env.lua", "local _, _, _, environment = ...\nY = X + 1\nSeenX = rawget(environment, 'X')");
    write(root / "demo/fails.lua", "error('boom')");
    write(root / "demo/syntax.lua", "this is not lua");
    write(root / "demo/noop.lua", "Patched = (Patched or 0) + 1");
    write(root / "demo/compiled.lua", "local value = ...\nCompiledPatched = value");
    write(root / "demo/after_replace.lua", "AfterReplace = ...");
    std::vector<std::string> messages;
    auto index = Index::load(root, messages);
    for (const auto& message : messages) std::printf("  %s\n", message.c_str());
    CHECK(index.mods.size() == 1);

    LuaApi api{};
    api.loadBuffer = &luaL_loadbuffer;
    api.getTop = &lua_gettop;
    api.setTop = &lua_settop;
    api.pushValue = &lua_pushvalue;
    api.insert = &lua_insert;
    api.pushClosure = &lua_pushcclosure;
    api.pcall = &lua_pcall;
    api.toLString = &lua_tolstring;
    api.toNumber = &lua_tonumber;
    api.toBoolean = &lua_toboolean;
    api.pushBoolean = &lua_pushboolean;
    api.type = &lua_type;
    // Invalid adapter names are never exposed.
    api.adapters = {{"Award", &award}, {"has", &award}, {"1bad", &award}, {"bad name", &award}};

    lua_State* state = luaL_newstate();
    luaL_openlibs(state);
    // Every C function of the reference libraries, as an engine profile would list them;
    // configure() keeps only its allowlist.
    for (const char* library : {"_G", "table", "string", "math"}) {
        lua_getglobal(state, library);
        const std::string prefix = std::strcmp(library, "_G") ? std::string(library) + "." : "";
        for (lua_pushnil(state); lua_next(state, -2); lua_pop(state, 1))
            if (lua_type(state, -2) == LUA_TSTRING && lua_iscfunction(state, -1))
                api.library.push_back({prefix + lua_tostring(state, -2), lua_tocfunction(state, -1)});
        lua_pop(state, 1);
    }
    CHECK(api.library.size() > 60);
    {
        LuaApi incomplete = api;
        incomplete.library.clear();
        CHECK(!configure(incomplete, Index{}, &capture, false));
    }
    CHECK(configure(api, std::move(index), &capture, false));

    // Untargeted chunks pass through.
    CHECK(run(state, "return 'game'", "@scripts/other.lua") == 0 && resultString(state) == "game");
    lua_settop(state, 0);

    // Override replaces the source; patches on the same chunk still compose afterwards.
    CHECK(run(state, "return 'game'", "@Scripts\\Replaced.lua") == 0 && resultString(state) == "mod");
    lua_settop(state, 0);
    CHECK(evaluate(state, "Replaced == true and AfterReplace == 'mod'"));

    // A broken override falls back to the game chunk.
    CHECK(run(state, "return 'game'", "@scripts/broken.lua") == 0 && resultString(state) == "game");
    lua_settop(state, 0);
    CHECK(logText.find("mods/demo/broken.lua failed to compile; the game chunk is used instead") != std::string::npos);

    // Patches see the first result, typed options and the log; they compose in manifest order.
    CHECK(run(state, "Menu = {items = {'a'}}\nreturn Menu", "@scripts/menu.lua") == 0);
    lua_settop(state, 0);
    CHECK(evaluate(state, "#Menu.items == 3 and Menu.items[3] == 'extra' and Menu.second == 3"));
    CHECK(logText.find("Mod demo/menu.lua: added") != std::string::npos);

    // The environment the game assigns to the chunk is shared with the patch.
    {
        const std::string source = "X = 1";
        CHECK(loadBuffer(state, source.data(), source.size(), "@scripts/env.lua") == 0);
        lua_newtable(state);
        lua_setfenv(state, -2);
        lua_getfenv(state, -1);
        lua_insert(state, -2);
        CHECK(lua_pcall(state, 0, 0, 0) == 0);
        lua_getfield(state, -1, "Y");
        CHECK(lua_tonumber(state, -1) == 2);
        // The fourth argument is that environment itself, for walking the chunk's globals.
        lua_getfield(state, -2, "SeenX");
        CHECK(lua_tonumber(state, -1) == 1);
        lua_settop(state, 0);
        CHECK(evaluate(state, "X == nil and Y == nil"));
    }

    // A failing patch is reported and never alters the chunk's results.
    CHECK(run(state, "return 'kept'", "@scripts/fails.lua") == 0 && resultString(state) == "kept");
    lua_settop(state, 0);
    CHECK(logText.find("Mod demo/fails.lua: FAILED:") != std::string::npos && logText.find("boom") != std::string::npos);

    // A patch that does not compile leaves the game chunk exactly as compiled.
    CHECK(run(state, "return 'intact'", "@scripts/syntax.lua") == 0 && resultString(state) == "intact");
    lua_settop(state, 0);
    CHECK(logText.find("Mod mods/demo/syntax.lua failed to compile") != std::string::npos);

    // Multiple results including nils are preserved; arguments still reach the chunk.
    {
        const std::string source = "local a, b = ...\nreturn a, nil, b, nil";
        CHECK(loadBuffer(state, source.data(), source.size(), "@scripts/multi.lua") == 0);
        lua_pushinteger(state, 7);
        lua_pushinteger(state, 9);
        CHECK(lua_pcall(state, 2, LUA_MULTRET, 0) == 0);
        CHECK(lua_gettop(state) == 4 && lua_tointeger(state, 1) == 7 && lua_isnil(state, 2) &&
            lua_tointeger(state, 3) == 9 && lua_isnil(state, 4));
        lua_settop(state, 0);
    }

    // The chunk's own errors propagate unchanged and the patch does not run.
    CHECK(run(state, "error('original', 0)", "@scripts/error.lua") != 0 && resultString(state) == "original");
    lua_settop(state, 0);
    CHECK(evaluate(state, "Patched == 1"));

    // Precompiled chunks are matched by the source name inside the bytecode.
    {
        const std::string source = "return string.dump(loadstring('return 42', '@Scripts/Compiled.lua'))";
        CHECK(luaL_loadbuffer(state, source.data(), source.size(), "=dump") == 0 && lua_pcall(state, 0, 1, 0) == 0);
        std::size_t length{};
        const char* bytes = lua_tolstring(state, -1, &length);
        const std::string bytecode(bytes, length);
        lua_settop(state, 0);
        CHECK(run(state, bytecode, "=packed chunk") == 0 && lua_tointeger(state, -1) == 42);
        lua_settop(state, 0);
        CHECK(evaluate(state, "CompiledPatched == 42"));
    }

    // Unnamed chunks are matched by content; named chunks with the same text are not.
    CHECK(run(state, "Marker = 'UNNAMED_MARKER'", "") == 0);
    lua_settop(state, 0);
    CHECK(evaluate(state, "UnnamedPatched == 'UNNAMED_MARKER'"));
    CHECK(run(state, "UnnamedPatched = nil Marker = 'UNNAMED_MARKER'", "@scripts/named.lua") == 0);
    lua_settop(state, 0);
    CHECK(evaluate(state, "UnnamedPatched == nil"));

    // The game loads data tables into states without any library; patches still get lib.
    {
        lua_State* bare = luaL_newstate();
        // Adapters are reachable from every patch, even in a state without any library, and
        // nothing is added to the game's globals.
        CHECK(run(bare, "AdapterResult = nil", "@scripts/adapter.lua") == 0);
        lua_settop(bare, 0);
        CHECK(logText.find("adapter.lua: adapter true false false true") != std::string::npos);
        lua_getglobal(bare, "AdapterResult");
        CHECK(lua_isboolean(bare, -1) && !lua_toboolean(bare, -1));
        lua_settop(bare, 0);
        lua_getglobal(bare, "LiteralCrab");
        CHECK(lua_isnil(bare, -1));
        lua_settop(bare, 0);
        CHECK(run(bare, "Data = {b = 2, a = 1, list = {3, 1, 2}}", "@scripts/data.lua") == 0);
        lua_settop(bare, 0);
        CHECK(logText.find("data.lua: keys a,b; sorted 1 2 3; floor 2; no io") != std::string::npos);
        lua_getglobal(bare, "Data");
        lua_getfield(bare, -1, "patched");
        CHECK(lua_toboolean(bare, -1));
        lua_settop(bare, 0);
        // Globals the patch did not define stay absent from the game's state.
        lua_getglobal(bare, "pairs");
        CHECK(lua_isnil(bare, -1));
        lua_settop(bare, 0);
        lua_close(bare);
    }

    CHECK(lua_gettop(state) == 0);
    lua_close(state);
    // Exercise the option through the real mod wrapper in a data-only Lua state.
    const std::string limitsSource =
        "ToyBoxLimits={SystemRam=101,GPUSkinHeap=11,GPURam=51,AnimationHeaders=13,"
        "GraphicsPrims=9,Performance=31,Network=7,Other=123}\nreturn 'kept',nil,42";
    {
        const auto examples = fs::path(LITERALCRAB_TEST_ROOT) / "meter-example";
        fs::create_directories(examples / "example");
        fs::copy(fs::path(LITERALCRAB_SOURCE) / "examples/mods/example", examples / "example",
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        write(examples / "example/user.ini", "[Mod]\nEnabled=1\n");
        CHECK(configure(api, Index::load(examples, messages), &capture, false));
        for (const char* name : {"@GameDB/Core/ToyBoxStats_Limits.lua", ""}) {
            const auto start = logText.size();
            lua_State* bare = luaL_newstate();
            CHECK(run(bare, limitsSource, name, 3) == 0);
            CHECK(logText.find("Toy Box meter SystemRam=101", start) != std::string::npos);
            lua_getglobal(bare, "ToyBoxLimits");
            lua_getfield(bare, -1, "SystemRam");
            CHECK(lua_tonumber(bare, -1) == 101);
            lua_close(bare);
        }
    }
    const auto runLimits = [&](std::string_view source, const char* name, double scale,
                               std::string_view beforePatch = {}) {
        Index limitsIndex;
        if (!beforePatch.empty()) limitsIndex.addBuiltinPatch({"toyboxstats_limits.lua"},
            "BeforeLimits", std::string(beforePatch), "{}");
        crabe::di2::addToyBoxLimits(limitsIndex, scale);
        CHECK(configure(api, std::move(limitsIndex), &capture, false));
        lua_State* bare = luaL_newstate();
        CHECK(run(bare, source, name, 3) == 0);
        CHECK(lua_gettop(bare) == 3);
        if (source == limitsSource) {
            CHECK(std::strcmp(lua_tostring(bare, 1), "kept") == 0);
            CHECK(lua_isnil(bare, 2) && lua_tonumber(bare, 3) == 42);
        }
        lua_settop(bare, 0);
        return bare;
    };
    for (const double scale : {1.0, 1.5, 2.0, 4.0}) {
        Index disabled;
        crabe::di2::addToyBoxLimits(disabled, 1);
        CHECK(disabled.empty() && disabled.mods.empty());
        lua_State* bare = runLimits(limitsSource, "@GameDB/Core/ToyBoxStats_Limits.lua", scale);
        lua_getglobal(bare, "ToyBoxLimits");
        const char* keys[] = {"SystemRam","GPUSkinHeap","GPURam","AnimationHeaders",
                             "GraphicsPrims","Performance","Network","Other"};
        const double expected[] = {101,11,51,13,9,31,7,123};
        for (unsigned i = 0; i < 8; ++i) {
            lua_getfield(bare, -1, keys[i]);
            CHECK(lua_tonumber(bare, -1) == (i < 7 ? std::floor(expected[i]*scale) : expected[i]));
            lua_pop(bare, 1);
        }
        lua_settop(bare, 0);
        lua_getglobal(bare, "pairs"); CHECK(lua_isnil(bare, -1));
        lua_close(bare);
    }
    for (const double scale : {0.0, -1.0, 0.5, 4.01, HUGE_VAL, static_cast<double>(NAN)}) {
        Index invalid;
        crabe::di2::addToyBoxLimits(invalid, scale);
        CHECK(invalid.empty() && invalid.mods.empty());
    }
    {
        lua_State* bare = runLimits(limitsSource, "", 2);
        lua_getglobal(bare, "ToyBoxLimits"); lua_getfield(bare, -1, "SystemRam");
        CHECK(lua_tonumber(bare, -1) == 202);
        lua_close(bare);
        bare = runLimits(limitsSource, "@unrelated.lua", 2);
        lua_getglobal(bare, "ToyBoxLimits"); lua_getfield(bare, -1, "SystemRam");
        CHECK(lua_tonumber(bare, -1) == 101);
        lua_close(bare);
    }
    // Invalid last field must not partially alter earlier fields.
    for (const char* badValue : {"nil", "'bad'", "-1", "0", "1.5", "0/0", "1/0", "2147483647"}) {
        const std::string altered = "ToyBoxLimits.Network=" + std::string(badValue);
        const std::string source = limitsSource.substr(0, limitsSource.find("return")) + altered;
        lua_State* bare = runLimits(source, "@toyboxstats_limits.lua", 2);
        lua_getglobal(bare, "ToyBoxLimits"); lua_getfield(bare, -1, "SystemRam");
        CHECK(lua_tonumber(bare, -1) == 101);
        lua_close(bare);
    }
    {
        lua_State* bare = runLimits(limitsSource, "@toyboxstats_limits.lua", 2,
            "ToyBoxLimits.SystemRam=303");
        lua_getglobal(bare, "ToyBoxLimits"); lua_getfield(bare, -1, "SystemRam");
        CHECK(lua_tonumber(bare, -1) == 606);
        lua_close(bare);
        bare = runLimits("return 'kept'", "@toyboxstats_limits.lua", 2);
        CHECK(logText.find("ToyBoxLimits table missing") != std::string::npos);
        lua_close(bare);
    }
    // [Display] ShowWholeCity: single-screen region culling off in both New York masters.
    {
        Index off;
        crabe::di2::addCityView(off, true, false);
        crabe::di2::addCityView(off, false, true);
        CHECK(off.empty() && off.mods.empty());
        const auto runCity = [&](std::string_view source, const char* name) {
            Index city;
            crabe::di2::addCityView(city, true, true);
            CHECK(!city.empty());
            CHECK(configure(api, std::move(city), &capture, false));
            lua_State* bare = luaL_newstate();
            CHECK(run(bare, source, name, 0) == 0);
            return bare;
        };
        lua_State* zones = runCity("ZoneList={Records={Zones={"
            "AVG_NYCity={VisCullingParms={EnableOnPC=true,EnableOnPCP2=true,EnableOnPS4=false},Keep=1},"
            "SPD_Master={DefaultAvatar='spd_spiderman'},"
            "SPD_NewYork={MasterZone='SPD_Master'},"
            "GOG_Knowhere={VisCullingParms={EnableOnPC=true}}}}}", "@gamedb/core/zonelist.lua");
        CHECK(evaluate(zones, R"lua((function()
            local z=ZoneList.Records.Zones
            return z.AVG_NYCity.VisCullingParms.EnableOnPC==false
                and z.AVG_NYCity.VisCullingParms.EnableOnPCP2==true
                and z.AVG_NYCity.VisCullingParms.EnableOnPS4==false and z.AVG_NYCity.Keep==1
                and z.SPD_Master.VisCullingParms.EnableOnPC==false
                and z.SPD_Master.VisCullingParms.EnableOnPCP2==nil
                and z.SPD_NewYork.VisCullingParms==nil
                and z.GOG_Knowhere.VisCullingParms.EnableOnPC==true
        end)())lua"));
        CHECK(logText.find("whole city drawn on single screen in AVG_NYCity, SPD_Master") != std::string::npos);
        lua_close(zones);
        zones = runCity("ZoneList={Records={Zones={AVG_NYCity={VisCullingParms=7}}}}", "@gamedb/core/zonelist.lua");
        CHECK(evaluate(zones, "ZoneList.Records.Zones.AVG_NYCity.VisCullingParms==7"));
        CHECK(logText.find("AVG_NYCity VisCullingParms is not a table") != std::string::npos);
        lua_close(zones);
        zones = runCity("ZoneList={Records={Zones={AVG_NYCity={VisCullingParms={EnableOnPC=true}}}}}", "@unrelated.lua");
        CHECK(evaluate(zones, "ZoneList.Records.Zones.AVG_NYCity.VisCullingParms.EnableOnPC==true"));
        lua_close(zones);
        std::ifstream fixture(fs::path(LITERALCRAB_TEST_ROOT) / "installed/zonelist-stock.lua", std::ios::binary);
        if (fixture) {
            const std::string chunk(std::istreambuf_iterator<char>(fixture), {});
            lua_State* stock = luaL_newstate();
            CHECK(luaL_loadbuffer(stock, chunk.data(), chunk.size(), "stock zonelist") == 0);
            CHECK(lua_pcall(stock, 0, 0, 0) == 0);
            CHECK(evaluate(stock, R"lua((function()
                local z=ZoneList.Records.Zones
                return z.AVG_NYCity.VisCullingParms.EnableOnPC==true
                    and z.AVG_NYCity.VisCullingParms.EnableOnPS4==false
                    and z.SPD_Master.VisCullingParms==nil and z.SPD_NewYork.MasterZone=='SPD_Master'
            end)())lua"));
            lua_close(stock);
            lua_State* patched = runCity(chunk, "@gamedb/core/zonelist.lua");
            CHECK(evaluate(patched, R"lua((function()
                local z=ZoneList.Records.Zones
                return z.AVG_NYCity.VisCullingParms.EnableOnPC==false
                    and z.AVG_NYCity.VisCullingParms.EnableOnPCP2==true
                    and z.SPD_Master.VisCullingParms.EnableOnPC==false
            end)())lua"));
            lua_close(patched);
        }
    }
    // Optional installed data stays in ignored build fixtures, never in the distribution.
    {
        std::ifstream fixture(fs::path(LITERALCRAB_TEST_ROOT) / "installed/toyboxstats_limits.lua", std::ios::binary);
        if (fixture) {
            const std::string source(std::istreambuf_iterator<char>(fixture), {});
            lua_State* original = runLimits(source, "@toyboxstats_limits.lua", 1);
            lua_State* patched = runLimits(source, "@toyboxstats_limits.lua", 2);
            lua_getglobal(original, "ToyBoxLimits"); lua_getglobal(patched, "ToyBoxLimits");
            for (const char* key : {"SystemRam","GPUSkinHeap","GPURam","AnimationHeaders",
                                   "GraphicsPrims","Performance","Network"}) {
                lua_getfield(original, -1, key); lua_getfield(patched, -1, key);
                CHECK(lua_tonumber(original, -1) > 0);
                CHECK(lua_tonumber(patched, -1) == 2*lua_tonumber(original, -1));
                lua_pop(original, 1); lua_pop(patched, 1);
            }
            lua_close(original); lua_close(patched);
            std::puts("PASS: all seven thresholds in the installed PC limit table doubled");
        } else std::puts("SKIP: optional installed PC Toy Box table fixture absent");
    }
    if (failures) return 1;
    {
        Index menuIndex;
        for (unsigned i=0;i<2;++i) menuIndex.addBuiltinPatch({"presentation/toyboxselectmenu.lua"},
            "toybox_share",std::string(crabe::di2::toyBoxShareMenuPatch),"{}");
        CHECK(configure(api,menuIndex,&capture,false));
        lua_State* noShare=luaL_newstate(); luaL_openlibs(noShare);
        CHECK(run(noShare,"return {GetItems=function() return 'Native' end}","@Presentation/ToyboxSelectMenu.lua")==0);
        lua_setglobal(noShare,"Menu");
        CHECK(evaluate(noShare,"Menu:GetItems()=='Native'"));
        lua_close(noShare);
        auto menuApi=api;
        menuApi.adapters.push_back({"ToyBoxes",&catalogueFixture});
        CHECK(configure(menuApi,std::move(menuIndex),&capture,false));
        lua_State* menuState=luaL_newstate(); luaL_openlibs(menuState);
        CHECK(run(menuState,"return {items='NativeItem',GetItems=function(self,arg) self.arg=arg return self.items end}",
            "@Presentation/ToyboxSelectMenu.lua")==0);
        lua_setglobal(menuState,"Menu");
        CHECK(evaluate(menuState,"Menu:GetItems(123)=='NativeItem,Scn_UGC_Title' and Menu.arg==123"));
        CHECK(evaluate(menuState,"Menu:GetItems()=='NativeItem,Scn_UGC_Title'"));
        CHECK(luaL_dostring(menuState,"Menu.items='Scn_UGC_Title'")==0);
        CHECK(evaluate(menuState,"Menu:GetItems()=='Scn_UGC_Title'"));
        CHECK(luaL_dostring(menuState,"Menu.items=''")==0);
        CHECK(evaluate(menuState,"Menu:GetItems()=='Scn_UGC_Title'"));
        CHECK(luaL_dostring(menuState,"Menu.items=false")==0);
        CHECK(evaluate(menuState,"Menu:GetItems()==false"));
        CHECK(run(menuState,"return 'unchanged'","@Presentation/ToyboxSelectMenu.lua")==0);
        CHECK(resultString(menuState)=="unchanged");
        lua_close(menuState);
    }
    if (failures) return 1;
    {
        const auto fixtureRoot=fs::path(LITERALCRAB_TEST_ROOT)/"installed";
        if(fs::exists(fixtureRoot/"playsetselectmenu-le.lua")) {
            Index menus;
            using namespace crabe::di2;
            for(unsigned repeat=0;repeat<2;++repeat) {
                menus.addBuiltinPatch({"presentation/playsetselectmenu.lua"},"playset",std::string(toyBoxSharePlaysetPatch),"{}");
                menus.addBuiltinPatch({"presentation/ugctarget.lua"},"categories",std::string(toyBoxShareCategoriesPatch),"{}");
                menus.addBuiltinPatch({"presentation/gameload.lua"},"catalogue",std::string(toyBoxShareCataloguePatch),"{}");
            }
            api.adapters.push_back({"ToyBoxes",&catalogueFixture});
            CHECK(configure(api,std::move(menus),&capture,false));
            lua_State* stockState=luaL_newstate();luaL_openlibs(stockState);
            CHECK(execute(stockState,R"lua(
                platform='TARGET_WIN32'; build='TOYBOX_TOGO'
                KeyMap={GN_LST_NORTH='north',GN_LST_WEST='west',GN_LST_CANCEL='cancel'}
                local function noop() end
                local base={ScreenDefinition={}}
                base.AddListButton=function(self,id) self.listData[#self.listData+1]={id=id} end
                base.AddScreen=function(self,data) self.opened=data return 77 end
                base.RequestExit=noop; base.onEnter=noop; base.SetFocus=noop; base.Rebuild=noop
                base.CallFlashFunction=noop; base.CallScreenFunction=noop
                base.UpdateDetailsPanelData=noop; base.RequestScreenShot=noop
                base.onKeyDown=noop; base.LoadInProgress=function() return false end
                base.HandleLoadLevelResult=function(self,result,world) self.result=result self.world=world end
                local factory={CreateClass=function(name,parent)
                    local class={superClass=function() return parent end}
                    return setmetatable(class,{__index=parent})
                end}
                package.preload.ClassFactory=function() return factory end
                package.preload.MenuBase=function() return base end
                package.preload.Screen=function() return base end
                package.preload.KeyMap=function() return KeyMap end
                package.preload.AvaHelpers=function() return {
                    splitToTable=function(text) local out={} for word in string.gmatch(text,'[^,]+') do out[#out+1]=word end return out end,
                    tableToString=function(list) return table.concat(list,',') end
                } end
                package.preload.InfinityHelpers=function() return {} end
                package.preload.FSM_Standard=function() return {} end
                SaveLoad_CanSave=function() return true end
                UI_CanContinuePlayset=function() return false end
                UI_IsTOGOOfflineGame=function() return true end
                UI_IsPlalaGame=function() return false end
                UGC_CloudSaveByDefault=function() return false end
                SaveLoad_SetPlaysetFilter=function(playset,set) Filter={playset,set} end
                SaveLoad_GetPlaysetFilter=function() return 'ToyBox' end
                UI_GetListPlayerIndx=function() return 0,'' end
                SaveLoad_IsSaving=function() return false end
                UnloadScreenShot=function() end
                SaveLoad_Load=function(...) LoadArgs={...} return 1,'RumpusRoom_Blank' end
                newInstance=function(class,kind)
                    return setmetatable({InstanceData={playerNum=0,dataProvider=kind and {literalCrabToyBoxes=kind}},listData={},selectedId='1',startId=1}, {__index=class})
                end
                -- Native AddScreen whitelists fields; arbitrary top-level flags are discarded.
                fromRequest=function(class,args)
                    return setmetatable({InstanceData={playerNum=args.playerNum or 0,dataProvider=args.dataProvider},
                        hasExternalDataProvider=args.dataProvider~=nil,listData={},selectedId='1',startId=1}, {__index=class})
                end
            )lua")==0);
            const auto loadFixture=[&](const char* name) {
                std::ifstream in(fixtureRoot/(std::string(name)+"-le.lua"),std::ios::binary);
                CHECK(static_cast<bool>(in));
                const std::string code(std::istreambuf_iterator<char>(in),{});
                const auto status=run(stockState,code,"",1);
                if(status) std::printf("STOCK %s: %s\n",name,lua_tostring(stockState,-1));
                CHECK(status==0);
                lua_pop(stockState,1);
            };
            loadFixture("levelselectmenu");
            CHECK(execute(stockState,"Root=newInstance(LevelSelectMenu); Root.worldFilter='root'; Root.worldCatagoryList='ToyBox,START_Settings'")==0);
            CHECK(evaluate(stockState,"Root:GetItems()=='ToyBox,START_Settings' and Root.literalCrabToyBoxShare==nil"));
            CHECK(execute(stockState,"Root.worldFilter='Avengers'")==0);
            CHECK(evaluate(stockState,"not string.find(Root:GetItems(),'Scn_UGC_Title',1,true)"));
            CHECK(execute(stockState,"package.preload.LevelSelectMenu=function() return LevelSelectMenu end")==0);
            loadFixture("toyboxgameswin32");
            CHECK(execute(stockState,"Games=newInstance(ToyBoxGamesWin32); Games.worldFilter='root'; Games:PopulateWorldCatagoryList()")==0);
            CHECK(evaluate(stockState,"Games:GetItems()=='Kyln,Brave,Asgard,Stitch' and Games.literalCrabToyBoxShare==nil"));
            loadFixture("playsetselectmenu");
            CHECK(execute(stockState,"Playset=newInstance(PlaysetSelectMenu); Playset.worldFilter='ToyBox'; Playset:BuildList(); Count=0; for i,v in ipairs(Playset.listData) do if v.id=='Scn_UGC_Title' then Count=Count+1; Playset:SelectItem(tostring(i)) end end")==0);
            CHECK(evaluate(stockState,"Count==1 and Playset.listData[1].id=='Scn_Save_New' and Playset.opened.dataProvider.literalCrabToyBoxes==true"));
            loadFixture("ugctarget");
            CHECK(execute(stockState,"Categories=fromRequest(UGCTarget,Playset.opened); Categories:Initialize(); Categories:CheckOnline(); Categories:SelectItem('2')")==0);
            CHECK(evaluate(stockState,"#Categories.listData==2 and Categories.hasDID and not Categories.hasExternalDataProvider and Categories.InstanceData.literalCrabToyBoxes==nil and Categories.opened.screenName=='GameLoad' and Categories.opened.dataProvider.literalCrabToyBoxes=='server'"));
            CHECK(execute(stockState,"Categories:SelectItem('1')")==0);
            CHECK(evaluate(stockState,"Categories.opened.dataProvider.literalCrabToyBoxes=='local'"));
            CHECK(execute(stockState,"Ordinary=newInstance(UGCTarget); Ordinary:Initialize()")==0);
            CHECK(evaluate(stockState,"#Ordinary.listData==3"));
            loadFixture("gamesaveloadugcbase");
            CHECK(execute(stockState,"package.preload.GameSaveLoadUGCBase=function() return GameSaveLoadUGCBase end")==0);
            loadFixture("gamesaveloadbase");
            CHECK(execute(stockState,R"lua(
                package.preload.GameSaveLoadBase=function() return GameSaveLoadBase end
                -- UI lifecycle is simulated; actual native list/entry/load functions are retained.
                GameSaveLoadBase.onEnter=function(self) self.allowUpdate=true; self.UGCBase_Loading=false end
                GameSaveLoadBase.MovieLoaded=function(self) self.ready=true end
                UI_IsPlalaGame=function() return false end
                function checkScroll(menu)
                    local old=menu.listData
                    menu.ScheduleTimer=function(self,kind,delay,method)
                        assert(kind=='REPEAT' and self[method]); return 7
                    end
                    menu:MovieLoaded()
                    assert(menu.literalCrabTimer==7)
                    menu.listData={}
                    for i=1,52 do menu.listData[i]={indx=i+500} end
                    menu.Rebuild=function(self) self.selectedId=self.startId end
                    menu.selectedId=1
                    DragY,Inside=100,true; menu:LiteralCrabDrag()
                    DragY,Inside=500,false; menu:LiteralCrabDrag(); assert(menu.selectedId==22)
                    DragY=1100; menu:LiteralCrabDrag(); assert(menu.selectedId==43 and menu.shotIndex==543)
                    DragY=nil; menu:LiteralCrabDrag()
                    DragY=0; menu:LiteralCrabDrag(); assert(menu.selectedId==43)
                    DragY=nil; menu:LiteralCrabDrag()
                    DragY,Inside=900,true; menu:LiteralCrabDrag()
                    DragY=-5; menu:LiteralCrabDrag(); assert(menu.selectedId==1)
                    DragY=nil; menu:LiteralCrabDrag()
                    assert(menu.listData[43].indx==543)
                    menu.listData=old
                    if #old>0 then menu:RequestScreenShot(1) end
                end
                GameSaveLoadBase.UpdateDetailsPanelData=function() end
                GameSaveLoadBase.RequestScreenShot=function(self)
                    self.shotIndex=self.listData[tonumber(self.selectedId)].indx
                end
                SaveLoad_GetSavedGamesList=function(menu,player,refresh)
                    NativeRequests=(NativeRequests or 0)+1
                    Active:ClearList({count=3,maxCount=3})
                    local rows={{slotset=1,indx=0,name='Own Save'},
                        {slotset=301,indx=3,name='Local Box'}, {slotset=302,indx=8,name='Server Box'}}
                    for _,row in ipairs(rows) do
                        row.playset='ToyBox'; row.slotlevel=0; row.timePlayed=0
                        row.isLocal=true; row.isGlobal=false; row.isInSync=true; row.performanceStatus=1
                        row.creator=''; row.platformCreator=''; row.date=''; row.time=''; row.desc=''
                        Active:UpdateListIndex(row)
                    end
                    Active:UpdateUIList({count=3,maxCount=3})
                    return 1,''
                end
            )lua")==0);
            loadFixture("gameload");
            // Replace only lifecycle effects from the stock class before instantiation.
            CHECK(execute(stockState,R"lua(
                LogUIScreenView=function() end; LogUIScreenViewStepTime=function() end
                UGC_SetTarget=function() end
                Active=fromRequest(GameLoad,Categories.opened); Active.menuName='GameLoad'; Active.playsetFilter='ToyBox'
                Active:onEnter(); Active:RequestList(); checkScroll(Active); Active:LoadLevel()
            )lua")==0);
            CHECK(evaluate(stockState,"#Active.listData==1 and Active.listData[1].name=='Local Box' and Active.listData[1].indx==3 and Active.shotIndex==3 and LoadArgs[3]==301 and LoadArgs[4]==0 and LoadArgs[5]==3 and NativeRequests==1"));
            CHECK(execute(stockState,"Categories:SelectItem('2'); Active=fromRequest(GameLoad,Categories.opened); Active.menuName='GameLoad'; Active.playsetFilter='ToyBox'; Active:onEnter(); Active:RequestList(); checkScroll(Active); Active:LoadLevel()")==0);
            CHECK(execute(stockState,"checkScroll(newInstance(GameLoad))")==0);
            CHECK(evaluate(stockState,"#Active.listData==1 and Active.listData[1].name=='Server Box' and Active.listData[1].indx==8 and Active.shotIndex==8 and LoadArgs[3]==302 and LoadArgs[5]==8"));
            CHECK(logText.find("LISTED: 1 local Toy Boxes")!=std::string::npos);
            CHECK(logText.find("LISTED: 1 server Toy Boxes")!=std::string::npos);
            lua_close(stockState);
            std::puts("PASS: installed DI2 menu bytecode, offline routing, dense lists and native loader/screenshot indices");
        } else std::puts("SKIP: optional installed DI2 executable menu fixtures absent");
    }
    if(failures) return 1;
    {
        const auto runPatched = [&](LuaApi freedom, std::string_view source, const char* name) {
            Index patches;
            crabe::di2::addCharacterFreedomPatches(patches);
            CHECK(!patches.empty());
            CHECK(configure(freedom, std::move(patches), &capture, false));
            lua_State* bare = luaL_newstate();
            CHECK(run(bare, source, name, 1) == 0);
            lua_settop(bare, 0);
            return bare;
        };
        LuaApi freedom = api;
        freedom.adapters = {{"RegisterPlaysetAvatars", &recordAvatars}, {"IsRegisteredAvatar", &knownAvatar}};
        {
            LuaApi mountApi = api;
            mountApi.adapters = {{"IsRegisteredAvatar", &knownVisitor}};
            const auto mounts = [&](std::string_view source, const char* name) {
                Index patches; crabe::di2::addCharacterFreedomPatches(patches);
                CHECK(configure(mountApi, std::move(patches), &capture, false));
                lua_State* state = luaL_newstate(); luaL_openlibs(state);
                CHECK(run(state, source, name, 0) == 0);
                return state;
            };
            const char* summon = "type(DNA.AgentGadgets.SummonMount)=='table' and "
                "DNA.AgentGadgets.SummonMount.Mounts[1].CreationKey=='IN_MRINC_CAR' and "
                "DNA.AgentGadgets.SummonMount.Mounts[2].Lock=='RC_INC_MrInc_SportsCar' and "
                "DNA.AgentGadgets.SummonMount.TypedMounts.IN_HelicopterHitchingPost[1].CreationKey=='INC_Helicopter_Bomb'";
            const char* visitor = "DNA={AgentGadgets={Avatar={},Rider={},AvatarInteractionHud={},"
                "Identification={Name='TB_DonaldDuck'}}}";
            lua_State* state = mounts(visitor, "@characters/tb_donaldduck.dnax");
            CHECK(evaluate(state, summon)); lua_close(state);
            state = mounts(visitor, ""); // unnamed chunk selected by content
            CHECK(evaluate(state, summon)); lua_close(state);
            state = mounts("DNA={AgentGadgets={Avatar={},Rider={},AvatarInteractionHud={},"
                "Identification={Name='TB_DonaldDuck'},SummonMount={Mounts={{CreationKey='Custom'}}}}}", "");
            CHECK(evaluate(state, "#DNA.AgentGadgets.SummonMount.Mounts==1 and DNA.AgentGadgets.SummonMount.Mounts[1].CreationKey=='Custom' "
                "and DNA.AgentGadgets.SummonMount.TypedMounts==nil")); lua_close(state);
            state = mounts("DNA={AgentGadgets={Avatar={},AvatarInteractionHud={},Identification={Name='TB_DonaldDuck'}}}", "");
            CHECK(evaluate(state, "DNA.AgentGadgets.SummonMount==nil")); lua_close(state); // no Rider gadget
            state = mounts("DNA={AgentGadgets={Avatar={},Rider={},AvatarInteractionHud={},Identification={Name='Blockhead'}}}", "");
            CHECK(evaluate(state, "DNA.AgentGadgets.SummonMount==nil")); lua_close(state); // unregistered actor
            state = mounts("DNA='broken' -- AvatarInteractionHud", "");
            CHECK(evaluate(state, "DNA=='broken'")); lua_close(state);
            int checked = 0;
            for (const char* file : {"tb_donaldduck.dnax", "pnf_perry_infinite.dnax", "avg_thor.dnax"}) {
                const auto fixture = fs::path(LITERALCRAB_TEST_ROOT)/"installed"/file;
                if (!fs::exists(fixture)) continue;
                std::ifstream input(fixture, std::ios::binary);
                const std::string chunk(std::istreambuf_iterator<char>(input), {});
                lua_State* stock = luaL_newstate(); luaL_openlibs(stock);
                CHECK(luaL_loadbuffer(stock, chunk.data(), chunk.size(), "=original-dna") == 0);
                CHECK(lua_pcall(stock, 0, 0, 0) == 0);
                CHECK(execute(stock, "Original=DNA; OriginalSummon=DNA.AgentGadgets.SummonMount") == 0);
                Index patches; crabe::di2::addCharacterFreedomPatches(patches);
                CHECK(configure(mountApi, std::move(patches), &capture, false));
                CHECK(run(stock, chunk, (std::string("@characters/") + file).c_str(), 0) == 0);
                CHECK(evaluate(stock, summon));
                if (!std::strcmp(file, "avg_thor.dnax")) // native Marvel definition is the template, untouched
                    CHECK(evaluate(stock, "OriginalSummon~=nil and DNA.AgentGadgets.Avatar~=nil"));
                else
                    CHECK(evaluate(stock, "OriginalSummon==nil and DNA.AgentGadgets.Rider~=nil and "
                        "DNA.AgentGadgets.Avatar.iconName==Original.AgentGadgets.Avatar.iconName"));
                lua_close(stock); ++checked;
            }
            std::printf("%s: visitor vehicle-pad SummonMount (%d installed DNA fixtures)\n",
                checked ? "PASS" : "PASS (synthetic only)", checked);
        }
        {
            LuaApi munitionApi=freedom;
            munitionApi.adapters.push_back({"CharacterMunitions",&stockMunitions});
            const char* source="MunitionsTable={DynamicProjectile={DYNPRJ_AVG_THOR_HAMMER_PHYSICS={Native=true}},Physics={PERRY_PHYSICS={speed=123}},Other={Keep={value=7}}}; NativeTable=MunitionsTable";
            lua_State* muni=runPatched(munitionApi,source,"@munitions_avengers.lua");
            CHECK(evaluate(muni,"MunitionsTable==NativeTable and MunitionsTable.DynamicProjectile.DYNPRJ_PNF_PERRY_HAT_PHYSICS.ReturntoSender==1 and MunitionsTable.Physics.PERRY_PHYSICS.speed==123 and MunitionsTable.Other.Keep.value==7 and LeakedStockGlobal==nil"));
            CHECK(run(muni,"-- MunitionsTable\nreturn MunitionsTable","",0)==0);
            CHECK(evaluate(muni,"MunitionsTable==NativeTable and MunitionsTable.Physics.PERRY_PHYSICS.speed==123"));lua_close(muni);
            const int calls=stockMunitionCalls;
            lua_State* core=runPatched(munitionApi,"MunitionsTable={DynamicProjectile={CORE_ONLY={Keep=true}}}","@munitions_core.lua");
            CHECK(stockMunitionCalls==calls);CHECK(evaluate(core,"MunitionsTable.DynamicProjectile.DYNPRJ_PNF_PERRY_HAT_PHYSICS==nil"));lua_close(core);
            lua_State* noAdapter=runPatched(freedom,source,"@munitions_avengers.lua");
            CHECK(evaluate(noAdapter,"MunitionsTable.DynamicProjectile.DYNPRJ_PNF_PERRY_HAT_PHYSICS==nil"));lua_close(noAdapter);
            lua_State* invalidMuni=runPatched(munitionApi,
                "MunitionsTable={DynamicProjectile={DYNPRJ_AVG_THOR_HAMMER_PHYSICS={Native=true}},Physics=5}","@munitions_avengers.lua");
            CHECK(evaluate(invalidMuni,"MunitionsTable.DynamicProjectile.DYNPRJ_PNF_PERRY_HAT_PHYSICS==nil and MunitionsTable.Physics==5"));lua_close(invalidMuni);
        }
        const auto munitionArchive=fs::path(LITERALCRAB_TEST_ROOT)/"installed/character-munitions-core.zip";
        if(fs::exists(munitionArchive)) {
            LuaApi munitionApi=freedom;
            CHECK(crabe::di2::bindCharacterMunitions(munitionApi,munitionArchive.wstring(),&capture));
            for(const char* package : {"core","toybox","avengers","guardians","spiderman"}) {
                const auto fixture=fs::path(LITERALCRAB_TEST_ROOT)/"installed"/(std::string(package)+"-munitions-stock.lua");
                std::ifstream input(fixture,std::ios::binary);
                const std::string chunk(std::istreambuf_iterator<char>(input),{});
                CHECK(!chunk.empty());
                Index patches;crabe::di2::addCharacterFreedomPatches(patches);
                CHECK(configure(munitionApi,std::move(patches),&capture,false));
                lua_State* stock=luaL_newstate();luaL_openlibs(stock);
                CHECK(luaL_loadbuffer(stock,chunk.data(),chunk.size(),"=original-munitions")==0);
                CHECK(lua_pcall(stock,0,0,0)==0);
                CHECK(execute(stock,"OriginalMunitions=MunitionsTable")==0);
                CHECK(run(stock,chunk,"",0)==0);
                CHECK(execute(stock,R"lua(
                    local function same(a,b)
                        if type(a)~='table' then return a==b end
                        if type(b)~='table' then return false end
                        for k,v in pairs(a) do if not same(v,b[k]) then return false end end
                        for k in pairs(b) do if a[k]==nil then return false end end
                        return true
                    end
                    for kind,rows in pairs(OriginalMunitions) do
                        for name,row in pairs(rows) do assert(same(row,MunitionsTable[kind][name])) end
                    end
                    local seen={}
                    for kind,rows in pairs(MunitionsTable) do
                        for name in pairs(rows) do assert(not seen[name]);seen[name]=true end
                    end
                )lua")==0);
                if(std::strcmp(package,"core")) {
                    CHECK(evaluate(stock,"MunitionsTable.DynamicProjectile.DYNPRJ_PNF_PERRY_HAT_PHYSICS.ReturntoSender==1 and MunitionsTable.DynamicProjectile.DYNPRJ_PNF_PERRY_HAT_PHYSICS.m_outOfLifeAction=='OOL_ACTION_RETURN_TO_OWNER' and MunitionsTable.MuniType_SubSonic.SUBSONIC_PNF_PERRY_HAT_PHYSICS.DynamicProjectile=='DYNPRJ_PNF_PERRY_HAT_PHYSICS'"));
                    CHECK(evaluate(stock,"MunitionsTable.DynamicProjectile.DYNPRJ_GOG_GAMORA_GUNSHOT~=nil and MunitionsTable.DynamicProjectile.DYNPRJ_AVG_THOR_HAMMER_PHYSICS~=nil"));
                } else CHECK(evaluate(stock,"MunitionsTable.DynamicProjectile.DYNPRJ_PNF_PERRY_HAT_PHYSICS==nil"));
                lua_close(stock);
            }
        }
        const char* actorTypes = R"lua(
            Data={Package='Avengers',Version=1,Sets={
                {set='Unrelated',masks={{mask='NPC',UID=90000}}},
                {set='ActorType',count=2,properties={Keep=true},
                 masks={{mask='AV_Thor',UID=4355},{mask='NativeNPC',UID=90001}},
                 filters={{filter='AV_CartoonClass',UID=5480,desc='NativeNPC'}},
                 metafilters={{filter='PlayerControllable',UID=274,desc='AV_Thor'}}}}}
        )lua";
        lua_State* types = runPatched(freedom, actorTypes, "@GameDB/Avengers/bitmasks.lua");
        luaL_openlibs(types); // Assertions use libraries; the patch above ran in a bare data state.
        CHECK(execute(types,R"lua(
            function findType(kind,name)
                for _,row in ipairs(Data.Sets[2][kind]) do
                    if (row.mask or row.filter)==name then return row end
                end
            end
            function member(kind,name,value)
                local row=findType(kind,name)
                for token in string.gmatch(row.desc,'[^|]+') do if token==value then return true end end
                return false
            end
        )lua")==0);
        CHECK(evaluate(types,"Data.Package=='Avengers' and Data.Version==1 and Data.Sets[2].count==2 and Data.Sets[2].properties.Keep"));
        CHECK(evaluate(types,"findType('masks','AV_DonaldDuck').UID==4499 and member('metafilters','PlayerControllable','AV_DonaldDuck') and member('metafilters','PlayerControllable','AV_Thor')"));
        CHECK(evaluate(types,"not member('metafilters','PlayerControllable','NativeNPC') and member('filters','AV_CartoonClass','NativeNPC') and member('filters','AV_CartoonClass','AV_DonaldDuck')"));
        CHECK(evaluate(types,"not member('filters','AV_Fliers','AV_DonaldDuck') and member('filters','AV_Fliers','AV_Thor') and member('filters','AV_SuperJumpers','AV_DonaldDuck')"));
        // Preserve a filter's existing category; a second execution must change nothing.
        CHECK(evaluate(types,"(function() for _,row in ipairs(Data.Sets[2].metafilters) do if row.filter=='AV_CartoonClass' then return false end end return true end)()"));
        CHECK(execute(types,"BeforeMasks=#Data.Sets[2].masks; BeforeDesc=findType('metafilters','PlayerControllable').desc")==0);
        CHECK(run(types,"-- PlayerControllable\nreturn Data","",1)==0);lua_settop(types,0);
        CHECK(evaluate(types,"BeforeMasks==#Data.Sets[2].masks and BeforeDesc==findType('metafilters','PlayerControllable').desc"));
        lua_close(types);
        lua_State* foreign = runPatched(freedom,
            "Data={Package='OtherMod',Sets={{set='ActorType',masks={},metafilters={}}}}", "@bitmasks.lua");
        CHECK(evaluate(foreign,"#Data.Sets[1].masks==0 and #Data.Sets[1].metafilters==0"));lua_close(foreign);
        lua_State* conflict = runPatched(freedom,
            "Data={Package='Core',Sets={{set='ActorType',masks={{mask='AV_DonaldDuck',UID=90000}},metafilters={}}}}", "@bitmasks.lua");
        CHECK(evaluate(conflict,"#Data.Sets[1].masks==1 and #Data.Sets[1].metafilters==0 and Data.Sets[1].filters==nil"));lua_close(conflict);
        lua_State* uidConflict = runPatched(freedom,
            "Data={Package='Core',Sets={{set='ActorType',masks={{mask='NativeNPC',UID=4499}},metafilters={}}}}", "@bitmasks.lua");
        CHECK(evaluate(uidConflict,"#Data.Sets[1].masks==1 and Data.Sets[1].filters==nil"));lua_close(uidConflict);
        lua_State* invalid = runPatched(freedom,
            "Data={Package='Core',Sets={{set='ActorType',masks={},metafilters='broken'}}}", "@bitmasks.lua");
        CHECK(evaluate(invalid,"#Data.Sets[1].masks==0 and Data.Sets[1].filters==nil"));lua_close(invalid);
        for(const char* package : {"core", "toybox", "avengers", "guardians", "spiderman"}) {
            const auto fixture = fs::path(LITERALCRAB_TEST_ROOT)/"installed"/(std::string(package)+"-bitmasks-stock.lua");
            if(!fs::exists(fixture)) continue;
            std::ifstream input(fixture,std::ios::binary);
            const std::string chunk(std::istreambuf_iterator<char>(input),{});
            Index patches; crabe::di2::addCharacterFreedomPatches(patches);
            CHECK(configure(freedom,std::move(patches),&capture,false));
            lua_State* stock=luaL_newstate();luaL_openlibs(stock);
            CHECK(luaL_loadbuffer(stock,chunk.data(),chunk.size(),"=original-bitmasks")==0);
            CHECK(lua_pcall(stock,0,0,0)==0);
            CHECK(execute(stock,"OriginalData=Data")==0);
            CHECK(run(stock,chunk,"",0)==0); // The shipped chunks have no source name.
            CHECK(execute(stock,R"lua(
                function actorTypes(root)
                    for _,set in ipairs(root.Sets) do if set.set=='ActorType' then return set end end
                end
                function typeRows(set)
                    local rows={}
                    for _,kind in ipairs({'masks','filters','metafilters'}) do
                        for _,row in ipairs(set[kind] or {}) do rows[row.mask or row.filter]=row end
                    end
                    return rows
                end
                function tokens(text)
                    local words={}
                    for word in string.gmatch(text or '', '[^|]+') do words[word]=true end
                    return words
                end
                local orig,current=actorTypes(OriginalData),actorTypes(Data)
                local before,after=typeRows(orig),typeRows(current)
                if OriginalData.Package~='ToyBox' then
                    assert(before.AV_DonaldDuck==nil)
                    assert(not tokens(before.PlayerControllable.desc).AV_DonaldDuck)
                end
                assert(after.AV_DonaldDuck.UID==4499)
                assert(tokens(after.PlayerControllable.desc).AV_DonaldDuck)
                assert(tokens(after.AV_AvatarBiped.desc).AV_DonaldDuck)
                assert(tokens(after.AV_CartoonClass.desc).AV_DonaldDuck)
                assert(not tokens(after.AV_Fliers.desc).AV_DonaldDuck)
                for name,row in pairs(before) do
                    assert(after[name].UID==row.UID)
                    for token in pairs(tokens(row.desc)) do assert(tokens(after[name].desc)[token]) end
                end
                for i,set in ipairs(OriginalData.Sets) do
                    if set.set~='ActorType' then
                        local function same(a,b)
                            if type(a)~='table' then return a==b end
                            if type(b)~='table' then return false end
                            for k,v in pairs(a) do if not same(v,b[k]) then return false end end
                            for k in pairs(b) do if a[k]==nil then return false end end
                            return true
                        end
                        assert(same(set,Data.Sets[i]))
                    end
                end
                FirstData=Data
            )lua")==0);
            CHECK(run(stock,chunk,"",0)==0); // Recreate package data; this does not execute the native unload.
            CHECK(evaluate(stock,"typeRows(actorTypes(Data)).PlayerControllable.desc==typeRows(actorTypes(FirstData)).PlayerControllable.desc"));
            lua_close(stock);
        }
        registeredAvatars.clear();
        const char* avengers =
            "Data={Type='ActorList',Records={"
            "a={Type='Avatar',Name='avg_blackwidow_ps'},"
            "b={Type='NPC',Name='av_sparkman'},"
            "c={Type='Avatar',DNA='characters/AVG_Hulk.dnax'},"
            "d={Type='Avatar',Name='avg_hulk_ps'},"
            "e={Type='Vehicle',SubType='AvatarCar',Name='av_holly'},"
            "f={Type='Vehicle',SubType='Traffic',Name='avg_taxi'},"
            "g={Type='Vehicle',Name='avg_quinjet'}}}";
        lua_State* actors = runPatched(freedom, avengers, "@GameDB/Core/Avengers_Actors.lua");
        CHECK(registeredAvatars.find("Avengers=av_holly;") != std::string::npos);
        CHECK(registeredAvatars.find("avg_taxi") == std::string::npos);
        CHECK(registeredAvatars.find("avg_quinjet") == std::string::npos);
        CHECK(registeredAvatars.find("Avengers=avg_blackwidow_ps;") != std::string::npos);
        CHECK(registeredAvatars.find("Avengers=avg_hulk_ps;") != std::string::npos);
        CHECK(registeredAvatars.find("av_sparkman") == std::string::npos);
        CHECK(registeredAvatars.find("DNA") == std::string::npos);
        lua_close(actors);
        registeredAvatars.clear();
        lua_State* unnamed = runPatched(freedom,
            "Data={Type='ActorList',Records={a={Type='Avatar',Name='gog_starlord_ps'}}}\n"
            "-- gog_starlord_ps", "");
        CHECK(registeredAvatars == "Guardians=gog_starlord_ps;");
        lua_close(unnamed);
        registeredAvatars.clear();
        lua_State* common = runPatched(freedom,
            "Data={Type='ActorList',Records={a={Type='Avatar',Name='av_sparkman'}}}",
            "@GameDB/Core/common_actors.lua");
        CHECK(registeredAvatars.empty());
        lua_close(common);
        lua_State* zones = runPatched(freedom,
            "ZoneList={Records={PlaysetProperties={"
            "Avengers={PlaysetUniqueID='AVG',DefaultAvatar='AVG_Thor'},"
            "SpiderMan={PlaysetUniqueID='SPD',WantToyBoxFX=false,HideTeamColors=false},"
            "ToyBox={PlaysetUniqueID='TB',WantToyBoxFX=true,HideTeamColors=false},"
            "HiddenToyBox={PlaysetUniqueID='TB2',WantToyBoxFX=true,HideTeamColors=true},"
            "DefaultToyBox={PlaysetUniqueID='TB3',WantToyBoxFX=true},"
            "Front={Name='menu'}},Zones={"
            "TBX_Dungeon_BRV_1={MetaGame_Crawl=true,AllowCars=false},"
            "TBX_Mode_Defend_HUB_Stitch={MetaGame_Defend=true,AllowCars=false},"
            "OtherRestricted={AllowCars=false}}}}",
            "@gamedb/core/zonelist.lua");
        CHECK(evaluate(zones, "ZoneList.Records.PlaysetProperties.Avengers.WantToyBoxFX==true and "
            "ZoneList.Records.PlaysetProperties.Avengers.WantBloatFX==true and "
            "ZoneList.Records.PlaysetProperties.Avengers.HideTeamColors==true and "
            "ZoneList.Records.PlaysetProperties.Front.WantToyBoxFX==nil and "
            "ZoneList.Records.Zones.TBX_Dungeon_BRV_1.AllowCars==true and "
            "ZoneList.Records.Zones.TBX_Mode_Defend_HUB_Stitch.AllowCars==true and "
            "ZoneList.Records.Zones.OtherRestricted.AllowCars==false"));
        CHECK(evaluate(zones, R"lua((function()
            local p=ZoneList.Records.PlaysetProperties
            -- Native TeamColors::ShouldBeDisabled (DI2 RVA A15E50).
            local function hidden(world) return not world.WantToyBoxFX or world.HideTeamColors or false end
            return hidden(p.Avengers) and hidden(p.SpiderMan) and not hidden(p.ToyBox)
                and hidden(p.HiddenToyBox) and not hidden(p.DefaultToyBox)
                and p.ToyBox.HideTeamColors==false and p.DefaultToyBox.HideTeamColors==nil
                and p.Front.HideTeamColors==nil and p.SpiderMan.WantBloatFX==true
        end)())lua"));
        CHECK(run(zones, "return ZoneList", "@gamedb/core/zonelist.lua", 1)==0);
        CHECK(evaluate(zones, "ZoneList.Records.PlaysetProperties.Avengers.HideTeamColors==true and "
            "ZoneList.Records.PlaysetProperties.ToyBox.HideTeamColors==false"));
        lua_close(zones);
        const auto zoneFixture=fs::path(LITERALCRAB_TEST_ROOT)/"installed/zonelist-stock.lua";
        if (fs::exists(zoneFixture)) {
            std::ifstream input(zoneFixture,std::ios::binary);
            const std::string chunk(std::istreambuf_iterator<char>(input),{});
            lua_State* native=luaL_newstate(); luaL_openlibs(native);
            CHECK(luaL_loadbuffer(native,chunk.data(),chunk.size(),"stock zonelist")==0);
            CHECK(lua_pcall(native,0,0,0)==0);
            CHECK(evaluate(native,R"lua((function()
                local p=ZoneList.Records.PlaysetProperties
                return p.Avengers.WantToyBoxFX==nil and p.Guardians.WantToyBoxFX==nil
                    and p.SpiderMan.WantToyBoxFX==nil and p.ToyBox.WantToyBoxFX==true
                    and p.ToyBox.HideTeamColors==nil
            end)())lua"));
            lua_close(native);
            lua_State* patched=runPatched(freedom,chunk,"");
            CHECK(evaluate(patched,R"lua((function()
                local p=ZoneList.Records.PlaysetProperties
                local z=ZoneList.Records.Zones
                return p.Avengers.HideTeamColors==true and p.Guardians.HideTeamColors==true
                    and p.SpiderMan.HideTeamColors==true and p.ToyBox.HideTeamColors==nil
                    and p.Avengers.WantToyBoxFX==true and p.Avengers.WantBloatFX==true
                    and p.ToyBox.WantToyBoxFX==true
                    and z.TBX_Mode_Defend_Dozer.HideTeamColors==true
                    and z.TBX_Mode_Defend_Dozer.AllowCars==true
                    and z.TBX_Dungeon_BRV_HUB.AllowCars==true
                    and z.TBX_Mode_Defend_HUB_Stitch.AllowCars==true
                    and z.TBX_Dungeon_KYLN_HUB.AllowCars==true
            end)())lua"));
            lua_close(patched);
        }
        {
            Index patches;
            crabe::di2::addCharacterFreedomPatches(patches);
            CHECK(configure(freedom, std::move(patches), &capture, false));
            lua_State* returned = luaL_newstate();
            CHECK(run(returned, "return {Records={PlaysetProperties={SpiderMan={PlaysetUniqueID=1,Keep=7}}}}", "", 1) == 0);
            lua_getfield(returned, -1, "Records");
            lua_getfield(returned, -1, "PlaysetProperties");
            lua_getfield(returned, -1, "SpiderMan");
            lua_getfield(returned, -1, "WantToyBoxFX");
            CHECK(lua_toboolean(returned, -1));
            lua_pop(returned, 1);
            lua_getfield(returned, -1, "WantBloatFX");
            CHECK(lua_toboolean(returned, -1));
            lua_pop(returned, 1);
            lua_getfield(returned, -1, "HideTeamColors");
            CHECK(lua_toboolean(returned, -1));
            lua_pop(returned, 1);
            lua_getfield(returned, -1, "Keep");
            CHECK(lua_tonumber(returned, -1) == 7);
            lua_close(returned);
        }
        const char* datamap =
            "DataMap={Playset={_loadforallplaysets_={Includes={'kept|Include'}}},"
            "Include={avatartools={Files={'Cho|tool_punch'}}},"
            "Actor={avg_blackwidow={Files={'Cho|AVG_Punch','Model|skip','cho|avg_upper'},"
            "Includes={'shared|Actor'}},avg_thor={Files={'Cho|thor_only'}},"
            "shared={Files={'Cho|shared_hit'}}}}";
        lua_State* maps = runPatched(freedom, datamap, "@GameDB/Core/coredatamap.lua");
        CHECK(evaluate(maps, "DataMap.Playset._loadforallplaysets_.Includes[1]=='kept|Include' and "
            "#DataMap.Playset._loadforallplaysets_.Includes==1"));
        CHECK(evaluate(maps, "#DataMap.Include.literalcrab_avatar_fx.Files==4"));
        CHECK(evaluate(maps, "DataMap.Playset._loadforallplaysets_.Files==nil and DataMap.Zone==nil"));
        CHECK(evaluate(maps, "DataMap.Include.literalcrab_avatar_fx.Files[1]=='Cho|AVG_Punch' and "
            "DataMap.Include.literalcrab_avatar_fx.Files[2]=='cho|avg_upper' and "
            "DataMap.Include.literalcrab_avatar_fx.Files[3]=='Cho|shared_hit' and "
            "DataMap.Include.literalcrab_avatar_fx.Files[4]=='Cho|tool_punch'"));
        lua_close(maps);
        LuaApi toolsOnly = api;
        toolsOnly.adapters = {{"RegisterPlaysetAvatars", &recordAvatars}};
        lua_State* noFx = runPatched(toolsOnly, datamap, "@GameDB/Core/toyboxdatamap.lua");
        CHECK(evaluate(noFx, "#DataMap.Playset._loadforallplaysets_.Includes==1 and "
            "DataMap.Include.literalcrab_avatar_fx==nil"));
        lua_close(noFx);
        lua_State* noActor = runPatched(freedom,
            "DataMap={Playset={_loadforallplaysets_={Includes={}}},Include={avatartools={Files={'Cho|tool'}}}}",
            "@coredatamap.lua");
        CHECK(evaluate(noActor, "#DataMap.Playset._loadforallplaysets_.Includes==0 and "
            "DataMap.Include.literalcrab_avatar_fx==nil and DataMap.Playset.literalcrab_avatar_fx==nil"));
        lua_close(noActor);
        {
            Index patches; patches.disabledBuiltins = {"character_preloads"};
            crabe::di2::addCharacterFreedomPatches(patches);
            CHECK(configure(freedom, std::move(patches), &capture, false));
            lua_State* skipped = luaL_newstate();
            CHECK(run(skipped, "DataMap={Zone={_core_={Files={'Original'}}},Playset={avengers={}}}",
                "@avengersdatamap.lua", 0) == 0);
            luaL_openlibs(skipped);
            CHECK(evaluate(skipped, "#DataMap.Zone._core_.Files==1 and "
                "DataMap.Playset.avengers.Includes==nil"));
            lua_close(skipped);
        }
        for (const auto* name : {"avengers", "guardians", "spiderman"}) {
            const auto file = std::string(name) + "datamap.lua";
            const auto source = std::string("DataMap={Playset={toybox={},") + name +
                "={Includes={'kept|Include','avatar.auto|Include'},Files={'Cho|celeb_" + name + "'}}}}";
            auto* story = runPatched(freedom, source, "");
            luaL_openlibs(story);
            const auto target = "@" + file;
            CHECK(run(story, "return DataMap", target.c_str(), 0) == 0);
            const auto checkLinks = std::string("table.concat(DataMap.Playset.") + name +
                ".Includes,',')=='kept|Include,avatar.auto|Include,avatartools|Include,"
                "literalcrab_avatar_fx|Include,literalcrab_toybox_avatar_fx|Include' and DataMap.Playset.toybox.Includes==nil";
            CHECK(evaluate(story, checkLinks.c_str()));
            lua_close(story);
            std::ifstream input(fs::path(LITERALCRAB_TEST_ROOT)/"installed"/file, std::ios::binary);
            if (input) {
                const std::string chunk(std::istreambuf_iterator<char>(input), {});
                auto* stock = runPatched(freedom, chunk, "");
                luaL_openlibs(stock);
                const auto checkStock = std::string("table.concat(DataMap.Playset.") + name +
                    ".Includes,',')=='avatartools|Include,literalcrab_avatar_fx|Include,"
                    "avatar.auto|Include,literalcrab_toybox_avatar_fx|Include'";
                CHECK(evaluate(stock, checkStock.c_str()));
                lua_close(stock);
            }
        }
        lua_State* orphan = runPatched(freedom,
            "DataMap={Include={},Actor={avg_blackwidow={Files={'Cho|only'}}}}",
            "@GameDB/Core/toyboxdatamap.lua");
        CHECK(evaluate(orphan, "DataMap.Playset==nil and DataMap.Include.literalcrab_avatar_fx.Files[1]=='Cho|only'"));
        lua_close(orphan);
        const char* portal = R"lua(
            calls = 0
            function UI_IsWorldAPlayset() calls = calls + 1; return true end
            keeper = UI_IsWorldAPlayset
            function UI_GetZoneMgrString() return "Avengers" end
            platform = "TARGET_WIN32"
            VirtualReaderData = {SourceAvatarData = {
                {Gateway = "AVG_Thor", Category = "@Avengers"},
                {Gateway = "AV_Buzz", Category = "@ToyStory"},
                {Gateway = "CAR_Mater", Category = "@Cars", catalog = false}}}
            VirtualReader = {curCharFilter = "All_Characters"}
            function VirtualReader:IsIGPValid(name)
                local index = 1
                local rows = VirtualReaderData.SourceAvatarData
                while rows[index] do
                    if rows[index].Gateway == name then return rows[index].catalog ~= false end
                    index = index + 1
                end
                return false
            end
            function VirtualReader:BuildCharacterList()
                if platform == "TARGET_WIN32" or platform == "TARGET_WIN8" then
                    if UI_IsWorldAPlayset() then
                        local playset = UI_GetZoneMgrString("<current>", "PlaysetProperties")
                        self.curCharFilter = playset == "SpiderMan" and "Spiderman" or playset
                    end
                end
                self.sawPlaysetAfter = UI_IsWorldAPlayset()
                self.MenuOptions = {}
                local index = 1
                local rows = VirtualReaderData.SourceAvatarData
                while rows[index] do
                    local avatar = rows[index]
                    if self:IsIGPValid(avatar.Gateway) then
                        local include = self.curCharFilter == "All_Characters"
                        if not include and avatar.Category == "@" .. self.curCharFilter then include = true end
                        if include then self.MenuOptions[#self.MenuOptions + 1] = avatar.Gateway end
                    end
                    index = index + 1
                end
            end
            function VirtualReader:onEnter(value)
                self:BuildCharacterList()
                return value
            end
            return VirtualReader
        )lua";
        lua_State* collection = runPatched(freedom, portal, "@Presentation/VirtualReader.lua");
        CHECK(execute(collection, "VirtualReader:BuildCharacterList()") == 0);
        CHECK(evaluate(collection, "VirtualReader.curCharFilter=='All_Characters' and "
            "VirtualReader.MenuOptions[1]=='AVG_Thor' and VirtualReader.MenuOptions[2]=='AV_Buzz' and "
            "VirtualReader.MenuOptions[3]==nil and VirtualReader.sawPlaysetAfter==true and calls==2 and "
            "UI_IsWorldAPlayset==keeper"));
        CHECK(execute(collection, "VirtualReader:BuildCharacterList()") == 0);
        CHECK(evaluate(collection, "calls==4 and VirtualReader.MenuOptions[2]=='AV_Buzz' and UI_IsWorldAPlayset==keeper"));
        CHECK(execute(collection, "VirtualReader.literalCrabCharacterFilterOpened=nil; VirtualReader.curCharFilter='Avengers'; VirtualReader:BuildCharacterList()") == 0);
        CHECK(evaluate(collection, "VirtualReader.curCharFilter=='All_Characters' and VirtualReader.MenuOptions[2]=='AV_Buzz'"));
        CHECK(evaluate(collection, "VirtualReader:onEnter(17)==17 and VirtualReader.MenuOptions[2]=='AV_Buzz'"));
        lua_close(collection);
        const char* failingPortal = R"lua(
            platform = "TARGET_WIN32"
            function UI_IsWorldAPlayset() return true end
            keeper = UI_IsWorldAPlayset
            VirtualReader = {}
            function VirtualReader:BuildCharacterList()
                UI_IsWorldAPlayset()
                error("stop")
            end
            return VirtualReader
        )lua";
        lua_State* brokenPortal = runPatched(freedom, failingPortal, "@Presentation/VirtualReader.lua");
        lua_getglobal(brokenPortal, "VirtualReader");
        lua_getfield(brokenPortal, -1, "BuildCharacterList");
        lua_pushvalue(brokenPortal, -2);
        CHECK(lua_pcall(brokenPortal, 1, 0, 0) != 0);
        lua_settop(brokenPortal, 0);
        CHECK(evaluate(brokenPortal, "UI_IsWorldAPlayset==keeper"));
        lua_close(brokenPortal);
        const char* otherPlatform = R"lua(
            platform = "TARGET_IOS"
            function UI_IsWorldAPlayset() return true end
            function UI_GetZoneMgrString() return "Avengers" end
            VirtualReaderData = {SourceAvatarData = {
                {Gateway = "AVG_Thor", Category = "@Avengers"},
                {Gateway = "AV_Buzz", Category = "@ToyStory"}}}
            VirtualReader = {curCharFilter = "All_Characters"}
            function VirtualReader:BuildCharacterList()
                if UI_IsWorldAPlayset() then self.curCharFilter = UI_GetZoneMgrString() end
                self.MenuOptions = {}
                local index = 1
                while VirtualReaderData.SourceAvatarData[index] do
                    local avatar = VirtualReaderData.SourceAvatarData[index]
                    if self.curCharFilter == "All_Characters" or avatar.Category == "@" .. self.curCharFilter then
                        self.MenuOptions[#self.MenuOptions + 1] = avatar.Gateway
                    end
                    index = index + 1
                end
            end
            return VirtualReader
        )lua";
        lua_State* iosPortal = runPatched(freedom, otherPlatform, "@Presentation/VirtualReader.lua");
        CHECK(execute(iosPortal, "VirtualReader:BuildCharacterList()") == 0);
        CHECK(evaluate(iosPortal, "VirtualReader.curCharFilter=='Avengers' and "
            "VirtualReader.MenuOptions[1]=='AVG_Thor' and VirtualReader.MenuOptions[2]==nil"));
        lua_close(iosPortal);
        // Run the installed reader, including its real category/catalogue/lock checks and
        // captured local data. The fixture is local build data, never shipped with the mod.
        const auto stockPath = fs::path(LITERALCRAB_TEST_ROOT) / "installed/virtualreader-le.lua";
        if (fs::exists(stockPath)) {
            Index stockPatches;
            crabe::di2::addCharacterFreedomPatches(stockPatches);
            CHECK(configure(freedom, std::move(stockPatches), &capture, false));
            lua_State* stock = luaL_newstate(); luaL_openlibs(stock);
            CHECK(execute(stock, R"lua(
                platform='TARGET_WIN32'; build='TOYBOX_TOGO'
                package.preload.AvaHelpers=function() return {clone=function(row)
                    local copy={} for key,value in pairs(row) do copy[key]=value end return copy
                end, splitToTable=function(text, separator)
                    local out={} for word in string.gmatch(text,'[^'..separator..']+') do out[#out+1]=word end return out
                end} end
                StockData={SourceAvatarData={
                    {Gateway='AVG_Thor',Category='@Avengers',sku_id=1},
                    {Gateway='AV_Buzz',Category='@ToyStory',sku_id=2},
                    {Gateway='GOG_StarLord',Category='@Guardians',sku_id=3},
                    {Gateway='CAR_Mater',Category='@Cars',sku_id=4},
                    {Gateway='AV_Missing',Category='@Disney',sku_id=5},
                    {Gateway='AV_Locked',Category='@Disney',sku_id=6}},AvatarBundles={}}
                function StockData:GetSKUByName(name)
                    for _,row in ipairs(self.SourceAvatarData) do if row.Gateway==name then return row.sku_id end end
                end
                function StockData:IsItemLocked(name) return name=='AV_Locked' end
                package.preload.VirtualReaderData=function() return StockData end
                package.preload.InfinityHelpers=function() return {} end
                package.preload.KeyMap=function() return {} end
                package.preload.Screen=function() return {ScreenDefinition={}} end
                package.preload.ClassFactory=function() return {CreateClass=function(name,parent)
                    return setmetatable({superClass=function() return parent end},{__index=parent})
                end} end
                function UI_IsWorldAPlayset() return true end
                keeper=UI_IsWorldAPlayset
                function UI_GetZoneMgrString() return 'Avengers' end
                function UI_IsProductInCatalog(sku) return sku~=5 end
                function Player_IsCharacterValid(sku) return sku~=4 end -- car restriction retained
            )lua") == 0);
            std::ifstream input(stockPath, std::ios::binary);
            const std::string code(std::istreambuf_iterator<char>(input), {});
            const auto status = run(stock, code, "", 1);
            if (status) std::printf("STOCK VirtualReader: %s\n", lua_tostring(stock, -1));
            CHECK(status == 0); lua_settop(stock, 0);
            CHECK(execute(stock, R"lua(
                Reader=setmetatable({InstanceData={playerNum=0,handle=1},MenuOptions={},curCharFilter='Avengers'},
                    {__index=VirtualReader})
                Reader.IsAvatarLocked=function(self,name) return name=='AV_Locked' end
                Reader.PrintAvatarState=function() end
                OriginalNative=Player_IsCharacterValid
                Reader:BuildCharacterList()
            )lua") == 0);
            CHECK(evaluate(stock, "Reader.curCharFilter=='All_Characters' and #Reader.MenuOptions==4 and "
                "Reader.MenuOptions[1]=='AVG_Thor' and Reader.MenuOptions[2]=='AV_Buzz' and "
                "Reader.MenuOptions[3]=='GOG_StarLord' and Reader.MenuOptions[4]=='AV_Locked' and "
                "UI_IsWorldAPlayset==keeper and Player_IsCharacterValid==OriginalNative"));
            CHECK(evaluate(stock, "Reader:GetCurrentFilter()=='@All_Characters'"));
            // Game classes may assign an environment to a method independently of its chunk.
            CHECK(execute(stock, R"lua(
                local method
                for i=1,20 do
                    local name,value=debug.getupvalue(VirtualReader.BuildCharacterList,i)
                    if name=='original' then method=value; break end
                end
                assert(type(method)=='function')
                local methodEnv=setmetatable({platform='TARGET_WIN32',UI_IsWorldAPlayset=keeper},{__index=_G})
                setfenv(method,methodEnv)
                OriginalMethod=method; OriginalMethodEnv=methodEnv
                Reader.literalCrabCharacterFilterOpened=nil
                Reader.MenuOptions={}; Reader.curCharFilter='Avengers'; Reader:BuildCharacterList()
            )lua") == 0);
            CHECK(evaluate(stock, "#Reader.MenuOptions==4 and Reader.curCharFilter=='All_Characters' and "
                "UI_IsWorldAPlayset==keeper and getfenv(OriginalMethod)==OriginalMethodEnv"));
            CHECK(execute(stock, "Reader.MenuOptions={}; Reader.curCharFilter='Guardians'; Reader:BuildCharacterList()") == 0);
            CHECK(evaluate(stock, "#Reader.MenuOptions==1 and Reader.MenuOptions[1]=='GOG_StarLord' and "
                "Reader:GetCurrentFilter()=='@Guardians'"));
            CHECK(execute(stock, "Reader.listMode='hex'; Reader.curHexFilter='All_Hex'") == 0);
            CHECK(evaluate(stock, "Reader:GetCurrentFilter()=='@All_Hex' and UI_IsWorldAPlayset==keeper"));
            lua_close(stock);
        }
        CHECK(logText.find("registered 3 Avengers avatar variants") != std::string::npos);
        CHECK(logText.find("play sets enable Toy Box and motion FX") != std::string::npos);
        CHECK(logText.find("visitor preloads linked to avengers") != std::string::npos);
        CHECK(logText.find("My Collection uses the All Characters list inside a playset") != std::string::npos);
        {
            Index audio;
            crabe::di2::addToyBoxCarAudio(audio);
            CHECK(configure(api, std::move(audio), &capture, false));
            lua_State* car = luaL_newstate();
            CHECK(run(car, "DataMap={Include={inc_tbgamemode_toybox={Files={'Original','Audio|RumpusVehicles.fev'}}}}",
                "", 0) == 0);
            CHECK(run(car, "return DataMap", "@toyboxdatamap.lua", 0) == 0);
            luaL_openlibs(car);
            CHECK(evaluate(car, "table.concat(DataMap.Include.inc_tbgamemode_toybox.Files,',')=="
                "'Original,Audio|RumpusVehicles.fev,Audio|rumpusvehicles.fev:spd_hovercar,Audio|tomahawk.fev,"
                "Audio|steps.fev,Audio|biped.fev,Audio|melee.fev,Audio|clothfoley.fev,Audio|piratefoley.fev,Audio|piratesword.fev'"));
            CHECK(run(car, "DataMap.Include.inc_tbgamemode_toybox.Files={'Other'}", "@toyboxdatamap.lua", 0) == 0);
            CHECK(evaluate(car, "#DataMap.Include.inc_tbgamemode_toybox.Files==1"));
            lua_close(car);
        }
        {
            Index audio;
            crabe::di2::addVisitorAudio(audio);
            CHECK(configure(api, std::move(audio), &capture, false));
            for (const auto* id : {"avengers", "guardians", "spiderman"}) {
                const std::string file = std::string(id) + "datamap.lua";
                const std::string group = std::string(id) + "zoneincludes";
                auto* s = luaL_newstate();
                const auto source = "DataMap={Include={" + group +
                    "={Files={'Original','Audio|Tomahawk.fev','Audio|RumpusVehicles.fev','Audio|Steps.fev'}}}}";
                CHECK(run(s, source, "", 0) == 0);
                CHECK(run(s, "return DataMap", ("@" + file).c_str(), 0) == 0);
                luaL_openlibs(s);
                CHECK(evaluate(s, ("table.concat(DataMap.Include." + group + ".Files,',')=="
                    "'Original,Audio|Tomahawk.fev,Audio|RumpusVehicles.fev,Audio|Steps.fev,Audio|rumpusvehicles.fev:spd_hovercar,"
                    "Audio|biped.fev,Audio|melee.fev,Audio|clothfoley.fev,Audio|piratefoley.fev,Audio|piratesword.fev'").c_str()));
                lua_close(s);
                std::ifstream input(fs::path(LITERALCRAB_TEST_ROOT)/"installed"/file, std::ios::binary);
                if (!input) continue;
                const std::string chunk(std::istreambuf_iterator<char>(input), {});
                s = luaL_newstate();
                luaL_openlibs(s);
                CHECK(run(s, chunk, "", 0) == 0);
                const auto banks = "(function() local n={} for _,f in ipairs(DataMap.Include." + group +
                    ".Files) do n[f]=(n[f] or 0)+1 end return n['Audio|rumpusvehicles.fev']==1 and "
                    "n['Audio|rumpusvehicles.fev:spd_hovercar']==1 and n['Audio|tomahawk.fev']==1 and "
                    "n['Audio|steps.fev']==1 and n['Audio|clothfoley.fev']==1 and n['Audio|piratefoley.fev']==1 end)()";
                CHECK(evaluate(s, banks.c_str()));
                CHECK(run(s, "return DataMap", ("@" + file).c_str(), 0) == 0);
                CHECK(evaluate(s, banks.c_str()));
                lua_close(s);
            }
            // Toy Box Games (defend and dungeon) receive the same shared avatar sound groups,
            // including creating inc_tbgamemode_defend.Files when stock omits it.
            {
                auto* s = luaL_newstate();
                const char* source = "DataMap={Include={inc_tbgamemode_defend={Includes={'inc_tbgamemode_all|Include'}},"
                    "inc_tbgamemode_dungeon={Files={'Audio|dungeon_crawler.fev'}}}}";
                CHECK(run(s, source, "", 0) == 0);
                CHECK(run(s, "return DataMap", "@toyboxdatamap.lua", 0) == 0);
                luaL_openlibs(s);
                CHECK(evaluate(s, "table.concat(DataMap.Include.inc_tbgamemode_defend.Files,',')=="
                    "'Audio|rumpusvehicles.fev,Audio|rumpusvehicles.fev:spd_hovercar,Audio|tomahawk.fev,"
                    "Audio|steps.fev,Audio|biped.fev,Audio|melee.fev,Audio|clothfoley.fev,Audio|piratefoley.fev,Audio|piratesword.fev'"));
                CHECK(evaluate(s, "DataMap.Include.inc_tbgamemode_dungeon.Files[1]=='Audio|dungeon_crawler.fev' and "
                    "#DataMap.Include.inc_tbgamemode_dungeon.Files==10"));
                lua_close(s);
            }
        }
        // Installed map fixtures: validate the cross-map edge that synthetic merged maps hid.
        for (const auto* name : {"coredatamap", "toyboxdatamap"}) {
            const auto path = fs::path(LITERALCRAB_TEST_ROOT) / "installed" / (std::string(name)+"-stock.lua");
            if (!fs::exists(path)) continue;
            std::ifstream input(path, std::ios::binary);
            const std::string chunk(std::istreambuf_iterator<char>(input), {});
            LuaApi mapApi=api;
            mapApi.adapters={{"IsRegisteredAvatar", &knownAvatar}, {"RegisterPlaysetAvatars", &recordAvatars}};
            Index mapPatches; crabe::di2::addCharacterFreedomPatches(mapPatches);
            crabe::di2::addToyBoxCarAudio(mapPatches);
            crabe::di2::addVisitorAudio(mapPatches);
            CHECK(configure(mapApi,std::move(mapPatches),&capture,false));
            lua_State* inspected=luaL_newstate(); luaL_openlibs(inspected);
            CHECK(chunkIdentity(chunk.data(),chunk.size(),"").empty());
            CHECK(run(inspected, chunk, "", 1)==0);
            if (!std::strcmp(name,"toyboxdatamap")) {
                CHECK(evaluate(inspected,R"lua((function()
                    local files = DataMap.Include.inc_tbgamemode_toybox.Files
                    local count, throws = 0, 0
                    for _,file in ipairs(files) do
                        if file == 'Audio|rumpusvehicles.fev:spd_hovercar' then count = count + 1 end
                        if file == 'Audio|tomahawk.fev' then throws = throws + 1 end
                    end
                    local defend = DataMap.Include.inc_tbgamemode_defend.Files
                    local dungeon = DataMap.Include.inc_tbgamemode_dungeon.Files
                    local car = DataMap.Include['vehicle_avatarcar.auto'].Files
                    local playset = DataMap.Playset.toybox.Files
                    local has = function(list, target)
                        for _, f in ipairs(list or {}) do if f == target then return true end end
                        return false
                    end
                    return count == 1 and throws == 1 and files[1] == 'Audio|rumpusvehicles.fev'
                        and files[2] == 'Audio|rumpuscarbody.fev'
                        and type(defend) == 'table' and #defend == 9
                        and type(dungeon) == 'table' and dungeon[1] == 'Audio|dungeon_crawler.fev' and #dungeon == 10
                        and has(car, 'Audio|rumpusvehicles.fev') and has(car, 'Audio|rumpusvehicles.fev:spd_hovercar')
                        and has(car, 'Audio|rumpuscarbody.fev') and has(car, 'Audio|surfacetype.fev')
                        and has(car, 'Audio|weapons.fev')
                        and has(playset, 'Audio|rumpusvehicles.fev:spd_hovercar')
                end)())lua"));
            }
            if(lua_istable(inspected,-1)) lua_setglobal(inspected,"InspectedResult");
            CHECK(execute(inspected,R"lua(
                local root=DataMap or Data or InspectedResult
                local lines={}
                local function dump(value,path,depth)
                    if type(value)~='table' then lines[#lines+1]=path..'='..tostring(value); return end
                    if depth>4 then return end
                    for key,child in pairs(value) do dump(child,path..'/'..tostring(key),depth+1) end
                end
                if root then dump(root,'root',0) end
                table.sort(lines)
                InspectionText=table.concat(lines,'\n')
            )lua")==0);
            lua_getglobal(inspected,"InspectionText");
            write(fs::path(LITERALCRAB_TEST_ROOT)/"installed"/(std::string(name)+"-inspection.txt"),resultString(inspected));
            if (!std::strcmp(name,"coredatamap")) {
                CHECK(evaluate(inspected,R"lua((function()
                    local common=DataMap.Playset._loadforallplaysets_
                    return #common.Includes==1 and common.Includes[1]=='_proxyavatar|Actor'
                        and common.Files[1]=='Particles|universal'
                end)())lua"));
            } else {
                CHECK(evaluate(inspected,R"lua((function()
                    local files=DataMap.Include.literalcrab_toybox_avatar_fx.Files
                    local spawn,donald=false,false
                    for _,file in ipairs(files) do
                        if file=='Cho|avatarspawn' then spawn=true end
                        if file=='Cho|tb_donald_redhead' then donald=true end
                    end
                    return spawn and donald and DataMap.Include.literalcrab_avatar_fx==nil
                        and DataMap.Playset.toybox.Includes==nil
                        and DataMap.Actor.tb_donaldduck.Includes[1]=='tb_donaldduck_inc|Include'
                        and DataMap.Include['avatar.auto'].Files[1]=='AnimTreeProject|characters/biped/biped'
                end)())lua"));
            }
            lua_close(inspected);
        }
    }
    if(failures) return 1;
    std::puts("PASS: script mod overrides, patches and failure isolation on Lua 5.1.5");
    return 0;
}
