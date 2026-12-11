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
    /// `roll` (0..1) under `chance`; Up: no kick.
    inline constexpr float sAiKickChance = 0.15f;
    Direction chooseAiKick(float distanceToTarget, float roll, float chance = sAiKickChance);
    /// How often an NPC kicks when an attack begins in reach: `sAiKickChance`
    /// at Hand-to-hand 50, half that at 0 and half again more at 100
    /// (fortified skill counts as 100).
    float aiKickChance(float handToHand);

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

    /// Kicks beyond the four plain ones (Jediwind design, Jedi Academy's sequences).
    enum class KickKind
    {
        Plain, ///< `BOTH_A7_KICK_F`, `_B`, `_L`, `_R` and their `_AIR` versions (kickSequence)
        Spin, ///< `BOTH_A7_KICK_S`: a jumping spin, the foot sweeping a full circle: lands on everyone in reach
        HiltBash, ///< `BOTH_A7_HILT`: the staff's hilt driven up and forward into the enemy in front
    };
    /// The player's kick kind when an attack begins on the ground: crouching
    /// (sneak) without a direction spins; crouching forward with a staff bashes
    /// with the hilt (the single blades lunge or attack there); anything else is
    /// a plain kick or none (chooseKick).
    KickKind chooseKickKind(SaberStyle style, bool sneaking, float right, float forward);
    /// An AI kick's kind from the roll that chose the kick (under
    /// `sAiKickChance`): its lowest third is the staff's hilt bash or, for a
    /// single blade, the spin kick.
    KickKind chooseAiKickKind(SaberStyle style, float roll, float chance = sAiKickChance);
    /// The sequence of a kick kind (empty for Plain: kickSequence has those).
    std::string kickKindSequence(KickKind kind);
    /// Seconds after the kick starts at which it lands: 0.3 plain; the spin's foot
    /// is out at full reach from 0.75 s and the hilt comes up at 0.55 s (read off
    /// the retail frames with `jediwind-inspect track`).
    float kickHitTime(KickKind kind);
    /// Fatigue the kicker spends: plain 8 (10 in the air), spin 12, hilt bash 10.
    float kickKindFatigueCost(KickKind kind, bool inAir);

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

    // ---- Rolls, cartwheels, aerials, roll get-ups, butterflies (Jediwind design) ----

    /// Acrobatics from which sideways jumps become aerials and sideways rolls cartwheels.
    inline constexpr float sAerialSkill = 75.f;
    /// Whether a jump takes off as an aerial (`BOTH_ARIAL_LEFT` / `_RIGHT`).
    bool jumpAerial(Direction direction, float acrobaticsSkill);
    /// The aerial take-off for a sideways jump (empty otherwise).
    std::string aerialSequence(Direction direction);

    /// A roll (sneak + jump + direction): `BOTH_ROLL_F`, `_B`, `_L`, `_R`, or a
    /// cartwheel to the side for an acrobat. Empty for Up.
    std::string rollSequence(Direction direction, float acrobaticsSkill);
    /// Units per second while the roll travels: faster than most characters run, so
    /// a roll gets clear of a swing (it was 220, slower than a run).
    inline constexpr float sRollSpeed = 300.f;
    /// Seconds the roll travels. From then on, moving or attacking ends the roll
    /// early instead of waiting for the rest of the get-up.
    inline constexpr float sRollMoveTime = 0.7f;
    inline constexpr float sRollFatigue = 8.f;

    /// A hop (Jedi Academy's `BOTH_HOP_F`, `_B`, `_L`, `_R`; Jediwind design): a
    /// quick evasive step that stays on its feet, shorter and cheaper than a roll.
    /// It travels `sHopSpeed` for `sHopMoveTime` (about 115 units); from
    /// `sHopCancelTime` on, moving or attacking ends it early. A hop is not
    /// tucked under a swing the way a roll is. Empty for Up.
    std::string hopSequence(Direction direction);
    inline constexpr float sHopSpeed = 330.f;
    inline constexpr float sHopMoveTime = 0.35f;
    inline constexpr float sHopCancelTime = 0.4f;
    inline constexpr float sHopFatigue = 4.f;

    /// The rolling get-up from a knockdown (`BOTH_GETUP_BROLL_*` after a fall
    /// that ends face up, `FROLL_*` face down) toward `direction`; empty for Up
    /// or an unknown knockdown.
    std::string getUpRollSequence(std::string_view knockdown, Direction direction);
    inline constexpr float sGetUpRollSpeed = 150.f;
    inline constexpr float sGetUpRollMoveTime = 0.8f;

    /// The staff's butterfly, its attack begun in the air to the side (empty otherwise).
    std::string butterflySequence(Direction direction);

    // ---- Wall moves (Jediwind design) ----

    /// Pressing jump in the air while moving forward next to a wall.
    enum class WallMove
    {
        None,
        RunLeft, ///< along a wall on the left
        RunRight,
        FlipBack, ///< off a wall ahead, flipping back
        FlipOffLeft, ///< jumping off the wall of a run on the left, away from it
        FlipOffRight,
    };
    /// How far a wall may be from the actor's centre for a wall move.
    inline constexpr float sWallReach = 60.f;
    inline constexpr float sWallMoveFatigue = 10.f;
    WallMove chooseWallMove(bool wallLeft, bool wallRight, bool wallAhead, float forwardInput);
    std::string wallMoveSequence(WallMove move);
    /// Velocity the move carries the actor at, `elapsed` seconds in, in the
    /// actor's frame (x right, y forward, z up), units per second.
    struct WallVelocity
    {
        float mRight = 0.f;
        float mForward = 0.f;
        float mUp = 0.f;
    };
    WallVelocity wallMoveVelocity(WallMove move, float elapsed);
    /// How long the move carries the actor before it falls freely.
    float wallMoveTime(WallMove move);
    /// The jump off a wall run (empty for anything else).
    WallMove wallRunFlipOff(WallMove run);

    /// The style's jump attack, an attack begun in the air (empty if none).
    std::string jumpAttackSequence(SaberStyle style);
    inline constexpr float sJumpAttackFatigue = 20.f;
}

#endif
