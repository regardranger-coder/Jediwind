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

    /// True for the gaits that travel (walk, run, sneak and swim with a
    /// direction): their playback speed follows the actor's speed.
    bool locomotionTravels(Gait gait, Direction direction);

    /// Playback speed that makes a movement loop's feet keep pace with the
    /// actor: `actorSpeed / animationSpeed` (both in units per second), within
    /// 0.25 to 4. 1 when either speed is unknown (0 or less).
    float locomotionPlaybackSpeed(float actorSpeed, float animationSpeed);
}

#endif
