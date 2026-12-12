-- Jediwind: the player's direction combos and double-tap dodges, without game
-- API (unit-tested in apps/components_tests/jediwind/testcombos.cpp).
--
-- A tap is a movement direction pressed from no movement or from another
-- direction. While attacking (attack held, or pressed a moment ago), the last
-- taps can make a combo, a unique saber move:
--   back, forward                              a spin slash
--   forward, forward                           a lunge (the staff: a spin slash)
--   back, back                                 a backstab
-- Outside an attack the same direction tapped twice quickly is a dodge (a hop).
-- Left, right, left is no combo here: those are plain swings, and the third comes
-- down from overhead (comboSwing in components/jediwind/combat/saberchain.hpp).
-- The kata has a key of its own (scripts/jediwind/controls.lua).
-- These combos are Jediwind's own; Jedi Academy starts its special moves with
-- a direction and the attack (or both attacks) at once, which still works.
local M = {}

M.defaults = {
    combos = true, -- direction combos while attacking
    comboWindow = 0.9, -- seconds from a combo's first tap to its last
    attackGrace = 0.5, -- seconds after an attack press that still count as attacking
    doubleTapDodge = true, -- a direction tapped twice hops that way
    doubleTapWindow = 0.3, -- seconds between the two taps
    easyAcrobatics = true, -- flips, aerials and rolls do not wait for the Acrobatics skill
    comboMessages = true, -- name the move a combo starts
    gore = true, -- saber cuts sizzle and throw burned chunks; kills take bodies apart
    dismemberChance = 0.5, -- share of saber kills that take a limb off
    goreChunks = 1, -- how many burned chunks fly, times the usual
}

-- A longer combo would go before the shorter ones its last taps make.
M.combos = {
    { taps = { 'back', 'forward' }, move = 'spinslash' },
    { taps = { 'forward', 'forward' }, move = 'lunge' },
    { taps = { 'back', 'back' }, move = 'backstab' },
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

-- The move the latest taps make, all within `window` of now; nil for none.
-- `style` is the saber style in use ("fast", "medium", "strong", "staff").
function M.match(tracker, now, window, style)
    local taps = tracker.taps
    for _, combo in ipairs(M.combos) do
        local n = #combo.taps
        if #taps >= n and now - taps[#taps - n + 1].time <= window then
            local same = true
            for i = 1, n do
                if taps[#taps - n + i].direction ~= combo.taps[i] then
                    same = false
                    break
                end
            end
            if same then
                if combo.move == 'lunge' and style == 'staff' then
                    return 'spinslash' -- the staff has no lunge
                end
                return combo.move
            end
        end
    end
    return nil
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
