// SPDX-License-Identifier: GPL-3.0-only
#include "toybox_limits.hpp"
#include <cmath>
#include <cstdio>
#include <locale.h>
#include <string>

namespace crabe::di2 {
void addToyBoxLimits(mods::Index& index, double scale) {
    if (!std::isfinite(scale) || scale <= 1 || scale > 4) return;
    char number[32]{};
    const auto locale = _create_locale(LC_NUMERIC, "C");
    if (!locale) return;
    const int length = _sprintf_s_l(number, sizeof(number), "%.17g", locale, scale);
    _free_locale(locale);
    if (length <= 0) return;
    // Change the shipped limit table, never per-toy costs or physical memory allocations.
    // Validate every field before writing any, including changes made by another mod.
    index.addBuiltinPatch({"toyboxstats_limits.lua", "contains:ToyBoxLimits"}, "ToyBoxLimits", R"lua(
local _, options, log, environment = ...
local limits = rawget(environment, "ToyBoxLimits")
if type(limits) ~= "table" then
    log("REFUSED: ToyBoxLimits table missing; data unchanged")
    return
end
local keys = {"SystemRam", "GPUSkinHeap", "GPURam", "AnimationHeaders",
              "GraphicsPrims", "Performance", "Network"}
local values = {}
for i, key in ipairs(keys) do
    local value = rawget(limits, key)
    if type(value) ~= "number" or value ~= value or value <= 0 or
       value > 2147483647 / options.Scale or value ~= math.floor(value) then
        log("REFUSED: invalid or overflowing " .. key .. "; data unchanged")
        return
    end
    values[i] = math.floor(value * options.Scale)
end
for i, key in ipairs(keys) do rawset(limits, key, values[i]) end
log("limit thresholds scaled by " .. tostring(options.Scale) ..
    "; physical memory and per-toy costs unchanged")
)lua", "{Scale=" + std::string(number, static_cast<std::size_t>(length)) + "}");
}
}
