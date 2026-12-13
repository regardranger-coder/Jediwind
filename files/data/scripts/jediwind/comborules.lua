-- Jediwind: the player's double-tap dodges, and the defaults of the combat
-- options, without game API (unit-tested in
-- apps/components_tests/jediwind/testcombos.cpp).
--
-- A tap is a movement direction pressed from no movement or from another
-- direction. Outside an attack the same direction tapped twice quickly is a dodge
-- (a hop). While attacking the directions belong to the swings alone: their combos
-- are Jedi Academy's (components/jediwind/combat/saberchain.hpp).
local M = {}

M.defaults = {
    attackGrace = 0.5, -- seconds after an attack press that still count as attacking
    doubleTapDodge = true, -- a direction tapped twice hops that way
    doubleTapWindow = 0.3, -- seconds between the two taps
    easyAcrobatics = true, -- flips, aerials and rolls do not wait for the Acrobatics skill
    gore = true, -- saber cuts sizzle and throw burned chunks; kills take bodies apart
    dismemberChance = 1, -- share of saber kills that cut the body where the blade went through it
    goreChunks = 1, -- how many burned chunks fly, times the usual
}

-- The dominant direction of a movement input (right and forward in -1..1);
-- nil inside the dead zone.
function M.direction(right, forward, deadZone)
    deadZone = deadZone or 0.5
    if math.max(math.abs(right), math.abs(forward)) < deadZone then
        return nil
    end
    if math.abs(forward) >= math.abs(right) then
        return forward > 0 and 'forward' or 'back'
    end
    return right > 0 and 'right' or 'left'
end

function M.newTracker()
    return { taps = {}, held = nil }
end

function M.clear(tracker)
    tracker.taps = {}
end

-- This frame's direction (nil for none) at time `now`. Returns true when it is
-- a new tap. Taps older than `window` are forgotten.
function M.feed(tracker, direction, now, window)
    local tapped = direction ~= nil and direction ~= tracker.held
    tracker.held = direction
    if tapped then
        table.insert(tracker.taps, { direction = direction, time = now })
    end
    while #tracker.taps > 0 and now - tracker.taps[1].time > window do
        table.remove(tracker.taps, 1)
    end
    while #tracker.taps > 4 do
        table.remove(tracker.taps, 1)
    end
    return tapped
end

-- The direction tapped twice within `window`, as the latest two taps; nil if not.
function M.doubleTap(tracker, window)
    local taps = tracker.taps
    if #taps < 2 then
        return nil
    end
    local a, b = taps[#taps - 1], taps[#taps]
    if a.direction == b.direction and b.time - a.time <= window then
        return b.direction
    end
    return nil
end

return M
