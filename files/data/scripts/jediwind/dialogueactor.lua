-- Jediwind: the one the player is talking with. The world goes on during a
-- conversation (scripts/jediwind/dialogue.lua), so whoever is spoken to puts
-- their own business aside, stands still and turns to the player until the
-- talk is over. The player's script says "stay" every fraction of a second;
-- when it stops saying so (the talk ended, however it ended) they go back to
-- what they were doing.

local core = require('openmw.core')
local self = require('openmw.self')
local types = require('openmw.types')

-- Simulated seconds without a "stay" after which they let go.
local sLetGoAfter = 1.5
-- Radians a second they turn to the player.
local sTurnSpeed = 4

local held = nil -- { player, last }

local function letGo()
    if held then
        held = nil
        self:enableAI(true)
        self.controls.yawChange = 0
    end
end

return {
    engineHandlers = {
        onUpdate = function(dt)
            if not held then
                return
            end
            local player = held.player
            if core.getSimulationTime() - held.last > sLetGoAfter or not player:isValid()
                or types.Actor.isDead(self) then
                letGo()
                return
            end
            self.controls.movement = 0
            self.controls.sideMovement = 0
            self.controls.run = false
            self.controls.jump = false
            self.controls.use = 0
            local to = player.position - self.position
            local want = math.atan2(to.x, to.y)
            local turn = want - self.rotation:getYaw()
            turn = (turn + math.pi) % (2 * math.pi) - math.pi
            local step = sTurnSpeed * dt
            self.controls.yawChange = math.max(-step, math.min(step, turn))
        end,
        onInactive = letGo,
        onSave = function()
            return { held = held ~= nil }
        end,
        onLoad = function(data)
            -- Saved while held: nobody is talking after a load.
            if data and data.held then
                self:enableAI(true)
            end
        end,
    },
    eventHandlers = {
        JediwindDialogueHold = function(e)
            if e.hold and e.player then
                if not held then
                    self:enableAI(false)
                end
                held = { player = e.player, last = core.getSimulationTime() }
            else
                letGo()
            end
        end,
    },
}
