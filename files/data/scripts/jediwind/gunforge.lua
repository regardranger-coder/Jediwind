-- Jediwind: lets Starwind's blasters fire as Jediwind's own guns do
-- (scripts/jediwind/gun.lua), as the content is loaded. Which fires as what is
-- in scripts/jediwind/starwindguns.lua; their looks, names and the rest stay.
-- Without Starwind there is nothing to change.

local content = require('openmw.content')
local vfs = require('openmw.vfs')

local rules = require('scripts.jediwind.starwindguns')

if not vfs.fileExists(rules.packFile) then
    return
end

local records = content.weapons.records

if vfs.fileExists(rules.otherMod) then
    if records['sw_blasterrifle'] then
        print("Jediwind: Starwind - FPS Overhaul is loaded: Starwind's guns are left to it")
    end
    return
end

local guns, cells = 0, 0
for id, kind in pairs(rules.guns) do
    local source = records[id]
    if source and (source.type == rules.TYPE.bow or source.type == rules.TYPE.crossbow) then
        local fields = rules.gunFields(kind, source)
        if fields then
            fields.template = source
            records[id] = fields
            guns = guns + 1
        end
    end
end
for id in pairs(rules.cells) do
    local source = records[id]
    if source then
        cells = cells + 1
        if source.type == rules.TYPE.arrow then
            records[id] = { template = source, type = rules.TYPE.bolt }
        end
    end
end
if guns > 0 then
    print(("Jediwind: %d of Starwind's blasters fire as Jedi Academy's guns, with %d kinds of cell"):format(guns, cells))
end
