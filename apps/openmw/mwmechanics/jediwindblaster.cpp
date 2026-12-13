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
#include <components/jediwind/weapons/viewweapon.hpp>
#include <components/misc/rng.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwphysics/collisiontype.hpp"
#include "../mwphysics/raycasting.hpp"

#include "../mwrender/camera.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/inventorystore.hpp"

#include "actorutil.hpp"
#include "creaturestats.hpp"
#include "combat.hpp"
#include "jediwindbodies.hpp"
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

        /// `met`: what of the world a shot hit there (empty: the ground), or null for a body or the air.
        void spawn(std::string_view path, const osg::Vec3f& where, const osg::Vec3f& axis,
            const MWWorld::Ptr* met = nullptr)
        {
            if (const Jediwind::Effects::EffectFile* effect = findJediwindEffect(path))
                MWBase::Environment::get().getWorld()->spawnJediwindShotEffect(
                    *effect, where, axis, met != nullptr, met != nullptr ? *met : MWWorld::Ptr());
        }

        void spawnMuzzle(std::string_view path, const osg::Vec3f& where, const osg::Vec3f& axis)
        {
            if (const Jediwind::Effects::EffectFile* effect = findJediwindEffect(path))
                MWBase::Environment::get().getWorld()->spawnJediwindMuzzleEffect(*effect, where, axis);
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
        spawnMuzzle(Jediwind::Saber::sBlasterMuzzleEffect, muzzle, direction);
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
        if (body)
            spawn(Jediwind::Saber::sBlasterFleshEffect, at, back);
        else
            spawn(Jediwind::Saber::sBlasterWallEffect, where, back, &victim);
        MWBase::Environment::get().getWorld()->spawnJediwindFlash(
            at, osg::Vec4f(1.f, 0.4f, 0.15f, 1.f), body ? 180.f : 300.f, 0.14f);
        playAt(at, Jediwind::Saber::sBlasterHitWallSound, body ? 0.7f : 1.f, pitchRoll());
    }

    std::optional<Jediwind::Weapons::Gun> jediwindGun(const MWWorld::ConstPtr& item)
    {
        if (item.isEmpty() || item.getType() != ESM::Weapon::sRecordId)
            return std::nullopt;
        return Jediwind::Saber::blasterGun(item.get<ESM::Weapon>()->mBase->mModel);
    }

    namespace
    {
        const Jediwind::Weapons::GunData& gunData(Jediwind::Weapons::Gun gun)
        {
            return Jediwind::Weapons::installedGun(gun, *MWBase::Environment::get().getResourceSystem()->getVFS());
        }

        void playOn(const MWWorld::Ptr& actor, std::string_view path, float volume, float pitch = 1.f)
        {
            const std::string sound = findSound(path);
            if (!sound.empty())
                MWBase::Environment::get().getSoundManager()->playSound3D(
                    actor, VFS::Path::Normalized(sound), volume, pitch);
        }

        osg::Quat lookAlong(const osg::Vec3f& direction)
        {
            osg::Quat orient;
            orient.makeRotate(osg::Vec3f(0, 1, 0), direction);
            return orient;
        }
    }

    void jediwindGunFired(const MWWorld::Ptr& shooter, Jediwind::Weapons::Gun gun, const osg::Vec3f& muzzle,
        const osg::Vec3f& direction)
    {
        const Jediwind::Weapons::GunData& data = gunData(gun);
        const Jediwind::Weapons::FireMode& mode = data.mode(false);
        playOn(shooter, mode.mFireSound, 1.f, pitchRoll());
        spawnMuzzle(data.muzzleEffect(false), muzzle, direction);
        MWBase::Environment::get().getWorld()->spawnJediwindFlash(
            muzzle, Jediwind::Weapons::boltColour(mode), 260.f, 0.09f);
    }

    int jediwindLoadedCells(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty() || !actor.getClass().hasInventoryStore(actor))
            return 0;
        const MWWorld::InventoryStore& inventory = actor.getClass().getInventoryStore(actor);
        const MWWorld::ConstContainerStoreIterator ammo = inventory.getSlot(MWWorld::InventoryStore::Slot_Ammunition);
        if (ammo == inventory.end() || ammo->getType() != ESM::Weapon::sRecordId
            || ammo->get<ESM::Weapon>()->mBase->mData.mType != ESM::Weapon::Bolt)
            return 0;
        return ammo->getCellRef().getCount();
    }

    bool jediwindFireGun(const MWWorld::Ptr& actor, bool alt, float charge, const JediwindGunAim& aim)
    {
        using namespace Jediwind::Weapons;
        if (actor.isEmpty() || !actor.getClass().hasInventoryStore(actor))
            return false;
        MWWorld::InventoryStore& inventory = actor.getClass().getInventoryStore(actor);
        const MWWorld::ContainerStoreIterator held = inventory.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
        const MWWorld::ContainerStoreIterator ammo = inventory.getSlot(MWWorld::InventoryStore::Slot_Ammunition);
        if (held == inventory.end() || ammo == inventory.end())
            return false;
        const std::optional<Gun> gun = jediwindGun(*held);
        if (!gun)
            return false;
        const GunData& data = gunData(*gun);
        const FireMode& mode = data.mode(alt);
        const int loaded = jediwindLoadedCells(actor);
        if (loaded < mode.mCells)
            return false;
        // A charge held longer than the cells allow fires as what they do allow.
        const int cells = std::min(loaded, shotCells(mode, charge));

        MWBase::World* world = MWBase::Environment::get().getWorld();
        auto& prng = world->getPrng();
        MWWorld::Ptr weapon = *held;
        MWWorld::Ptr cell = *ammo;
        MWWorld::Ptr shooter = actor;

        Shot shot = Jediwind::Saber::blasterShot(mode, charge);
        shot.mCertain = true;
        const int count = shotCount(mode, charge);
        const int marksman = static_cast<int>(actor.getClass().getSkill(actor, ESM::Skill::Marksman));
        const float spread = mode.mSpread + skillSpread(marksman);
        for (int i = 0; i < count; ++i)
        {
            const osg::Vec3f direction = shotDirection(aim.mForward, aim.mRight, aim.mUp, i, count, spread, mode.mFan,
                Misc::Rng::rollClosedProbability(prng), Misc::Rng::rollClosedProbability(prng));
            world->launchJediwindShot(shooter, cell, aim.mMuzzle, lookAlong(direction), weapon, shot);
        }
        inventory.remove(cell, cells);

        playOn(actor, mode.mFireSound, 1.f, pitchRoll());
        spawnMuzzle(data.muzzleEffect(alt), aim.mMuzzle, aim.mForward);
        world->spawnJediwindFlash(aim.mMuzzle, boltColour(mode), 220.f + 60.f * mode.mKick, 0.09f);
        Log(Debug::Verbose) << "Jediwind: " << actor.getCellRef().getRefId().toDebugString() << " fires the "
                            << data.mSpec.mName << (alt ? " (second trigger)" : "") << ": " << count << " bolt"
                            << (count == 1 ? "" : "s") << ", charge " << charge << ", " << cells << " cell"
                            << (cells == 1 ? "" : "s") << ", " << loaded - cells << " left";
        return true;
    }

    void jediwindGunEmpty(const MWWorld::Ptr& actor)
    {
        playOn(actor, Jediwind::Weapons::sEmptySound, 1.f);
    }

    JediwindSight jediwindPlayerSight(MWWorld::Ptr* seen)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const MWRender::Camera* camera = world->getCamera();
        JediwindSight sight;
        sight.mFrom = osg::Vec3f(camera->getPosition());
        const osg::Vec3f forward = camera->getOrient() * osg::Vec3f(0, 1, 0);
        sight.mPoint = sight.mFrom + forward * Jediwind::Weapons::sCrosshairReach;
        // What a bolt would stop on: the scenery, doors and bodies. Never the player.
        const MWWorld::Ptr player = getPlayer();
        const MWPhysics::RayCastingResult result = world->getRayCasting()->castRay(sight.mFrom, sight.mPoint,
            { player }, {},
            MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap | MWPhysics::CollisionType_Door
                | MWPhysics::CollisionType_Actor);
        if (result.mHit)
        {
            sight.mHit = true;
            sight.mPoint = result.mHitPos;
            if (seen != nullptr && !result.mHitObject.isEmpty() && result.mHitObject.getClass().isActor())
                *seen = result.mHitObject;
        }
        return sight;
    }

    std::optional<Jediwind::Weapons::CrosshairMark> jediwindGunCrosshair()
    {
        const MWWorld::Ptr player = getPlayer();
        if (player.isEmpty() || !player.isInCell() || !player.getClass().hasInventoryStore(player))
            return std::nullopt;
        if (player.getClass().getCreatureStats(player).getDrawState() != DrawState::Weapon)
            return std::nullopt;
        const MWWorld::InventoryStore& inventory = player.getClass().getInventoryStore(player);
        const MWWorld::ConstContainerStoreIterator held = inventory.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
        if (held == inventory.end() || !jediwindGun(*held))
            return std::nullopt;
        MWWorld::Ptr seen;
        jediwindPlayerSight(&seen);
        if (seen.isEmpty())
            return Jediwind::Weapons::CrosshairMark::Nothing;
        const CreatureStats& stats = seen.getClass().getCreatureStats(seen);
        const bool dead = stats.isDead();
        const bool fighting = !dead && stats.getAiSequence().isInCombat(player);
        const bool aggressive = !dead && !fighting
            && MWBase::Environment::get().getMechanicsManager()->isAggressive(seen, player);
        return Jediwind::Weapons::crosshairMark(true, dead, fighting, aggressive);
    }

    MWWorld::Ptr jediwindPlayerMark()
    {
        MWWorld::Ptr seen;
        jediwindPlayerSight(&seen);
        if (!seen.isEmpty() && seen.getClass().getCreatureStats(seen).isDead())
            return MWWorld::Ptr();
        return seen;
    }

    void jediwindGunSelected(const MWWorld::Ptr& actor, Jediwind::Weapons::Gun gun)
    {
        playOn(actor, gunData(gun).mSelectSound, 0.8f);
    }

    void jediwindGunCharging(const MWWorld::Ptr& actor, Jediwind::Weapons::Gun gun, bool alt)
    {
        // Jedi Academy's charging sounds: the Bryar's for every gun that has none of its own.
        const std::string_view name = Jediwind::Weapons::gunSpec(gun).mName;
        std::string path = "sound/weapons/bryar/altcharge";
        if (name == "bowcaster" || name == "disruptor" || name == "demp2")
            path = "sound/weapons/" + std::string(name) + "/altcharge";
        playOn(actor, path, 0.8f);
    }

    void jediwindShotImpact(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& velocity,
        const Jediwind::Weapons::Shot& shot)
    {
        osg::Vec3f back = -velocity;
        if (back.normalize() < 1e-6f)
            back = sUp;
        const osg::Vec3f at = where + back * 3.f;
        const bool body = !victim.isEmpty() && victim.getClass().isActor();
        const std::string& effect = body && !shot.mFleshEffect.empty() ? shot.mFleshEffect : shot.mWallEffect;
        // On a surface the sparks fly out of it. Off a body a bolt's fly back the way it came; what
        // bursts on one bursts upward.
        if (body)
            spawn(effect, at, shot.mSplash > 0.f ? sUp : back);
        else
            spawn(effect, where, back, &victim);
        const float burst = shot.mSplash > 0.f ? 2.f : 1.f;
        MWBase::Environment::get().getWorld()->spawnJediwindFlash(
            at, shot.mColour, (body ? 180.f : 300.f) * burst, 0.14f * burst);
        playAt(at, shot.mHitSound.empty() ? Jediwind::Saber::sBlasterHitWallSound : std::string_view(shot.mHitSound),
            body && shot.mSplash <= 0.f ? 0.7f : 1.f, pitchRoll());
        if (!body && shot.mSplash <= 0.f)
            jediwindShotAtBodies(where, velocity);
    }

    void jediwindShotGlances(const osg::Vec3f& where, const osg::Vec3f& velocity,
        const Jediwind::Weapons::Shot& shot)
    {
        osg::Vec3f back = -velocity;
        if (back.normalize() < 1e-6f)
            back = sUp;
        const osg::Vec3f at = where + back * 3.f;
        spawn(shot.mWallEffect, at, back);
        MWBase::Environment::get().getWorld()->spawnJediwindFlash(at, shot.mColour, 200.f, 0.1f);
        playAt(at, shot.mHitSound.empty() ? Jediwind::Saber::sBlasterHitWallSound : std::string_view(shot.mHitSound),
            0.6f, pitchRoll());
    }

    void jediwindSplash(const MWWorld::Ptr& caster, const MWWorld::Ptr& direct, const MWWorld::Ptr& bow,
        const MWWorld::Ptr& projectile, const osg::Vec3f& where, const Jediwind::Weapons::Shot& shot)
    {
        if (shot.mSplash <= 0.f || caster.isEmpty() || bow.isEmpty())
            return;
        MWBase::World* world = MWBase::Environment::get().getWorld();
        std::vector<MWWorld::Ptr> near;
        // Bodies have some size: reach a little past the radius, and measure to each one's nearest side.
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(where, shot.mSplash + 80.f, near);
        for (const MWWorld::Ptr& actor : near)
        {
            if (actor == direct || actor.getClass().getCreatureStats(actor).isDead())
                continue;
            const osg::Vec3f half = world->getHalfExtents(actor);
            osg::Vec3f centre = actor.getRefData().getPosition().asVec3();
            centre.z() += half.z();
            const float distance = std::max(0.f, (centre - where).length() - std::max(half.x(), half.y()));
            float part = Jediwind::Weapons::splashFalloff(distance, shot.mSplash);
            if (part <= 0.f)
                continue;
            if (actor == caster)
                part *= 0.5f;
            Log(Debug::Verbose) << "Jediwind: the burst takes " << actor.getCellRef().getRefId().toDebugString()
                                << " at " << distance << " units (" << part << " of the damage)";
            projectileHit(caster, actor, bow, projectile, centre, 1.f, true, shot.mDamage * part);
        }
        jediwindBlastBodies(where, shot.mSplash, {});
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

    void jediwindShotIncoming(const MWWorld::Ptr& shooter, const osg::Vec3f& where, const osg::Vec3f& velocity)
    {
        using namespace Jediwind::Combat;
        MWBase::World* world = MWBase::Environment::get().getWorld();
        std::vector<MWWorld::Ptr> near;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(where, sDeflectPoseRange, near);
        for (const MWWorld::Ptr& actor : near)
        {
            if (actor == shooter || !actor.getClass().hasInventoryStore(actor) || !hasJediwindLitBlade(actor))
                continue;
            CreatureStats& stats = actor.getClass().getCreatureStats(actor);
            if (stats.getDrawState() != DrawState::Weapon || stats.isDead() || stats.getKnockedDown()
                || stats.isParalyzed())
                continue;
            const MWWorld::InventoryStore& inventory = actor.getClass().getInventoryStore(actor);
            const MWWorld::ConstContainerStoreIterator held
                = inventory.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
            if (held == inventory.end() || held->getType() != ESM::Weapon::sRecordId)
                continue;
            const ESM::Weapon* saber = held->get<ESM::Weapon>()->mBase;
            if (!Jediwind::Saber::isSaberModel(saber->mModel))
                continue;
            const SaberStyle style
                = withOffhandSaber(styleForWeaponType(saber->mData.mType), !jediwindOffhandSaber(actor).isEmpty());
            const osg::Vec3f half = world->getHalfExtents(actor);
            osg::Vec3f middle = actor.getRefData().getPosition().asVec3();
            middle.z() += half.z();
            const float yaw = actor.getRefData().getPosition().rot[2];
            const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
            const osg::Vec3f right(std::cos(yaw), -std::sin(yaw), 0.f);
            const osg::Vec3f toShot = where - middle;
            if (!deflectPoseWanted(toShot, velocity, forward, style))
                continue;
            const osg::Vec3f arrival = deflectArrival(toShot, velocity);
            const float side = half.x() > 1.f ? std::clamp((arrival * right) / half.x(), -1.f, 1.f) : 0.f;
            const float height
                = half.z() > 1.f ? std::clamp((arrival.z() + half.z()) / (2.f * half.z()), 0.f, 1.f) : 0.6f;
            const int skill = jediwindDuelRules().mEnabled
                ? sDuelDeflectSkill
                : static_cast<int>(actor.getClass().getSkill(actor, held->getClass().getEquipmentSkill(*held)));
            JediwindCombatState& combat = stats.getJediwindCombat();
            combat.mDeflectPoseFrom = static_cast<int>(deflectGuardFrom(side, height));
            combat.mShotGuardHold = deflectPoseHold(skill);
        }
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
        // The blade snaps to it and is free for the next shot almost at once.
        combat.mShotGuardHold = deflectPoseHold(duel ? sDuelDeflectSkill : input.mSkill);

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
