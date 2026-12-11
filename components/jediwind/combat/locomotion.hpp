#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_LOCOMOTION_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_LOCOMOTION_H

#include "acrobatics.hpp"
#include "saberstyle.hpp"

#include <string_view>

namespace Jediwind::Combat
{
    /// How an actor is moving, for the Jedi Academy movement layer that
    /// replaces Morrowind's third-person movement animation.
    enum class Gait
    {
        Stand,
        Turn, ///< turning on the spot
        Walk,
        Run,
        Sneak, ///< crouched, standing or moving
        Swim, ///< in water, still or moving
        Fall, ///< airborne
    };

    /// The Jedi Academy movement sequence (a loop) for a gait, the direction of
    /// movement (Up: none) and the drawn saber style (None: nothing drawn, or a
    /// weapon Jedi Academy has no movement for). Single sabers move with Jedi
    /// Academy's saber set (`BOTH_WALK2`, `BOTH_RUN2`, `BOTH_WALKBACK2`,
    /// `BOTH_RUNBACK2`), the staff with its own (`*_STAFF`), anything else with
    /// the empty-handed set (`BOTH_WALK1`, `BOTH_RUN1`, ...). Strafing, crouching,
    /// swimming, turning and falling share one set. Standing with a saber
    /// holds its style's stance. Jedi Academy has no crouched strafe and no
    /// swimming backwards: those use the crouched walk and the forward stroke.
    std::string_view locomotionSequence(Gait gait, Direction direction, SaberStyle style);

    /// Which movement loop carries an actor that travels in any direction, and how
    /// far its legs turn under the torso to do it.
    struct LocomotionHeading
    {
        Direction mDirection = Direction::Up; ///< the loop's own direction of travel (Up: none)
        /// Turn of the pelvis and legs about the vertical, radians, positive to the
        /// left (a rotation about +Z), that points the loop along the travel.
        float mLegsYaw = 0.f;
    };

    /// The legs never turn further than this under the torso (walking and
    /// running; crouched).
    inline constexpr float sMaxLegsYaw = 1.0472f; // 60 degrees
    inline constexpr float sMaxSneakLegsYaw = 0.8727f; // 50 degrees

    /// Omnidirectional movement (Jediwind design, after the way Jedi Academy turns
    /// the legs under the torso; its animation set has no diagonal loops). `right`
    /// and `forward` give the travel in the actor's frame, any length. Walking and
    /// running: within 60 degrees of straight ahead the forward loop plays, within
    /// 60 degrees of straight back the backward loop, between them the strafe to
    /// that side, and the legs turn by what is left, so the eight key directions
    /// and everything a stick gives between them have feet that follow the
    /// ground. Crouched there is no strafe: the forward loop covers the front
    /// half, the backward loop the rest, turned up to 50 degrees. Swimming keeps
    /// the body straight. `previous` is the direction in use: it is kept until
    /// the travel is 8 degrees past its sector, so a travel direction on a
    /// boundary does not flick between two loops. Standing, turning and falling
    /// have no heading.
    LocomotionHeading locomotionHeading(Gait gait, float right, float forward, Direction previous = Direction::Up);

    /// True for the gaits that travel (walk, run, sneak and swim with a
    /// direction): their playback speed follows the actor's speed.
    bool locomotionTravels(Gait gait, Direction direction);

    /// Playback speed that makes a movement loop's feet keep pace with the
    /// actor: `actorSpeed / animationSpeed` (both in units per second), within
    /// 0.25 to 4. 1 when either speed is unknown (0 or less).
    float locomotionPlaybackSpeed(float actorSpeed, float animationSpeed);
}

#endif
