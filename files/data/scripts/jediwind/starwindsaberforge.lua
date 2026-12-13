-- Jediwind: makes Starwind's lightsabers Jediwind's, as the content is loaded
-- (scripts/jediwind/starwindsabers.lua says how). Everyone who carries, sells
-- or seeks one has the same item as before, in old saves too. Without Starwind
-- there is nothing to change.

local content = require('openmw.content')
local vfs = require('openmw.vfs')

local crystals = require('scripts.jediwind.crystalrules')
local rules = require('scripts.jediwind.starwindsabers')

if not vfs.fileExists(rules.packFile) then
    return
end

local records = content.weapons.records
local enchantments = content.enchantments.records

--- The constant enchantment that is a crystal's gift (one record a crystal).
local gifts = {}
local function gift(crystal)
    if not gifts[crystal] then
        local effects = {}
        for _, e in ipairs(crystals.crystals[crystal].effects) do
            effects[#effects + 1] = {
                id = e.id, affectedAttribute = e.attribute, affectedSkill = e.skill,
                magnitudeMin = e.magnitude, magnitudeMax = e.magnitude,
            }
        end
        gifts[crystal] = 'jediwind_crystal_' .. crystal
        enchantments[gifts[crystal]] = { type = content.enchantments.TYPE.ConstantEffect, effects = effects }
    end
    return gifts[crystal]
end

local sabers = {}
for i = 1, #records do
    local source = records[i]
    if rules.saberOfModel(source.model) then
        sabers[#sabers + 1] = source.id
    end
end
local count = 0
for _, id in ipairs(sabers) do
    local source = records[id]
    local fields, crystal = rules.fields(source, crystals)
    if fields then
        fields.template = source
        if crystal then
            fields.enchant = gift(crystal)
        end
        records[id] = fields
        count = count + 1
    end
end
if count > 0 then
    print(("Jediwind: %d of Starwind's lightsabers have Jediwind's blades"):format(count))
end
