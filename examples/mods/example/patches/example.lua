local _, options, log, environment = ...
local limits = rawget(environment, "ToyBoxLimits")
if type(limits) == "table" and type(limits.SystemRam) == "number" then
    log(options.Label .. " SystemRam=" .. tostring(limits.SystemRam))
end
