-- Jediwind: Starwind's blasters, fired the way Jediwind's guns are.
--
-- Rules only, with no game calls, so the unit tests load this file as it is
-- (apps/components_tests/jediwind/teststarwindguns.cpp); the load script
-- scripts/jediwind/gunforge.lua puts them in the game.
--
-- A blaster stays Starwind's (or Starwind Enhanced's, or Guns and Gear's): its
-- look, name, icon, script, enchantment, weight, value and speed are its own.
-- Only its shooting is one of Jedi Academy's guns' (components/jediwind/weapons/gun.hpp):
-- its model path names the gun it fires as and the mesh it looks like
-- (components/jediwind/saber/blastermodel.hpp).
--
-- Pistol cells, arrows in Starwind, become bolts: a Jediwind gun is a crossbow
-- to Morrowind, held in the right hand, and any cell fits any gun.

local M = {}

--- There only with the user's Jedi Academy install mounted: no guns without it.
M.packFile = 'jediacademy/ext_data/weapons.dat'
--- Starwind - FPS Overhaul fires every blaster by itself: where it is loaded its guns are left to it.
M.otherMod = 'scripts/plasma_crossbows/player.lua'

M.TYPE = { bow = 9, crossbow = 10, arrow = 12, bolt = 13 }

--- Weapon record id -> the gun it fires as (a name in components/jediwind/weapons/gun.cpp).
M.guns = {
    -- Pistols
    ['sw_pistolblasternoshield'] = 'pistol',
    ['sw_pistolblasternoshield2'] = 'pistol',
    ['sw_pistolblasternoshield3'] = 'dl44',
    ['sw_pistolblasternoshieldgreat'] = 'dl44',
    ['sw_revolver'] = 'dl44',
    ['sw_blasterpistoltwitch'] = 'pistol',
    ['sw_pistolblaster'] = 'pistol',
    ['sw_pistolblastech'] = 'pistol',
    ['sw_pistolblastark'] = 'dl44',
    ['sw_pistolblaststrong'] = 'dl44',
    ['sw_pistolblaststrongun'] = 'dl44',
    ['sw_pistolblastuni'] = 'dl44',
    ['sw_disruptpistol'] = 'dl44',
    ['swgg_bryar'] = 'pistol', -- Guns and Gear's, as all that start so
    ['swgg_scout'] = 'dl44',
    ['swgg_worn'] = 'pistol',
    ['swgg_echanipistol'] = 'pistol',
    ['swgg_dl44'] = 'dl44',
    -- Blaster rifles
    ['sw_blasterpistol'] = 'rifle',
    ['sw_blasterpistolworn'] = 'rifle',
    ['sw_blasterpistolbeero'] = 'rifle',
    ['sw_arkblasterpistol'] = 'rifle',
    ['sw_arkblasterpistolun'] = 'rifle',
    ['sw_blasterrifle'] = 'rifle',
    ['sw_blasterrifleold'] = 'rifle',
    ['sw_blasterrifleworn'] = 'rifle',
    ['sw_blasterrifleark'] = 'rifle',
    ['sw_blasterrifleech'] = 'rifle',
    ['sw_blasterriflemando'] = 'rifle',
    ['sw_blasterriflebounty1'] = 'rifle',
    ['sw_blasterriflebounty2'] = 'rifle',
    ['sw_blasterriflebounty4'] = 'rifle',
    ['sw_blasterriflestrong'] = 'rifle',
    ['sw_blasterriflestrongest'] = 'rifle',
    ['sw_blasterriflestrongestun'] = 'rifle',
    ['sw_blasterrifleholo'] = 'rifle',
    ['sw_blasterriflegavan'] = 'rifle',
    ['sw_blasterriflenew1ech'] = 'rifle',
    ['sw_blasterriflenew1mand'] = 'rifle',
    ['sw_blasterriflenew1ark'] = 'rifle',
    ['sw_blasterriflenew1chea'] = 'rifle',
    ['sw_blasterg7'] = 'rifle',
    ['sw_serenrifle'] = 'rifle',
    ['sw_moorifle'] = 'rifle',
    ['swe_chromeblasterrifle'] = 'rifle',
    ['swe_czblasterrifle'] = 'rifle',
    -- Tusken rifles
    ['sw_tuskenrifle'] = 'tusken',
    ['sw_tuskenriflespec'] = 'tusken',
    -- Sniper rifles: the disruptor, for its scope
    ['sw_blastersniper'] = 'disruptor',
    ['sw_blastersniperech'] = 'disruptor',
    ['sw_blastersniperark'] = 'disruptor',
    -- Bowcasters
    ['sw_blasterriflewook'] = 'bowcaster',
    ['sw_blasterriflewooklok'] = 'bowcaster',
    ['sw_blasterriflelok'] = 'bowcaster',
    ['sw_blasterriflezoboo'] = 'bowcaster',
    ['sw_docspistols'] = 'bowcaster',
    -- Repeaters
    ['sw_blasterrifleordo'] = 'repeater',
    ['sw_blasterrepeater'] = 'repeater',
    ['sw_blasterrepeatercow'] = 'repeater',
    ['sw_blasterrepeaterevga'] = 'repeater',
    ['sw_blasterrepeaterlok'] = 'repeater',
    ['sw_blasterrepeaterstrong'] = 'repeater',
    ['sw_blasterrepeatertank'] = 'repeater',
    ['sw_blasterrepeaterweak'] = 'repeater',
    ['sw_exprepeater'] = 'repeater',
    -- Flechette rifles
    ['sw_blasterrifleflechette'] = 'flechette',
    ['sw_blasterrifleoldflechette'] = 'flechette',
    ['sw_blasterpistolflechette'] = 'flechette',
    ['sw_blasterpistolwornflechette'] = 'flechette',
    -- Jawa shockcasters: the ion gun
    ['sw_blasterriflejawa'] = 'demp2',
    ['sw_blasterriflejawabetter'] = 'demp2',
}

