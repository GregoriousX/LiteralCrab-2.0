// SPDX-License-Identifier: GPL-3.0-only
#include "character_freedom_data.hpp"
#include "character_avatar_types.hpp"

namespace crabe::di2 {
namespace {
    constexpr std::string_view customizationPatch = R"lua(
local first, options, log, environment = ...
local data = type(first)=='table' and first or rawget(environment,'Data')
if type(data)~='table' or data.Type~='Customization' or type(data.Databases)~='table' then return end
local target
for _,db in ipairs(data.Databases) do
    if type(db)=='table' and db.DBName=='Avatar' then
        if target then log('REFUSED: multiple Avatar customization databases'); return end
        target=db
    end
end
if not target or target.Type~='Customization' or target.Version~=0.3 or type(target.Records)~='table' then return end
if not (LiteralCrab.has('CharacterCustomization') and LiteralCrab.has('CommitCharacterCustomization') and
        LiteralCrab.has('OwnsCharacterCustomization')) then
    log('UNAVAILABLE: installed visitor customization data'); return
end
local kinds={'Prebuilt','Items','Materials'}
local tags={Categories='C',Prebuilt='P',Items='I',Materials='M'}
local function uid(value) return type(value)=='number' and value>0 and value<=2147483647 and value==math.floor(value) end
local function rowsValid(rows)
    if type(rows)~='table' then return false end
    local count=#rows
    if count>4096 then return false end
    for key,row in pairs(rows) do
        if type(key)~='number' or key<1 or key>count or key~=math.floor(key) or
           type(row)~='table' or not uid(row.UID) or type(row.name)~='string' or row.name=='' then return false end
    end
    for i=1,count do if type(rows[i])~='table' then return false end end
    return true
end
-- Core owns the supplement for the process lifetime. Later native packages must
-- not register its UIDs again: their unload would remove the persistent UID map.
if target.ID~=2 then
    local replacements,removed={},0
    for _,kind in ipairs({'Categories','Prebuilt','Items','Materials'}) do
        local rows=target.Records[kind]
        if rows~=nil then
            if not rowsValid(rows) then log('REFUSED: invalid Avatar customization rows'); return end
            local kept={}
            for _,row in ipairs(rows) do
                if LiteralCrab.OwnsCharacterCustomization(tags[kind],row.UID) then removed=removed+1
                else kept[#kept+1]=row end
            end
            replacements[kind]=kept
        end
    end
    if removed>0 then
        for kind,rows in pairs(replacements) do rawset(target.Records,kind,rows) end
        log('APPLIED: '..removed..' persistent visitor customization duplicates omitted; native package ID retained')
    end
    return
end
local function original(package,id)
    local chunk=LiteralCrab.CharacterCustomization(package)
    if type(chunk)~='function' then return nil end
    local isolated={}; setfenv(chunk,isolated)
    if not pcall(chunk) then return nil end
    local root=rawget(isolated,'Data')
    if type(root)~='table' or root.Type~='Customization' or type(root.Databases)~='table' then return nil end
    local found
    for _,db in ipairs(root.Databases) do
        if type(db)=='table' and db.DBName=='Avatar' then
            if found or db.ID~=id or db.Version~=0.3 or db.Type~='Customization' or type(db.Records)~='table' then return nil end
            found=db
        end
    end
    return found
end
local baseline=original('core',2)
if not baseline then log('REFUSED: invalid original Core customization'); return end
local index,prebuiltNames,planned,ownership,owned={},{},{},{},{}
for _,kind in ipairs(kinds) do
    local rows=target.Records[kind]
    if not rowsValid(rows) or not rowsValid(baseline.Records[kind]) then log('REFUSED: invalid Core Avatar customization rows'); return end
    index[kind],planned[kind],owned[kind]={},{},{}
    for _,row in ipairs(rows) do
        if index[kind][row.UID] or (kind=='Prebuilt' and prebuiltNames[row.name]) then
            log('REFUSED: conflicting Core customization identifiers'); return
        end
        index[kind][row.UID]=row; planned[kind][#planned[kind]+1]=row
        ownership[#ownership+1]=tags[kind]..':'..tostring(row.UID); owned[kind][row.UID]=true
        if kind=='Prebuilt' then prebuiltNames[row.name]=row.UID end
    end
    for _,row in ipairs(baseline.Records[kind]) do
        local live=index[kind][row.UID]
        if not live or live.name~=row.name then log('REFUSED: Core customization baseline was replaced'); return end
    end
end
local categories={}
if not rowsValid(target.Records.Categories) then log('REFUSED: missing Avatar customization categories'); return end
for _,row in ipairs(target.Records.Categories) do
    if categories[row.UID] then log('REFUSED: conflicting Avatar customization categories'); return end
    categories[row.UID]=row
    ownership[#ownership+1]='C:'..tostring(row.UID)
end
local added=0
local packages={{'cars',62},{'incredibles',107},{'loneranger',47},{'monsters',77},
    {'pirates',92},{'toybox',17},{'toystory',32}}
local additions={Prebuilt={},Items={},Materials={}}
for _,package in ipairs(packages) do
    local source=original(package[1],package[2])
    if not source then log('REFUSED: invalid original visitor customization'); return end
    for _,kind in ipairs(kinds) do
        local rows=source.Records[kind] or {}
        if not rowsValid(rows) then log('REFUSED: invalid original visitor customization rows'); return end
        for _,row in ipairs(rows) do
            local previous=index[kind][row.UID]
            if (previous and previous.name~=row.name) or
               (kind=='Prebuilt' and prebuiltNames[row.name] and prebuiltNames[row.name]~=row.UID) then
                log('REFUSED: conflicting visitor customization identifiers'); return
            end
            if not owned[kind][row.UID] then
                ownership[#ownership+1]=tags[kind]..':'..tostring(row.UID); owned[kind][row.UID]=true
            end
            if not previous then
                index[kind][row.UID]=row; planned[kind][#planned[kind]+1]=row
                additions[kind][#additions[kind]+1]=row; added=added+1
                if kind=='Prebuilt' then prebuiltNames[row.name]=row.UID end
            end
        end
    end
end
-- Check the original visitor dependency closure before publishing any rows.
for _,row in ipairs(additions.Prebuilt) do
    if type(row.groups)~='table' then log('REFUSED: missing customization groups'); return end
    for _,group in ipairs(row.groups) do
        if type(group)~='table' or not categories[group[1]] or not index.Items[group[2]] or
           (group[3]~=nil and group[3]~=-1) then log('REFUSED: unresolved customization group'); return end
    end
end
for _,row in ipairs(additions.Items) do
    if type(row.categories)~='table' or not categories[row.groupCategoryID] then
        log('REFUSED: unresolved customization category'); return
    end
    for _,category in ipairs(row.categories) do
        if not categories[category] then log('REFUSED: unresolved customization category'); return end
    end
    if row.materialUID and row.materialUID~=-1 and not index.Materials[row.materialUID] then
        log('REFUSED: unresolved customization material'); return
    end
    for _,field in ipairs({'pieceUID','locatorID','defaultColorUID','colorSetUID'}) do
        if row[field]~=nil and row[field]~=-1 then log('REFUSED: unsupported visitor customization dependency'); return end
    end
end
for _,row in ipairs(additions.Materials) do
    if type(row.setName)~='string' or row.setName=='' then log('REFUSED: invalid customization material set'); return end
end
if not LiteralCrab.CommitCharacterCustomization(table.concat(ownership,',')) then
    log('REFUSED: visitor customization ownership could not be committed'); return
end
for _,kind in ipairs(kinds) do rawset(target.Records,kind,planned[kind]) end
log('APPLIED: '..added..' missing visitor customization records; Core ownership and native identifiers retained')
)lua";

    constexpr std::string_view munitionPatch = R"lua(
local first, options, log, environment = ...
local target = rawget(environment, "MunitionsTable")
if type(target) ~= "table" then return end
local dynamic = rawget(target, "DynamicProjectile")
if type(dynamic) ~= "table" then return end
-- Core must keep its persistent package ownership separate. These are native
-- records of the supported story/Toy Box packages, including anonymous bytecode.
if not (rawget(dynamic, "DYNPRJ_AVG_THOR_HAMMER_PHYSICS") or
        rawget(dynamic, "DYNPRJ_GOG_GAMORA_GUNSHOT") or
        rawget(dynamic, "DYNPRJ_SPD_SPIDERWEBBOLT_PHYSICS") or
        rawget(dynamic, "DYNPRJ_PNF_PERRY_HAT_PHYSICS")) then return end
if not LiteralCrab.has("CharacterMunitions") then
    log("UNAVAILABLE: installed Toy Box munition data"); return
end
local chunk = LiteralCrab.CharacterMunitions()
if type(chunk) ~= "function" then return end
local isolated = {}
setfenv(chunk, isolated)
local ok = pcall(chunk)
local source = rawget(isolated, "MunitionsTable")
if not ok or type(source) ~= "table" then log("REFUSED: invalid original munition table"); return end
-- Add missing rows to the existing package, never a second overlapping native
-- package. The original native unload owns every row added here.
local names = {}
for _, entries in pairs(target) do
    if type(entries) == "table" then for name in pairs(entries) do names[name] = true end end
end
for kind, entries in pairs(source) do
    local existing = rawget(target, kind)
    if type(entries) ~= "table" or (existing ~= nil and type(existing) ~= "table") then
        log("REFUSED: incompatible munition categories"); return
    end
end
local added = 0
for kind, entries in pairs(source) do
    local existing = rawget(target, kind)
    if existing == nil then existing = {}; rawset(target, kind, existing) end
    for name, row in pairs(entries) do
        if not names[name] then
            rawset(existing, name, row); names[name] = true; added = added + 1
        end
    end
end
log("APPLIED: " .. added .. " missing native Toy Box munition records; existing rows retained")
)lua";

    // Loaded before DNA initialization: otherwise an unknown visitor mask falls back
    // to Actor and Players::SetAvatar rejects it. Keep category/ability memberships
    // native, and restore them in each package after the previous package unloads.
    constexpr std::string_view actorTypesPatch = R"lua(
local first, options, log, environment = ...
local data = type(first) == "table" and first or rawget(environment, "Data")
if type(data) ~= "table" then return end
local packages = {Core=true, ToyBox=true, Avengers=true, Guardians=true, SpiderMan=true}
if not packages[rawget(data, "Package")] then return end
local sets = rawget(data, "Sets")
if type(sets) ~= "table" then return end
local target
for _, row in ipairs(sets) do
    if type(row) == "table" and rawget(row, "set") == "ActorType" then target = row; break end
end
if not target then return end
local names, uids = {}, {}
-- Validate the entire merge before mutating the game's table. A modified database
-- with conflicting identifiers must retain its original definitions.
for _, kind in ipairs({"masks", "filters", "metafilters"}) do
    local rows = rawget(target, kind)
    if rows ~= nil and type(rows) ~= "table" then log("REFUSED: invalid ActorType rows"); return end
    for _, row in ipairs(rows or {}) do
        local key = kind == "masks" and "mask" or "filter"
        local name = type(row) == "table" and rawget(row, key)
        local uid = type(row) == "table" and rawget(row, "UID")
        if type(name) ~= "string" or type(uid) ~= "number" or
           (kind ~= "masks" and type(rawget(row, "desc")) ~= "string") or
           (names[name] and names[name].UID ~= uid) or (uids[uid] and uids[uid] ~= name) then
            log("REFUSED: conflicting ActorType identifiers"); return
        end
        names[name], uids[uid] = row, name
    end
end
for _, kind in ipairs({"masks", "filters", "metafilters"}) do
    for _, row in ipairs(schema[kind]) do
        local name = row.mask or row.filter
        local existing = names[name]
        if (existing and (existing.UID ~= row.UID or (existing.mask ~= nil) ~= (row.mask ~= nil))) or
           (uids[row.UID] and uids[row.UID] ~= name) then
            log("REFUSED: incompatible avatar ActorType identifiers"); return
        end
    end
end
local added, expanded = 0, 0
for _, kind in ipairs({"masks", "filters", "metafilters"}) do
    local rows = rawget(target, kind)
    if rows == nil then rows = {}; rawset(target, kind, rows) end
    for _, row in ipairs(schema[kind]) do
        local name = row.mask or row.filter
        local existing = names[name]
        if not existing then
            existing = {}
            for key, value in pairs(row) do existing[key] = value end
            rows[#rows+1], names[name] = existing, existing
            if kind == "masks" then added = added + 1 end
        elseif row.desc then
            local description, present = existing.desc, {}
            for word in string.gmatch(description, "[^|]+") do present[word] = true end
            local additions = {}
            for word in string.gmatch(row.desc, "[^|]+") do
                if not present[word] then additions[#additions+1] = word; present[word] = true end
            end
            if #additions > 0 then
                existing.desc = (#description > 0 and description .. "|" or "") .. table.concat(additions, "|")
                expanded = expanded + 1
            end
        end
    end
end
log("APPLIED: " .. data.Package .. " avatar ActorTypes; " .. added .. " masks added, " .. expanded .. " categories expanded")
)lua";

    constexpr std::string_view actorPatch = R"lua(
local first, options, log, environment = ...
local function recordsFrom(value)
    if type(value) ~= "table" or rawget(value, "Type") ~= "ActorList" then return nil end
    local records = rawget(value, "Records")
    if type(records) ~= "table" then return nil end
    return records
end
local records = recordsFrom(first) or recordsFrom(rawget(environment, "Data"))
if not records then return end
if type(options) ~= "table" or type(options.Playset) ~= "string" then return end
if not LiteralCrab.has("RegisterPlaysetAvatars") then
    log("UNAVAILABLE: character ownership adapter")
    return
end
local count = 0
for _, actor in pairs(records) do
    -- Playable cars are Vehicle/AvatarCar records. Without ownership they would take
    -- the Cars playset's _PS form in a story playset instead of their Toy Box form.
    local kind = type(actor) == "table" and rawget(actor, "Type")
    local playable = kind == "Avatar" or (kind == "Vehicle" and rawget(actor, "SubType") == "AvatarCar")
    if playable and type(rawget(actor, "Name")) == "string" then
        LiteralCrab.RegisterPlaysetAvatars(options.Playset, rawget(actor, "Name"))
        count = count + 1
    end
end
if count > 0 then
    log("APPLIED: registered " .. count .. " " .. options.Playset .. " avatar variants")
end
)lua";

    constexpr std::string_view playsetPatch = R"lua(
local first, options, log, environment = ...
local function sectionFrom(root, key)
    if type(root) ~= "table" then return nil end
    local records = rawget(root, "Records")
    if type(records) == "table" and type(rawget(records, key)) == "table" then
        return rawget(records, key)
    end
    if type(rawget(root, key)) == "table" then return rawget(root, key) end
    local zone = rawget(root, "ZoneList")
    if type(zone) == "table" and zone ~= root then
        local nested = rawget(zone, "Records")
        if type(nested) == "table" and type(rawget(nested, key)) == "table" then
            return rawget(nested, key)
        end
    end
    return nil
end
local properties = sectionFrom(first, "PlaysetProperties") or sectionFrom(environment, "PlaysetProperties") or
    sectionFrom(rawget(environment, "ZoneList"), "PlaysetProperties")
if type(properties) == "table" then
    local changed = 0
    for _, record in pairs(properties) do
        if type(record) == "table" and rawget(record, "PlaysetUniqueID") ~= nil then
            -- TeamColors also tests WantToyBoxFX. Preserve the native hidden-team
            -- appearance when enabling visitor effects in a story playset; worlds
            -- which already requested Toy Box FX retain their own team-color policy.
            if rawget(record, "WantToyBoxFX") ~= true then
                rawset(record, "HideTeamColors", true)
            end
            rawset(record, "WantToyBoxFX", true)
            rawset(record, "WantBloatFX", true)
            changed = changed + 1
        end
    end
    if changed > 0 then
        log("APPLIED: " .. changed .. " play sets enable Toy Box and motion FX")
    end
end
local zones = sectionFrom(first, "Zones") or sectionFrom(environment, "Zones") or
    sectionFrom(rawget(environment, "ZoneList"), "Zones")
if type(zones) == "table" then
    local cars = 0
    for _, record in pairs(zones) do
        if type(record) == "table" and rawget(record, "AllowCars") == false and
           (rawget(record, "MetaGame_Crawl") == true or rawget(record, "MetaGame_Defend") == true) then
            rawset(record, "AllowCars", true)
            cars = cars + 1
        end
    end
    if cars > 0 then
        log("APPLIED: " .. cars .. " Toy Box Game zones allow playable cars")
    end
end
)lua";

    // avatartools is requested by name because the Toy Box dependency map defines
    // that group. Pin the installed Core Avatar database in the core zone so its
    // supplemented records outlive individual playsets. Cho files still come only
    // from registered actors in this same chunk.
    constexpr std::string_view preloadPatch = R"lua(
local first, options, log, environment = ...
local function mapFrom(root)
    if type(root) ~= "table" then return nil end
    if type(rawget(root, "Playset")) == "table" or type(rawget(root, "Include")) == "table" or
       type(rawget(root, "Actor")) == "table" then
        return root
    end
    local nested = rawget(root, "DataMap")
    if type(nested) == "table" then return nested end
    return nil
end
local map = mapFrom(first) or mapFrom(rawget(environment, "DataMap")) or mapFrom(environment)
if type(map) ~= "table" then return end
local zones=rawget(map,'Zone')
local core=type(zones)=='table' and rawget(zones,'_core_') or nil
if type(core)=='table' and LiteralCrab.has('CharacterCustomization') then
    local files=rawget(core,'Files')
    if type(files)=='table' then
        local name='GameDB|gamedb/core/cust_avatar__lua.lua|1|cust'
        local found=false
        for _,file in ipairs(files) do if file==name then found=true; break end end
        if not found then files[#files+1]=name end
        log('APPLIED: Core Avatar customization retained across playset changes')
    end
end
local groups = rawget(map, "Include")
local actors = rawget(map, "Actor")
if type(groups) ~= "table" or type(actors) ~= "table" then return end
if not LiteralCrab.has("IsRegisteredAvatar") then return end
local files, seen, visited = {}, {}, {}
local function collect(group, name)
    if type(group) ~= "string" or type(name) ~= "string" then return end
    local key = group .. "|" .. name
    if visited[key] then return end
    visited[key] = true
    local records = rawget(map, group)
    local record = type(records) == "table" and rawget(records, name) or nil
    if type(record) ~= "table" then return end
    local listed = rawget(record, "Files")
    if type(listed) == "table" then
        for index = 1, #listed do
            local file = listed[index]
            if type(file) == "string" and string.lower(string.sub(file, 1, 4)) == "cho|" then
                local canonical = string.lower(file)
                if not seen[canonical] then
                    files[#files + 1] = file
                    seen[canonical] = true
                end
            end
        end
    end
    local dependencies = rawget(record, "Includes")
    if type(dependencies) == "table" then
        for index = 1, #dependencies do
            local dependency = dependencies[index]
            if type(dependency) == "string" then
                local child, kind = string.match(dependency, "^([^|]+)|([^|]+)")
                if child and (kind == "Include" or kind == "Actor") then collect(kind, child) end
            end
        end
    end
end
for name in pairs(actors) do
    if type(name) == "string" and LiteralCrab.IsRegisteredAvatar(name) then collect("Actor", name) end
end
collect("Include", "avatartools")
collect("Include", "avatar.auto")
local isToyBox = type(rawget(actors, "tb_donaldduck")) == "table"
-- Core and Toy Box define distinct groups. Only story playsets request their files.
local groupName = isToyBox and "literalcrab_toybox_avatar_fx" or "literalcrab_avatar_fx"
if #files > 0 then
    rawset(groups, groupName, {Files = files})
    log("APPLIED: defined " .. groupName .. " with " .. #files .. " choreographies for story playsets")
end
)lua";

    constexpr std::string_view storyPreloadPatch = R"lua(
local first, _, log, env = ...
local map = type(first) == "table" and (first.DataMap or first) or env.DataMap
local playsets = type(map) == "table" and rawget(map, "Playset")
if type(playsets) ~= "table" then return end
local function addInclude(record, name)
    local includes = rawget(record, "Includes")
    if type(includes) ~= "table" then
        includes = {}
        rawset(record, "Includes", includes)
    end
    for index = 1, #includes do
        if includes[index] == name then return end
    end
    includes[#includes + 1] = name
end
-- The shared _loadforallplaysets_ record also runs in Toy Box.
for _, name in ipairs({"avengers", "guardians", "spiderman"}) do
    local record = rawget(playsets, name)
    if type(record) == "table" then
        addInclude(record, "avatartools|Include")
        addInclude(record, "literalcrab_avatar_fx|Include")
        addInclude(record, "avatar.auto|Include")
        addInclude(record, "literalcrab_toybox_avatar_fx|Include")
        log("APPLIED: visitor preloads linked to " .. name)
    end
end
-- Two story maps hold an unfinished copy of a Toy Box figure's row, without its skill tree, tools
-- and attacks. With the maps of every world loaded at once the game finds that copy first, so the
-- figure has an empty skill tree. Without the copy it finds the complete Toy Box row.
local actors = rawget(map, "Actor")
if type(actors) == "table" then
    for _, name in ipairs({"avg_loki", "spd_greengoblin"}) do
        local row = rawget(actors, name)
        local files = type(row) == "table" and rawget(row, "Files")
        if type(files) == "table" and type(rawget(actors, name .. "_ps")) == "table" then
            local complete = false
            for index = 1, #files do
                if type(files[index]) == "string" and string.find(string.lower(files[index]), "|progression", 1, true) then complete = true end
            end
            if not complete then
                rawset(actors, name, nil)
                log("APPLIED: incomplete preload row of " .. name .. " removed; the Toy Box row is used")
            end
        end
    end
end
)lua";

    // Story-playset vehicle pads only act for avatars with a SummonMount gadget.
    // Marvel avatars carry one; Toy Box avatar DNA omits it. Add the same native
    // definition to registered biped visitors; the pad HUD keeps native locks.
    constexpr std::string_view mountPatch = R"lua(
local first, options, log, environment = ...
local dna = type(first) == "table" and first or rawget(environment, "DNA")
local gadgets = type(dna) == "table" and rawget(dna, "AgentGadgets")
if type(gadgets) ~= "table" or type(rawget(gadgets, "Avatar")) ~= "table" or
   type(rawget(gadgets, "Rider")) ~= "table" or type(rawget(gadgets, "Identification")) ~= "table" then return end
if rawget(gadgets, "SummonMount") ~= nil then return end
if not LiteralCrab.has("IsRegisteredAvatar") then return end
local identity = rawget(gadgets, "Identification")
local name = rawget(identity, "Name")
if type(name) ~= "string" or not LiteralCrab.IsRegisteredAvatar(string.lower(name)) then return end
rawset(gadgets, "SummonMount", {
    Mounts = {
        {Lock = "RC_IN_MRINC_CAR", CreationKey = "IN_MRINC_CAR"},
        {Lock = "RC_INC_MrInc_SportsCar", CreationKey = "INC_MrInc_SportsCar"},
    },
    TypedMounts = {
        IN_HelicopterHitchingPost = {
            {Lock = "RC_TOY_SUPER_HERO_HELICOPTER", CreationKey = "INC_Helicopter_Bomb"},
        },
    },
})
log("APPLIED: " .. name .. " can use story-playset vehicle pads; native locks retained")
)lua";

    // Suppress only the UI playset filter, in the original method's own environment.
    // Clear a remembered playset filter on entry; retain subsequent user filter choices.
    // Native catalogue, avatar validity and lock checks remain in the stock methods.
    constexpr std::string_view collectionPatch = R"lua(
local first, options, log, environment = ...
local reader = first
if type(reader) ~= "table" then reader = rawget(environment, "VirtualReader") end
if type(reader) ~= "table" then return end
local original = rawget(reader, "BuildCharacterList")
if type(original) ~= "function" then return end
local function windowsPlayset(method)
    local env = getfenv(method)
    local host, ask = env.platform, env.UI_IsWorldAPlayset
    return (host == "TARGET_WIN32" or host == "TARGET_WIN8") and type(ask) == "function" and ask()
end
local function withoutFilter(method, self, ...)
    local env = getfenv(method)
    local host, ask = env.platform, env.UI_IsWorldAPlayset
    if (host ~= "TARGET_WIN32" and host ~= "TARGET_WIN8") or type(ask) ~= "function" then
        return method(self, ...)
    end
    local answered = false
    local function once()
        if not answered then answered = true; return false end
        return ask()
    end
    setfenv(method, setmetatable({UI_IsWorldAPlayset = once}, {__index = env, __newindex = env}))
    local ok, a, b, c, d = pcall(method, self, ...)
    setfenv(method, env)
    if not ok then error(a, 0) end
    return a, b, c, d
end
local builds = 0
rawset(reader, "BuildCharacterList", function(self, ...)
    if windowsPlayset(original) then
        if not rawget(self, "literalCrabCharacterFilterOpened") then
            self.curCharFilter = "All_Characters"
            rawset(self, "literalCrabCharacterFilterOpened", true)
        end
    else
        rawset(self, "literalCrabCharacterFilterOpened", nil)
    end
    local a, b, c, d = withoutFilter(original, self, ...)
    if builds < 8 then
        builds = builds + 1
        local rows = self.AvailableAvatarData
        log("LISTED: My Collection filter=" .. tostring(self.curCharFilter) ..
            "; avatars=" .. (type(rows) == "table" and #rows or 0))
    end
    return a, b, c, d
end)
local enter = rawget(reader, "onEnter")
if type(enter) == "function" then
    rawset(reader, "onEnter", function(self, ...)
        rawset(self, "literalCrabCharacterFilterOpened", nil)
        return enter(self, ...)
    end)
end
local filter = rawget(reader, "GetCurrentFilter")
if type(filter) == "function" then
    rawset(reader, "GetCurrentFilter", function(self, ...)
        return withoutFilter(filter, self, ...)
    end)
end
log("APPLIED: My Collection uses the All Characters list inside a playset")
)lua";
}

void addCharacterFreedomPatches(mods::Index& index) {
    index.addBuiltinPatch({"cust__lua.lua", "cust_avatar__lua.lua", "contains:Customization"},
        "character_customization", std::string(customizationPatch), "{}");
    index.addBuiltinPatch({"munitions_avengers.lua", "munitions_guardians.lua", "munitions_spiderman.lua",
        "munitions_toybox.lua", "contains:MunitionsTable"}, "character_munitions", std::string(munitionPatch), "{}");
    index.addBuiltinPatch({"bitmasks.lua", "contains:PlayerControllable"}, "character_actor_types",
        "local schema=" + std::string(avatarTypeSchema) + "\n" + std::string(actorTypesPatch), "{}");
    const std::string actors(actorPatch);
    struct Home { const char* file; const char* marker; const char* playset; const char* label; };
    const Home homes[] = {
        {"avengers_actors.lua", "contains:avg_blackwidow_ps", "Avengers", "character_avengers"},
        {"guardians_actors.lua", "contains:gog_starlord_ps", "Guardians", "character_guardians"},
        {"spiderman_actors.lua", "contains:spd_spiderman_ps", "SpiderMan", "character_spiderman"},
        {"toybox_actors.lua", "contains:av_cars_francesco", "ToyBox", "character_toybox"},
    };
    for (const auto& home : homes)
        index.addBuiltinPatch({home.file, home.marker}, home.label, actors,
            std::string("{Playset=\"") + home.playset + "\"}");
    index.addBuiltinPatch({"zonelist.lua", "contains:PlaysetProperties"}, "character_playsets",
        std::string(playsetPatch), "{}");
    index.addBuiltinPatch({"coredatamap.lua", "toyboxdatamap.lua", "contains:_loadforallplaysets_",
        "contains:tb_donaldduck.avatar.btx"},
        "character_preloads", std::string(preloadPatch), "{}");
    index.addBuiltinPatch({"avengersdatamap.lua", "guardiansdatamap.lua", "spidermandatamap.lua",
        "contains:Cho|celeb_avengers", "contains:Cho|celeb_guardians", "contains:Cho|celeb_spiderman"},
        "character_preloads", std::string(storyPreloadPatch), "{}");
    // Toy Box visitor avatar DNA, by file name and, for unnamed chunks, by content.
    index.addBuiltinPatch({
        "al_aladdin.dnax", "al_aladdin_princeali.dnax", "al_jasmine.dnax", "bhs_baymax.dnax",
        "bhs_baymax_markone.dnax", "bhs_hiro.dnax", "brv_merida.dnax", "fro_anna.dnax", "fro_elsa.dnax",
        "inc_bob.dnax", "inc_bob_glorydays.dnax", "inc_bob_infinite.dnax", "inc_dash.dnax", "inc_helen.dnax",
        "inc_syndrome.dnax", "inc_violet.dnax", "las_stitch.dnax", "lr_loneranger.dnax",
        "lr_loneranger_infinite.dnax", "lr_tonto.dnax", "mal_maleficent.dnax", "mu_mike.dnax",
        "mu_randall.dnax", "mu_sullivan.dnax", "mu_sullivan_infinite.dnax", "nbc_jackskellington.dnax",
        "nbc_jackskellington_sandyclaws.dnax", "pir_barbossa.dnax", "pir_davyjones.dnax",
        "pir_jacksparrow.dnax", "pir_jacksparrow_cursed.dnax", "pir_jacksparrow_infinite.dnax",
        "pnf_perry.dnax", "pnf_perry_infinite.dnax", "pnf_phineas.dnax", "tan_rapunzel.dnax",
        "tb_donaldduck.dnax", "tb_donaldduck_threemusketeer.dnax", "tb_mickeymouse.dnax",
        "tb_mickeymouse_infinite.dnax", "tb_tinkerbell.dnax", "trn_clu.dnax", "trn_quorra.dnax",
        "trn_sam.dnax", "ts_buzz.dnax", "ts_buzz_glow.dnax", "ts_buzz_infinite.dnax", "ts_jessie.dnax",
        "ts_jessie_glow.dnax", "ts_woody.dnax", "ts_woody_glow.dnax", "ts_zurg.dnax", "wr_ralph.dnax",
        "wr_vanellope.dnax",
        "contains:AvatarInteractionHud"},
        "character_mounts", std::string(mountPatch), "{}");
    index.addBuiltinPatch({"presentation/virtualreader.lua"}, "character_collection",
        std::string(collectionPatch), "{}");
}
}
