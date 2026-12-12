-- Jediwind: one of the road encounters' people (added by
-- scripts/jediwind/encounterworld.lua with the init data below). Sets their
-- numbers once, takes their side for the Force (each order knows only its
-- own side's powers, and the dark side marks its people's bodies), arms
-- them, and once a second makes sure they are fighting the right enemy:
-- the other side's people of the encounter, and the player when their side
-- fights the player.
--
-- Init data: side ('dark' | 'light'), rank (1..3), stats (from
-- encounterrules.memberStats), foes (the other side's people), player,
-- hostile (fights the player), charge (comes for the player at once),
-- wander (how far they wander when not fighting; 600 if nil).

local core = require('openmw.core')
local self = require('openmw.self')
local types = require('openmw.types')
local I = require('openmw.interfaces')

local Actor = types.Actor

--- The alignment rating each rank stands at (the dark side's mark on the
--- body grows from -50 and is full at -150).
local sRatings = { 80, 115, 150 }
--- How near a foe has to be to be fought, and the player when not charging.
local sFoeReach = 3000
local sPlayerReach = 1500

local data = nil
local applied = false
local sinceThink = 1

local function setSkill(name, value)
    local skill = types.NPC.stats.skills[name]
    if skill then
        skill(self).base = value
    end
end

local function apply()
    local s = data.stats
    Actor.stats.level(self).current = s.level
    for _, name in ipairs({ 'longblade', 'spear', 'shortblade', 'bluntweapon' }) do
        setSkill(name, s.weaponSkill)
    end
    setSkill('acrobatics', s.acrobatics)
    setSkill('mysticism', data.side == 'mandalorian' and 0 or s.mysticism)
    setSkill('block', math.floor(s.weaponSkill * 0.6))
    local attributes = Actor.stats.attributes
    attributes.willpower(self).base = s.willpower
    attributes.strength(self).base = s.strength
    attributes.agility(self).base = s.agility
    attributes.speed(self).base = s.speed
    attributes.endurance(self).base = s.endurance
    local health = Actor.stats.dynamic.health(self)
    health.base = s.health
    health.current = s.health
    local fatigue = Actor.stats.dynamic.fatigue(self)
    fatigue.current = fatigue.base
    Actor.stats.ai.fight(self).base = data.hostile and 100 or 30
    Actor.stats.ai.flee(self).base = 0
    -- The saber and the Force are their weapons: no spells from the class.
    pcall(function()
        local spells = Actor.spells(self)
        local ids = {}
        for _, spell in pairs(spells) do
            if spell.type == core.magic.SPELL_TYPE.Spell then
                ids[#ids + 1] = spell.id
            end
        end
        for _, id in ipairs(ids) do
            spells:remove(id)
        end
    end)
    -- Dressed and armed.
    local equipment = Actor.getEquipment(self)
    for index, item in ipairs(Actor.inventory(self):getAll()) do
        if types.Weapon.objectIsInstance(item) then
            equipment[Actor.EQUIPMENT_SLOT.CarriedRight] = item
        elseif types.Armor.objectIsInstance(item) then
            -- Slots beyond Ammunition ask the engine for the item's natural slot.
            equipment[Actor.EQUIPMENT_SLOT.Ammunition + index] = item
        elseif types.Clothing.objectIsInstance(item) then
            local kind = types.Clothing.record(item).type
            if kind == types.Clothing.TYPE.Robe then
                equipment[Actor.EQUIPMENT_SLOT.Robe] = item
            elseif kind == types.Clothing.TYPE.Shoes then
                equipment[Actor.EQUIPMENT_SLOT.Boots] = item
            end
        end
    end
    Actor.setEquipment(self, equipment)
end

local function takeSide()
    if data.side == 'mandalorian' then return end
    local rating = sRatings[data.rank] or sRatings[1]
    Actor.setJediwindAlignment(self, data.side == 'dark' and -rating or rating)
end

local function alive(actor)
    return actor and actor:isValid() and actor.count > 0 and not Actor.isDead(actor)
end

local function think()
    if Actor.isDead(self) then
        return
    end
    local package = I.AI.getActivePackage()
    if package and package.type == 'Combat' and alive(package.target) then
        return
    end
    local target, nearest = nil, sFoeReach
    for _, foe in ipairs(data.foes or {}) do
        if alive(foe) then
            local d = (foe.position - self.position):length()
            if d < nearest then
                target, nearest = foe, d
            end
        end
    end
    local player = data.player
    if not target and data.hostile and alive(player) then
        local d = (player.position - self.position):length()
        if data.charge or d < sPlayerReach then
            target = player
        end
    end
    if target then
        I.AI.startPackage({ type = 'Combat', target = target })
    elseif not package then
        I.AI.startPackage({ type = 'Wander', distance = data.wander or 600 })
    end
end

return {
    engineHandlers = {
        onInit = function(initData)
            data = initData
        end,
        onActive = function()
            if data then
                takeSide() -- not kept in the save: taken again whenever the actor comes into play
            end
        end,
        onUpdate = function(dt)
            if not data then
                return
            end
            if not applied then
                applied = true
                apply()
                takeSide()
                if data.side ~= 'mandalorian' then
                    local _, most = Actor.getJediwindForce(self)
                    Actor.setJediwindForce(self, most)
                end
            end
            sinceThink = sinceThink + dt
            if sinceThink >= 1 then
                sinceThink = 0
                think()
            end
        end,
        onSave = function()
            return { data = data, applied = applied }
        end,
        onLoad = function(saved)
            if saved then
                data = saved.data
                applied = saved.applied
            end
        end,
    },
}
