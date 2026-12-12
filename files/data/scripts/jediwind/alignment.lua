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
--   One born under The Balance (a birthsign of Jediwind's) earns half as much again of both.
--   Light side:
--     slaying a daedra or an undead creature 1 (JediwindKill);
--     answering for crimes (paying a bounty or serving time) 1 per 100 gold
--     of bounty cleared;
--     finishing a quest of the Temple or the Imperial Cult 5.
-- Alignment shapes the Force (the engine reads the rating sent here:
-- Jediwind::Combat::alignedForceCost, alignedForcePowerLevel), marks a dark
-- player's body (the engine's corruption shading) and, with the HUD's side
-- setting on 'alignment', picks the windows' and HUD's look.
-- What the mark on the body looks like follows the deeds the dark side points
-- came by (Jediwind::Effects::corruptionLook), kept here by kind:
--   blood: murder, assault, the Morag Tong's quests: veins, bruised sockets, red eyes;
--   power: the dark powers, and points given without a kind: cracked skin, yellow eyes;
--   guile: theft, pickpocketing, picked locks, the Thieves Guild's quests: a grey,
--     shadowed face with violet eyes.
-- Every murder is an innocent killed; more than 666 of them and the killer is a
-- fiend: crimson scales, dead white eyes, glowing runes, whatever the rating.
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
local sDarkQuests = { mt_ = 'blood', tg_ = 'guile' }

--- More innocents killed than this makes a fiend (Jediwind::Effects::sFiendKills).
local sFiendKills = 666

local sDarkPowers = { grip = true, lightning = true, drain = true, rage = true }

local light, dark = 0, 0
-- Dark side points by the kind of deed; the rest of `dark` came without a kind.
local deeds = { blood = 0, power = 0, guile = 0 }
local innocentKills = 0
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
    local key = table.concat({ light, dark, deeds.blood, deeds.power, deeds.guile, innocentKills }, ',')
    if key ~= shown then
        shown = key
        ui._setJediwindAlignment(light, dark)
        local untold = math.max(dark - deeds.blood - deeds.power - deeds.guile, 0)
        ui._setJediwindDeeds(deeds.blood, deeds.power + untold, deeds.guile, innocentKills)
    end
end

--- One born under The Balance (components/jediwind/rpg/chargen.hpp, sBalanceSign): every deed
--- weighs half as much again, on either side.
local sBalanceSign = 'jediwind_balance'
local sBalanceBoost = 1.5

local function boost()
    local ok, sign = pcall(types.Player.getBirthSign, self)
    return (ok and sign == sBalanceSign) and sBalanceBoost or 1
end

local function add(side, amount, reason, deed)
    amount = math.floor(amount * boost() + 0.5)
    if amount <= 0 then return end
    if side == 'light' then
        light = light + amount
    else
        dark = dark + amount
        if deeds[deed] then
            deeds[deed] = deeds[deed] + amount
        end
    end
    if reason and settings:get('messages') ~= false then
        ui.showMessage(l10n(side == 'light' and 'alignmentLightGained' or 'alignmentDarkGained',
            { amount = amount, reason = l10n(reason) }))
    end
    push()
end

--- Innocents killed: past sFiendKills the body is a fiend's.
local function setInnocentKills(count)
    count = math.max(math.floor(count), 0)
    local was = innocentKills
    innocentKills = count
    if was <= sFiendKills and count > sFiendKills then
        ui.showMessage(l10n('alignmentFiend'))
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
        version = 2,
        --- Light side points, dark side points, the rating and 'light', 'neutral' or 'dark'.
        get = function()
            local side, rating = alignment(light, dark)
            return light, dark, rating, side
        end,
        --- How much the player's deeds count: 1, or 1.5 for one born under The Balance.
        boost = boost,
        --- Give points (times `boost()`): `side` 'light' or 'dark'; `reason` an l10n key of the Jediwind context or nil;
        --- `deed` what dark side points came by: 'blood', 'power', 'guile' or nil (counts as power).
        add = add,
        --- Dark side points by kind of deed { blood, power, guile }, and the innocents killed.
        deeds = function()
            return { blood = deeds.blood, power = deeds.power, guile = deeds.guile }, innocentKills
        end,
        --- Sets the count of innocents killed (murders add to it by themselves).
        setInnocentKills = setInnocentKills,
        fiendKills = sFiendKills,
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
            else
                for prefix, deed in pairs(sDarkQuests) do
                    if id:sub(1, #prefix) == prefix then
                        finishedPaid[questId] = true
                        add('dark', 5, 'alignmentReasonQuest', deed)
                        break
                    end
                end
            end
        end,
        onSave = function()
            return { version = 2, light = light, dark = dark, finished = finishedPaid,
                deeds = deeds, innocentKills = innocentKills }
        end,
        onLoad = function(data)
            if not data then return end
            light = data.light or 0
            dark = data.dark or 0
            finishedPaid = data.finished or {}
            -- Saves from before the deeds were kept: all of it counts as power.
            local saved = data.deeds or {}
            deeds = { blood = saved.blood or 0, power = saved.power or 0, guile = saved.guile or 0 }
            innocentKills = data.innocentKills or 0
            shown = nil
        end,
    },
    eventHandlers = {
        JediwindCrime = function(data)
            local kind = data.type
            if kind == 'murder' then
                add('dark', 10, 'alignmentReasonMurder', 'blood')
                setInnocentKills(innocentKills + 1)
            elseif kind == 'assault' then
                add('dark', 2, 'alignmentReasonAssault', 'blood')
            elseif kind == 'pickpocket' then
                add('dark', 2, 'alignmentReasonPickpocket', 'guile')
            elseif kind == 'theft' then
                add('dark', math.min(5, 1 + math.floor((data.value or 0) / 200)), 'alignmentReasonTheft', 'guile')
            elseif kind == 'trespass' then
                add('dark', 1, 'alignmentReasonTrespass', 'guile')
            end
        end,
        JediwindForceUsed = function(data)
            if sDarkPowers[data.power] then
                add('dark', 1, nil, 'power') -- quietly: it happens often in a fight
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
