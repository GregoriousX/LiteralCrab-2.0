// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string_view>
namespace crabe::di2 {
inline constexpr std::string_view toyBoxShareMenuPatch = R"lua(
local menu, _, log = ...
if not LiteralCrab.has("ToyBoxes") then return end
if type(menu) ~= "table" or type(menu.GetItems) ~= "function" then
    log("FALLBACK: Toy Box menu not found; Toy Box Share has no entry")
    return
end
if menu.literalCrabToyBoxShare then return end
menu.literalCrabToyBoxShare = true
local getItems = menu.GetItems
menu.GetItems = function(self, ...)
    local items = getItems(self, ...)
    if type(items) == "string" and not string.find(items, "Scn_UGC_Title", 1, true) then
        items = items == "" and "Scn_UGC_Title" or items .. ",Scn_UGC_Title"
    end
    return items
end
local selectItem = menu.SelectItem
if type(selectItem) == "function" then
    menu.SelectItem = function(self, item, ...)
        if item == "Scn_UGC_Title" then
            SaveLoad_SetPlaysetFilter("ToyBox", -1)
            return self:AddScreen({screenName="UGCTarget", playerNum=self.InstanceData.playerNum,
                dataProvider={literalCrabToyBoxes=true}})
        end
        return selectItem(self, item, ...)
    end
end
log("APPLIED: Toy Box Share entry in the Toy Box menu")
)lua";

inline constexpr std::string_view toyBoxSharePlaysetPatch = R"lua(
local menu, _, log = ...
if not LiteralCrab.has("ToyBoxes") then return end
if type(menu) ~= "table" or type(menu.BuildList) ~= "function" or type(menu.SelectItem) ~= "function" then
    log("FALLBACK: DI2 Toy Box submenu ABI differs") return
end
if menu.literalCrabToyBoxShare then return end
menu.literalCrabToyBoxShare = true
local buildList, selectItem = menu.BuildList, menu.SelectItem
menu.BuildList = function(self, ...)
    buildList(self, ...)
    if self.worldFilter == "ToyBox" then
        for _, item in ipairs(self.listData or {}) do
            if item.id == "Scn_UGC_Title" then return end
        end
        self:AddListButton("Scn_UGC_Title")
    end
end
menu.SelectItem = function(self, item, ...)
    local entry = self.listData and self.listData[tonumber(item)]
    if entry and entry.id == "Scn_UGC_Title" and not self.cloudLoadStarted then
        SaveLoad_SetPlaysetFilter("ToyBox", -1)
        return self:AddScreen({screenName="UGCTarget", playerNum=self.InstanceData.playerNum,
            dataProvider={literalCrabToyBoxes=true}})
    end
    return selectItem(self, item, ...)
end
log("APPLIED: Toy Box Share entry in DI2 PlaysetSelectMenu")
)lua";

inline constexpr std::string_view toyBoxShareCategoriesPatch = R"lua(
local menu, _, log = ...
if not LiteralCrab.has("ToyBoxes") then return end
if type(menu) ~= "table" or type(menu.Initialize) ~= "function" or type(menu.CheckOnline) ~= "function" or
    type(menu.SelectItem) ~= "function" then
    log("FALLBACK: DI2 catalogue categories ABI differs") return
end
if menu.literalCrabToyBoxShare then return end
menu.literalCrabToyBoxShare = true
local initialize, checkOnline, selectItem = menu.Initialize, menu.CheckOnline, menu.SelectItem
local function enabled(self)
    local data = self.InstanceData and self.InstanceData.dataProvider
    return type(data) == "table" and data.literalCrabToyBoxes == true
end
menu.Initialize = function(self, ...)
    if not enabled(self) then return initialize(self, ...) end
    self.hasExternalDataProvider = false -- Payload carries routing state, not UI field callbacks.
    self.listData = {
        {id="1", text="@Scn_UGC_Private", widgetType="Button", buttonState="",
            buttonLegend="Btn_Legend_Accept,Btn_Legend_Back"},
        {id="2", text="@Scn_UGC_Public", widgetType="Button", buttonState="",
            buttonLegend="Btn_Legend_Accept,Btn_Legend_Back"},
    }
