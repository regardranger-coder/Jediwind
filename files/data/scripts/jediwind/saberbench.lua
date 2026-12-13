-- Jediwind: the inventory's Saber tab, lightsaber modification. The engine
-- draws the tab (MWGui::InventoryWindow) from rows this script sends it
-- (ui._setJediwindSaberBench) and sends back the button pressed (the event
-- JediwindSaberBench: action). The rules are scripts/jediwind/crystalrules.lua;
-- scripts/jediwind/sabers.lua (global) swaps the items (JediwindModifySaber).
--
-- The tab shows the saber in hand, or else the first one carried (Next goes
-- through the others): its crystal and its focusing lens, what each does, and
-- the crystals and lenses carried, each with an Install button. Installing a
-- part gives back the one it replaces; a saber always keeps a crystal.
-- A colourless kyber crystal in a saber can be attuned (it bonds with its
-- wielder and takes its colour; all the Force it asks is spent). One leaning
-- to the dark side can bleed a crystal red; one leaning to the light can
-- heal a bled crystal white. A Prismsaber's crystal is tuned in its own
-- window; the Daedric Hatesaber's cannot be reached.
-- Other scripts read the saber shown with I.JediwindSaberBench.

local core = require('openmw.core')
local self = require('openmw.self')
local types = require('openmw.types')
local ui = require('openmw.ui')
local I = require('openmw.interfaces')
local rules = require('scripts.jediwind.crystalrules')
local prism = require('scripts.jediwind.prismrules')

local l10n = core.l10n('Jediwind')
local Actor = types.Actor
local Weapon = types.Weapon
local Misc = types.Miscellaneous
local sRight = Actor.EQUIPMENT_SLOT.CarriedRight

local chosen = nil -- the saber shown (an item), when it is not simply the first
local nextRefresh = 0 -- real time of the next look at the inventory
local pendingEquip = nil -- { item, timeLeft }: the modified saber, to put back in hand
local waiting = false -- a change was asked of the global script and not yet answered

local sAttributes = { 'strength', 'intelligence', 'willpower', 'agility', 'speed', 'endurance', 'personality', 'luck' }
local sSkills = { 'longblade', 'spear', 'bluntweapon', 'axe', 'block', 'mysticism', 'restoration', 'alteration',
    'illusion', 'sneak', 'acrobatics', 'security', 'shortblade', 'marksman' }

