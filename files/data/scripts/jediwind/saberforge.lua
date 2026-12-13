-- Jediwind: turns Morrowind's melee weapons into lightsabers as the content is
-- loaded (scripts/jediwind/vanillasabers.lua says which into what).
--
-- Each record keeps its id, type, enchantment, script, value and condition and
-- gets the saber's name, model, icon and numbers: everyone who carries, sells
-- or guards the weapon has the saber, in old saves too, and quests still find
-- what they look for. Quest weapons and artifacts are not touched; for the
-- people who carry one, a saber of their own is made here and given to them by
-- scripts/jediwind/questarms.lua.
--
-- Only where the pack that has the hilts is mounted (a jedi-academy-archive
-- line in openmw.cfg); take the line away and the weapons are Morrowind's again.

local content = require('openmw.content')
local vfs = require('openmw.vfs')

local rules = require('scripts.jediwind.vanillasabers')

if not vfs.fileExists(rules.packFile) then
    return
end

local records = content.weapons.records

local function forge(id, entry, source)
    local fields = rules.fields(entry, source)
    fields.template = source
    records[id] = fields
end

local sabers, standIns = 0, 0
for id, entry in pairs(rules.standIns) do
    local source = records[id]
    if source then
        local fields = rules.fields(entry, source)
        fields.template = source
        fields.enchant = ''
        fields.mwscript = ''
        fields.value = math.max(20, math.floor(source.value * rules.standInValue))
        fields.isMagical = false
        records[rules.standInPrefix .. id] = fields
        standIns = standIns + 1
    end
end
local function exchange(id, entry)
    local source = records[id]
    -- A weapon another mod made a saber or a gun of is that mod's.
    if source and source.model:lower():sub(-8) ~= '.jwsaber' and source.type <= 8 then
        forge(id, entry, source)
        sabers = sabers + 1
    end
end
for id, entry in pairs(rules.weapons) do
    exchange(id, entry)
end
for id, original in pairs(rules.copies) do
    exchange(id, rules.weapons[original])
end
print(('Jediwind: %d weapons are lightsabers, %d more for the bearers of quest weapons'):format(sabers, standIns))
