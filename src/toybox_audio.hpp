// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mods/mod_index.hpp"

namespace crabe::di2 {
inline void addToyBoxCarAudio(mods::Index& index) {
    // The standard McQueen engine lives in a separate FMOD root group normally
    // requested by the S.H.I.E.L.D. hovercar. Keep it resident with Toy Box vehicles.
    index.addBuiltinPatch({"toyboxdatamap.lua", "contains:inc_tbgamemode_toybox"},
        "toybox_car_audio", R"lua(
local first, _, log, env = ...
local map = type(first) == "table" and (first.DataMap or first) or env.DataMap
local groups = type(map) == "table" and map.Include
local toy = type(groups) == "table" and groups.inc_tbgamemode_toybox
local files = type(toy) == "table" and toy.Files
if type(files) ~= "table" then return end
local bank = "audio|rumpusvehicles.fev"
local group = bank .. ":spd_hovercar"
local found = false
for _, item in ipairs(files) do
    if type(item) == "string" then
        local key = string.lower(item)
        if key == group then return end
        if key == bank then found = true end
    end
end
if found then
    files[#files + 1] = "Audio|rumpusvehicles.fev:spd_hovercar"
    log("Requested spd_hovercar for av_mcqueen_engine in Toy Box")
end
)lua", "{}");
}
}
