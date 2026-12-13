-- Jediwind: the Daedric Hatesaber in Morrowind (Jediwind's own design).
--
-- The Dremora carry hatesabers: every Dremora Lord, Divayth Fyr's own
-- Dremora and Gothren's two guards, and about one plain Dremora in three.
-- The first time one of them comes into play it is decided once; a chosen
-- one gives up its forged weapons for a Daedric Hatesaber
-- (scripts/jediwind/sabers.lua) and takes it in hand
-- (scripts/jediwind/hatesaberwielder.lua). Summoned Dremora keep their own.
--
-- In the Tower of Tel Fyr, beside Divayth Fyr's other chests in the Hall of
-- Fyr, stands one more: locked, trapped, opened by the last key of his
-- chain. In it lies Bathax's Hateblade, the blade the others were copied
-- from; on its lid a bounty hunter's datapad (Starwind's, where Starwind is
-- loaded; else a paper note) tells where it came from. Both
-- are placed once per game (saves from before them included) and only if
-- Morrowind's own Tel Fyr is there.

local types = require('openmw.types')
local util = require('openmw.util')
local vfs = require('openmw.vfs')
local world = require('openmw.world')
local I = require('openmw.interfaces')

local sKept = require('scripts.jediwind.vanillasabers').kept

--- Creature record id -> the chance that it carries a hatesaber.
local sWielders = {
    ['dremora_lord'] = 1,
    ['dremora_special_fyr'] = 1,
    ['dremora_gothren_guard1'] = 1,
    ['dremora_gothren_guard2'] = 1,
    ['dremora'] = 0.35,
}

local sCell = 'Tower of Tel Fyr, Hall of Fyr'
--- A chest like Divayth Fyr's own (for its mesh) and the key and trap it takes.
local sChestLike = 'de_r_chest_01_tel_fyr'
local sKey = 'key_divayth_fyr'
local sTrap = 'trap_shock00'
local sNoteLike = 'bk_notetoinorra'
--- Starwind's datapad (the mesh and icon of its "Datapad" books), used where its data is loaded.
local sDatapadModel = 'meshes/ig/activators/datapad.nif'
local sDatapadIcon = 'icons/ig/cb1zl-2c6my.dds'
--- On the upper floor, before the bookshelf across from his Scourge's chest, facing the room.
local sChestPosition = util.vector3(4258, 4772, 14854.6)
local sChestTurn = math.rad(90)
local sNotePosition = util.vector3(4258, 4772, 14878)
local sNoteTurn = math.rad(70)

local sNoteText = [[<DIV ALIGN="LEFT"><FONT COLOR="000000" SIZE="3" FACE="Magic Cards"><BR>
[Log, last entries]<BR>
<BR>
...the drive died over a world that is on no chart of mine. A red sky. Black towers like claws. Rivers that burn.<BR>
<BR>
I have taken bounties on nine worlds. I have hunted the Sith, acolyte and lord alike, and I know the sound a red blade makes in the dark. I believed I knew what hate was.<BR>
<BR>
The warriors here are horned, their skin black and red like banked coals, and they do not tire. They carry lightsabers, but wrong ones. The blade is flat, shaped like an old short sword grown long: black at the heart, blood-red at the edge, and crimson lightning crawls over it as if the blade were trying to tear itself apart. It does not hum. It snarls. A Sith Lord's saber is the tool of his anger. These blades are the anger. I watched one cut down three of its bearer's own kin for standing too near.<BR>
<BR>
Their lords call the weapon a hatesaber. Every one of them is a copy of a single blade, the first, carried by a warlord they name Bathax. I took the contract on him myself. Nobody is paying. I wanted to know if it could be done.<BR>
<BR>
It could. It cost me my left hand and my ship. I have his blade. It does not want to be held by me. It wants me to hate it, and I am beginning to.<BR>
<BR>
A door of fire let me out onto an island of giant mushrooms. An old wizard was waiting there, in armor of the same black, horned make those warriors wear, as though he had been expecting a caller. He offered a bed, a healer and a fair price for the blade. I will take all three, and I will not ask what he wants it for.<BR>
<BR>
<BR>
[Appended below, in another hand:]<BR>
<BR>
He thought it was a planet. They always do.<BR>
<BR>
Bathax's blade is in the chest with the rest of my toys, and the key, as ever, is wherever I left it. If you can take it, you have earned it. Do try not to let it have opinions.<BR>
<BR>
- D. F.<BR>
]]

local decided = {} -- actor id -> true: this daedra has had its roll
local toWield = {} -- { actor, item }: to take in hand next frame, once it is in the inventory
local placed = false -- the chest and the note are in Tel Fyr
local recordIds = {} -- chest, note

