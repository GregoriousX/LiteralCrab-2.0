// SPDX-License-Identifier: GPL-3.0-only
// The New York maps are split into visibility regions. Each region lists the regions seen
// from it, and only their objects are drawn: blocks beyond the next crossing stay empty
// until the camera enters a new region. When a level loads, the game reads
// VisCullingParms.EnableOnPC (single screen) from the master zone's ZoneList record and
// draws every region when it is false. Avengers ships false for PS4 and Xbox One only;
// Spider-Man has no table, so culling stays on. Split screen (EnableOnPCP2) is left alone.
#include "city_view.hpp"
#include "policy.hpp"
#include <cstdio>
#include <locale.h>
#include <string>

namespace crabe::di2 {
void addCityView(mods::Index& index, bool modsEnabled, bool enabled) {
    if (!modsEnabled || !enabled) return;
    index.addBuiltinPatch({"zonelist.lua", "contains:VisCullingParms"}, "city_view", R"lua(
local first, options, log, environment = ...
local function zonesFrom(root)
    if type(root) ~= "table" then return nil end
    local records = rawget(root, "Records")
    if type(records) == "table" and type(rawget(records, "Zones")) == "table" then
        return rawget(records, "Zones")
    end
    return nil
end
local zones = zonesFrom(first) or zonesFrom(rawget(environment, "ZoneList"))
if type(zones) ~= "table" then return end
local changed = {}
for _, name in ipairs({"AVG_NYCity", "SPD_Master"}) do
    local zone = rawget(zones, name)
    if type(zone) == "table" then
        local parms = rawget(zone, "VisCullingParms")
        if parms == nil then
            parms = {}
            rawset(zone, "VisCullingParms", parms)
        end
        if type(parms) == "table" then
            rawset(parms, "EnableOnPC", false)
            changed[#changed + 1] = name
        else
            log("REFUSED: " .. name .. " VisCullingParms is not a table; unchanged")
        end
    end
end
if #changed > 0 then
    log("whole city drawn on single screen in " .. table.concat(changed, ", ") ..
        "; split screen keeps region culling")
end
)lua", "{}");
}

namespace {
void addTrafficPatch(mods::Index& index, float scale, bool moving) {
    if (scale == 0.f) return;
    char number[32]{};
    const auto locale = _create_locale(LC_NUMERIC, "C");
    if (!locale) return;
    const int length = _sprintf_s_l(number, sizeof(number), "%.9g", locale, static_cast<double>(scale));
    _free_locale(locale);
    if (length <= 0) return;
    index.addBuiltinPatch({"zonelist.lua", "contains:TrafficQuarterback"},
        moving ? "traffic_distance" : "parked_car_distance", R"lua(
local first, options, log, environment = ...
local function zonesFrom(root)
    if type(root) ~= "table" then return nil end
    local records = rawget(root, "Records")
    if type(records) == "table" and type(rawget(records, "Zones")) == "table" then
        return rawget(records, "Zones")
    end
    return nil
end
local zones = zonesFrom(first) or zonesFrom(rawget(environment, "ZoneList"))
if type(zones) ~= "table" then return end
local native = options.Moving and {
    RecycleInNearDistanceCars = 80, RecycleInFarDistanceCars = 150,
    RecycleOutNearDistanceCars = 150, RecycleOutFarDistanceCars = 165
} or {
    -- Keep the hidden recycle radius equal to the placement minimum so a
    -- parked car cannot immediately cycle back into the same offscreen spot.
    RecycleInNearDistanceParkedCars = 80, RecycleOutInvisibleDistanceParkedCars = 80,
    RecycleOutNearDistanceParkedCars = 200, RecycleOutFarDistanceParkedCars = 215,
    RecycleInFarDistanceParkedCars = 200
}
local kind = options.Moving and "moving cars" or "parked cars"
local changed = {}
for _, name in ipairs({"AVG_NYCity", "SPD_Master"}) do
    local zone = rawget(zones, name)
    if type(zone) == "table" and (not options.Moving or rawget(zone, "TrafficQuarterback") == true) then
        local own = false
        for key in pairs(native) do
            if rawget(zone, key) ~= nil then own = true end
        end
        if own then
            log("REFUSED: " .. name .. " already sets " ..
                (options.Moving and "moving-car" or "parked-car") .. " distances; unchanged")
        else
            for key, value in pairs(native) do rawset(zone, key, value * options.Scale) end
            changed[#changed + 1] = name
        end
    end
end
if #changed > 0 then
    log(kind .. " placed out to " .. tostring((options.Moving and 150 or 200) * options.Scale) .. " m in " ..
        table.concat(changed, ", "))
end
)lua", "{Scale=" + std::string(number, static_cast<std::size_t>(length)) +
        (moving ? ",Moving=true}" : ",Moving=false}"));
}
}

void addParkedCarDistance(mods::Index& index, float multiplier) {
    addTrafficPatch(index, clampPropDistance(multiplier), false);
}
void addTrafficDistance(mods::Index& index, float multiplier) {
    addTrafficPatch(index, clampTrafficDistance(multiplier), true);
}
}
