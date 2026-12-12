-- Jediwind: RPG Mode or Duel Mode, chosen on the Jediwind settings page and
-- changed at any time, also in the middle of a fight.
--   RPG Mode: lightsabers fight by Morrowind's numbers (weapon damage, skills,
--     armour, fatigue, difficulty).
--   Duel Mode: one or two clean hits from a lightsaber kill anyone, the player
--     too, and a lit saber blocks by the guard set here. The block key guards
--     by hand, with auto-blocking on or off.
-- The rules are in components/jediwind/combat/duelmode.hpp; the engine keeps
-- the player's choice for everyone in the world.
local async = require('openmw.async')
local core = require('openmw.core')
local input = require('openmw.input')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local I = require('openmw.interfaces')

local l10n = core.l10n('Jediwind')

local sGroup = 'SettingsJediwindDuelMode'
local sBlock = 'JediwindBlock'
local lethalities = { duelLethalityStyle = 'style', duelLethalityOne = 'one', duelLethalityTwo = 'two' }

local settings = {
    { key = 'mode', renderer = 'select', default = 'combatModeRpg',
        argument = { l10n = 'Jediwind', items = { 'combatModeRpg', 'combatModeDuel' } } },
    { key = 'lethality', renderer = 'select', default = 'duelLethalityStyle',
        argument = { l10n = 'Jediwind', items = { 'duelLethalityStyle', 'duelLethalityOne', 'duelLethalityTwo' } } },
    { key = 'autoBlock', renderer = 'checkbox', default = true, argument = {} },
    { key = 'autoBlockChance', renderer = 'number', default = 80, argument = { integer = true, min = 0, max = 100 } },
    { key = 'blockArc', renderer = 'number', default = 140, argument = { integer = true, min = 30, max = 360 } },
    { key = 'guardWear', renderer = 'number', default = 10, argument = { integer = true, min = 0, max = 50 } },
    { key = 'blockShots', renderer = 'checkbox', default = true, argument = {} },
    { key = 'opponentBlock', renderer = 'number', default = 60, argument = { integer = true, min = 0, max = 100 } },
}
local defaults = {}
for _, s in ipairs(settings) do
    s.name = 'duelMode_' .. s.key
    s.description = s.name .. '_description'
    defaults[s.key] = s.default
end
I.Settings.registerGroup {
    key = sGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'duelModeGroup',
    description = 'duelModeGroup_description',
    permanentStorage = true,
    order = -1, -- first on the page
    settings = settings,
}
local section = storage.playerSection(sGroup)
local function option(key)
    local value = section:get(key)
    if value == nil then return defaults[key] end
    return value
end
local function isDuel()
    return option('mode') == 'combatModeDuel'
end

-- The block key, held.
input.registerAction {
    key = sBlock,
    l10n = 'Jediwind',
    name = sBlock .. '_name',
    description = sBlock .. '_description',
    type = input.ACTION_TYPE.Boolean,
    defaultValue = false,
}
local keys = {
    { id = sBlock, device = 'mouse', button = 5 },
    { id = sBlock .. 'Key', device = 'keyboard', button = input.KEY.Y },
}
local keySettings = {}
for _, k in ipairs(keys) do
    keySettings[#keySettings + 1] = {
        key = k.id,
        renderer = 'inputBinding',
        name = k.id .. '_name',
        description = k.id .. '_description',
        default = k.id,
        argument = { key = sBlock, type = 'action' },
    }
end
I.Settings.registerGroup {
    key = 'SettingsJediwindBlockControls',
    page = 'OMWControls',
    l10n = 'Jediwind',
    name = 'blockControls',
    permanentStorage = true,
    settings = keySettings,
}
-- Bound once; a binding the player clears later stays cleared.
local function setDefaultKeys()
    local bindings = storage.playerSection('OMWInputBindings')
    local state = storage.playerSection('JediwindControls')
    for _, k in ipairs(keys) do
        if not state:get('bound.' .. k.id) then
            if bindings:get(k.id) == nil then
                bindings:set(k.id, { device = k.device, button = k.button, type = 'action', key = sBlock })
            end
            state:set('bound.' .. k.id, true)
        end
    end
end

-- What RPG Mode does not use is greyed out.
local function greyOut()
    local duel, auto = isDuel(), option('autoBlock')
    for _, s in ipairs(settings) do
        if s.key ~= 'mode' then
            local argument = {}
            for k, v in pairs(s.argument) do argument[k] = v end
            argument.disabled = not duel
                or (not auto and (s.key == 'autoBlockChance' or s.key == 'blockShots'))
            I.Settings.updateRendererArgument(sGroup, s.key, argument)
        end
    end
end

local function send()
    types.Actor.setJediwindDuelRules(self, {
        enabled = isDuel(),
        lethality = lethalities[option('lethality')] or 'style',
        autoBlock = option('autoBlock') and option('autoBlockChance') or 0,
        blockArc = option('blockArc'),
        guardWear = option('guardWear'),
        blockShots = option('blockShots') and true or false,
        opponentBlock = option('opponentBlock'),
    })
end

local shownDuel = isDuel()
local function changed()
    send()
    greyOut()
    if isDuel() ~= shownDuel then
        shownDuel = isDuel()
        ui.showMessage(l10n(shownDuel and 'combatModeDuel' or 'combatModeRpg'))
    end
end
section:subscribe(async:callback(changed))

local initialized = false
local blocking = false
return {
    interfaceName = 'JediwindDuelMode',
    interface = {
        version = 1,
        --- Whether Duel Mode is on (RPG Mode when not).
        isDuel = isDuel,
        --- Switches to Duel Mode (true) or RPG Mode, as the settings page does.
        setDuel = function(duel)
            section:set('mode', duel and 'combatModeDuel' or 'combatModeRpg')
        end,
    },
    engineHandlers = {
        onFrame = function()
            if not initialized then
                initialized = true
                setDefaultKeys()
                send()
                greyOut()
            end
            local held = isDuel() and I.UI.getMode() == nil and input.getBooleanActionValue(sBlock)
            if held ~= blocking then
                blocking = held
                types.Actor.setJediwindBlocking(self, held)
            end
        end,
    },
}
