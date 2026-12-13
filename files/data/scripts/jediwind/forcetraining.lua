-- Jediwind: Force training. A Force trainer (scripts/jediwind/forcetrainer.lua,
-- in the Balmora Guild of Mages) teaches, for gold, the Force powers the
-- player does not yet know: mind trick, protect, absorb, grip, lightning,
-- drain and rage, which otherwise come with Mysticism 25. Talking to the
-- trainer opens a window listing them, each with its side, what it does,
-- its price and a Learn button. A taught power is known at level 1; Mysticism
-- still raises it (the engine: Jediwind::Combat::forcePowerLevel), and the
-- light and dark sides keep the mastery of their own. The rules are
-- scripts/jediwind/forcetrainrules.lua. The powers taught are kept in the
-- save and given back to the engine on load.
--
-- This script also tells the global script where to put the trainer: the
-- first time the player is in the guild, beside its steward, on the navmesh.
-- Other scripts open the window with I.JediwindForceTraining.open().

local async = require('openmw.async')
local core = require('openmw.core')
local nearby = require('openmw.nearby')
local self = require('openmw.self')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local hf = require('scripts.jediwind.hudframe')
local rules = require('scripts.jediwind.forcetrainrules')

local l10n = core.l10n('Jediwind')
local Actor = types.Actor

local taught = {} -- power -> true
local window = nil
local modeSeen = false -- the window's Interface mode has begun (setMode lands a frame later)
local asked = {} -- powers paid for, waiting for the global script's answer
local placeAsked = false -- the trainer's place was sent this session

local sWidth = 680
local sPad = 18
local sTop = 64
local sRow = 46
local sHeight = sTop + #rules.powers * sRow + 56

local function applyTaught()
    for _, entry in ipairs(rules.powers) do
        Actor.setJediwindForcePowerTaught(self, entry.power, rules.isTaught(taught, entry.power))
    end
end

local function gold()
    return Actor.inventory(self):countOf('gold_001')
end

local function playerLevel()
    return Actor.stats.level(self).current
end

local close, render

local function image(position, size, tint, alpha)
    return {
        type = ui.TYPE.Image,
        props = { resource = hf.white, color = tint, alpha = alpha or 1, position = position, size = size },
    }
end

local function button(label, position, width, action, palette, enabled)
    return {
        type = ui.TYPE.Widget,
        props = { position = position, size = util.vector2(width, 24) },
        content = ui.content {
            image(util.vector2(0, 0), util.vector2(width, 24), palette.slotEdge),
            image(util.vector2(1, 1), util.vector2(width - 2, 22), palette.slot),
            hf.text(label, {
                relativePosition = util.vector2(0.5, 0.5),
                anchor = util.vector2(0.5, 0.5),
                textSize = 15,
                textColor = enabled and palette.accent or palette.dim,
            }),
        },
        events = enabled and { mousePress = async:callback(action) } or nil,
    }
end

local function learn(power, price)
    if asked[power] or rules.isTaught(taught, power) then
        return
    end
    asked[power] = true
    core.sendGlobalEvent('JediwindForceTrainingPay', { player = self.object, power = power, price = price })
end

local function row(index, entry, palette, price, money)
    local top = sTop + (index - 1) * sRow
    local level = Actor.getJediwindForcePowerLevel(self, entry.power)
    local state = rules.state(entry.power, taught, level, money, price)
    local sideColour = entry.side == 'light' and util.color.rgb(0.55, 0.75, 1.0) or util.color.rgb(1.0, 0.45, 0.35)
    local content = {
        image(util.vector2(0, sRow - 4), util.vector2(sWidth - 2 * sPad, 1), palette.slotEdge, 0.6),
        hf.text(l10n('power_' .. entry.power), { position = util.vector2(0, 2), textSize = 17, textColor = palette.text }),
        hf.text(l10n('forceTrainingSide_' .. entry.side), {
            position = util.vector2(150, 4),
            textSize = 14,
            textColor = sideColour,
        }),
        hf.text(l10n('powerDesc_' .. entry.power, { mysticism = core.stats.Skill.records.mysticism.name }), {
            position = util.vector2(0, 22),
            size = util.vector2(sWidth - 2 * sPad - 150, 18),
            textSize = 13,
            textColor = palette.dim,
        }),
    }
    local right = sWidth - 2 * sPad
    if state == 'taught' or state == 'known' then
        content[#content + 1] = hf.text(l10n(state == 'taught' and 'forceTrainingTaught' or 'forceTrainingKnown',
            { level = level }), {
            position = util.vector2(right - 130, 6),
            textSize = 14,
            textColor = palette.dim,
        })
    else
        content[#content + 1] = hf.text(l10n('forceTrainingPrice', { price = price }), {
            position = util.vector2(right - 230, 6),
            textSize = 14,
            textColor = state == 'gold' and util.color.rgb(0.8, 0.3, 0.25) or palette.text,
        })
        content[#content + 1] = button(l10n('forceTrainingLearn'), util.vector2(right - 110, 2), 110, function()
            learn(entry.power, price)
        end, palette, state == 'learn' and not asked[entry.power])
    end
    return {
        type = ui.TYPE.Widget,
        props = { position = util.vector2(sPad, top), size = util.vector2(sWidth - 2 * sPad, sRow) },
        content = ui.content(content),
    }