end
menu.CheckOnline = function(self, ...)
    if not enabled(self) then return checkOnline(self, ...) end
    log("ROUTED: offline Toy Box categories; Disney sign-in check skipped")
    self.isOnline, self.hasDID, self.ExitAtMovieLoaded = true, true, false
end
menu.SelectItem = function(self, item, ...)
    if not enabled(self) then return selectItem(self, item, ...) end
    if self.lockControls then return end
    local index = tonumber(item)
    if index ~= 1 and index ~= 2 then return end
    SaveLoad_SetPlaysetFilter("ToyBox", -1)
    return self:AddScreen({screenName="GameLoad", playerNum=self.InstanceData.playerNum,
        dataProvider={literalCrabToyBoxes=index == 1 and "local" or "server"}})
end
log("APPLIED: offline local/server Toy Box categories in DI2 UGCTarget")
)lua";

// The native save list also returns the imported sets to every ordinary save/load screen.
// GameLoad, GameSave and DoorSelect share GameSaveLoadUGCBase; only the Toy Box Share
// catalogue keeps imported rows, so player saves are listed as in the unmodified game.
// The catalogue patch also targets gamesaveloadugcbase.lua, so the filter is in place before any
// save list; on GameLoad it applies again, idempotently.
#define LITERALCRAB_TOYBOX_SAVE_LIST_FILTER R"lua(
local function literalCrabFilterSaveList(menu, log)
if type(menu) ~= "table" or type(menu.UpdateListIndex) ~= "function" or type(menu.UpdateUIList) ~= "function" or
    type(menu.ClearList) ~= "function" or type(menu.UpdatePagingInfo) ~= "function" or
    not LiteralCrab.has("ToyBoxes") then
    log("FALLBACK: DI2 save list ABI differs; imported Toy Boxes may appear among saves") return
end
if rawget(menu, "literalCrabSaveList") then return end
rawset(menu, "literalCrabSaveList", true)
local clearList, updateListIndex, updateUIList, updatePagingInfo =
    menu.ClearList, menu.UpdateListIndex, menu.UpdateUIList, menu.UpdatePagingInfo
local function imported(self, data)
    local slot = type(data) == "table" and tonumber(data.slotset)
    if slot == nil then return false end
    if not self.literalCrabImported then
        self.literalCrabImported = LiteralCrab.ToyBoxes("imported") or {}
    end
    return self.literalCrabImported[slot] == true
end
menu.ClearList = function(self, ...)
    self.literalCrabAllowed = nil
    self.literalCrabImported = nil
    if not self.literalCrabCatalogue then self.literalCrabSkipped = 0 end
    return clearList(self, ...)
end
menu.UpdateListIndex = function(self, data, ...)
    if self.literalCrabCatalogue or not imported(self, data) then return updateListIndex(self, data, ...) end
    self.literalCrabSkipped = (self.literalCrabSkipped or 0) + 1
end
menu.UpdateUIList = function(self, data, ...)
    self.literalCrabImported = nil
    local skipped = self.literalCrabSkipped or 0
    if self.literalCrabCatalogue or skipped == 0 or type(data) ~= "table" then return updateUIList(self, data, ...) end
    local copy = {}
    for key, value in pairs(data) do copy[key] = value end
    -- Report the counts the game would have produced without the imported sets.
    if type(copy.count) == "number" then copy.count = math.max(0, copy.count - skipped) end
    if type(copy.maxCount) == "number" then copy.maxCount = math.max(0, copy.maxCount - skipped) end
    log("FILTERED: " .. tostring(skipped) .. " imported Toy Box(es) kept out of " .. tostring(self.menuName or "a save list"))
    return updateUIList(self, copy, ...)