--- The sabers carried, the one in hand first: { item, config, why, inHand }.
local function sabers()
    local inHand = Actor.getEquipment(self, sRight)
    local list = {}
    for _, weapon in ipairs(Actor.inventory(self):getAll(Weapon)) do
        local record = Weapon.record(weapon)
        local config, why = rules.parseModel(record.model)
        -- A Prismsaber (told by its name: a void one's model could be a void crystal's) keeps its crystal.
        if why ~= 'notSaber' and (record.name == prism.name or record.name == prism.unstableName) then
            config, why = nil, 'prism'
        end
        if config or why ~= 'notSaber' then
            local entry = { item = weapon, config = config, why = why, inHand = inHand ~= nil and weapon == inHand }
            if entry.inHand then
                table.insert(list, 1, entry)
            else
                list[#list + 1] = entry
            end
        end
    end
    return list
end

--- The saber the tab shows, and all of them.
local function current()
    local list = sabers()
    if chosen then
        for _, entry in ipairs(list) do
            if entry.item == chosen then
                return entry, list
            end
        end
        chosen = nil
    end
    return list[1], list
end

--- The crystals and lenses carried: { kind, id, count }, crystals first, in the rules' order.
local function parts()
    local counts = {}
    for _, item in ipairs(Actor.inventory(self):getAll(Misc)) do
        local kind, id = rules.partOfModel(Misc.record(item).model)
        if kind then
            local key = kind .. '.' .. id
            counts[key] = (counts[key] or 0) + item.count
        end
    end
    local list = {}
    for _, group in ipairs { { 'crystal', rules.crystalOrder }, { 'lens', rules.lensOrder } } do
        for _, id in ipairs(group[2]) do
            local count = counts[group[1] .. '.' .. id]
            if count then
                list[#list + 1] = { kind = group[1], id = id, count = count }
            end
        end
    end
    return list
end

local function rating()
    local alignment = I.JediwindAlignment
    if not alignment then
        return 0, 0, 0
    end
    local light, dark, value = alignment.get()
    return value, light, dark
end

local function force()
    return (Actor.getJediwindForce(self))
end

--- Who the wielder is, for a crystal that bonds (crystalrules.bond).
local function wielder()
    local attributes, skills = {}, {}
    for _, name in ipairs(sAttributes) do
        attributes[name] = Actor.stats.attributes[name](self).modified
    end
    if types.NPC.objectIsInstance(self) then
        for _, name in ipairs(sSkills) do
            skills[name] = types.NPC.stats.skills[name](self).modified
        end
    end
    local who = rules.callings(attributes, skills)
    who.rating, who.light, who.dark = rating()
    return who
end

--- What the game loaded calls an attribute, skill or effect of a crystal or lens; nil if it has no name for it.
local function statName(name)
    if name == 'FortifyFatigue' then
        -- Starwind renames Fatigue but leaves this effect's name.
        local format = core.getGMST('sEffectFortifyFatigue')
        return format and (format:gsub('Fatigue', core.getGMST('sFatigue') or 'Fatigue'))
    elseif name == 'ResistMagicka' then
        return core.getGMST('sEffectResistMagicka')
    end
    local record = core.stats.Attribute.records[name] or core.stats.Skill.records[name]
    return record and record.name
end

local function partLine(description, part)
    local does = rules.partText(part, statName)
    if does == '' then
        return description
    end
    return description .. ' ' .. does .. '.'
end

local function rows()
    local list = { { kind = 'title', text = l10n('benchTitle') } }
    local saber, all = current()
    if not saber then
        list[#list + 1] = { kind = 'text', text = l10n('benchNoSaber') }
    else
        local record = Weapon.record(saber.item)
        list[#list + 1] = {
            kind = 'item', icon = record.icon, text = record.name,
            detail = l10n(saber.inHand and 'benchInHand' or 'benchCarried', {
                least = math.min(record.chopMinDamage, record.slashMinDamage, record.thrustMinDamage),
                most = math.max(record.chopMaxDamage, record.slashMaxDamage, record.thrustMaxDamage),
                speed = string.format('%.2f', record.speed), reach = string.format('%.2f', record.reach),
            }),
            button = #all > 1 and l10n('benchNext') or nil, action = 'next',
            tooltip = l10n('benchNextTip', { count = #all }),
        }
        if not saber.config then
            if saber.why == 'prism' and prism.parseModel(record.model) then
                list[#list + 1] = {
                    kind = 'item', text = l10n('benchPrism'), detail = l10n('benchPrismDesc'),
                    button = l10n('benchTune'), action = 'tune',
                }
            else
                list[#list + 1] = { kind = 'text', text = l10n(saber.why == 'sealed' and 'benchSealed' or 'benchUnknown') }
            end
        else
            local crystal = rules.crystals[saber.config.crystal]
            local crystalItem = rules.part('crystal', saber.config.crystal)
            list[#list + 1] = { kind = 'title', text = l10n('benchCrystalTitle') }
            list[#list + 1] = {
                kind = 'item', icon = crystalItem.icon, text = crystal.name, color = crystal.hex,
                detail = partLine(l10n('crystalDesc_' .. saber.config.crystal), crystal),
            }
            local alignment = rating()
            for _, rite in ipairs(rules.rites(saber.config.crystal, alignment, force())) do
                local detail = l10n('benchRiteDesc_' .. rite.action, {
                    force = rules.attuneForce, points = rite.action == 'bleed' and rules.bleedPoints or rules.purifyPoints,
                })
                if rite.why then
                    detail = detail .. ' ' .. l10n('benchRiteNeeds_' .. rite.why, {
                        force = rules.attuneForce,
                        rating = rite.action == 'bleed' and rules.bleedRating or rules.purifyRating,
                    })
                end
                list[#list + 1] = {
                    kind = 'item', text = l10n('benchRite_' .. rite.action), detail = detail,
                    button = l10n('benchRiteDo_' .. rite.action), action = rite.action,
                    enabled = rite.enabled and not waiting,
                }
            end

            local lens = rules.lenses[saber.config.lens]
            local lensItem = rules.part('lens', saber.config.lens)
            list[#list + 1] = { kind = 'title', text = l10n('benchLensTitle') }
            list[#list + 1] = {
                kind = 'item', icon = lensItem and lensItem.icon or nil, text = lens.name, color = lens.hex,
                detail = partLine(l10n('lensDesc_' .. saber.config.lens), lens),
                button = saber.config.lens ~= 'none' and l10n('benchRemove') or nil, action = 'lens:none',
                enabled = not waiting,
            }

            list[#list + 1] = { kind = 'title', text = l10n('benchPartsTitle') }
            local carried = parts()
            if #carried == 0 then
                list[#list + 1] = { kind = 'text', text = l10n('benchNoParts') }
            end
            for _, part in ipairs(carried) do
                local what = part.kind == 'crystal' and rules.crystals[part.id] or rules.lenses[part.id]
                local item = rules.part(part.kind, part.id)
                local name = what.name
                if part.count > 1 then
                    name = name .. ' (' .. part.count .. ')'
                end
                list[#list + 1] = {
                    kind = 'item', icon = item.icon, text = name, color = what.hex,
                    detail = partLine(l10n((part.kind == 'crystal' and 'crystalDesc_' or 'lensDesc_') .. part.id), what),
                    button = l10n('benchInstall'), action = part.kind .. ':' .. part.id,
                    enabled = not waiting and saber.config[part.kind] ~= part.id,
                }
            end
        end
    end
    return list
end

local function refresh()
    ui._setJediwindSaberBench(rows())
end

--- Asks the global script for the change: `change` holds crystal or lens, and rite.
local function modify(saber, change)
    waiting = true
    change.actor = self.object
    change.item = saber.item
    change.equip = saber.inHand
    core.sendGlobalEvent('JediwindModifySaber', change)
end

local function attune(saber)
    if saber.config.crystal ~= 'clear' then
        return
    end
    local now = force()
    if now < rules.attuneForce then
        ui.showMessage(l10n('benchRiteNeeds_force', { force = rules.attuneForce }))
        return
    end
    local colour = rules.bond(wielder())
    Actor.setJediwindForce(self, now - rules.attuneForce)
    if colour == 'red' and I.JediwindAlignment then
        -- It would not bond with one who walks the dark side: it bled.
        I.JediwindAlignment.add('dark', rules.bleedPoints, 'alignmentReasonBleed', 'power')
    end
    modify(saber, { crystal = colour, rite = 'attune' })
end

local function bleed(saber)
    for _, rite in ipairs(rules.rites(saber.config.crystal, rating(), force())) do
        if rite.action == 'bleed' and rite.enabled then
            if I.JediwindAlignment then
                I.JediwindAlignment.add('dark', rules.bleedPoints, 'alignmentReasonBleed', 'power')
            end
            modify(saber, { crystal = 'red', rite = 'bleed' })
        end
    end
end

local function purify(saber)
    for _, rite in ipairs(rules.rites(saber.config.crystal, rating(), force())) do
        if rite.action == 'purify' and rite.enabled then
            if I.JediwindAlignment then
                I.JediwindAlignment.add('light', rules.purifyPoints, 'alignmentReasonPurify')
            end
            modify(saber, { crystal = 'white', rite = 'purify' })
        end
    end
end

local function act(action)
    local saber, all = current()
    if action == 'next' then
        if #all > 1 then
            local index = 1
            for i, entry in ipairs(all) do
                if entry.item == saber.item then
                    index = i
                end
            end
            chosen = all[index % #all + 1].item
        end
    elseif action == 'tune' then
        if I.JediwindPrism then
            I.JediwindPrism.open()
        end
    elseif saber and saber.config and not waiting then
        if action == 'attune' then
            attune(saber)
        elseif action == 'bleed' then
            bleed(saber)
        elseif action == 'purify' then
            purify(saber)
        else
            local kind, id = action:match('^(%a+):(%a+)$')
            if kind == 'crystal' and rules.crystals[id] and id ~= saber.config.crystal then
                modify(saber, { crystal = id })
            elseif kind == 'lens' and rules.lenses[id] and id ~= saber.config.lens then
                modify(saber, { lens = id })
            end
        end
    end
    refresh()
end

return {
    interfaceName = 'JediwindSaberBench',
    interface = {
        version = 1,
        --- The saber the Saber tab shows (an item) and what is in it ({ hilt, crystal, lens },
        --- nil for a saber that cannot be modified); nil with no saber carried.
        current = function()
            local saber = current()
            if saber then
                return saber.item, saber.config
            end
            return nil
        end,
        --- Presses one of the tab's buttons: 'next', 'tune', 'attune', 'bleed', 'purify',
        --- 'crystal:<id>' or 'lens:<id>' ('lens:none' takes the lens out).
        act = act,
        --- The rows the tab shows now.
        rows = rows,
    },
    engineHandlers = {
        onFrame = function(dt)
            -- While a menu is up, what is carried may change: look again twice a second.
            local now = core.getRealTime()
            if now >= nextRefresh and I.UI.getMode() ~= nil then
                nextRefresh = now + 0.5
                refresh()
            end
            if pendingEquip then
                local saber = pendingEquip.item
                pendingEquip.timeLeft = pendingEquip.timeLeft - dt
                if saber:isValid() and saber.parentContainer == self.object then
                    local equipment = Actor.getEquipment(self)
                    equipment[sRight] = saber
                    Actor.setEquipment(self, equipment)
                    pendingEquip = nil
                elseif pendingEquip.timeLeft <= 0 then
                    pendingEquip = nil
                end
            end
        end,
    },
    eventHandlers = {
        JediwindSaberBench = function(e)
            if e.action == 'open' then
                refresh()
            else
                act(e.action)
            end
        end,
        JediwindSaberModified = function(e)
            waiting = false
            if e.failed then
                if e.failed ~= 'same' then
                    ui.showMessage(l10n('benchFailed'))
                end
            else
                if e.rite == 'attune' then
                    ui.showMessage(l10n(e.crystal == 'red' and 'benchAttunedBled' or 'benchAttuned',
                        { colour = string.lower(rules.colourName(e.crystal)) }))
                elseif e.rite == 'bleed' then
                    ui.showMessage(l10n('benchBled'))
                elseif e.rite == 'purify' then
                    ui.showMessage(l10n('benchPurified'))
                else
                    ui.showMessage(l10n('benchInstalled'))
                end
                if e.item then
                    chosen = e.item
                    if e.equip then
                        pendingEquip = { item = e.item, timeLeft = 2 }
                    end
                end
            end
            refresh()
        end,
    },
}
