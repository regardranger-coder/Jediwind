-- Jediwind: the kill cam's shot, without any game API (components-tests runs
-- it: JediwindKillCam.*). The shot: the camera moves from where it is in to
-- a ring round a point between the player and the one they killed (the pan),
-- then sweeps round that ring (the orbit), all in real time while the world
-- runs slow; the world comes back to speed over the last moment.
-- Where something stands in the way the camera is drawn in toward the point
-- watched (M.fit), and it goes round the side, and as far, as there is room.
-- Points are plain { x, y, z } tables; angles in radians. Camera angles are
-- OpenMW's: yaw from +Y (north) toward +X (east), pitch positive looking down.

local M = {}

--- The settings and their defaults (scripts/jediwind/killcam.lua shows them).
M.defaults = {
    enabled = true,
    onlyLast = true, -- only the blow that kills the last one fighting the player
    chance = 100, -- per cent
    slowMotion = 25, -- per cent of normal speed
    duration = 3.0, -- seconds, real time, the whole shot
    pan = 0.5, -- seconds of it moving in
    distance = 160, -- the ring's radius
    height = 30, -- the ring above the point watched
    sweep = 120, -- degrees round the ring
    direction = 'random', -- 'random', 'left', 'right'
}

--- How long the world takes to come back to speed at the end (seconds, real time).
M.recover = 0.35
--- The point watched: this far above the feet, between the two.
M.focusHeight = 80

local function lerp(a, b, t)
    return a + (b - a) * t
end

local function clamp01(t)
    if t ~= t then
        return 0
    end
    return math.max(0, math.min(1, t))
end

--- Smooth start and stop: 0 at 0, 1 at 1, flat at both ends.
function M.ease(t)
    t = clamp01(t)
    return t * t * (3 - 2 * t)
end

--- Camera yaw and pitch to look along (dx, dy, dz).
function M.lookAngles(dx, dy, dz)
    local flat = math.sqrt(dx * dx + dy * dy)
    if flat < 1e-6 and math.abs(dz) < 1e-6 then
        return 0, 0
    end
    return math.atan2(dx, dy), -math.atan2(dz, flat)
end

--- Whether a killing blow gets a kill cam: `blow` = { last = bool }, `roll` in [0, 1).
function M.shouldPlay(blow, settings, roll)
    if not settings.enabled then
        return false
    end
    if settings.onlyLast and not blow.last then
        return false
    end
    return roll * 100 < (settings.chance or 100)
end

--- The point watched: between the player's and the victim's feet, raised.
function M.focus(player, victim)
    return {
        x = (player.x + victim.x) / 2,
        y = (player.y + victim.y) / 2,
        z = (player.z + victim.z) / 2 + M.focusHeight,
    }
end

--- The shot from the camera where it is (`camera`) round `focus`; `sideRoll`
--- in [0, 1) picks the way round when the direction is random.
function M.plan(camera, focus, settings, sideRoll)
    local dx, dy = camera.x - focus.x, camera.y - focus.y
    local radius = math.sqrt(dx * dx + dy * dy)
    local angle = radius > 1 and math.atan2(dy, dx) or 0
    local sign
    if settings.direction == 'left' then
        sign = 1
    elseif settings.direction == 'right' then
        sign = -1
    else
        sign = (sideRoll or 0) < 0.5 and 1 or -1
    end
    local duration = math.max(0.2, settings.duration or M.defaults.duration)
    return {
        focus = focus,
        startAngle = angle,
        startRadius = math.max(radius, 1),
        startHeight = camera.z - focus.z,
        radius = math.max(10, settings.distance or M.defaults.distance),
        height = settings.height or M.defaults.height,
        sweep = sign * math.rad(settings.sweep or M.defaults.sweep),
        pan = math.max(0, math.min(settings.pan or M.defaults.pan, duration * 0.9)),
        duration = duration,
    }
end

--- The shot's path is tried at this many steps.
M.steps = 32
--- Room enough: this much of the ring's distance all the way round.
M.room = 0.7

