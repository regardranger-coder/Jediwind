#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_DUEL_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_DUEL_H

#include "acrobatics.hpp"

/// How an NPC with a saber moves and defends while it is within reach of its
/// target (Jediwind's own design, aiming at the feel of a Jedi Academy duel):
/// it circles its opponent between swings, steps back out of a combo, backs
/// off to get its breath back, and rolls out of the way of a swing or a
/// thrown saber. Morrowind's combat AI still decides when to close in and
/// when to swing.
namespace Jediwind::Combat
{
    /// What a duelling NPC sees when it chooses its next move.
    struct DuelInput
    {
        float mDistance = 0.f; ///< to its target, bounds to bounds
        float mReach = 0.f; ///< its own melee reach
        float mTargetReach = 0.f; ///< the target's melee reach (0: none, for instance a ranged weapon)
        bool mTargetSwinging = false; ///< the target's swing is under way
        bool mSaberIncoming = false; ///< a thrown saber is flying at it
        bool mJustAttacked = false; ///< its own swing ended a moment ago
        float mSkill = 0.f; ///< its weapon skill, 0..100
        float mAcrobatics = 0.f; ///< 0..100
        float mFatigueFraction = 1.f; ///< current over base fatigue
        int mCircleSide = 0; ///< the side it circled last: -1 left, +1 right, 0 not yet
        float mRoll = 0.f; ///< a uniform 0..1 draw
        float mRoll2 = 0.f; ///< another, independent
    };

    enum class DuelStep
    {
        Hold, ///< stand and let the attack logic act
        Circle, ///< sidestep around the target, still facing it
        StepBack, ///< a short step out of reach
        BackOff, ///< walk back further, to recover fatigue
        Dodge, ///< a roll (`mRoll` gives its direction)
    };

    /// The chosen move: movement relative to the actor's facing (right and
    /// forward, -1..1) for `mDuration` seconds, or a roll.
    struct DuelMove
    {
        DuelStep mStep = DuelStep::Hold;
        float mRight = 0.f;
        float mForward = 0.f;
        float mDuration = 0.f;
        Direction mRoll = Direction::Up; ///< Dodge only: Back, Left or Right
    };

    /// The chance of reading a swing or a throw and rolling clear: 10%, plus
    /// up to 40 points from the mean of acrobatics and weapon skill (both
    /// 0..100), so 30% at 50/50 and 50% for a master of both.
    float dodgeChance(float acrobatics, float skill);

    /// The chance of circling when nothing threatens: 25%, plus up to 35
    /// points from weapon skill. Skilled duellists keep moving.
    float circleChance(float skill);

    /// Below this fatigue fraction an NPC backs off to recover.
    inline constexpr float sDuelTiredFraction = 0.25f;
    /// The chance of stepping back after its own combo.
    inline constexpr float sStepBackAfterAttack = 0.5f;
    /// How far past its reach a swing still makes the defender react.
    inline constexpr float sThreatMargin = 1.1f;
    /// Sidestep and step speeds, as a fraction of the actor's run.
    inline constexpr float sCircleSpeed = 0.6f;
    inline constexpr float sStepSpeed = 1.f;
    inline constexpr float sBackOffSpeed = 0.5f;
    /// How long a hold lasts before the next choice (a swing or a throw at
    /// the actor still gets an answer at once).
    inline constexpr float sHoldTime = 0.5f;
    /// How long after its own swing ends an actor counts as having just attacked.
    inline constexpr float sJustAttackedTime = 0.5f;
    /// How long the moves last, in seconds.
    inline constexpr float sCircleMinTime = 0.6f;
    inline constexpr float sCircleExtraTime = 0.6f;
    inline constexpr float sStepBackTime = 0.35f;
    inline constexpr float sStepBackAfterAttackTime = 0.4f;
    inline constexpr float sBackOffTime = 1.5f;
    /// The chance of changing sides when it circles again.
    inline constexpr float sCircleSwitchChance = 0.3f;

    /// The next move, first match wins:
    /// - a saber flying at it: a roll to a side (`mRoll2` < 0.5 left), with
    ///   `dodgeChance` + 15 points;
    /// - the target swinging and within its reach (× `sThreatMargin`): a roll
    ///   with `dodgeChance` (back for `mRoll2` < 0.4, else left or right),
    ///   otherwise a step back with 25 more points;
    /// - tired: back off;
    /// - its own combo just ended: step back with `sStepBackAfterAttack`;
    /// - within its reach: circle with `circleChance`, keeping its last side
    ///   unless `mRoll2` < `sCircleSwitchChance`, for a time from `mRoll2`;
    /// - otherwise hold for `sHoldTime`.
    /// The caller checks that the way is clear and the fatigue is there.
    DuelMove chooseDuelMove(const DuelInput& input);

    /// Whether a move takes the actor away from its target, so it must not be
    /// cut short by the pursuit that brings it back.
    bool movesAway(DuelStep step);
}

#endif
