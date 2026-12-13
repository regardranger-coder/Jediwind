-- Jediwind: Starwind's lightsabers, as lightsabers of Jediwind's.
--
-- Rules only, with no game calls, so the unit tests load this file as it is
-- (apps/components_tests/jediwind/teststarwindsabers.cpp); the load script
-- scripts/jediwind/starwindsaberforge.lua puts them in the game.
--
-- A saber stays Starwind's (or Starwind Enhanced's, or Guns and Gear's): its
-- id, hilt, name, icon, speed, reach, weight and value are its own. Its blade
-- is Jediwind's: the model path names the hilt's mesh and the blade's colour
-- (components/jediwind/saber/saberloader.hpp), and from there on it is a
-- lightsaber like any other, to the engine and to the Saber tab. The colour is
-- the crystal's in it, whose gift it gets (scripts/jediwind/crystalrules.lua)
-- in place of Starwind's one enchantment for all (Turn Undead, so that the
-- saber counts as magical: every lightsaber does now), and whose strength: a
-- red blade cuts deeper.
--
-- Starwind wields most single sabers in both hands; Jedi Academy has no such
-- thing. They become one-handed weapons of the same skill, so that any style
-- can be chosen and a second one lit in the off hand. Double-bladed sabers and
-- pikes fight in the staff style.
--
-- Sabers are known by their meshes, so that another mod's record on one of
-- them is a lightsaber too. The electroblades are not lightsabers.

local M = {}

--- There only with the user's Jedi Academy install mounted: no saber moves or sounds without it.
M.packFile = 'jediacademy/ext_data/weapons.dat'

M.TYPE = {
    shortOne = 0, longOne = 1, longTwo = 2, bluntOne = 3, bluntTwoClose = 4, bluntTwoWide = 5, spear = 6,
}

--- The colour in a name like "l_bl_cl" -> the crystal.
local sColours = { bl = 'blue', gr = 'green', pr = 'purple', rd = 'red', ye = 'yellow' }
--- What such a name begins with -> the shape of the saber.
local sShapes = { l = 'single', s = 'single', s1 = 'single', tw = 'double', sp = 'pike' }

--- The other meshes -> shape and crystal. `colour` instead of a crystal: a blade no crystal gives.
local sMeshes = {
    ['ig/weapons/lightsabblue'] = { 'single', 'blue' },
    ['ig/weapons/lightsabed'] = { 'single', 'red' },
    ['ig/weapons/lightsabgreen'] = { 'single', 'green' },
    ['ig/weapons/lightsaboran'] = { 'single', 'orange' },
    ['ig/weapons/lightsabpurp'] = { 'single', 'purple' },
    ['ig/weapons/lightsabsilv'] = { 'single', 'white' },
    ['ig/weapons/lightsabyell'] = { 'single', 'yellow' },
    ['ig/weapons/lightsabblkcor'] = { 'single', 'void' },
    ['ig/weapons/darksaber'] = { 'single', 'void' },
    ['ig/weapons/shortoran'] = { 'single', 'orange' },
    ['ig/weapons/lightdblblue'] = { 'double', 'blue' },
    ['ig/weapons/lightdblgree'] = { 'double', 'green' },
    ['ig/weapons/lightdbljaina'] = { 'double', 'red' },
    ['ig/weapons/lightdbloran'] = { 'double', 'orange' },
    ['ig/weapons/lightdblpurp1'] = { 'double', 'purple' },
    ['ig/weapons/lightdblred'] = { 'double', 'red' },
    ['ig/weapons/lightdblyell'] = { 'double', 'yellow' },
    ['ig/weapons/sabspearblue'] = { 'pike', 'blue' },
    ['ig/weapons/sabspeargreen'] = { 'pike', 'green' },
    ['ig/weapons/sabspearorang'] = { 'pike', 'orange' },
    ['ig/weapons/sabspearpurp'] = { 'pike', 'purple' },
    ['ig/weapons/sabspearred'] = { 'pike', 'red' },
    ['ig/weapons/sabspearyell'] = { 'pike', 'yellow' },
    ['lg/weapon/spblack'] = { 'pike', 'void' },
    ['lg/weapon/spsilver'] = { 'pike', 'white' },
    -- The joke saber, which is also the one a Bound Longsword spell conjures:
    -- it must not be opened for its crystal, so its blue is no crystal's.
    ['ig/weapons/dildosaber'] = { 'single', colour = '2a6bff' },
}

--- What a saber's hilt is: { hilt, shape, crystal or colour }, or nil for any other model.
-- `model` is a weapon record's, with or without "meshes/" and either slash.
function M.saberOfModel(model)
    if type(model) ~= 'string' then
        return nil
    end
    local hilt = string.lower(model):gsub('\\', '/'):gsub('^meshes/', ''):match('^(.+)%.nif$')
    if not hilt then
        return nil
    end
    local known = sMeshes[hilt]
    if known then
        return { hilt = hilt, shape = known[1], crystal = known[2], colour = known.colour }
    end
    local shape, colour = hilt:match('^lg/weapon/(%w+)_(%a%a)_[%w_]+$')
    if shape and sShapes[shape] and sColours[colour] then
        return { hilt = hilt, shape = sShapes[shape], crystal = sColours[colour] }
    end
    return nil
end

--- Names under which an icon for a hilt with a crystal is looked up, the most
--- fitting first: the same hilt in another colour, then any of its shape.
function M.iconKeys(hilt, crystal)
    local saber = M.saberOfModel(hilt .. '.nif')
    if not saber then
        return {}
    end
    local family = hilt:gsub('^(lg/weapon/%w+_)%a%a_', '%1')
    return { family .. '/' .. crystal, saber.shape .. '/' .. crystal }
end

local sOneHanded = { [M.TYPE.longTwo] = M.TYPE.longOne, [M.TYPE.bluntTwoClose] = M.TYPE.bluntOne }
local sDamage = {
    'chopMinDamage', 'chopMaxDamage', 'slashMinDamage', 'slashMaxDamage', 'thrustMinDamage', 'thrustMaxDamage',
}

--- What changes in a weapon record (`source`) that is one of Starwind's
--- sabers: the fields, and the crystal in it (nil: a blade no crystal gives,
--- whose enchantment stays). Nil for any other weapon. `crystals` is
--- scripts/jediwind/crystalrules.lua.
function M.fields(source, crystals)
    if source.type < M.TYPE.shortOne or source.type > M.TYPE.spear then
        return nil
    end
    local saber = M.saberOfModel(source.model)
    if not saber then
        return nil
    end
    local fields = {
        type = sOneHanded[source.type] or source.type,
        -- Starwind's scripts stand in for the sounds of a saber drawn, put away and humming: it has its own now.
        mwscript = '',
    }
    if not saber.crystal then
        fields.model = crystals.saberDirectory .. saber.hilt .. '.' .. saber.colour .. '.jwsaber'
        return fields, nil
    end
    fields.model = crystals.model({ hilt = saber.hilt, crystal = saber.crystal, lens = 'none' })
    fields.isMagical = true
    local factor = crystals.crystals[saber.crystal].damage
    for _, name in ipairs(sDamage) do
        fields[name] = math.min(255, math.floor(source[name] * factor + 0.5))
    end
    return fields, saber.crystal
end

return M
