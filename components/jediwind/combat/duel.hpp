#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_DUEL_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_DUEL_H

#include "acrobatics.hpp"

/// How an NPC with a saber moves and defends while it is within reach of its
/// target (Jediwind's own design, aiming at the feel of a Jedi Academy duel):
/// it swings in combos and presses in behind them, keeps the distance its
/// blade wants, circles its opponent between swings, vaults over it, steps back out of a combo, backs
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
        bool mAttacking = false; ///< its own combo is under way
        bool mCanVault = false; ///< it knows the Force jump and has the Force for one
        bool mHurt = false; ///< it has just come out of a flinch
        bool mJustAttacked = false; ///< its own combo ended a moment ago
        float mSkill = 0.f; ///< its weapon skill, 0..100
        float mAcrobatics = 0.f; ///< 0..100
        float mAgility = 50.f; ///< 0..100
        float mFatigueFraction = 1.f; ///< current over base fatigue
        int mCircleSide = 0; ///< the side it circled last: -1 left, +1 right, 0 not yet
        float mRoll = 0.f; ///< a uniform 0..1 draw
        float mRoll2 = 0.f; ///< another, independent
        float mRoll3 = 1.f; ///< a third (hops and leaps; 1 never takes them)
        float mRoll4 = 1.f; ///< a fourth (the roll stab and the vault; 1 never takes them)
    };

    enum class DuelStep
    {
        Hold, ///< stand and let the attack logic act
        Circle, ///< sidestep around the target, still facing it
        StepBack, ///< a short step out of reach
        BackOff, ///< walk back further, to recover fatigue
        Dodge, ///< a roll or a hop (`mRoll` gives its direction)
        Leap, ///< a jump at the target with an attack in the air (a flip for an acrobat)
        Press, ///< follow the target in behind its own swings
        GiveGround, ///< too close for the blade: ease back and around
        Vault, ///< a Force jump over the target, to land behind it
        StandOff, ///< keep its distance and watch: it does not come on yet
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
        bool mHop = false; ///< Dodge only: a hop (BOTH_HOP_*) rather than a roll
        bool mRollStab = false; ///< Dodge only (a roll to a side): end it in the roll stab if the target is close
    };

    /// The chance of reading a swing or a throw and rolling clear: 10%, plus
    /// up to 40 points from the mean of acrobatics and weapon skill (both
    /// 0..100), so 30% at 50/50 and 50% for a master of both.
    float dodgeChance(float acrobatics, float skill);

    /// The chance of circling when nothing threatens: 25%, plus up to 35
    /// points from weapon skill. Skilled duellists keep moving.
    float circleChance(float skill);

    /// The chance that a dodge is a hop rather than a roll: 20%, plus up to 40
    /// points from Agility (40% at 50). Hops are quicker and cheaper; rolls
    /// pass under high swings.
    float hopChance(float agility);
    /// The chance of hopping aside instead of circling: 5%, plus up to 15
    /// points from Agility.
    float sideHopChance(float agility);
    /// The chance that a roll to a side ends in the roll stab when the target
    /// is close: 10%, plus up to 30 points from weapon skill.
    float rollStabChance(float skill);
    /// The chance of leaping at a target just out of reach: 4%, plus up to 16
    /// points from Acrobatics (12% at 50).
    float leapChance(float acrobatics);
    /// The chance of vaulting over a target within reach, for one that can: 3%,
    /// plus up to 12 points from Acrobatics (9% at 50).
    float vaultChance(float acrobatics);
    /// How many swings an NPC's next combo runs, 1..`limit` (the style's chain
    /// limit): a novice mostly one or two, a master up to the limit. `roll` is a
    /// uniform 0..1 draw.
    unsigned comboLength(float skill, unsigned limit, float roll);
    /// The pause between combos as a share of Morrowind's: 0.8 for a novice, 0.35 for a master.
    float attackPauseScale(float skill);
    /// How far past its reach an NPC leaps from, and how long the leap's
    /// run-up and flight are given.
    inline constexpr float sLeapRange = 220.f;
    inline constexpr float sLeapTime = 0.9f;
    /// Below this fatigue fraction an NPC does not leap.
    inline constexpr float sLeapFatigueFraction = 0.5f;

    /// Below this fatigue fraction an NPC backs off to recover.
    inline constexpr float sDuelTiredFraction = 0.25f;
    /// The chance of stepping back after its own combo.
    inline constexpr float sStepBackAfterAttack = 0.35f;
    /// Closer than this (bounds to bounds, world units) the blades cross behind
    /// the bodies: an NPC eases back. Further than sPressDistance its swings fall
    /// short: it presses in behind them.
    inline constexpr float sCrowdedDistance = 24.f;
    inline constexpr float sPressDistance = 55.f;
    inline constexpr float sPressSpeed = 0.9f;
    inline constexpr float sPressTime = 0.25f;
    inline constexpr float sGiveGroundSpeed = 0.7f;
    inline constexpr float sGiveGroundTime = 0.25f;
    /// The longest a vault is given; it ends when the jumper lands (about 1.9 s on level ground).
    inline constexpr float sVaultTime = 3.f;
    /// A vault whose jump has not begun this soon was refused: it is given up.
    inline constexpr float sVaultRefusedTime = 0.15f;
    /// How far past its reach a swing still makes the defender react.
    inline constexpr float sThreatMargin = 1.1f;
    /// Sidestep and step speeds, as a fraction of the actor's run.
    inline constexpr float sCircleSpeed = 0.75f;
    inline constexpr float sStepSpeed = 1.f;
    inline constexpr float sBackOffSpeed = 0.5f;
    /// How long a hold lasts before the next choice (a swing or a throw at
    /// the actor still gets an answer at once).
    inline constexpr float sHoldTime = 0.3f;
    /// The chance of getting clear after being hit, on top of `dodgeChance`.
    inline constexpr float sGetClearChance = 0.35f;
    inline constexpr float sGetClearTime = 0.45f;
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
    /// (any dodge is a hop for `mRoll3` < `hopChance`, and a roll to a side
    /// carries the roll stab for `mRoll4` < `rollStabChance`)
    /// - just hurt: gets clear, `dodgeChance` + `sGetClearChance` (a hop or roll
    ///   for `mRoll3` < `hopChance`, else a longer step back);
    /// - its own combo under way: it keeps its distance behind its swings (gives
    ///   ground when crowded, presses in when they fall short, else circles);
    /// - the target swinging and within its reach (× `sThreatMargin`): a roll
    ///   with `dodgeChance` (back for `mRoll2` < 0.4, else left or right),
    ///   otherwise a step back with 25 more points;
    /// - tired: back off;
    /// - its own combo just ended: step back with `sStepBackAfterAttack`;
    /// - out of its reach by up to `sLeapRange`, fatigue above
    ///   `sLeapFatigueFraction`: leap with `leapChance` (`mRoll3`);
    /// - within its reach, rested and able: vault with `vaultChance` (`mRoll4`);
    /// - crowded: give ground;
    /// - within its reach: circle with `circleChance`, keeping its last side
    ///   unless `mRoll2` < `sCircleSwitchChance`, for a time from `mRoll2`;
    ///   it hops that way instead for `mRoll3` < `sideHopChance`;
    /// - otherwise hold for `sHoldTime`.
    /// The caller checks that the way is clear and the fatigue is there.
    DuelMove chooseDuelMove(const DuelInput& input);

    /// Whether a move takes the actor away from its target (a vault: past it), so it must not be
    /// cut short by the pursuit that brings it back.
    bool movesAway(DuelStep step);
}

#endif
