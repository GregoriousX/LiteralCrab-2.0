// SPDX-License-Identifier: GPL-3.0-only
// Independent moving and parked traffic patches on zonelist.lua, using Lua 5.1.5.
#include "mods/lua_mods.hpp"
#include "city_view.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstring>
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

int main() {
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
    lua_State* libraries = luaL_newstate();
    {
        luaL_openlibs(libraries);
        for (const char* library : {"_G", "table", "string", "math"}) {
            lua_getglobal(libraries, library);
            const std::string prefix = std::strcmp(library, "_G") ? std::string(library) + "." : "";
            for (lua_pushnil(libraries); lua_next(libraries, -2); lua_pop(libraries, 1))
                if (lua_type(libraries, -2) == LUA_TSTRING && lua_iscfunction(libraries, -1))
                    api.library.push_back({prefix + lua_tostring(libraries, -2), lua_tocfunction(libraries, -1)});
            lua_pop(libraries, 1);
        }
    }
    const auto runZones = [&](std::string_view source, const char* name, float scale, float moving = 0.f) {
        Index index;
        crabe::di2::addTrafficDistance(index, moving);
        crabe::di2::addParkedCarDistance(index, scale);
        CHECK(!index.empty());
        CHECK(configure(api, std::move(index), &capture, false));
        lua_State* state = luaL_newstate();
        const int status = loadBuffer(state, source.data(), source.size(), name);
        CHECK(status == 0);
        if (!status) CHECK(lua_pcall(state, 0, 0, 0) == 0);
        return state;
    };
    for (const float off : {0.f, 1.f, 0.5f}) {
        Index index;
        crabe::di2::addTrafficDistance(index, off);
        crabe::di2::addParkedCarDistance(index, off);
        CHECK(index.empty() && index.mods.empty());
    }
    const char* zones = "ZoneList={Records={Zones={"
        "AVG_NYCity={TrafficQuarterback=true,TrafficGroup_CarDensityLimit=20},"
        "SPD_Master={TrafficQuarterback=true},"
        "SPD_NewYork={MasterZone='SPD_Master'},"
        "GOG_Knowhere={TrafficQuarterback=true}}}}";
    lua_State* state = runZones(zones, "@gamedb/core/zonelist.lua", 0.f, 1.5f);
    CHECK(evaluate(state, R"lua((function()
        local z=ZoneList.Records.Zones
        local a=z.AVG_NYCity
        return a.RecycleInNearDistanceCars==120 and a.RecycleInFarDistanceCars==225
            and a.RecycleOutNearDistanceCars==225 and a.RecycleOutFarDistanceCars==247.5
            and a.RecycleOutInvisibleDistanceCars==nil and a.RecycleInFarDistanceParkedCars==nil
            and a.TrafficGroup_CarDensityLimit==20 and z.SPD_Master.RecycleInFarDistanceCars==225
            and z.SPD_NewYork.RecycleInFarDistanceCars==nil and z.GOG_Knowhere.RecycleInFarDistanceCars==nil
    end)())lua"));
    lua_close(state);
    state = runZones("ZoneList={Records={Zones={AVG_NYCity={TrafficQuarterback=true,RecycleInFarDistanceCars=175},"
        "SPD_Master={TrafficQuarterback=false}}}}", "@zonelist.lua", 0.f, 1.5f);
    CHECK(evaluate(state, "ZoneList.Records.Zones.AVG_NYCity.RecycleInFarDistanceCars==175 and "
        "ZoneList.Records.Zones.AVG_NYCity.RecycleOutFarDistanceCars==nil and "
        "ZoneList.Records.Zones.SPD_Master.RecycleInFarDistanceCars==nil"));
    lua_close(state);
    state = runZones(zones, "@gamedb/core/zonelist.lua", 2.f);
    CHECK(evaluate(state, R"lua((function()
        local z=ZoneList.Records.Zones
        return z.AVG_NYCity.RecycleInFarDistanceParkedCars==400
            and z.AVG_NYCity.RecycleOutFarDistanceParkedCars==430
            and z.AVG_NYCity.RecycleOutNearDistanceParkedCars==400
            and z.AVG_NYCity.RecycleInNearDistanceParkedCars==160
            and z.AVG_NYCity.RecycleOutInvisibleDistanceParkedCars==160
            and z.AVG_NYCity.RecycleInFarDistanceCars==nil and z.AVG_NYCity.TrafficGroup_CarDensityLimit==20
            and z.SPD_Master.RecycleInFarDistanceParkedCars==400
            and z.SPD_NewYork.RecycleInFarDistanceParkedCars==nil
            and z.GOG_Knowhere.RecycleInFarDistanceParkedCars==nil
    end)())lua"));
    CHECK(logText.find("parked cars placed out to 400 m in AVG_NYCity, SPD_Master") != std::string::npos);
    lua_close(state);
    state = runZones(zones, "@gamedb/core/zonelist.lua", 10.f);
    CHECK(evaluate(state, "ZoneList.Records.Zones.AVG_NYCity.RecycleInFarDistanceParkedCars==600"));
    lua_close(state);
    state = runZones("ZoneList={Records={Zones={AVG_NYCity={RecycleInFarDistanceParkedCars=250}}}}",
        "@gamedb/core/zonelist.lua", 2.f);
    CHECK(evaluate(state, "ZoneList.Records.Zones.AVG_NYCity.RecycleInFarDistanceParkedCars==250 and "
        "ZoneList.Records.Zones.AVG_NYCity.RecycleOutFarDistanceParkedCars==nil"));
    CHECK(logText.find("AVG_NYCity already sets parked-car distances") != std::string::npos);
    lua_close(state);
    state = runZones(zones, "@unrelated.lua", 2.f);
    CHECK(evaluate(state, "ZoneList.Records.Zones.AVG_NYCity.RecycleInFarDistanceParkedCars==nil"));
    lua_close(state);
    const auto fixture = fs::path(LITERALCRAB_TEST_ROOT) / "installed/zonelist-stock.lua";
    if (fs::exists(fixture)) {
        std::ifstream input(fixture, std::ios::binary);
        const std::string chunk(std::istreambuf_iterator<char>(input), {});
        lua_State* stock = luaL_newstate();
        luaL_openlibs(stock);
        CHECK(luaL_loadbuffer(stock, chunk.data(), chunk.size(), "stock zonelist") == 0);
        CHECK(lua_pcall(stock, 0, 0, 0) == 0);
        CHECK(evaluate(stock, R"lua((function()
            for name, zone in pairs(ZoneList.Records.Zones) do
                for key in pairs(zone) do
                    if type(key)=='string' and key:find('^Recycle') then return false end
                end
            end
            local z=ZoneList.Records.Zones
            return z.AVG_NYCity.TrafficQuarterback==true and z.SPD_Master.TrafficQuarterback==true
        end)())lua"));
        lua_close(stock);
        state = runZones(chunk, "@gamedb/core/zonelist.lua", 2.f);
        CHECK(evaluate(state, R"lua((function()
            local z=ZoneList.Records.Zones
            return z.AVG_NYCity.RecycleInFarDistanceParkedCars==400
                and z.SPD_Master.RecycleOutFarDistanceParkedCars==430
        end)())lua"));
        lua_close(state);
        for (auto name : {"", "@gamedb/core/zonelist.lua"}) {
            state = runZones(chunk, name, 1.5f, 1.5f);
            CHECK(evaluate(state, R"lua((function()
                local z=ZoneList.Records.Zones
                local function correct(a)
                    return a.RecycleInNearDistanceCars==120 and a.RecycleInFarDistanceCars==225
                        and a.RecycleOutNearDistanceCars==225 and a.RecycleOutFarDistanceCars==247.5
                        and a.RecycleInFarDistanceParkedCars==300 and a.RecycleOutFarDistanceParkedCars==322.5
                        and a.RecycleInNearDistanceParkedCars==120 and a.RecycleOutInvisibleDistanceParkedCars==120
                        and a.TrafficGroup_CarDensityLimit==20
                end
                return correct(z.AVG_NYCity) and correct(z.SPD_Master)
            end)())lua"));
            lua_close(state);
        }
    } else std::puts("SKIP: installed zonelist fixture absent");
    lua_close(libraries);
    if (failures) return 1;
    std::puts("PASS: traffic distance patches on Lua 5.1.5");
    return 0;
}
