-- Jediwind: experience points, in the manner of a party RPG, on top of
-- Morrowind's levels. Kills, quests and skill increases all give experience
-- (XP); enough XP readies the next level, which comes as in Morrowind on the
-- next rest (with its attribute choice, still weighted by the skills raised).
--   Levels: going from level L to L + 1 takes 1000 * L XP, so level L starts
--     at 500 * L * (L - 1) XP in all.
--   Kills: (10 + 10 * victim level) XP, times 1 + 0.15 per level the victim
--     is above the player (less below), kept within 0.2..2. A kill is the
--     player's when they or a follower hurt the victim (the engine sends
--     JediwindKill).
--   Quests: 30 + 20 * player level for every new journal stage, and
--     150 + 100 * player level when a quest is finished.
--   Skills: a major or minor skill raised gives 50 * player level, any other
--     10 * player level (Morrowind's own level progress from skills is off;
--     this script sets the progress from the XP).
-- Turned off in the settings (Jediwind, "Experience"), levels come from
-- skills alone as in Morrowind. The XP is kept in the save.
-- Other player scripts read it through I.JediwindExperience.
local async = require('openmw.async')
local core = require('openmw.core')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local I = require('openmw.interfaces')

local l10n = core.l10n('Jediwind')

I.Settings.registerPage {
    key = 'Jediwind',
    l10n = 'Jediwind',
    name = 'jediwindPage',
    description = 'jediwindPage_description',
}
I.Settings.registerGroup {
    key = 'SettingsJediwindExperience',
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'experienceGroup',
    permanentStorage = true,
    settings = {
        {
            key = 'enabled',
            renderer = 'checkbox',
            name = 'experienceEnabled',
            description = 'experienceEnabled_description',
            default = true,
        },
        {
            key = 'messages',
            renderer = 'checkbox',
            name = 'experienceMessages',
            description = 'experienceMessages_description',
            default = true,
        },
    },
}
local settings = storage.playerSection('SettingsJediwindExperience')

local function enabled()
    return settings:get('enabled') ~= false
end

local levelStat = types.Actor.stats.level(self)

local function levelStart(level)
    return 500 * level * (level - 1)
end

local function levelSpan(level)
    return 1000 * level
end

local xp = nil -- set on the first frame or from the save
local rewardedStage = {} -- quest id -> highest stage already paid
local rewardedFinish = {} -- quest id -> true once its finish is paid
local readyShown = false

local function playerLevel()
    return levelStat.current
end

local function gain(amount, reason)
    if not enabled() or amount <= 0 then return end
    xp = (xp or levelStart(playerLevel())) + math.floor(amount + 0.5)
    if reason and settings:get('messages') ~= false then
        ui.showMessage(l10n('xpGained', { amount = math.floor(amount + 0.5), reason = l10n(reason) }))
    end
end

local function killExperience(victimLevel, level)
    local factor = math.min(2, math.max(0.2, 1 + 0.15 * (victimLevel - level)))
    return (10 + 10 * victimLevel) * factor
end

-- Morrowind's level progress (0..iLevelupTotal) from the XP: full when the
-- next level is ready, else the share of this level done.
local function updateProgress()
    local level = playerLevel()
    if xp < levelStart(level) then
        xp = levelStart(level) -- raised some other way (a console command, an old save)
    end
    local total = core.getGMST('iLevelupTotal') or 10
    local ready = xp >= levelStart(level + 1)
    local progress = ready and total or math.floor(total * (xp - levelStart(level)) / levelSpan(level))
    if levelStat.progress ~= progress then
        levelStat.progress = progress
    end
    if ready and not readyShown then
        readyShown = true
        ui.showMessage(core.getGMST('sLevelUpMsg') or l10n('xpLevelReady'))
    elseif not ready then
        readyShown = false
    end
end

I.SkillProgression.addSkillLevelUpHandler(function(skillid, source, options)
    if not enabled() or source == 'jail' then return end
    local level = playerLevel()
    if options.levelUpProgress and options.levelUpProgress > 0 then
        gain(50 * level)
    else
        gain(10 * level)
    end
    options.levelUpProgress = nil -- the XP sets the progress
end)

return {
    interfaceName = 'JediwindExperience',
    interface = {
        version = 1,
        --- XP in all, the XP at which the current level started and the XP the next level needs.
        get = function()
            local level = playerLevel()
            return xp or levelStart(level), levelStart(level), levelStart(level + 1)
        end,
        enabled = enabled,
        --- Give XP (other scripts' rewards); `reason` an l10n key of the Jediwind context or nil.
        add = function(amount, reason) gain(amount, reason) end,
        killExperience = killExperience,
    },
    engineHandlers = {
        onFrame = function()
            if not enabled() then return end
            if xp == nil then
                -- A new game or a save from before: start where the level stands.
                local level = playerLevel()
                local total = core.getGMST('iLevelupTotal') or 10
                xp = levelStart(level) + math.floor(levelSpan(level) * math.min(levelStat.progress, total) / total)
            end
            updateProgress()
        end,
        onQuestUpdate = function(questId, stage)
            local quest = types.Player.quests(self)[questId]
            local level = playerLevel()
            if stage > (rewardedStage[questId] or 0) then
                rewardedStage[questId] = stage
                gain(30 + 20 * level, 'xpReasonQuest')
            end
            if quest and quest.finished and not rewardedFinish[questId] then
                rewardedFinish[questId] = true
                gain(150 + 100 * level, 'xpReasonQuestDone')
            end
        end,
        onSave = function()
            return { version = 1, xp = xp, stages = rewardedStage, finished = rewardedFinish }
        end,
        onLoad = function(data)
            if not data then return end
            xp = data.xp
            rewardedStage = data.stages or {}
            rewardedFinish = data.finished or {}
        end,
    },
    eventHandlers = {
        JediwindKill = function(data)
            local victim = data.victim
            if not victim or not types.Actor.objectIsInstance(victim) then return end
            gain(killExperience(types.Actor.stats.level(victim).current, playerLevel()), 'xpReasonKill')
        end,
    },
}
