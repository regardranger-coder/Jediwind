#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_REACTION_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_REACTION_H

#include <span>
#include <string_view>

namespace Jediwind::Combat
{
    /// The side of an actor a blow comes from.
    enum class HitSide
    {
        Front,
        Back,
        Left,
        Right,
    };

    /// The side an attacker at `toAttacker` (x, y: victim to attacker, world)
    /// stands on for a victim facing `yaw` (radians, Morrowind's z rotation:
    /// forward is (sin yaw, cos yaw)). Front when the attacker is on the victim.
    HitSide hitSide(float yaw, float toAttackerX, float toAttackerY);

    /// Jedi Academy flinches (`BOTH_PAINn`) for a blow from a side, sorted by
    /// how the head moves in each (measured from the retail animations, see
    /// docs/jediwind/retargeting.md): from the front the head recoils back or
    /// the body doubles over; from behind it is thrown forward; from the right
    /// it is knocked to the left. No flinch knocks the head clearly to the
    /// right, so blows from the left use the small flinches.
    std::span<const std::string_view> painSequences(HitSide side);

    /// Jedi Academy deaths (`BOTH_DEATHn`, played holding the last frame) for a
    /// killing blow from a side: from the front the body falls back, from
    /// behind forward, from the left to the right and from the right to the
    /// left (measured the same way).
    std::span<const std::string_view> deathSequences(HitSide side);

    /// One of the sequences for a side; `pick` is any number (a random roll or
    /// a count), taken modulo the list.
    std::string_view painSequence(HitSide side, unsigned pick);
    std::string_view deathSequence(HitSide side, unsigned pick);
}

#endif
