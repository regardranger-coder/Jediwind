#include "types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

#include <components/detournavigator/agentbounds.hpp>
#include <components/debug/debuglog.hpp>
#include <components/lua/luastate.hpp>
#include <components/esm3/loadweap.hpp>
#include <components/jediwind/combat/acrobatics.hpp>
#include <components/jediwind/combat/duelmode.hpp>
#include <components/jediwind/combat/force.hpp>
#include <components/jediwind/combat/saberstyle.hpp>
#include <components/jediwind/combat/specialmove.hpp>
#include <components/misc/finitevalues.hpp>
#include <components/settings/values.hpp>

#include "apps/openmw/mwworld/datetimemanager.hpp"
#include "apps/openmw/mwmechanics/jediwindbalance.hpp"
#include "apps/openmw/mwbase/environment.hpp"
#include "apps/openmw/mwbase/mechanicsmanager.hpp"
#include "apps/openmw/mwbase/windowmanager.hpp"
#include "apps/openmw/mwbase/world.hpp"
#include "apps/openmw/mwmechanics/actorutil.hpp"
#include "apps/openmw/mwmechanics/combat.hpp"
#include "apps/openmw/mwmechanics/creaturestats.hpp"
#include "apps/openmw/mwmechanics/drawstate.hpp"
#include "apps/openmw/mwmechanics/jediwindblaster.hpp"
#include "apps/openmw/mwmechanics/jediwindsaberfx.hpp"
#include "apps/openmw/mwworld/class.hpp"
#include "apps/openmw/mwworld/inventorystore.hpp"
#include "apps/openmw/mwworld/worldmodel.hpp"

#include "../localscripts.hpp"
#include "../luamanagerimp.hpp"
#include "../magicbindings.hpp"
#include "../stats.hpp"

namespace MWLua
{
    using EquipmentItem = std::variant<std::string, ObjectId>;
    using Equipment = std::map<int, EquipmentItem>;
    static constexpr int sAnySlot = -1;

    static std::pair<MWWorld::ContainerStoreIterator, bool> findInInventory(
        MWWorld::ContainerStore& store, const EquipmentItem& item, int slot, bool isInventoryStore)
    {
        auto oldIt = slot != sAnySlot && isInventoryStore ? static_cast<MWWorld::InventoryStore&>(store).getSlot(slot)
                                                          : store.end();
        MWWorld::Ptr itemPtr;

        if (std::holds_alternative<ObjectId>(item))
        {
            itemPtr = MWBase::Environment::get().getWorldModel()->getPtr(std::get<ObjectId>(item));
            if (oldIt != store.end() && *oldIt == itemPtr)
                return { oldIt, true }; // already equipped
            if (itemPtr.isEmpty() || itemPtr.getCellRef().getCount() == 0 || itemPtr.getContainerStore() != &store)
            {
                Log(Debug::Warning) << "Object" << std::get<ObjectId>(item).toString() << " is not in inventory";
                return { store.end(), false };
            }
        }
        else
        {
            const auto& stringId = std::get<std::string>(item);
            ESM::RefId recordId = ESM::RefId::deserializeText(stringId);
            if (oldIt != store.end() && oldIt->getCellRef().getRefId() == recordId)
                return { oldIt, true }; // already equipped
            itemPtr = store.search(recordId);
            if (itemPtr.isEmpty() || itemPtr.getCellRef().getCount() == 0)
            {
                Log(Debug::Warning) << "There is no object with recordId='" << stringId << "' in inventory";
                return { store.end(), false };
            }
        }

        // TODO: Refactor InventoryStore to accept Ptr and get rid of this linear search.
        MWWorld::ContainerStoreIterator it = std::find(store.begin(), store.end(), itemPtr);
        if (it == store.end()) // should never happen
            throw std::logic_error("Item not found in container");

        return { it, false };
    }

