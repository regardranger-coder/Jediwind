#include "jediwindbodies.hpp"

#include <components/esm3/loadweap.hpp>
#include <components/jediwind/retarget/ragdoll.hpp>
#include <components/jediwind/weapons/gun.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"
#include "../mwrender/animation.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/datetimemanager.hpp"

#include "creaturestats.hpp"
#include "jediwindsaberfx.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace MWMechanics
{
    namespace
    {
        /// A death this soon after a blow (simulation seconds) is taken to be of it.
        constexpr double sBlowMemory = 0.5;
        /// Share of a blade's own speed it gives a body, and the least and most that is.
        constexpr float sBladeShare = 0.2f;
        constexpr float sBladeLeast = 110.f;
        constexpr float sBladeMost = 280.f;
        /// A blade within this of a bone's middle cuts the body.
        constexpr float sBodyThickness = 9.f;
        constexpr double sCutInterval = 0.25;
        /// A body is left to fall for this long before blades cut it: the swing that
        /// killed it is still passing through.
        constexpr double sFirstCut = 0.5;
        /// A shot or a thrown saber this near one of its points strikes the body.
        constexpr float sShotReach = 20.f;
        constexpr float sShotSpeed = 150.f;
        constexpr float sThrowSpeed = 240.f;
        /// Speed a burst gives a body at its middle.
        constexpr float sBlastSpeed = 520.f;

        /// The player's time: the world's, but for True Balance, when blades are quick and bodies slow.
        double simulationTime()
        {
            return MWBase::Environment::get().getWorld()->getTimeManager()->getJediwindPlayerTime();
        }
    }

    osg::Vec3f jediwindMiddleOf(const MWWorld::Ptr& actor)
    {
        osg::Vec3f middle = actor.getRefData().getPosition().asVec3();
        middle.z() += MWBase::Environment::get().getWorld()->getHalfExtents(actor).z();
        return middle;
    }

    bool jediwindIsLooseBody(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty() || !actor.getClass().isActor() || !actor.getClass().getCreatureStats(actor).isDead())
            return false;
        const MWRender::Animation* animation = MWBase::Environment::get().getWorld()->getAnimation(actor);
        return animation != nullptr && animation->isJediAcademyRagdoll();
    }

    osg::Vec3f jediwindBodyPosition(const MWWorld::Ptr& body)
    {
        if (const MWRender::Animation* animation = MWBase::Environment::get().getWorld()->getAnimation(body))
            if (const auto points = animation->getJediAcademyRagdollPoints(); !points.empty())
                return points[Jediwind::Retarget::Ragdoll::Pelvis];
        return body.getRefData().getPosition().asVec3();
    }

    void jediwindStrikeBody(const MWWorld::Ptr& victim, const osg::Vec3f& at, const osg::Vec3f& velocity, bool whole)
    {
        if (victim.isEmpty() || !victim.getClass().isActor())
            return;
        if (jediwindIsLooseBody(victim))
        {
            MWBase::Environment::get().getWorld()->getAnimation(victim)->strikeJediAcademyRagdoll(at, velocity, whole);
            return;
        }
        JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
        for (int i = 0; i < 3; ++i)
        {
            combat.mBlowAt[i] = at[i];
            combat.mBlowVelocity[i] = velocity[i];
        }
        combat.mBlowWhole = whole;
        combat.mBlowTime = simulationTime();
    }

    void jediwindWeaponBlow(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, const osg::Vec3f& where,
        int attackType, float damage)
    {
        if (attacker.isEmpty() || victim.isEmpty() || damage <= 0.f)
            return;
        const JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
        if (attacker.getClass().getCreatureStats(attacker).getJediwindCombat().mBladeHit
            && combat.mBlowTime == simulationTime())
            return;
        const osg::Vec3f middle = jediwindMiddleOf(victim);
        osg::Vec3f away = middle - jediwindMiddleOf(attacker);
        away.z() = 0.f;
        if (away.normalize() < 1e-4f)
            return;
        // A slash comes round from the right, a chop down, a thrust straight.
        osg::Vec3f direction = away;
        if (attackType == ESM::Weapon::AT_Slash)
            direction += osg::Vec3f(-away.y(), away.x(), 0.f) * 0.6f;
        else if (attackType == ESM::Weapon::AT_Chop)
            direction.z() -= 0.5f;
        direction.normalize();
        // Some attacks have no point: they land on the near side of the middle.
        const osg::Vec3f at = (where - middle).length() < 200.f ? where : middle - away * 10.f;
        jediwindStrikeBody(victim, at, direction * std::clamp(130.f + 2.5f * damage, 130.f, 290.f));
    }

    osg::Vec3f jediwindBladeBlow(const Jediwind::Combat::BladeSegment& previous,
        const Jediwind::Combat::BladeSegment& current, const osg::Vec3f& contact, float duration)
    {
        const osg::Vec3f blade = current.mTip - current.mBase;
        const float along
            = std::clamp(((contact - current.mBase) * blade) / std::max(blade.length2(), 1e-4f), 0.f, 1.f);
        const osg::Vec3f before = previous.mBase + (previous.mTip - previous.mBase) * along;
        osg::Vec3f moved = current.mBase + blade * along - before;
        const float length = moved.normalize();
        if (length < 1e-4f || duration <= 0.f)
            return {};
        return moved * std::clamp(length / duration * sBladeShare, sBladeLeast, sBladeMost);
    }

    void jediwindShotAtBodies(const osg::Vec3f& where, const osg::Vec3f& velocity)
    {
        osg::Vec3f direction = velocity;
        if (direction.normalize() < 1e-4f)
            return;
        const MWBase::World* world = MWBase::Environment::get().getWorld();
        std::vector<MWWorld::Ptr> near;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(where, 200.f, near);
        for (const MWWorld::Ptr& actor : near)
        {
            if (!jediwindIsLooseBody(actor))
                continue;
            for (const osg::Vec3f& point : world->getAnimation(actor)->getJediAcademyRagdollPoints())
                if ((point - where).length2() < sShotReach * sShotReach)
                {
                    jediwindStrikeBody(actor, where, direction * sShotSpeed);
                    break;
                }
        }
    }

    bool jediwindThrowThroughBody(const MWWorld::Ptr& body, const osg::Vec3f& from, const osg::Vec3f& to)
    {
        if (!jediwindIsLooseBody(body))
            return false;
        const osg::Vec3f path = to - from;
        const float length2 = path.length2();
        if (length2 <= 0.f)
            return false;
        for (const osg::Vec3f& point :
            MWBase::Environment::get().getWorld()->getAnimation(body)->getJediAcademyRagdollPoints())
        {
            const osg::Vec3f at = from + path * std::clamp(((point - from) * path) / length2, 0.f, 1.f);
            if ((point - at).length2() > sShotReach * sShotReach)
                continue;
            jediwindStrikeBody(body, at, path * (sThrowSpeed / std::sqrt(length2)));
            return true;
        }
        return false;
    }

    void jediwindBlastBodies(const osg::Vec3f& where, float radius, const MWWorld::Ptr& ignore)
    {
        if (radius <= 0.f)
            return;
        std::vector<MWWorld::Ptr> near;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(where, radius + 150.f, near);
        for (const MWWorld::Ptr& actor : near)
        {
            if (actor == ignore)
                continue;
            const osg::Vec3f middle = jediwindIsLooseBody(actor) ? jediwindBodyPosition(actor) : jediwindMiddleOf(actor);
            osg::Vec3f away = middle - where;
            // To its nearest side, about.
            const float part = Jediwind::Weapons::splashFalloff(std::max(0.f, away.length() - 30.f), radius);
            if (part <= 0.f)
                continue;
            away.normalize();
            // What bursts on the ground throws up as well as away.
            away.z() = std::max(away.z(), 0.f) + 0.7f;
            away.normalize();
            jediwindStrikeBody(actor, middle, away * (sBlastSpeed * part), true);
        }
    }

    std::optional<JediwindBlow> jediwindTakeLastBlow(const MWWorld::Ptr& victim)
    {
        JediwindCombatState& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
        const double time = std::exchange(combat.mBlowTime, -1.0);
        combat.mNextBodyCut = simulationTime() + sFirstCut;
        if (time < 0.0 || simulationTime() - time > sBlowMemory)
            return std::nullopt;
        return JediwindBlow{ osg::Vec3f(combat.mBlowAt[0], combat.mBlowAt[1], combat.mBlowAt[2]),
            osg::Vec3f(combat.mBlowVelocity[0], combat.mBlowVelocity[1], combat.mBlowVelocity[2]),
            combat.mBlowWhole };
    }

    bool jediwindCutBody(const MWWorld::Ptr& attacker, const MWWorld::Ptr& body,
        const Jediwind::Combat::BladeSegment& previous, const Jediwind::Combat::BladeSegment& current, float duration,
        Jediwind::Combat::BodyCapsule* cut)
    {
        JediwindCombatState& combat = body.getClass().getCreatureStats(body).getJediwindCombat();
        const double now = simulationTime();
        if (now < combat.mNextBodyCut || !jediwindIsLooseBody(body))
            return false;
        const std::vector<osg::Vec3f> points
            = MWBase::Environment::get().getWorld()->getAnimation(body)->getJediAcademyRagdollPoints();
        if (points.empty())
            return false;
        for (const auto& [a, b] : Jediwind::Retarget::Ragdoll::bones())
        {
            const Jediwind::Combat::BodyCapsule limb{ points[a], points[b], sBodyThickness };
            const std::optional<osg::Vec3f> contact
                = Jediwind::Combat::sweptBodyContact(previous, current, limb, 4);
            if (!contact)
                continue;
            combat.mNextBodyCut = now + sCutInterval;
            if (cut != nullptr)
                *cut = limb;
            jediwindStrikeBody(body, *contact, jediwindBladeBlow(previous, current, *contact, duration));
            jediwindBodyCut(attacker, body, *contact, (points[a] + points[b]) * 0.5f);
            // And comes apart where the swing goes clean through it.
            jediwindRequestSlice(body, attacker, now);
            return true;
        }
        return false;
    }
}