end

local function layout()
    local palette = hf.palette()
    local price = rules.price(playerLevel())
    local money = gold()
    local content = {}
    content[#content + 1] = image(util.vector2(0, 0), util.vector2(sWidth, sHeight), util.color.rgb(0.01, 0.01, 0.015), 0.92)
    hf.frame(content, util.vector2(0, 0), util.vector2(sWidth, sHeight), nil, true)
    content[#content + 1] = hf.text(l10n('forceTrainingTitle'), {
        position = util.vector2(sPad, 14),
        textSize = 19,
        textColor = palette.accent,
    })
    content[#content + 1] = hf.text(l10n('forceTrainingGold', { gold = money }), {
        position = util.vector2(sWidth - sPad - 160, 18),
        textSize = 15,
        textColor = palette.text,
    })
    content[#content + 1] = hf.text(l10n('forceTrainingNote', { mysticism = core.stats.Skill.records.mysticism.name }), {
        position = util.vector2(sPad, 40),
        textSize = 13,
        textColor = palette.dim,
    })
    for index, entry in ipairs(rules.powers) do
        content[#content + 1] = row(index, entry, palette, price, money)
    end
    content[#content + 1] = button(l10n('forceTrainingDone'), util.vector2(sWidth - sPad - 110, sHeight - 40), 110,
        function() close() end, palette, true)
    return {
        layer = 'Windows',
        type = ui.TYPE.Widget,
        props = {
            relativePosition = util.vector2(0.5, 0.5),
            anchor = util.vector2(0.5, 0.5),
            size = util.vector2(sWidth, sHeight),
        },
        content = ui.content(content),
    }
end

render = function()
    if window then
        window.layout = layout()
        window:update()
    else
        window = ui.create(layout())
    end
end

close = function()
    modeSeen = false
    if window then
        window:destroy()
        window = nil
    end
    if I.UI.getMode() == 'Interface' then
        I.UI.setMode()
    end
end

local function open()
    if window then
        close()
        return
    end
    modeSeen = I.UI.getMode() == 'Interface'
    if I.UI.getMode() == nil then
        I.UI.setMode('Interface', { windows = {} })
    end
    render()
end

--- The first time in the trainer's cell, the place beside the steward.
local function offerPlace()
    if placeAsked then
        return
    end
    local cell = self.cell
    if not cell or cell.isExterior or string.lower(cell.name or '') ~= rules.trainerCell then
        return
    end
    for _, actor in ipairs(nearby.actors) do
        if actor.recordId == rules.anchor then
            placeAsked = true
            -- Around the steward, the first place on the navmesh that stays clear of her.
            local point = nil
            local yaw = actor.rotation:getYaw()
            for i = 0, 7 do
                local a = yaw + math.pi / 2 + i * math.pi / 4
                local wanted = actor.position + util.vector3(math.sin(a), math.cos(a), 0) * rules.anchorDistance
                local found = nearby.findNearestNavMeshPosition(wanted)
                if found and math.abs(found.z - actor.position.z) < 60
                    and (found - actor.position):length() >= rules.anchorDistance * 0.6 then
                    point = found
                    break
                end
            end
            point = point or (actor.position + util.vector3(rules.anchorDistance, 0, 0))
            core.sendGlobalEvent('JediwindPlaceForceTrainer', {
                player = self.object,
                position = point,
                facing = actor.position,
            })
            return
        end
    end
end

return {
    interfaceName = 'JediwindForceTraining',
    interface = {
        version = 1,
        --- Opens (or closes) the Force training window.
        open = open,
        --- Whether a power was taught by a trainer.
        isTaught = function(power)
            return rules.isTaught(taught, power)
        end,
    },
    engineHandlers = {
        onInit = applyTaught,
        onSave = function()
            return { taught = taught }
        end,
        onLoad = function(data)
            taught = rules.clean(data and data.taught)
            applyTaught()
        end,
        onFrame = function()
            if window then
                if I.UI.getMode() == 'Interface' then
                    modeSeen = true
                elseif modeSeen then
                    close() -- the player left the menu (Escape)
                end
            end
        end,
        onUpdate = offerPlace,
    },
    eventHandlers = {
        JediwindForceTrainingOpen = function()
            if not window then
                open()
            end
        end,
        --- The global script's answer: paid (taught) or not (too little gold).
        JediwindForceTrainingPaid = function(e)
            asked[e.power] = nil
            if e.paid and rules.find(e.power) then
                taught[e.power] = true
                Actor.setJediwindForcePowerTaught(self, e.power, true)
                ui.showMessage(l10n('forceTrainingLearned', { power = l10n('power_' .. e.power) }))
            else
                ui.showMessage(l10n('forceTrainingNoGold'))
            end
            if window then
                render()
            end
        end,
        JediwindForceTrainerPlaced = function()
            placeAsked = true
        end,
    },
}
