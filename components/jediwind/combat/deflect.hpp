#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_DEFLECT_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_DEFLECT_H

#include "saberchain.hpp"
#include "saberstyle.hpp"

#include <osg/Vec3f>

namespace Jediwind::Combat
{
    /// Turning a shot aside with a lit lightsaber, as Jedi Academy's saber
    /// defence does: a fighter who faces a blaster bolt with the blade ready
    /// may bat it back; an arrow or bolt of wood and steel is burned through.
    /// Jediwind's own numbers, on Morrowind's skills.
    struct DeflectInput
    {
        bool mSaberReady = false; ///< a lit lightsaber is in hand
        bool mHelpless = false; ///< dead, knocked down or out, paralysed
        bool mAttacking = false; ///< busy with a swing of its own
        /// Cosine of the angle (on the ground) between the way the defender
        /// faces and the way the shot comes from: 1 from straight ahead.
        float mFacing = 1.f;
        int mSkill = 0; ///< the defender's skill with the saber
        float mFatigue = 1.f; ///< current over maximum
        SaberStyle mStyle = SaberStyle::Medium;
    };

    /// Lowest mFacing a shot can be turned at: the front half for one blade,
    /// a little behind the shoulders too for two sabers or a staff.
    float deflectArc(SaberStyle style);

    /// Whether the defender can try at all: ready, not helpless, the shot within its arc.
    bool canDeflect(const DeflectInput& input);

    /// Chance in percent (0 when it cannot try). 75 + 0.25 per point of skill
    /// (so 100 at skill 100), ten more with two sabers or a staff, half while
    /// attacking, three fifths when fatigue is under a quarter; never under 5.
    int deflectChance(const DeflectInput& input);

    /// How wide of the shooter a turned bolt may go: the half-angle (radians)
    /// of the cone about the way back to the shooter. Wide at no skill (about
    /// 35 degrees), under 2 degrees at skill 100.
    float deflectSpread(int skill);

    /// The way a turned bolt flies: within `spread` of `toShooter` (need not be
    /// unit length), by two rolls in [0, 1). Unit length.
    osg::Vec3f deflectDirection(const osg::Vec3f& toShooter, float spread, float roll1, float roll2);

    /// The guard that meets a shot arriving at the defender's body, as the
    /// quadrant a parried swing would have come from (the attacker's frame,
    /// as saberParrySequence takes it). `side` is where it arrives across the
    /// body, -1 the defender's left to 1 its right; `height` 0 the feet to 1 the head.
    Quadrant deflectGuardFrom(float side, float height);

    // ---- the guard taken before a shot lands -------------------------------
    //
    // As in Jedi Academy, a fighter with the blade free does not wait for a bolt
    // to arrive: once one is near and coming in from the front, the blade goes to
    // where it will land, quickly, and is free for the next almost at once.

    /// How near a shot must be for the guard to be taken, Morrowind units (256 of Jedi Academy's).
    inline constexpr float sDeflectPoseRange = 550.f;
    /// Seconds the blade takes to reach the guard against a shot.
    inline constexpr float sDeflectPoseBlend = 0.05f;
    /// How near the defender's middle the shot's line must pass for it to count as coming in.
    inline constexpr float sDeflectPoseNear = 90.f;

    /// Seconds a guard against a shot is held, which is also how soon the next one can be
    /// taken: 0.3 at no skill, 0.15 at 60, 0.05 from 100 (Jedi Academy's three defence levels).
    float deflectPoseHold(int skill);

    /// Whether a shot at `toShot` from the defender's middle, flying along `velocity`, is one to
    /// take the guard for: within sDeflectPoseRange, still coming closer, its line passing within
    /// sDeflectPoseNear, and from inside the arc of `style` (`forward`: the way the defender
    /// faces, unit length, on the ground).
    bool deflectPoseWanted(const osg::Vec3f& toShot, const osg::Vec3f& velocity, const osg::Vec3f& forward,
        SaberStyle style);

    /// Where that shot's line passes nearest the defender's middle, from the middle.
    osg::Vec3f deflectArrival(const osg::Vec3f& toShot, const osg::Vec3f& velocity);
}

#endif
