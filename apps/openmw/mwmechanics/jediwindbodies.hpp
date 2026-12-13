#ifndef GAME_MWMECHANICS_JEDIWINDBODIES_H
#define GAME_MWMECHANICS_JEDIWINDBODIES_H

#include <components/jediwind/combat/bladeclash.hpp>

#include "../mwworld/ptr.hpp"

#include <osg/Vec3f>

#include <optional>
#include <vector>

namespace MWMechanics
{
    /// Blows to bodies that lie as ragdolls (Jediwind::Retarget::Ragdoll), and the
    /// blow that kills: a living actor remembers the last one, and its body takes
    /// it along if it dies of it. Nothing here hurts, angers or counts as an attack.

    /// The middle of an actor's collision box, in world space.
    osg::Vec3f jediwindMiddleOf(const MWWorld::Ptr& actor);

    /// A dead actor whose body moves by itself.
    bool jediwindIsLooseBody(const MWWorld::Ptr& actor);

    /// Where that body is: its pelvis, in world space (the actor's position before it has fallen).
    osg::Vec3f jediwindBodyPosition(const MWWorld::Ptr& body);

    /// Knocks what is at `at` away at `velocity` (world units a second), or with
    /// `whole` throws the whole body. A living victim remembers it for its death.
    void jediwindStrikeBody(
        const MWWorld::Ptr& victim, const osg::Vec3f& at, const osg::Vec3f& velocity, bool whole = false);

    /// A weapon's hit with Morrowind's numbers: from the attacker's side, by how it was
    /// swung (ESM::Weapon::AttackType) and how much it hurt. A blade whose sweep was
    /// already given (jediwindBladeBlow) keeps that.
    void jediwindWeaponBlow(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, const osg::Vec3f& where,
        int attackType, float damage);

    /// How fast the part of a blade at `contact` moved over the last `duration` seconds,
    /// as the speed it gives a body.
    osg::Vec3f jediwindBladeBlow(const Jediwind::Combat::BladeSegment& previous,
        const Jediwind::Combat::BladeSegment& current, const osg::Vec3f& contact, float duration);

    /// A shot that lands at `where`, flying at `velocity`, jolts the loose body it lands on.
    void jediwindShotAtBodies(const osg::Vec3f& where, const osg::Vec3f& velocity);

    /// A thrown saber on its way from `from` to `to` strikes the loose body it passes through.
    bool jediwindThrowThroughBody(const MWWorld::Ptr& body, const osg::Vec3f& from, const osg::Vec3f& to);

    /// A burst at `where`: every body within `radius` is thrown, and the living
    /// remember it for their death. `ignore` is left out.
    void jediwindBlastBodies(const osg::Vec3f& where, float radius, const MWWorld::Ptr& ignore);

    struct JediwindBlow
    {
        osg::Vec3f mAt;
        osg::Vec3f mVelocity;
        bool mWhole = false;
    };
    /// The blow an actor that has just died died of, if it was a moment ago. Forgets it.
    std::optional<JediwindBlow> jediwindTakeLastBlow(const MWWorld::Ptr& victim);

    /// A swinging blade cuts into a loose body it passes through, at most once every moment.
    /// `cut` is set to the part of the body it went into.
    bool jediwindCutBody(const MWWorld::Ptr& attacker, const MWWorld::Ptr& body,
        const Jediwind::Combat::BladeSegment& previous, const Jediwind::Combat::BladeSegment& current, float duration,
        Jediwind::Combat::BodyCapsule* cut = nullptr);
}

#endif