    static void setEquipment(const MWWorld::Ptr& actor, const Equipment& equipment)
    {
        bool isPlayer = actor == MWBase::Environment::get().getWorld()->getPlayerPtr();
        MWWorld::InventoryStore& store = actor.getClass().getInventoryStore(actor);
        std::array<bool, MWWorld::InventoryStore::Slots> usedSlots;
        std::fill(usedSlots.begin(), usedSlots.end(), false);

        auto tryEquipToSlot = [&store, &usedSlots, isPlayer](int slot, const EquipmentItem& item) -> bool {
            auto [it, alreadyEquipped] = findInInventory(store, item, slot, true);
            if (alreadyEquipped)
                return true;
            if (it == store.end())
                return false;
            MWWorld::Ptr itemPtr = *it;

            auto [allowedSlots, _] = itemPtr.getClass().getEquipmentSlots(itemPtr);
            bool requestedSlotIsAllowed
                = std::find(allowedSlots.begin(), allowedSlots.end(), slot) != allowedSlots.end();
            if (!requestedSlotIsAllowed)
            {
                auto firstAllowed
                    = std::find_if(allowedSlots.begin(), allowedSlots.end(), [&](int s) { return !usedSlots[s]; });
                if (firstAllowed == allowedSlots.end())
                {
                    Log(Debug::Warning) << "No suitable slot for " << itemPtr.toString();
                    return false;
                }
                slot = *firstAllowed;
            }

            bool skipEquip = false;

            if (isPlayer)
            {
                const ESM::RefId& script = itemPtr.getClass().getScript(itemPtr);
                if (!script.empty())
                {
                    MWScript::Locals& locals = itemPtr.getRefData().getLocals();
                    locals.setVarByInt(script, "onpcequip", 1);
                    skipEquip = locals.getIntVar(script, "pcskipequip") == 1;
                }
            }

            if (!skipEquip)
                store.equip(slot, it);

            return requestedSlotIsAllowed; // return true if equipped to requested slot and false if slot was changed
        };

        for (int slot = 0; slot < MWWorld::InventoryStore::Slots; ++slot)
        {
            auto oldIt = store.getSlot(slot);
            auto newIt = equipment.find(slot);
            if (newIt == equipment.end())
            {
                if (oldIt != store.end())
                    store.unequipSlot(slot);
                continue;
            }
            if (tryEquipToSlot(slot, newIt->second))
                usedSlots[slot] = true;
        }
        for (const auto& [slot, item] : equipment)
            if (slot >= MWWorld::InventoryStore::Slots)
                tryEquipToSlot(sAnySlot, item);
    }

    static void setSelectedEnchantedItem(const MWWorld::Ptr& actor, const EquipmentItem& item)
    {
        MWWorld::ContainerStore& contStore = actor.getClass().getContainerStore(actor);
        // We're not passing in a specific slot, so ignore the already equipped return value
        auto [it, _] = findInInventory(contStore, item, sAnySlot, actor.getClass().hasInventoryStore(actor));
        if (it == contStore.end())
            return;
        if (!actor.getClass().hasInventoryStore(actor))
        {
            contStore.setSelectedEnchantItem(it);
            return;
        }

        MWWorld::InventoryStore& store = actor.getClass().getInventoryStore(actor);
        MWWorld::Ptr itemPtr = *it;

        // Equip the item if applicable
        auto slots = itemPtr.getClass().getEquipmentSlots(itemPtr);
        if (!slots.first.empty())
        {
            bool alreadyEquipped = false;
            for (auto slot : slots.first)
            {
                if (store.getSlot(slot) == it)
                    alreadyEquipped = true;
            }

            if (!alreadyEquipped)
            {
                MWBase::Environment::get().getWindowManager()->useItem(itemPtr);
                // make sure that item was successfully equipped
                if (!store.isEquipped(itemPtr))
                    return;
            }
        }
        store.setSelectedEnchantItem(it);
        // to reset WindowManager::mSelectedSpell immediately
        MWBase::Environment::get().getWindowManager()->setSelectedEnchantItem(*it);
    }

