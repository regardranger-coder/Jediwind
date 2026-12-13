-- Jediwind: Blade Physics on the Jediwind settings page: the engine's procedural
-- swing motion (components/jediwind/combat/swingmotion.hpp), changed while playing.
-- A change counts from the next swing.
--
-- The engine keeps the values ([Jediwind] in settings.cfg): the page shows what is
-- there when the game starts, so editing that file by hand works too, and a change
-- on the page goes back to it.
--
-- To add an option:
--   1. the engine setting: components/settings/categories/jediwind.hpp and
--      files/settings-default.cfg;
--   2. its line in jediwindBladePhysics (apps/openmw/mwlua/uibindings.cpp);
--   3. a row below, with the same default as settings-default.cfg;
--   4. its texts, bladePhysics_<key> and bladePhysics_<key>_description, in
--      l10n/Jediwind/en.yaml.
local async = require('openmw.async')
local storage = require('openmw.storage')
local ui = require('openmw.ui')
local I = require('openmw.interfaces')

local sGroup = 'SettingsJediwindBladePhysics'

-- `setting`: the engine setting's name in settings.cfg.
local options = {
    { key = 'swingVariation', setting = 'swing variation', default = 1, min = 0, max = 2 },
    { key = 'bladeWeight', setting = 'blade weight', default = 1, min = 0, max = 2 },
    { key = 'bladeContact', setting = 'blade contact', default = 1, min = 0, max = 2 },
}

local settings = {}
for i, o in ipairs(options) do
    settings[i] = {
        key = o.key,
        renderer = 'number',
        name = 'bladePhysics_' .. o.key,
        description = 'bladePhysics_' .. o.key .. '_description',
        default = o.default,
        argument = { min = o.min, max = o.max },
    }
end
I.Settings.registerGroup {
    key = sGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'bladePhysicsGroup',
    description = 'bladePhysicsGroup_description',
    permanentStorage = true,
    order = -1, -- after the combat mode, before the rest
    settings = settings,
}
local section = storage.playerSection(sGroup)

-- The engine keeps single precision: 0.3 comes back as 0.30000001192.
local function rounded(value)
    return math.floor(value * 1000 + 0.5) / 1000
end

for _, o in ipairs(options) do
    section:set(o.key, rounded(ui._getJediwindBladePhysics(o.setting)))
end

section:subscribe(async:callback(function()
    for _, o in ipairs(options) do
        local value = section:get(o.key)
        if value ~= nil then
            ui._setJediwindBladePhysics(o.setting, value)
        end
    end
end))

return {}
