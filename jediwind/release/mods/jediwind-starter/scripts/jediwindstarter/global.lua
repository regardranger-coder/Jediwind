-- Jediwind starter kit: a new game begins with three sabers (green, blue, red),
-- a red double-bladed staff and a Prismsaber (any colour: K tunes it) in the
-- player's inventory. Equip them from the
-- inventory. Turn this off by removing "content=jediwind-starter.omwscripts"
-- from your openmw.cfg.
local types = require('openmw.types')
local I = require('openmw.interfaces')

local given = false

local starters = {
    { 'single_1', 'green' },
    { 'single_1', 'blue' },
    { 'single_1', 'red' },
    { 'dual_1', 'red' }, -- double-bladed staff
}

return {
    engineHandlers = {
        onPlayerAdded = function(player)
            if given then
                return
            end
            given = true
            if I.Jediwind.givePrism then
                local item = I.Jediwind.givePrism(player, '40e0d0')
                print('Jediwind starter kit: gave a Prismsaber (' .. item.recordId .. ')')
            end
            for _, s in ipairs(starters) do
                local item = I.Jediwind.giveSaber(player, s[1], s[2])
                if item then
                    print('Jediwind starter kit: gave ' .. s[1] .. ' ' .. s[2] .. ' (' .. item.recordId .. ')')
                end
            end
        end,
        onSave = function()
            return { given = given }
        end,
        onLoad = function(data)
            given = data and data.given or false
        end,
    },
}
