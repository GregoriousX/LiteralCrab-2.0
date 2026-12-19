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
local ids = options.toyBox and {"inc_tbgamemode_toybox"}
    or {"avengerszoneincludes", "guardianszoneincludes", "spidermanzoneincludes"}
for _, id in ipairs(ids) do
    local zone = groups[id]
    local files = type(zone) == "table" and zone.Files
    if type(files) == "table" then
        local seen = {}
        for _, item in ipairs(files) do
            if type(item) == "string" then seen[string.lower(item)] = true end
        end
        if not options.toyBox or seen["audio|rumpusvehicles.fev"] then
            local added = 0
            for _, bank in ipairs({"rumpusvehicles.fev", "rumpusvehicles.fev:spd_hovercar", "tomahawk.fev",
                    "steps.fev", "biped.fev", "melee.fev", "clothfoley.fev", "piratefoley.fev", "piratesword.fev"}) do
                if not seen["audio|" .. bank] then
                    files[#files + 1] = "Audio|" .. bank
                    added = added + 1
                end
            end
            if added > 0 then log("Requested " .. added .. " avatar sound groups in " .. id) end
        end
    end
end
)lua";

inline void addToyBoxCarAudio(mods::Index& index) {
    index.addBuiltinPatch({"toyboxdatamap.lua", "contains:inc_tbgamemode_toybox"},
        "toybox_car_audio", avatarAudioPatch, "{toyBox=true}");
}

inline void addVisitorAudio(mods::Index& index) {
    index.addBuiltinPatch({"avengersdatamap.lua", "guardiansdatamap.lua", "spidermandatamap.lua",
        "contains:avengerszoneincludes", "contains:guardianszoneincludes", "contains:spidermanzoneincludes"},
        "visitor_audio", avatarAudioPatch, "{}");
}
}