end
menu.UpdatePagingInfo = function(self, ...)
    local result = updatePagingInfo(self, ...)
    local skipped = self.literalCrabSkipped or 0
    if not self.literalCrabCatalogue and skipped > 0 and type(self.clientTotalItems) == "number" and
        (tonumber(self.clientNumPages) or 1) <= 1 then
        self.clientTotalItems = math.max(0, self.clientTotalItems - skipped)
        if type(self.clientBottomIndx) == "number" then
            self.clientBottomIndx = math.min(self.clientBottomIndx, self.clientTotalItems)
        end
    end
    return result
end
log("APPLIED: imported Toy Boxes kept out of ordinary DI2 save lists")
end
)lua"

inline constexpr std::string_view toyBoxShareCataloguePatch = LITERALCRAB_TOYBOX_SAVE_LIST_FILTER R"lua(
local menu, _, log = ...
if type(GameSaveLoadUGCBase) == "table" then literalCrabFilterSaveList(GameSaveLoadUGCBase, log) end
if menu == GameSaveLoadUGCBase then return end -- The base class only receives the filter.
if type(menu) ~= "table" or type(menu.onEnter) ~= "function" or type(menu.RequestList) ~= "function" or
    not LiteralCrab.has("ToyBoxes") then
    log("FALLBACK: DI2 catalogue list ABI differs") return
end
if menu.literalCrabToyBoxShare then return end
menu.literalCrabToyBoxShare = true
local onEnter, requestList, updateListIndex, updateUIList, onKeyDown =
    menu.onEnter, menu.RequestList, menu.UpdateListIndex, menu.UpdateUIList, menu.onKeyDown
menu.onEnter = function(self, ...)
    local payload = self.InstanceData and self.InstanceData.dataProvider
    local kind = type(payload) == "table" and payload.literalCrabToyBoxes
    self.literalCrabCatalogue = (kind == "local" or kind == "server") and kind or nil
    if self.literalCrabCatalogue then
        self.hasExternalDataProvider = false
        log("ROUTED: " .. self.literalCrabCatalogue .. " Toy Box catalogue")
    end
    return onEnter(self, ...)
end
menu.RequestList = function(self, ...)
    self.literalCrabAllowed = nil
    -- Populate the native SaveInfo array as well as the UI. The native loader and screenshot
    -- reader require its original index; a Lua-only list could pass a stale cloud index.
    return requestList(self, ...)
end
menu.UpdateListIndex = function(self, data, ...)
    if not self.literalCrabCatalogue then return updateListIndex(self, data, ...) end
    -- The native request may have just finished scanning a different profile.
    if not self.literalCrabAllowed then
        self.literalCrabAllowed = {}
        for _, box in ipairs(LiteralCrab.ToyBoxes(self.literalCrabCatalogue) or {}) do
            self.literalCrabAllowed[box.slotset] = true
        end
    end
    if not self.literalCrabAllowed[tonumber(data.slotset)] then return end
    local dense = #self.listData
    local copy = {}
    for key, value in pairs(data) do copy[key] = value end
    copy.indx = dense
    updateListIndex(self, copy, ...)
    if self.listData[dense+1] then self.listData[dense+1].indx = data.indx end
end
local updatePagingInfo = menu.UpdatePagingInfo
menu.UpdatePagingInfo = function(self, ...)
    if not self.literalCrabCatalogue then return updatePagingInfo(self, ...) end
    local count = #self.listData
    self.clientPageSize, self.clientNumPages, self.clientCurrPage = math.max(1,count), 1, 1
    self.clientTopIndx, self.clientBottomIndx, self.clientTotalItems = 1, count, count
    self.clientCurrIndx = tonumber(self.selectedId) or 1