--- How much of the way out to the path the camera can go, at each step (1: all of it).
--- `clear(focus, position)` gives the distance that is free from the one toward the other.
--- Also the least free distance on the ring.
local function reachOf(plan, clear)
    local f = plan.focus
    local found, worst = {}, math.huge
    for i = 0, M.steps do
        local t = plan.duration * i / M.steps
        local p = M.shot(plan, t)
        local dx, dy, dz = p.x - f.x, p.y - f.y, p.z - f.z
        local far = math.sqrt(dx * dx + dy * dy + dz * dz)
        local free = math.max(0, math.min(far, clear(f, p)))
        found[i] = far > 0 and free / far or 1
        if t >= plan.pan then
            worst = math.min(worst, free)
        end
    end
    return found, worst
end

--- Draws the camera in before it gets to an obstacle and lets it out after: the least of the
--- steps around, then their mean, which never goes over what was free at a step.
function M.smooth(reach)
    local function around(values, i, combine)
        local result, count = nil, 0
        for j = math.max(0, i - 2), math.min(M.steps, i + 2) do
            result = result and combine(result, values[j]) or values[j]
            count = count + 1
        end
        return result, count
    end
    local least, mean = {}, {}
    for i = 0, M.steps do
        least[i] = around(reach, i, math.min)
    end
    for i = 0, M.steps do
        local sum, count = around(least, i, function(a, b) return a + b end)
        mean[i] = sum / count
    end
    return mean
end

--- M.plan, fitted to its surroundings (see reachOf for `clear`): the first of these with
--- room all round: the whole sweep one way, the other way if the direction is random, then
--- shorter sweeps; failing that the one with the most room.
function M.fit(camera, focus, settings, sideRoll, clear)
    local plan = M.plan(camera, focus, settings, sideRoll)
    local ways = { plan.sweep }
    if settings.direction ~= 'left' and settings.direction ~= 'right' then
        ways[2] = -plan.sweep
    end
    local enough = M.room * math.sqrt(plan.radius * plan.radius + plan.height * plan.height)
    local best, bestReach, most = plan.sweep, nil, -1
    for _, part in ipairs({ 1, 0.75, 0.5, 0.25 }) do
        for _, way in ipairs(ways) do
            plan.sweep = way * part
            local reach, worst = reachOf(plan, clear)
            if worst > most + 1 then
                best, bestReach, most = plan.sweep, reach, worst
            end
            if worst >= enough then
                break
            end
        end
        if most >= enough then
            break
        end
    end
    plan.sweep = best
    plan.reach = M.smooth(bestReach)
    return plan
end

--- The camera at `t` seconds into the shot: a position and yaw, pitch looking at the focus.
function M.shot(plan, t)
    local angle, radius, height
    if t < plan.pan then
        local k = M.ease(t / plan.pan)
        angle = plan.startAngle
        radius = lerp(plan.startRadius, plan.radius, k)
        height = lerp(plan.startHeight, plan.height, k)
    else
        local orbit = plan.duration - plan.pan
        local k = orbit > 0 and M.ease((t - plan.pan) / orbit) or 1
        angle = plan.startAngle + plan.sweep * k
        radius = plan.radius
        height = plan.height
    end
    local f = plan.focus
    if plan.reach then
        local step = clamp01(t / plan.duration) * M.steps
        local i = math.min(math.floor(step), M.steps - 1)
        local reach = lerp(plan.reach[i], plan.reach[i + 1], step - i)
        radius = radius * reach
        height = height * reach
    end
    local position = { x = f.x + math.cos(angle) * radius, y = f.y + math.sin(angle) * radius, z = f.z + height }
    local yaw, pitch = M.lookAngles(f.x - position.x, f.y - position.y, f.z - position.z)
    return position, yaw, pitch
end

--- The world's speed (1 normal) at `t` seconds into a shot of `duration`:
--- slow, and back to normal over the last moment.
function M.timeScale(t, duration, slowMotion)
    local slow = math.max(0.01, math.min(1, (slowMotion or M.defaults.slowMotion) / 100))
    local left = duration - t
    if left >= M.recover then
        return slow
    end
    return lerp(1, slow, clamp01(left / M.recover))
end

return M
