#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_ACROBATICS_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_ACROBATICS_H

#include "saberstyle.hpp"

#include <string>
#include <string_view>

namespace Jediwind::Combat
{
    /// Which way a jump, flip or kick goes, relative to the actor's facing.
    enum class Direction
    {
        Up, ///< no horizontal input (jumps only)
        Forward,
        Back,
        Left,
        Right,
    };

    /// The dominant direction of a movement input (right, forward in -1..1);
    /// Up below `deadZone`.
    Direction inputDirection(float right, float forward, float deadZone = 0.3f);

    /// The three parts of a saber wielder's jump.
    struct JumpSequences
    {
        std::string mStart; ///< the take-off, or a flip
        std::string mInAir; ///< held while airborne after the take-off ends
        std::string mLand;
    };

    /// Whether a jump becomes a flip (Jediwind design): a directional jump
    /// by an actor with Acrobatics of at least `sFlipSkill`.
    inline constexpr float sFlipSkill = 50.f;
    bool jumpFlips(Direction direction, float acrobaticsSkill);

    /// Jedi Academy jump sequences for a direction, with a flip as the take-off
    /// when `flip` is set (Up never flips).
    JumpSequences jumpSequences(Direction direction, bool flip);

    /// A kick's direction from the input when the attack begins (Jediwind
    /// design): sneaking and moving left or right kicks that way; sneaking and
    /// moving back kicks behind if an enemy is there, otherwise in front. In
    /// the air the same holds without sneaking, and moving back with nobody
    /// behind also kicks in front. Up: no kick.
    Direction chooseKick(bool sneaking, bool inAir, float right, float forward, bool enemyBehind);

    /// The Jedi Academy kick sequence (empty for Up).
    std::string kickSequence(Direction direction, bool inAir);

    /// The direction an AI kicks: at its target in front when within reach
    /// (plus the step),
    /// `roll` (0..1) under `sAiKickChance`; Up: no kick.
    inline constexpr float sAiKickChance = 0.15f;
    Direction chooseAiKick(float distanceToTarget, float roll);

    /// How far a kick reaches, centre to centre, in Morrowind units, and how
    /// long after the kick starts the foot lands (the retail kicks run 0.7 to
    /// 0.75 s).
    inline constexpr float sKickReach = 110.f;
    inline constexpr float sKickHitTime = 0.3f;

    /// A ground kick at an actor just out of reach steps in first (Jediwind
    /// design): up to `sKickStep` units over the time to the hit, ending 80%
    /// of the reach away. The speed, in units per second (0: no step).
    inline constexpr float sKickStep = 70.f;
    float kickStepSpeed(float distanceToTarget);

    /// What a kick does to the actor it lands on (Jediwind design: a blow
    /// mostly to fatigue that can knock the victim down).
    struct KickEffect
    {
        float mHealth = 0.f;
        float mFatigue = 0.f;
        float mKnockdownChance = 0.f; ///< 0..1
    };
    KickEffect kickEffect(float attackerStrength, float victimAgility, bool inAir);

    /// Fatigue the kicker spends.
    float kickFatigueCost(bool inAir);

    /// Jedi Academy knockdowns for a Morrowind knockdown (Jediwind design, from
    /// the retail poses): a blow from the front falls backward and ends face
    /// up (`BOTH_KNOCKDOWN2`, `4`), one from behind falls forward (`3`, `5`);
    /// `variant` picks between the two. The get-up has the same number.
    std::string knockdownSequence(bool fromBehind, unsigned variant);
    std::string getUpSequence(std::string_view knockdown);
    /// Seconds a knocked-down actor lies still between falling and getting up.
    inline constexpr float sKnockdownLieTime = 0.6f;

    /// The style's jump attack, an attack begun in the air (empty if none).
    std::string jumpAttackSequence(SaberStyle style);
    inline constexpr float sJumpAttackFatigue = 20.f;
}

#endif
