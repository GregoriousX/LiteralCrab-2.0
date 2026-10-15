-- Example only: target a real DI2 chunk in mod.ini before enabling.
local result, options, log, environment = ...
log("loaded " .. options.Label)
-- Modify result or a known table in environment after checking its type.