end
menu.UpdateUIList = function(self, data, ...)
    if not self.literalCrabCatalogue then return updateUIList(self, data, ...) end
    self.literalCrabAllowed = nil
    local copy = {}
    for key, value in pairs(data) do copy[key] = value end
    copy.count, copy.maxCount = #self.listData, #self.listData
    local result = updateUIList(self, copy, ...)
    log("LISTED: " .. tostring(#self.listData) .. " " .. self.literalCrabCatalogue .. " Toy Boxes")
    return result
end
local requestScreenShot = menu.RequestScreenShot
menu.RequestScreenShot = function(self, ...)
    if self.literalCrabCatalogue and #self.listData == 0 then return end
    return requestScreenShot(self, ...)
end
local getDetailsButtonLegend = menu.GetDetailsButtonLegend
menu.GetDetailsButtonLegend = function(self, ...)
    if self.literalCrabCatalogue then return "Btn_Legend_PlayLevel,Btn_Legend_Back" end
    return getDetailsButtonLegend(self, ...)
end
-- Poll on the screen thread so dragging survives the row controls taking mouse focus.
local movieLoaded, onExit, selectItem = menu.MovieLoaded, menu.onExit, menu.SelectItem
menu.MovieLoaded = function(self, ...)
    local result = movieLoaded(self, ...)
    if not self.literalCrabTimer then
        self.literalCrabTimer = self:ScheduleTimer("REPEAT", 0.025, "LiteralCrabDrag")
    end
    return result
end
menu.onExit = function(self, ...)
    if self.literalCrabTimer then self:RemoveTimer(self.literalCrabTimer) end
    self.literalCrabTimer, self.literalCrabHeld, self.literalCrabGrab = nil, nil, nil
    return onExit(self, ...)
end
menu.SelectItem = function(self, ...)
    if self.literalCrabGrab then return end
    return selectItem(self, ...)
end
menu.LiteralCrabDrag = function(self)
    local count, visible = #self.listData, self.numVisibleElements or 10
    if count <= visible or self.UGCBase_Loading then
        self.literalCrabHeld, self.literalCrabGrab = nil, nil
        return
    end
    local y, inside = LiteralCrab.ToyBoxes("drag")
    if not y then
        self.literalCrabHeld, self.literalCrabGrab = nil, nil
        return
    end
    local last = count - visible
    if not self.literalCrabHeld then
        self.literalCrabHeld = true
        if not inside then return end
        local top = math.max(0, math.min(last, (tonumber(self.selectedId) or 1) - 1 - (tonumber(self.visibleIndex) or 0)))
        local offset = y * count / 1000 - top
        self.literalCrabGrab = offset >= 0 and offset <= visible and offset or visible / 2
        self.literalCrabTop = top
        log("DRAG: Load Game rows=" .. tostring(count))
    end
    if not self.literalCrabGrab then return end
    local top = math.max(0, math.min(last, math.floor(y * count / 1000 - self.literalCrabGrab + 0.5)))
    if top == self.literalCrabTop then return end
    self.literalCrabTop, self.startId, self.visibleIndex = top, top + 1, 0
    self:Rebuild()
    self:UpdateDetailsPanelData()
    self:RequestScreenShot(top + 1)
end
local listPage = menu.ListPage
menu.ListPage = function(self, ...)
    if self.literalCrabCatalogue then return end
    return listPage(self, ...)
end
local deleteGame, download, uploadUGC = menu.DeleteGame, menu.Download, menu.UploadUGC
menu.DeleteGame = function(self, ...)
    if self.literalCrabCatalogue then return end
    return deleteGame(self, ...)
end
menu.Download = function(self, ...)
    if self.literalCrabCatalogue then return end
    return download(self, ...)
end
menu.UploadUGC = function(self, ...)
    if self.literalCrabCatalogue then return end
    return uploadUGC(self, ...)
end
local rebuildPlaysetCategory = menu.RebuildPlaysetCategory
menu.RebuildPlaysetCategory = function(self, ...)
    if self.literalCrabCatalogue then return end
    return rebuildPlaysetCategory(self, ...)
end
menu.onKeyDown = function(self, key, ...)
    if self.literalCrabCatalogue and (key == KeyMap.GN_LST_NORTH or key == KeyMap.GN_LST_WEST) then
        return
    end
    return onKeyDown(self, key, ...)
end
log("APPLIED: native GameLoad catalogue for imported DI2 Toy Boxes")
)lua";

}
