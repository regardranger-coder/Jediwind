#include "jediwindblaster.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include <components/debug/debuglog.hpp>
#include <components/esm3/loaddial.hpp>
#include <components/esm3/loadgmst.hpp>
#include <components/esm3/loadinfo.hpp>
#include <components/esm3/loadscpt.hpp>
#include <components/esm3/loadskil.hpp>
#include <components/esm3/loadweap.hpp>
#include <components/jediwind/combat/deflect.hpp>
#include <components/jediwind/combat/duelmode.hpp>
#include <components/jediwind/combat/questitems.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/jediwind/combat/saberstyle.hpp>
#include <components/jediwind/effects/effectloader.hpp>
#include <components/jediwind/saber/saberloader.hpp>
#include <components/misc/rng.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/inventorystore.hpp"

#include "actorutil.hpp"
#include "creaturestats.hpp"
#include "combat.hpp"
#include "jediwindsaberfx.hpp"

namespace MWMechanics
{
    namespace
    {
        const osg::Vec3f sUp(0.f, 0.f, 1.f);

        std::string findSound(std::string_view path)
        {
            return Jediwind::Saber::findJediAcademyFile(
                *MWBase::Environment::get().getResourceSystem()->getVFS(), path, { ".wav", ".mp3" });
        }

        void playAt(const osg::Vec3f& where, std::string_view path, float volume, float pitch = 1.f)
        {
            const std::string sound = findSound(path);
            if (!sound.empty())
                MWBase::Environment::get().getSoundManager()->playSound3D(
                    where, VFS::Path::Normalized(sound), volume, pitch);
        }

        void spawn(std::string_view path, const osg::Vec3f& where, const osg::Vec3f& axis)
        {
            if (const Jediwind::Effects::EffectFile* effect = findJediwindEffect(path))
                MWBase::Environment::get().getWorld()->spawnJediwindEffect(*effect, where, axis);
        }

        float pitchRoll()
        {
            auto& prng = MWBase::Environment::get().getWorld()->getPrng();
            return 0.94f + 0.12f * Misc::Rng::rollClosedProbability(prng);
        }
    }

    std::optional<Jediwind::Saber::BlasterModelKind> jediwindBlasterKind(const MWWorld::ConstPtr& item)
    {
        if (item.isEmpty() || item.getType() != ESM::Weapon::sRecordId)
            return std::nullopt;
        const std::optional<Jediwind::Saber::BlasterModelKind> kind
            = Jediwind::Saber::blasterModelKind(item.get<ESM::Weapon>()->mBase->mModel);
        if (!kind || *kind == Jediwind::Saber::BlasterModelKind::Bolt)
            return std::nullopt;
        return kind;
    }

