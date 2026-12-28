// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/mod_index.hpp"

namespace crabe::di2 {
// Animation markers can refer to shared events outside the current avatar's
// Load list. Request them with the active zone, including the hovercar group
// for McQueen's engine and Tomahawk for Perry's hat launch.
inline constexpr char avatarAudioPatch[] = R"lua(
local first, options, log, env = ...
local map = type(first) == "table" and (first.DataMap or first) or env.DataMap
local groups = type(map) == "table" and map.Include
if type(groups) ~= "table" then return end
local function addBanks(record, id, banks, createFiles, requireRumpus)
    if type(record) ~= "table" then return end
    local files = record.Files
    if createFiles and files == nil then
        files = {}
        record.Files = files
    end
    if type(files) ~= "table" then return end
    local seen = {}
    for _, item in ipairs(files) do
        if type(item) == "string" then seen[string.lower(item)] = true end
    end
    if requireRumpus and not seen["audio|rumpusvehicles.fev"] then return end
    local added = 0
    for _, bank in ipairs(banks) do
        if not seen["audio|" .. bank] then
            files[#files + 1] = "Audio|" .. bank
            added = added + 1
        end
    end
    if added > 0 then log("Requested " .. added .. " avatar sound groups in " .. id) end
end
local shared = {"rumpusvehicles.fev", "rumpusvehicles.fev:spd_hovercar", "tomahawk.fev",
    "steps.fev", "biped.fev", "melee.fev", "clothfoley.fev", "piratefoley.fev", "piratesword.fev"}
if options.toyBox then
    addBanks(groups["inc_tbgamemode_toybox"], "inc_tbgamemode_toybox", shared, false, true)
    -- Every playable car includes vehicle_avatarcar.auto, so pinning engine, body, tire
    -- and car-weapon banks there keeps looping engines and car weapons working across zones.
    addBanks(groups["vehicle_avatarcar.auto"], "vehicle_avatarcar.auto",
        {"rumpusvehicles.fev", "rumpusvehicles.fev:spd_hovercar", "rumpuscarbody.fev",
         "surfacetype.fev", "weapons.fev"}, false, false)
else
    for _, id in ipairs({"avengerszoneincludes", "guardianszoneincludes", "spidermanzoneincludes",
            "inc_tbgamemode_defend", "inc_tbgamemode_dungeon"}) do
        addBanks(groups[id], id, shared, true, false)
    end
    -- Playset.toybox stays resident across Toy Box Game HUB/stage transitions, preventing
    -- zone unloads from dropping refcounts to zero and killing looping engine sounds.
    local playsets = type(map) == "table" and map.Playset
    if type(playsets) == "table" then
        addBanks(playsets["toybox"], "toybox", shared, false, false)
    end
end
)lua";

inline void addToyBoxCarAudio(mods::Index& index) {
    index.addBuiltinPatch({"toyboxdatamap.lua", "contains:inc_tbgamemode_toybox"},
        "toybox_car_audio", avatarAudioPatch, "{toyBox=true}");
}

inline void addVisitorAudio(mods::Index& index) {
    index.addBuiltinPatch({"avengersdatamap.lua", "guardiansdatamap.lua", "spidermandatamap.lua", "toyboxdatamap.lua",
        "contains:avengerszoneincludes", "contains:guardianszoneincludes", "contains:spidermanzoneincludes",
        "contains:inc_tbgamemode_defend"},
        "visitor_audio", avatarAudioPatch, "{}");
}
}
