-- Jediwind: the kill cam's shot, without any game API (components-tests runs
-- it: JediwindKillCam.*). The shot: the camera moves from where it is in to
-- a ring round a point between the player and the one they killed (the pan),
-- then sweeps round that ring (the orbit), all in real time while the world
-- runs slow; the world comes back to speed over the last moment.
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