    std::optional<Jediwind::Saber::BlasterModelKind> jediwindHeldBlaster(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty() || !actor.getClass().hasInventoryStore(actor))
            return std::nullopt;
        const MWWorld::InventoryStore& inventory = actor.getClass().getInventoryStore(actor);
        const MWWorld::ConstContainerStoreIterator held = inventory.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
        if (held == inventory.end())
            return std::nullopt;
        return jediwindBlasterKind(*held);
    }

    void jediwindBlasterFired(const MWWorld::Ptr& shooter, Jediwind::Saber::BlasterModelKind kind,
        const osg::Vec3f& muzzle, const osg::Vec3f& direction)
    {
        const std::string sound = findSound(Jediwind::Saber::blasterFireSound(kind));
        if (!sound.empty())
            MWBase::Environment::get().getSoundManager()->playSound3D(
                shooter, VFS::Path::Normalized(sound), 1.f, pitchRoll());
        spawn(Jediwind::Saber::sBlasterMuzzleEffect, muzzle, direction);
        MWBase::Environment::get().getWorld()->spawnJediwindFlash(
            muzzle, osg::Vec4f(1.f, 0.45f, 0.2f, 1.f), 260.f, 0.09f);
    }

    void jediwindBoltImpact(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& direction)
    {
        osg::Vec3f back = -direction;
        if (back.normalize() < 1e-6f)
            back = sUp;
        const osg::Vec3f at = where + back * 3.f;
        const bool body = !victim.isEmpty() && victim.getClass().isActor();
        spawn(body ? Jediwind::Saber::sBlasterFleshEffect : Jediwind::Saber::sBlasterWallEffect, at, back);
        MWBase::Environment::get().getWorld()->spawnJediwindFlash(
            at, osg::Vec4f(1.f, 0.4f, 0.15f, 1.f), body ? 180.f : 300.f, 0.14f);
        playAt(at, Jediwind::Saber::sBlasterHitWallSound, body ? 0.7f : 1.f, pitchRoll());
    }

    bool jediwindScriptsUseItem(const ESM::RefId& id)
    {
        static std::map<ESM::RefId, bool> sKnown;
        if (const auto found = sKnown.find(id); found != sKnown.end())
            return found->second;
        bool used = false;
        if (const ESM::StringRefId* stringId = id.getIf<ESM::StringRefId>())
        {
            const std::string lowerId = Misc::StringUtils::lowerCase(stringId->getValue());
            const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();
            for (const ESM::Script& script : store.get<ESM::Script>())
                if (Jediwind::Combat::scriptUsesItem(script.mScriptText, lowerId))
                {
                    used = true;
                    break;
                }
            if (!used)
                for (const ESM::Dialogue& dialogue : store.get<ESM::Dialogue>())
                {
                    for (const ESM::DialInfo& info : dialogue.mInfo)
                    {
                        if (Jediwind::Combat::scriptUsesItem(info.mResultScript, lowerId))
                            used = true;
                        for (const ESM::DialogueCondition& condition : info.mSelects)
                            if (Misc::StringUtils::ciEqual(condition.mVariable, lowerId))
                                used = true;
                        if (used)
                            break;
                    }
                    if (used)
                        break;
                }
        }
        sKnown.emplace(id, used);
        return used;
    }

    JediwindDeflectResult jediwindDeflectProjectile(const MWWorld::Ptr& defender, const MWWorld::Ptr& shooter,
        const osg::Vec3f& where, const osg::Vec3f& velocity, bool bolt)
    {
        using namespace Jediwind::Combat;
        JediwindDeflectResult result;
        if (defender.isEmpty() || !defender.getClass().isActor() || !defender.getClass().hasInventoryStore(defender))
            return result;
        if (!hasJediwindLitBlade(defender))
            return result;
        const MWWorld::InventoryStore& inventory = defender.getClass().getInventoryStore(defender);
        const MWWorld::ConstContainerStoreIterator held = inventory.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
        if (held == inventory.end() || held->getType() != ESM::Weapon::sRecordId)
            return result;
        const ESM::Weapon* saber = held->get<ESM::Weapon>()->mBase;
        if (!Jediwind::Saber::isSaberModel(saber->mModel))
            return result;

        MWBase::World* world = MWBase::Environment::get().getWorld();
        CreatureStats& stats = defender.getClass().getCreatureStats(defender);

        DeflectInput input;
        input.mSaberReady = stats.getDrawState() == DrawState::Weapon;
        input.mHelpless = stats.isDead() || stats.getKnockedDown() || stats.isParalyzed()
            || stats.getFatigue().getCurrent() < 0.f;
        input.mAttacking = stats.getAttackingOrSpell();
        input.mStyle = withOffhandSaber(styleForWeaponType(saber->mData.mType), !jediwindOffhandSaber(defender).isEmpty());
        input.mSkill = static_cast<int>(defender.getClass().getSkill(defender, held->getClass().getEquipmentSkill(*held)));
        const float fatigueMax = stats.getFatigue().getModified();
        input.mFatigue = fatigueMax > 0.f ? std::clamp(stats.getFatigue().getCurrent() / fatigueMax, 0.f, 1.f) : 1.f;

        const float yaw = defender.getRefData().getPosition().rot[2];
        const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
        const osg::Vec3f right(std::cos(yaw), -std::sin(yaw), 0.f);
        osg::Vec3f from(-velocity.x(), -velocity.y(), 0.f);
        input.mFacing = from.normalize() > 1e-4f ? forward * from : 1.f;

        auto& prng = world->getPrng();
        // Duel Mode: the guard set for lightsabers meets it, whatever the skill.
        const bool duel = jediwindDuelRules().mEnabled;
        const int chance = duel ? 0 : deflectChance(input);
        const bool met = duel
            ? !input.mHelpless && jediwindDuelGuardMeets(defender, defender.getRefData().getPosition().asVec3() - velocity, true)
            : chance > 0 && Misc::Rng::roll0to99(prng) < chance;
        Log(Debug::Verbose) << "Jediwind: " << defender.getCellRef().getRefId().toDebugString()
                            << (met ? (bolt ? " deflects a blaster bolt" : " cuts a projectile out of the air")
                                    : " fails to deflect a shot")
                            << " (" << (duel ? std::string("duel") : std::to_string(chance) + "%") << ", facing " << input.mFacing << ", style "
                            << saberStyleName(input.mStyle) << ")";
        if (!met)
            return result;

        // The guard that meets it, by where on the body it arrives.
        const osg::Vec3f feet = defender.getRefData().getPosition().asVec3();
        const osg::Vec3f half = world->getHalfExtents(defender);
        const float side = half.x() > 1.f ? std::clamp(((where - feet) * right) / half.x(), -1.f, 1.f) : 0.f;
        const float height = half.z() > 1.f ? std::clamp((where.z() - feet.z()) / (2.f * half.z()), 0.f, 1.f) : 0.6f;
        JediwindCombatState& combat = stats.getJediwindCombat();
        combat.mParriedFrom = static_cast<int>(deflectGuardFrom(side, height));
        combat.mKnockAway = false;

        // It costs a little breath, as a block does.
        if (!duel)
        {
            const MWWorld::Store<ESM::GameSetting>& gmst = world->getStore().get<ESM::GameSetting>();
            DynamicStat<float> fatigue = stats.getFatigue();
            fatigue.setCurrent(fatigue.getCurrent() - 0.5f * gmst.find("fFatigueBlockBase")->mValue.getFloat());
            stats.setFatigue(fatigue);
        }
        if (defender == getPlayer())
            defender.getClass().skillUsageSucceeded(
                defender, held->getClass().getEquipmentSkill(*held), ESM::Skill::Weapon_SuccessfulHit);

        osg::Vec3f back = -velocity;
        back.normalize();
        const osg::Vec3f at = where + back * 4.f;
        spawn(Jediwind::Saber::sBlasterDeflectEffect, at, back);
        world->spawnJediwindFlash(at, osg::Vec4f(1.f, 0.75f, 0.45f, 1.f), 320.f, 0.16f);

        if (!bolt)
        {
            playJediwindSaberSound(defender, "saberhitwall", 3);
            result.mResult = JediwindDeflect::Burned;
            return result;
        }
        const std::string sound = findSound(std::string(Jediwind::Saber::sBlasterReflectSound)
            + std::to_string(1 + Misc::Rng::rollDice(Jediwind::Saber::sBlasterReflectSoundCount, prng)));
        if (!sound.empty())
            MWBase::Environment::get().getSoundManager()->playSound3D(
                defender, VFS::Path::Normalized(sound), 1.f, pitchRoll());

        // Back toward whoever fired it, as truly as the defender's skill allows.
        osg::Vec3f toShooter = back;
        if (!shooter.isEmpty() && shooter != defender && shooter.getClass().isActor())
        {
            osg::Vec3f chest = shooter.getRefData().getPosition().asVec3();
            chest.z() += 1.4f * world->getHalfExtents(shooter).z();
            toShooter = chest - where;
        }
        result.mDirection = deflectDirection(toShooter, deflectSpread(duel ? sDuelDeflectSkill : input.mSkill),
            Misc::Rng::rollClosedProbability(prng), Misc::Rng::rollClosedProbability(prng));
        result.mResult = JediwindDeflect::Turned;
        return result;
    }
}