local sRanged = {
    [types.Weapon.TYPE.MarksmanBow] = true,
    [types.Weapon.TYPE.MarksmanCrossbow] = true,
    [types.Weapon.TYPE.MarksmanThrown] = true,
    [types.Weapon.TYPE.Arrow] = true,
    [types.Weapon.TYPE.Bolt] = true,
}

--- A hatesaber for the forged melee weapons the daedra came with.
--- A quest weapon or artifact (the Daedric Crescent of Lord Dregas Volar) stays in the pack.
local function arm(actor)
    for _, item in ipairs(types.Actor.inventory(actor):getAll(types.Weapon)) do
        if not sRanged[types.Weapon.record(item).type] and not sKept[item.recordId] then
            item:remove()
        end
    end
    local saber = I.Jediwind.giveHatesaber(actor)
    actor:addScript('scripts/jediwind/hatesaberwielder.lua')
    toWield[#toWield + 1] = { actor = actor, item = saber }
end

local function meet(actor)
    if not types.Creature.objectIsInstance(actor) then
        return
    end
    local chance = sWielders[actor.recordId]
    if not chance or decided[actor.id] then
        return
    end
    decided[actor.id] = true
    if types.Actor.isDead(actor) or math.random() >= chance then
        return
    end
    arm(actor)
    print('Jediwind: ' .. actor.recordId .. ' carries a Daedric Hatesaber')
end

local function chestRecord()
    if recordIds.chest and types.Container.record(recordIds.chest) then
        return recordIds.chest
    end
    local like = types.Container.record(sChestLike)
    recordIds.chest = world.createRecord(types.Container.createRecordDraft({
        name = 'Scorched Chest',
        model = like.model,
        weight = 200,
    })).id
    return recordIds.chest
end

--- The hunter's log: a Starwind datapad where Starwind's data is loaded
--- (its mesh and icon are the user's own), else a paper note.
local function noteRecord()
    if recordIds.note and types.Book.record(recordIds.note) then
        return recordIds.note
    end
    local datapad = vfs.fileExists(sDatapadModel)
    recordIds.note = world.createRecord(types.Book.createRecordDraft({
        template = types.Book.record(sNoteLike),
        name = datapad and "Bounty Hunter's Scorched Datapad" or "Bounty Hunter's Scorched Note",
        model = datapad and sDatapadModel or nil,
        icon = datapad and sDatapadIcon or nil,
        text = sNoteText,
        isScroll = true,
        value = datapad and 120 or 50,
        weight = datapad and 1 or nil,
    })).id
    return recordIds.note
end

--- The chest with Bathax's Hateblade and the note, once, where Morrowind's Tel Fyr exists.
local function place()
    if placed then
        return
    end
    if not (types.Container.record(sChestLike) and types.Book.record(sNoteLike)
            and types.Miscellaneous.record(sKey) and pcall(world.getCellByName, sCell)) then
        return -- not Morrowind
    end
    local chest = world.createObject(chestRecord(), 1)
    local inside = types.Container.inventory(chest)
    world.createObject(I.Jediwind.hatesaberRecord(true), 1):moveInto(inside)
    if types.Ingredient.record('ingred_daedras_heart_01') then
        world.createObject('ingred_daedras_heart_01', 3):moveInto(inside)
    end
    types.Lockable.lock(chest, 100)
    types.Lockable.setKeyRecord(chest, sKey)
    types.Lockable.setTrapSpell(chest, sTrap)
    chest:teleport(sCell, sChestPosition, { rotation = util.transform.rotateZ(sChestTurn) })
    world.createObject(noteRecord(), 1):teleport(sCell, sNotePosition,
        { rotation = util.transform.rotateZ(sNoteTurn) })
    placed = true
    print("Jediwind: Bathax's Hateblade locked in a chest in the " .. sCell)
end

return {
    engineHandlers = {
        onActorActive = meet,
        onPlayerAdded = place,
        onUpdate = function()
            if #toWield > 0 then
                for _, w in ipairs(toWield) do
                    if w.actor:isValid() and w.item:isValid() then
                        w.actor:sendEvent('JediwindWieldHatesaber', { item = w.item })
                    end
                end
                toWield = {}
            end
        end,
        onSave = function()
            return { decided = decided, placed = placed, recordIds = recordIds }
        end,
        onLoad = function(data)
            decided = (data and data.decided) or {}
            placed = (data and data.placed) or false
            recordIds = (data and data.recordIds) or {}
        end,
    },
}