    void addActorBindings(sol::table actor, const Context& context)
    {
        sol::state_view lua = context.sol();
        actor["STANCE"]
            = LuaUtil::makeStrictReadOnly(LuaUtil::tableFromPairs<std::string_view, MWMechanics::DrawState>(lua,
                {
                    { "Nothing", MWMechanics::DrawState::Nothing },
                    { "Weapon", MWMechanics::DrawState::Weapon },
                    { "Spell", MWMechanics::DrawState::Spell },
                }));
        actor["EQUIPMENT_SLOT"] = LuaUtil::makeStrictReadOnly(LuaUtil::tableFromPairs<std::string_view, int>(lua,
            { { "Helmet", MWWorld::InventoryStore::Slot_Helmet }, { "Cuirass", MWWorld::InventoryStore::Slot_Cuirass },
                { "Greaves", MWWorld::InventoryStore::Slot_Greaves },
                { "LeftPauldron", MWWorld::InventoryStore::Slot_LeftPauldron },
                { "RightPauldron", MWWorld::InventoryStore::Slot_RightPauldron },
                { "LeftGauntlet", MWWorld::InventoryStore::Slot_LeftGauntlet },
                { "RightGauntlet", MWWorld::InventoryStore::Slot_RightGauntlet },
                { "Boots", MWWorld::InventoryStore::Slot_Boots }, { "Shirt", MWWorld::InventoryStore::Slot_Shirt },
                { "Pants", MWWorld::InventoryStore::Slot_Pants }, { "Skirt", MWWorld::InventoryStore::Slot_Skirt },
                { "Robe", MWWorld::InventoryStore::Slot_Robe }, { "LeftRing", MWWorld::InventoryStore::Slot_LeftRing },
                { "RightRing", MWWorld::InventoryStore::Slot_RightRing },
                { "Amulet", MWWorld::InventoryStore::Slot_Amulet }, { "Belt", MWWorld::InventoryStore::Slot_Belt },
                { "CarriedRight", MWWorld::InventoryStore::Slot_CarriedRight },
                { "CarriedLeft", MWWorld::InventoryStore::Slot_CarriedLeft },
                { "Ammunition", MWWorld::InventoryStore::Slot_Ammunition } }));

        actor["getStance"] = [](const Object& o) {
            const MWWorld::Class& cls = o.ptr().getClass();
            if (cls.isActor())
                return cls.getCreatureStats(o.ptr()).getDrawState();
            else
                throw std::runtime_error("Actor expected");
        };
        actor["stance"] = actor["getStance"]; // for compatibility; should be removed later
        actor["setStance"] = [](const SelfObject& self, int stance) {
            const MWWorld::Class& cls = self.ptr().getClass();
            if (!cls.isActor())
                throw std::runtime_error("Actor expected");
            auto& stats = cls.getCreatureStats(self.ptr());
            if (stance != static_cast<int>(MWMechanics::DrawState::Nothing)
                && stance != static_cast<int>(MWMechanics::DrawState::Weapon)
                && stance != static_cast<int>(MWMechanics::DrawState::Spell))
            {
                throw std::runtime_error("Incorrect stance");
            }
            MWMechanics::DrawState newDrawState = static_cast<MWMechanics::DrawState>(stance);
            if (stats.getDrawState() == newDrawState)
                return;
            if (newDrawState == MWMechanics::DrawState::Spell)
            {
                bool hasSelectedSpell;
                if (self.ptr() == MWBase::Environment::get().getWorld()->getPlayerPtr())
                    // For the player selecting spell in UI doesn't change selected spell in CreatureStats (was
                    // implemented this way to prevent changing spell during casting, probably should be refactored), so
                    // we have to handle the player separately.
                    hasSelectedSpell = !MWBase::Environment::get().getWindowManager()->getSelectedSpell().empty();
                else
                    hasSelectedSpell = !stats.getSpells().getSelectedSpell().empty();
                if (!hasSelectedSpell)
                {
                    const MWWorld::ContainerStore& store = cls.getContainerStore(self.ptr());
                    if (store.getSelectedEnchantItem() == store.end())
                        return; // No selected spell and no selected enchanted item; can't use magic stance.
                }
            }
            MWBase::MechanicsManager* mechanics = MWBase::Environment::get().getMechanicsManager();
            // We want to interrupt animation only if attack is preparing, but still is not triggered.
            // Otherwise we will get a "speedshooting" exploit, when player can skip reload animation by hitting "Toggle
            // Weapon" key twice.
            if (mechanics->isAttackPreparing(self.ptr()))
                stats.setAttackingOrSpell(false); // interrupt attack
            else if (mechanics->isAttackingOrSpell(self.ptr()))
                return; // can't be interrupted; ignore setStance
            stats.setDrawState(newDrawState);
        };

        actor["getSelectedEnchantedItem"] = [](sol::this_state thisState, const Object& o) -> sol::object {
            const MWWorld::Ptr& ptr = o.ptr();
            if (!ptr.getClass().isActor())
                return sol::nil;
            MWWorld::ContainerStore& store = ptr.getClass().getContainerStore(ptr);
            auto it = store.getSelectedEnchantItem();
            if (it == store.end())
                return sol::nil;
            MWBase::Environment::get().getWorldModel()->registerPtr(*it);
            if (o.isGObject())
                return sol::make_object(thisState, GObject(*it));
            else
                return sol::make_object(thisState, LObject(*it));
        };
        actor["setSelectedEnchantedItem"] = [context](const SelfObject& obj, const sol::object& item) {
            const MWWorld::Ptr& ptr = obj.ptr();
            if (!ptr.getClass().isActor())
                return;

            EquipmentItem ei;
            if (item.is<Object>())
            {
                ei = LuaUtil::cast<Object>(item).id();
            }
            else
            {
                ei = LuaUtil::cast<std::string>(item);
            }
            context.mLuaManager->addAction(
                [obj = Object(ptr), ei = std::move(ei)] { setSelectedEnchantedItem(obj.ptr(), ei); },
                "setSelectedEnchantedItemAction");
        };

        actor["canMove"] = [](const Object& o) {
            const MWWorld::Class& cls = o.ptr().getClass();
            return cls.getMaxSpeed(o.ptr()) > 0;
        };
        actor["getRunSpeed"] = [](const Object& o) {
            const MWWorld::Class& cls = o.ptr().getClass();
            return cls.getRunSpeed(o.ptr());
        };
        actor["getWalkSpeed"] = [](const Object& o) {
            const MWWorld::Class& cls = o.ptr().getClass();
            return cls.getWalkSpeed(o.ptr());
        };
        actor["getCurrentSpeed"] = [](const Object& o) {
            const MWWorld::Class& cls = o.ptr().getClass();
            return cls.getCurrentSpeed(o.ptr());
        };

        // for compatibility; should be removed later
        actor["runSpeed"] = actor["getRunSpeed"];
        actor["walkSpeed"] = actor["getWalkSpeed"];
        actor["currentSpeed"] = actor["getCurrentSpeed"];

        actor["isOnGround"]
            = [](const LObject& o) { return MWBase::Environment::get().getWorld()->isOnGround(o.ptr()); };
        actor["isSwimming"]
            = [](const LObject& o) { return MWBase::Environment::get().getWorld()->isSwimming(o.ptr()); };

        actor["inventory"] = sol::overload([](const LObject& o) { return Inventory<LObject>{ o }; },
            [](const GObject& o) { return Inventory<GObject>{ o }; });
        auto getAllEquipment = [](sol::this_state thisState, const Object& o) {
            const MWWorld::Ptr& ptr = o.ptr();
            sol::table equipment(thisState, sol::create);
            if (!ptr.getClass().hasInventoryStore(ptr))
                return equipment;

            MWWorld::InventoryStore& store = ptr.getClass().getInventoryStore(ptr);
            for (int slot = 0; slot < MWWorld::InventoryStore::Slots; ++slot)
            {
                auto it = store.getSlot(slot);
                if (it == store.end())
                    continue;
                MWBase::Environment::get().getWorldModel()->registerPtr(*it);
                if (o.isGObject())
                    equipment[slot] = sol::make_object(thisState, GObject(*it));
                else
                    equipment[slot] = sol::make_object(thisState, LObject(*it));
            }
            return equipment;
        };
        auto getEquipmentFromSlot = [](sol::this_state thisState, const Object& o, int slot) -> sol::object {
            const MWWorld::Ptr& ptr = o.ptr();
            if (!ptr.getClass().hasInventoryStore(ptr))
                return sol::nil;
            MWWorld::InventoryStore& store = ptr.getClass().getInventoryStore(ptr);
            auto it = store.getSlot(slot);
            if (it == store.end())
                return sol::nil;
            MWBase::Environment::get().getWorldModel()->registerPtr(*it);
            if (o.isGObject())
                return sol::make_object(thisState, GObject(*it));
            else
                return sol::make_object(thisState, LObject(*it));
        };
        actor["getEquipment"] = sol::overload(getAllEquipment, getEquipmentFromSlot);
        actor["equipment"] = actor["getEquipment"]; // for compatibility; should be removed later
        actor["hasEquipped"] = [](const Object& o, const Object& item) {
            const MWWorld::Ptr& ptr = o.ptr();
            if (!ptr.getClass().hasInventoryStore(ptr))
                return false;
            MWWorld::InventoryStore& store = ptr.getClass().getInventoryStore(ptr);
            return store.isEquipped(item.ptr());
        };
        actor["setEquipment"] = [context](const SelfObject& obj, const sol::table& equipment) {
            const MWWorld::Ptr& ptr = obj.ptr();
            if (!ptr.getClass().hasInventoryStore(ptr))
            {
                if (!equipment.empty())
                    throw std::runtime_error(obj.toString() + " has no equipment slots");
                return;
            }
            Equipment eqp;
            for (auto& [key, value] : equipment)
            {
                int slot = LuaUtil::cast<int>(key);
                if (value.is<Object>())
                    eqp[slot] = LuaUtil::cast<Object>(value).id();
                else
                    eqp[slot] = LuaUtil::cast<std::string>(value);
            }
            context.mLuaManager->addAction(
                [obj = Object(ptr), eqp = std::move(eqp)] { setEquipment(obj.ptr(), eqp); }, "SetEquipmentAction");
        };
        actor["getPathfindingAgentBounds"] = [](sol::this_state thisState, const LObject& o) {
            const DetourNavigator::AgentBounds agentBounds
                = MWBase::Environment::get().getWorld()->getPathfindingAgentBounds(o.ptr());
            sol::table result(thisState, sol::create);
            result["shapeType"] = agentBounds.mShapeType;
            result["halfExtents"] = agentBounds.mHalfExtents;
            return result;
        };
        actor["isInActorsProcessingRange"] = [](const Object& o) {
            const MWWorld::Ptr player = MWMechanics::getPlayer();
            const auto& target = o.ptr();
            if (target == player)
                return true;

            if (!target.getClass().isActor())
                throw std::runtime_error("Actor expected");

            if (target.getCell()->getCell()->getWorldSpace() != player.getCell()->getCell()->getWorldSpace())
                return false;

            const int actorsProcessingRange = Settings::game().mActorsProcessingRange;
            const osg::Vec3f playerPos = player.getRefData().getPosition().asVec3();

            const float dist = (playerPos - target.getRefData().getPosition().asVec3()).length2();
            return dist <= (actorsProcessingRange * actorsProcessingRange);
        };

        actor["isDead"] = [](const Object& o) {
            const auto& target = o.ptr();
            return target.getClass().getCreatureStats(target).isDead();
        };

        actor["isDeathFinished"] = [](const Object& o) {
            const auto& target = o.ptr();
            return target.getClass().getCreatureStats(target).isDeathAnimationFinished();
        };

        // Jediwind: the Force pool (current, most) and Force powers.
        actor["getJediwindForce"] = [](const Object& object) -> std::tuple<float, float> {
            const MWWorld::Ptr ptr = object.ptr();
            const MWMechanics::JediwindCombatState& combat
                = ptr.getClass().getCreatureStats(ptr).getJediwindCombat();
            return { std::max(combat.mForce, 0.f), combat.mForceMax };
        };
        actor["setJediwindForce"] = [context](const SelfObject& self, float value) {
            if (!std::isfinite(value))
                throw std::runtime_error("setJediwindForce: value must be a finite number");
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), value] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mForce = std::max(value, 0.f);
                },
                "setJediwindForceAction");
        };
        // True Balance (scripts/jediwind/truebalance.lua): the player spends the whole Force pool, which must be
        // full, and for `duration` seconds everything but the player moves at `worldSpeed` (0 to 1).
        actor["startJediwindTrueBalance"] = [context](const SelfObject& self, float duration, float worldSpeed) {
            if (!std::isfinite(duration) || !std::isfinite(worldSpeed))
                throw std::runtime_error("startJediwindTrueBalance: values must be finite numbers");
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), duration, worldSpeed] {
                    MWMechanics::startJediwindBalance(obj.ptr(), duration, worldSpeed);
                },
                "startJediwindTrueBalanceAction");
        };
        // Seconds left of it and how many it has (0, 0: none), and whether the world is coming back to speed.
        actor["getJediwindTrueBalance"] = []() -> std::tuple<float, float, bool> {
            const Jediwind::Combat::TrueBalance& balance
                = MWBase::Environment::get().getWorld()->getTimeManager()->getJediwindBalance();
            return { balance.getTimeLeft(), balance.isActive() ? balance.getRules().mDuration : 0.f,
                balance.isActive() && !balance.isHeld() };
        };
        // An NPC's own alignment rating (road encounters: scripts/jediwind/encounteractor.lua):
        // it shapes its Force like the player's, marks a dark one's body, and keeps
        // the other side's powers from it.
        actor["setJediwindAlignment"] = [context](const SelfObject& self, float rating) {
            if (!std::isfinite(rating))
                throw std::runtime_error("setJediwindAlignment: rating must be a finite number");
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), rating] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    if (ptr == MWBase::Environment::get().getWorld()->getPlayerPtr())
                        return; // the player's comes from scripts/jediwind/alignment.lua
                    MWMechanics::JediwindCombatState& combat = ptr.getClass().getCreatureStats(ptr).getJediwindCombat();
                    combat.mAlignment = rating;
                    combat.mAligned = true;
                    combat.mSideOnly = true;
                },
                "setJediwindAlignmentAction");
        };
        actor["useJediwindForcePower"] = [context](const SelfObject& self, std::string_view name) {
            const Jediwind::Combat::ForcePower power = Jediwind::Combat::forcePowerFromName(name);
            if (power == Jediwind::Combat::ForcePower::None)
                throw std::runtime_error("useJediwindForcePower: unknown power '" + std::string(name) + "'");
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), power] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mForceRequest = static_cast<int>(power);
                },
                "useJediwindForcePowerAction");
        };
        // Jedi Academy's alternate attack with attack held: the style's kata.
        actor["requestJediwindKata"] = [context](const SelfObject& self) {
            context.mLuaManager->addAction(
                [obj = Object(self.ptr())] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mKataRequest = true;
                },
                "requestJediwindKataAction");
        };
        // A special saber move asked for by name ("kata", "lunge",
        // "backstab", "kick"): the player's kata and kick keys. It starts once no swing is
        // in flight, if the style has it (only the staff kicks) and the fatigue allows.
        actor["requestJediwindSpecial"] = [context](const SelfObject& self, std::string_view name) {
            const Jediwind::Combat::SpecialMove move = Jediwind::Combat::specialMoveFromName(name);
            if (move == Jediwind::Combat::SpecialMove::None)
                throw std::runtime_error("requestJediwindSpecial: unknown move " + std::string(name));
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), move] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mSpecialRequest = static_cast<int>(move);
                },
                "requestJediwindSpecialAction");
        };
        // A dodge ("forward", "back", "left", "right") with a saber ready: a roll, or with
        // the kind "hop" a quick hop that stays on its feet.
        actor["requestJediwindDodge"] = [context](const SelfObject& self, std::string_view direction,
                                            sol::optional<std::string_view> kind) {
            if (kind && *kind != "hop" && *kind != "roll")
                throw std::runtime_error("requestJediwindDodge: unknown kind " + std::string(*kind));
            const bool hop = kind && *kind == "hop";
            using Jediwind::Combat::Direction;
            Direction dir = Direction::Up;
            if (direction == "forward")
                dir = Direction::Forward;
            else if (direction == "back")
                dir = Direction::Back;
            else if (direction == "left")
                dir = Direction::Left;
            else if (direction == "right")
                dir = Direction::Right;
            else
                throw std::runtime_error("requestJediwindDodge: unknown direction " + std::string(direction));
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), dir, hop] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mDodgeRequest
                        = static_cast<int>(dir) + (hop ? MWMechanics::JediwindCombatState::sDodgeHop : 0);
                },
                "requestJediwindDodgeAction");
        };
        // Easy acrobatics: flips, aerials and rolls do not wait for the Acrobatics skill.
        actor["setJediwindEasyAcrobatics"] = [context](const SelfObject& self, bool easy) {
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), easy] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mEasyAcrobatics = easy;
                },
                "setJediwindEasyAcrobaticsAction");
        };
        // Saber gore for the whole world (the player's settings): on or off, the
        // share of saber kills that take a limb off, and how many chunks fly.
        actor["setJediwindGore"] = [context](const SelfObject& self, bool enabled, float chance, float chunks) {
            context.mLuaManager->addAction(
                [enabled, chance, chunks] {
                    MWMechanics::JediwindGoreOptions& options = MWMechanics::jediwindGoreOptions();
                    options.mEnabled = enabled;
                    options.mDismemberChance = std::clamp(chance, 0.f, 1.f);
                    options.mChunks = std::clamp(chunks, 0.f, 3.f);
                },
                "setJediwindGoreAction");
        };
        // Duel Mode for the whole world (the player's settings), in place of RPG Mode.
        actor["setJediwindDuelRules"] = [context](const SelfObject& self, const sol::table& options) {
            using namespace Jediwind::Combat;
            DuelRules rules;
            rules.mEnabled = options.get_or("enabled", rules.mEnabled);
            if (const sol::optional<std::string> name = options.get<sol::optional<std::string>>("lethality"))
            {
                const std::optional<DuelLethality> lethality = duelLethalityFromName(*name);
                if (!lethality)
                    throw std::runtime_error("setJediwindDuelRules: unknown lethality " + *name);
                rules.mLethality = *lethality;
            }
            const auto number = [&](const char* key, float fallback) { return options.get_or(key, fallback); };
            rules.mAutoBlock = static_cast<int>(number("autoBlock", static_cast<float>(rules.mAutoBlock)));
            rules.mBlockArc = number("blockArc", rules.mBlockArc);
            rules.mGuardWear = static_cast<int>(number("guardWear", static_cast<float>(rules.mGuardWear)));
            rules.mBlockShots = options.get_or("blockShots", rules.mBlockShots);
            rules.mOpponentBlock = static_cast<int>(number("opponentBlock", static_cast<float>(rules.mOpponentBlock)));
            context.mLuaManager->addAction(
                [rules = clampDuelRules(rules)] {
                    MWMechanics::jediwindDuelRules() = rules;
                    Log(Debug::Info) << "Jediwind: " << (rules.mEnabled ? "Duel Mode" : "RPG Mode") << ", auto-block "
                                     << rules.mAutoBlock << "%, arc " << rules.mBlockArc << ", wear "
                                     << rules.mGuardWear << ", shots " << rules.mBlockShots << ", opponents "
                                     << rules.mOpponentBlock << "%";
                },
                "setJediwindDuelRulesAction");
        };
        // Jump held down (a jump itself is asked for once, on the press): knocked down, it springs up.
        actor["setJediwindHoldsJump"] = [context](const SelfObject& self, bool held) {
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), held] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mHoldsJump = held;
                },
                "setJediwindHoldsJumpAction");
        };
        // The block key is held (Duel Mode).
        actor["setJediwindBlocking"] = [context](const SelfObject& self, bool blocking) {
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), blocking] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mHoldsBlock = blocking;
                },
                "setJediwindBlockingAction");
        };
        // Guns fired Jedi Academy's way (components/jediwind/weapons/gun.hpp): the player holds
        // the second trigger, which is a gun's other way of firing.
        actor["setJediwindAltFire"] = [context](const SelfObject& self, bool held) {
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), held] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mHoldsAltFire = held;
                },
                "setJediwindAltFireAction");
        };
        // The gun in the actor's hand: nil without one, else { name, cells, charge, primaryCells, altCells }:
        // which gun (its name in a model path), the power cells loaded, how far a held shot has
        // charged (0..1), and what a pull of each trigger takes.
        actor["getJediwindGun"] = [](sol::this_state lua, const Object& object) -> sol::object {
            const MWWorld::Ptr ptr = object.ptr();
            if (!ptr.getClass().isActor() || !ptr.getClass().hasInventoryStore(ptr))
                return sol::nil;
            const MWMechanics::CreatureStats& stats = ptr.getClass().getCreatureStats(ptr);
            if (stats.getDrawState() != MWMechanics::DrawState::Weapon)
                return sol::nil;
            const MWWorld::InventoryStore& inventory = ptr.getClass().getInventoryStore(ptr);
            const MWWorld::ConstContainerStoreIterator held
                = inventory.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
            if (held == inventory.end())
                return sol::nil;
            const std::optional<Jediwind::Weapons::Gun> gun = MWMechanics::jediwindGun(*held);
            if (!gun)
                return sol::nil;
            const Jediwind::Weapons::GunSpec& spec = Jediwind::Weapons::gunSpec(*gun);
            sol::table result(lua, sol::create);
            result["name"] = std::string(spec.mName);
            result["cells"] = MWMechanics::jediwindLoadedCells(ptr);
            result["charge"] = stats.getJediwindCombat().mGunCharge;
            result["scope"] = stats.getJediwindCombat().mGunScope;
            result["primaryCells"] = spec.mPrimary.mCells;
            result["altCells"] = spec.mAlt.mCells;
            return result;
        };
        // Ranged weapons as blasters ([Jediwind] ranged weapons as blasters), for mods
        // that fire blasters themselves instead of through Morrowind's attack: play
        // Jedi Academy's shot once, or keep Morrowind's animation while the mod
        // animates the blaster itself (a reload).
        actor["playJediwindBlasterShot"] = [context](const SelfObject& self) {
            context.mLuaManager->addAction(
                [obj = Object(self.ptr())] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mBlasterShot = true;
                },
                "playJediwindBlasterShotAction");
        };
        actor["setJediwindBlasterPaused"] = [context](const SelfObject& self, bool paused) {
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), paused] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mBlasterPaused = paused;
                },
                "setJediwindBlasterPausedAction");
        };
        // The saber style: the one in use ("fast", "medium", "strong", "staff",
        // "none") and, for single blades, the one chosen with the style key.
        actor["getJediwindSaberStyle"] = [](const Object& object) -> std::string {
            const MWWorld::Ptr ptr = object.ptr();
            const auto choice = static_cast<Jediwind::Combat::SaberStyle>(
                ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mSaberStyleChoice);
            Jediwind::Combat::SaberStyle weaponStyle = Jediwind::Combat::SaberStyle::None;
            if (ptr.getClass().hasInventoryStore(ptr))
            {
                const MWWorld::InventoryStore& inv = ptr.getClass().getInventoryStore(ptr);
                const auto held = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
                if (held != inv.end() && held->getType() == ESM::Weapon::sRecordId)
                    weaponStyle = Jediwind::Combat::styleForWeaponType(held->get<ESM::Weapon>()->mBase->mData.mType);
            }
            return std::string(Jediwind::Combat::saberStyleName(Jediwind::Combat::withOffhandSaber(
                Jediwind::Combat::chosenSaberStyle(weaponStyle, choice),
                !MWMechanics::jediwindOffhandSaber(ptr).isEmpty())));
        };
        // Dual wielding: the record id of a second single-bladed lightsaber in the inventory to
        // light in the off hand ('' for none). It shows, and the "dual" style is fought in, while
        // a single-bladed lightsaber is drawn and the shield hand is empty.
        actor["setJediwindOffhandSaber"] = [context](const SelfObject& self, std::string_view recordId) {
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), id = ESM::RefId::deserializeText(recordId)] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mOffhandSaber = id;
                },
                "setJediwindOffhandSaberAction");
        };
        // The record id of the saber showing in the off hand now, or ''.
        actor["getJediwindOffhandSaber"] = [](const Object& object) -> std::string {
            const MWWorld::Ptr item = MWMechanics::jediwindOffhandSaber(object.ptr());
            return item.isEmpty() ? std::string() : item.getCellRef().getRefId().serializeText();
        };
        actor["setJediwindSaberStyle"] = [context](const SelfObject& self, std::string_view name) {
            const Jediwind::Combat::SaberStyle style = Jediwind::Combat::saberStyleFromName(name);
            if (style == Jediwind::Combat::SaberStyle::Staff || style == Jediwind::Combat::SaberStyle::Dual
                || (style == Jediwind::Combat::SaberStyle::None && !name.empty()))
                throw std::runtime_error("setJediwindSaberStyle: expected 'fast', 'medium', 'strong' or '', got '"
                    + std::string(name) + "'");
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), style] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mSaberStyleChoice
                        = static_cast<int>(style);
                },
                "setJediwindSaberStyleAction");
        };
        // A power a Force trainer taught this actor (or not): known whatever its Mysticism
        // (scripts/jediwind/forcetraining.lua keeps the player's in the save).
        actor["setJediwindForcePowerTaught"] = [context](const SelfObject& self, std::string_view name, bool taught) {
            const Jediwind::Combat::ForcePower power = Jediwind::Combat::forcePowerFromName(name);
            if (power == Jediwind::Combat::ForcePower::None)
                throw std::runtime_error("setJediwindForcePowerTaught: unknown power '" + std::string(name) + "'");
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), power, taught] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    unsigned& set = ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mTaughtPowers;
                    const unsigned bit = Jediwind::Combat::forcePowerBit(power);
                    set = taught ? (set | bit) : (set & ~bit);
                },
                "setJediwindForcePowerTaughtAction");
        };
        // Force added to the most an actor can hold (holocrons: scripts/jediwind/holocron.lua
        // keeps the player's in the save and sends it again on load).
        actor["setJediwindForceBonus"] = [context](const SelfObject& self, float bonus) {
            if (!std::isfinite(bonus))
                throw std::runtime_error("setJediwindForceBonus: bonus must be a finite number");
            context.mLuaManager->addAction(
                [obj = Object(self.ptr()), bonus] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).getJediwindCombat().mForceBonus = std::max(bonus, 0.f);
                },
                "setJediwindForceBonusAction");
        };
        actor["getJediwindForcePowerLevel"] = [](const Object& object, std::string_view name) -> int {
            const Jediwind::Combat::ForcePower power = Jediwind::Combat::forcePowerFromName(name);
            if (power == Jediwind::Combat::ForcePower::None)
                throw std::runtime_error("getJediwindForcePowerLevel: unknown power '" + std::string(name) + "'");
            const MWWorld::Ptr ptr = object.ptr();
            return ptr.getClass().getCreatureStats(ptr).getJediwindCombat().forcePowerLevel(
                power, ptr.getClass().getSkill(ptr, ESM::Skill::Mysticism));
        };

        actor["getEncumbrance"] = [](const Object& object) -> float {
            const MWWorld::Ptr ptr = object.ptr();
            return ptr.getClass().getEncumbrance(ptr);
        };

        actor["getCapacity"] = [](const Object& object) -> float {
            const MWWorld::Ptr ptr = object.ptr();
            return ptr.getClass().getCapacity(ptr);
        };

        actor["getBarterGold"] = [](const Object& object) -> int {
            const MWWorld::Ptr ptr = object.ptr();
            return ptr.getClass().getCreatureStats(ptr).getGoldPool();
        };

        actor["setBarterGold"] = [context](const Object& object, int gold) {
            if (gold < 0)
                throw std::runtime_error("Barter gold must be positive");
            if (!object.isGObject() && !object.isSelfObject())
                throw std::runtime_error("Can only be used in global scripts or in local scripts on self.");
            context.mLuaManager->addAction(
                [obj = Object(object), gold] {
                    const MWWorld::Ptr ptr = obj.ptr();
                    ptr.getClass().getCreatureStats(ptr).setGoldPool(gold);
                },
                "SetBarterGoldAction");
        };

        actor["_onHit"] = [context](const SelfObject& self, const sol::table& options) {
            sol::optional<sol::table> damageLua = options.get<sol::optional<sol::table>>("damage");
            std::map<std::string, float> damageCpp;
            if (damageLua)
            {
                for (auto& [key, value] : damageLua.value())
                {
                    damageCpp[key.as<std::string>()] = value.as<Misc::FiniteFloat>();
                }
            }
            std::string sourceTypeStr = options.get_or<std::string>("sourceType", "unspecified");
            MWMechanics::DamageSourceType sourceType = MWMechanics::DamageSourceType::Unspecified;
            if (sourceTypeStr == "melee")
                sourceType = MWMechanics::DamageSourceType::Melee;
            else if (sourceTypeStr == "ranged")
                sourceType = MWMechanics::DamageSourceType::Ranged;
            else if (sourceTypeStr == "magic")
                sourceType = MWMechanics::DamageSourceType::Magical;
            std::string_view ammoId = options.get_or<std::string_view>("ammo", {});
            ESM::RefId weaponId = ESM::RefId::deserializeText(ammoId);
            if (weaponId.empty())
            {
                if (sol::optional<Object> weapon = options.get<sol::optional<Object>>("weapon"))
                {
                    MWWorld::Ptr weaponPtr = weapon->ptrOrEmpty();
                    if (!weaponPtr.isEmpty())
                        weaponId = weaponPtr.getCellRef().getRefId();
                }
            }

            context.mLuaManager->addAction(
                [self = Object(self), damages = std::move(damageCpp),
                    attacker = options.get<sol::optional<Object>>("attacker"), weaponId,
                    successful = options.get<bool>("successful"), sourceType = sourceType] {
                    MWWorld::Ptr attackerPtr;
                    MWWorld::Ptr weaponPtr;
                    if (attacker)
                        attackerPtr = attacker->ptr();
                    self.ptr().getClass().onHit(self.ptr(), damages, weaponId, attackerPtr, successful, sourceType);
                },
                "HitAction");
        };

        addActorStatsBindings(actor, context);
        addActorMagicBindings(actor, context);
    }
}