--- Ranged weapons of Starwind's that stay as they are.
M.kept = {
    ['sw_blasterdroidfly'] = true, -- "Droid Parts": the gun built into a flying droid, with no model
    ['sw_blasterdroidstrong'] = true,
    ['sw_grenadelauncharatech'] = true, -- takes grenades only, by a script of Starwind's
    ['sw_grenadelauncharkanian'] = true,
    ['sw_flamethrowertest'] = true, -- the developers' tests
    ['sw_testweapon2'] = true,
}

--- The cells, which the guns load from the pack by themselves (scripts/jediwind/gun.lua).
M.cells = {
    ['sw_blastboltarrow'] = true,
    ['sw_blastarrowgreater'] = true,
    ['sw_blastarrowbest'] = true,
    ['sw_blastbolt'] = true,
    ['sw_blastboltgreater'] = true,
    ['sw_blastboltbest'] = true,
    ['sw_blastboltmult'] = true,
    ['sw_blastboltmultnorm'] = true,
    ['sw_blastboltmultgreat'] = true,
    ['sw_flechettebolt'] = true,
    ['swe_blastboltyellow'] = true,
    ['swe_blastboltorange'] = true,
    ['swe_blastboltpurple'] = true,
    ['swe_blastboltpink'] = true,
}

--- Meshes that lie in their file in neither of the usual two ways.
M.holds = { ['ig/weapons/disruptorpistol'] = 'flipped' }

--- A bolt's damage, in the Starwind weapon's: less for a gun that sends many
--- bolts (ten a second, or five at once), so that a burst is worth about what
--- it was. One otherwise.
M.damage = { repeater = 0.4, flechette = 0.5 }

--- The model path of a gun that fires as `kind` and looks like the mesh `model`
--- of a weapon of type `weaponType`; nil if that is not a mesh file.
function M.model(kind, model, weaponType)
    local mesh = model:lower():gsub('\\', '/'):gsub('^meshes/', ''):match('^(.+)%.nif$')
    if not mesh then return nil end
    local hold = M.holds[mesh] or (weaponType == M.TYPE.bow and 'bow' or 'crossbow')
    return ('meshes/jediwind/blasters/%s.%s/%s.jwblaster'):format(kind, hold, mesh)
end

--- What changes in the weapon record `source` (read: model, type and the chop
--- damage) for it to fire as `kind`; nil if it cannot.
function M.gunFields(kind, source)
    local model = M.model(kind, source.model, source.type)
    if not model then return nil end
    local scale = M.damage[kind] or 1
    local function damage(value)
        if value <= 0 then return 0 end
        return math.max(1, math.floor(value * scale + 0.5))
    end
    return {
        model = model, type = M.TYPE.crossbow,
        chopMinDamage = damage(source.chopMinDamage), chopMaxDamage = damage(source.chopMaxDamage),
    }
end

return M
