#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_SPECIALMOVE_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_SPECIALMOVE_H

#include "saberstyle.hpp"

#include <string>
#include <string_view>

namespace Jediwind::Combat
{
    /// Jedi Academy saber special moves that stay on the ground. Jump attacks
    /// (Death From Above, flips, butterflies) wait for acrobatics.
    enum class SpecialMove
    {
        None,
        Lunge, ///< fast style: a low lunge forward with a rising thrust
        BackAttack, ///< a reverse stab at an enemy behind
        Kata, ///< each style's long multi-strike flourish
        StabDown, ///< a downward stab at an enemy lying on the ground
        JumpAttack, ///< an attack begun in the air (acrobatics.hpp: jumpAttackSequence)
        Kick, ///< a kick (acrobatics.hpp); hits with the foot, not the blade
        SpinSlash, ///< a full turn with the blade out: single blades BOTH_ALORA_SPIN_SLASH, the staff BOTH_SPINATTACK7
        RollStab, ///< an attack during a roll: the roll ends in a rising stab (BOTH_ROLL_STAB)
    };

    /// A special move asked for by name (the player's direction combos, Lua's
    /// types.Actor.requestJediwindSpecial): "kata", "lunge", "spinslash",
    /// "backstab"; None for any other name.
    SpecialMove specialMoveFromName(std::string_view name);

    /// What the attacker is doing and what is around it when an attack begins.
    struct SpecialInput
    {
        bool mSneaking = false;
        bool mAltAttack = false; ///< the alternate attack pressed with attack (Jedi Academy's kata input)
        float mRight = 0.f; ///< movement input, -1..1
        float mForward = 0.f; ///< movement input, -1..1
        bool mEnemyBehind = false; ///< a hostile actor close behind
        bool mDownedEnemyAhead = false; ///< a hostile actor knocked down close in front
        float mFatigue = 0.f; ///< current fatigue points
        float mSkill = 50.f; ///< weapon skill, 0..100 (the AI's chances scale with it)
    };

    /// The player's special move for an attack that begins with `input`
    /// (Jediwind design, after Jedi Academy's controls): a downed enemy in
    /// front draws a stab down; moving back with an enemy behind, a back
    /// attack; sneaking (crouching) forward with the fast style, a lunge; the
    /// alternate attack with attack, the style's kata. None if the attacker
    /// lacks the fatigue for it.
    SpecialMove chooseSpecialMove(SaberStyle style, const SpecialInput& input);

    /// An AI attacker's special move. AI never sneaks, so the stab down and
    /// back attack follow the situation alone; otherwise `roll` (0..1) gives a
    /// fast-style lunge 25% of the time at 100 to 250 units from its target
    /// (the medium and strong styles lunge too from weapon skill 50, up to 8%
    /// at 100, as the player can with a direction combo), a spin slash 3%
    /// within 130 units, else a kata 8% of the time. Those chances are at
    /// skill 50; they scale by `aiSkillFactor` (half at 0, 1.5 times at 100).
    SpecialMove chooseAiSpecialMove(
        SaberStyle style, const SpecialInput& input, float distanceToTarget, float roll);

    /// How an NPC's weapon skill scales its chance of a special move: 0.5 at
    /// skill 0, 1 at 50, 1.5 at 100 and above.
    float aiSkillFactor(float skill);

    /// The Jedi Academy sequence of a move for a style (empty if none).
    std::string specialSequence(SaberStyle style, SpecialMove move);

    /// Fatigue spent on the move (Jediwind design; Jedi Academy spends Force).
    float specialFatigueCost(SpecialMove move);

    /// Forward speed the move carries the attacker at, `elapsed` seconds in
    /// (Morrowind units per second; only the lunge moves).
    float specialForwardSpeed(SpecialMove move, float elapsed);

    /// Seconds before the move's blade can hit the same actor again: a kata
    /// strikes repeatedly, the others hit each actor once.
    float specialRehitDelay(SpecialMove move);

    /// Seconds into the move before its blade can hit at all: a kata winds
    /// up first, so a blade that starts inside an enemy does not strike at once.
    float specialFirstHitDelay(SpecialMove move);
}

#endif
