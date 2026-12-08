-- Jediwind: light and dark side alignment, in the manner of a party RPG.
-- Deeds earn light side or dark side points, which only ever grow; the
-- alignment rating is light minus dark, and the alignment Light Side,
-- Neutral or Dark Side follows from it. The Stats window's Alignment tab shows
-- them (the engine draws it; this script sends it the points).
--   Dark side:
--     murder 10, assault 2, pickpocketing 2, theft 1 (+1 per 200 gold the
--     goods are worth, at most 5 a time), picking an owned lock 1 (the engine
--     sends JediwindCrime for each crime, seen or not);
--     a dark power used (grip, lightning, drain, rage) 1 (JediwindForceUsed);
--     finishing a quest of the Morag Tong or the Thieves Guild 5.
--   Light side:
--     slaying a daedra or an undead creature 1 (JediwindKill);
--     answering for crimes (paying a bounty or serving time) 1 per 100 gold
--     of bounty cleared;
--     finishing a quest of the Temple or the Imperial Cult 5.
-- Alignment shapes the Force (the engine reads the rating sent here:
-- Jediwind::Combat::alignedForceCost, alignedForcePowerLevel), marks a dark
-- player's body (the engine's corruption shading) and, with the HUD's side
-- setting on 'alignment', picks the windows' and HUD's look.
-- Kept in the save. Other scripts read and add points through
-- I.JediwindAlignment.
local core = require('openmw.core')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local I = require('openmw.interfaces')
local hf = require('scripts.jediwind.hudframe')

local l10n = core.l10n('Jediwind')

I.Settings.registerGroup {
    key = 'SettingsJediwindAlignment',
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'alignmentGroup',
    permanentStorage = true,
    settings = {
        {
            key = 'messages',
            renderer = 'checkbox',
            name = 'alignmentMessages',
            description = 'alignmentMessages_description',
            default = true,
        },
    },
}
local settings = storage.playerSection('SettingsJediwindAlignment')

--- Where the alignment changes from Neutral (the rating, either way).
local sSideThreshold = 75

--- Quest id prefixes (lower case) whose finish counts for a side.
local sLightQuests = { 'tt_', 'ic' }
local sDarkQuests = { 'mt_', 'tg_' }

local sDarkPowers = { grip = true, lightning = true, drain = true, rage = true }

local light, dark = 0, 0
local shown = nil
local lastBounty = nil

local function alignment(lightPoints, darkPoints)
    local rating = lightPoints - darkPoints
    if rating >= sSideThreshold then
        return 'light', rating
    elseif rating <= -sSideThreshold then
        return 'dark', rating
    end
    return 'neutral', rating
end

local function push()
    local key = light .. ',' .. dark
    if key ~= shown then
        shown = key
        ui._setJediwindAlignment(light, dark)
    end
end

local function add(side, amount, reason)
    amount = math.floor(amount + 0.5)
    if amount <= 0 then return end
    if side == 'light' then
        light = light + amount
    else
        dark = dark + amount
    end
    if reason and settings:get('messages') ~= false then
        ui.showMessage(l10n(side == 'light' and 'alignmentLightGained' or 'alignmentDarkGained',
            { amount = amount, reason = l10n(reason) }))
    end
    push()
end

local function startsWithAny(id, prefixes)
    for _, prefix in ipairs(prefixes) do
        if id:sub(1, #prefix) == prefix then return true end
    end
    return false
end

local finishedPaid = {}

return {
    interfaceName = 'JediwindAlignment',
    interface = {
        version = 1,
        --- Light side points, dark side points, the rating and 'light', 'neutral' or 'dark'.
        get = function()
            local side, rating = alignment(light, dark)
            return light, dark, rating, side
        end,
        --- Give points: `side` 'light' or 'dark'; `reason` an l10n key of the Jediwind context or nil.
        add = add,
        threshold = sSideThreshold,
    },
    engineHandlers = {
        onFrame = function()
            push()
            -- The windows' look follows the alignment when the side setting says so (hudframe.side).
            local side = hf.side()
            if ui.getJediwindSide() ~= side then
                ui.setJediwindSide(side)
            end
            -- A bounty that went down (paid, or served in jail) is answered for.
            local bounty = types.Player.getCrimeLevel(self)
            if lastBounty and bounty < lastBounty then
                add('light', (lastBounty - bounty) / 100, 'alignmentReasonAtonement')
            end
            lastBounty = bounty
        end,
        onQuestUpdate = function(questId, stage)
            local quest = types.Player.quests(self)[questId]
            if not (quest and quest.finished) or finishedPaid[questId] then return end
            local id = questId:lower()
            if startsWithAny(id, sLightQuests) then
                finishedPaid[questId] = true
                add('light', 5, 'alignmentReasonQuest')
            elseif startsWithAny(id, sDarkQuests) then
                finishedPaid[questId] = true
                add('dark', 5, 'alignmentReasonQuest')
            end
        end,
        onSave = function()
            return { version = 1, light = light, dark = dark, finished = finishedPaid }
        end,
        onLoad = function(data)
            if not data then return end
            light = data.light or 0
            dark = data.dark or 0
            finishedPaid = data.finished or {}
            shown = nil
        end,
    },
    eventHandlers = {
        JediwindCrime = function(data)
            local kind = data.type
            if kind == 'murder' then
                add('dark', 10, 'alignmentReasonMurder')
            elseif kind == 'assault' then
                add('dark', 2, 'alignmentReasonAssault')
            elseif kind == 'pickpocket' then
                add('dark', 2, 'alignmentReasonPickpocket')
            elseif kind == 'theft' then
                add('dark', math.min(5, 1 + math.floor((data.value or 0) / 200)), 'alignmentReasonTheft')
            elseif kind == 'trespass' then
                add('dark', 1, 'alignmentReasonTrespass')
            end
        end,
        JediwindForceUsed = function(data)
            if sDarkPowers[data.power] then
                add('dark', 1, nil) -- quietly: it happens often in a fight
            end
        end,
        JediwindKill = function(data)
            local victim = data.victim
            if victim and types.Creature.objectIsInstance(victim) then
                local kind = types.Creature.record(victim).type
                if kind == types.Creature.TYPE.Daedra or kind == types.Creature.TYPE.Undead then
                    add('light', 1, nil)
                end
            end
        end,
    },
}
