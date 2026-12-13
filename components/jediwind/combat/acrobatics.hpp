#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_ACROBATICS_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_ACROBATICS_H

#include "saberstyle.hpp"

#include <string>
#include <string_view>
#include <vector>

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
        HiltBash, ///< `BOTH_A7_HILT`: the staff's hilt driven up and forward into the enemy in front
        Split, ///< `BOTH_A7_KICK_RL`: to both sides at once
        FrontBack, ///< `BOTH_A7_KICK_BF`: one way, then the other
        Spin, ///< `BOTH_A7_KICK_S`: the foot sweeps a full circle and hits everyone it comes to
    };

    /// The enemies close around a staff fighter, by the side they are on (NearbyEnemies::add).
    struct NearbyEnemies
    {
        int mAhead = 0;
        int mBehind = 0;
        int mLeft = 0;
        int mRight = 0;
        Direction mNearest = Direction::Up; ///< where the nearest is; Up: nobody is near
        float mNearestDistance = 0.f;

        /// One more, `distance` away in the direction (right, forward) as the fighter faces.
        void add(float right, float forward, float distance);
    };

    /// The staff fighter's kick, Jedi Academy's alternate attack for that weapon: the way the
    /// movement keys point (a side before ahead or back). Standing, where the enemies are: on both
    /// sides and hardly any ahead or behind, a split kick; in front and behind and hardly any to the
    /// sides, a kick each way; ahead or behind and to a side as well, the spin kick; else at the
    /// nearest one, and ahead when nobody is near. In the air only the plain kicks.
    struct KickChoice
    {
        Direction mDirection = Direction::Forward;
        KickKind mKind = KickKind::Plain;
    };
    KickChoice chooseStaffKick(float right, float forward, const NearbyEnemies& enemies, bool inAir);

    /// Moves whose foot hits whoever it meets, wherever it is then (Jedi Academy's times, seconds
    /// into the sequence): the spin kick, the kick in the staff's kata, the get-ups with a kick.
    struct FootSweep
    {
        float mFrom = 0.f;
        float mUntil = 0.f;
        bool isNone() const { return !(mUntil > mFrom); }
    };
    inline constexpr FootSweep sSpinKickSweep{ 0.55f, 1.05f };
    inline constexpr FootSweep sStaffKataSweep{ 1.4f, 1.5f };

    /// What a kick lands on, and when: the plain ones once, the two-way ones once each way
    /// (the spin kick sweeps instead: sSpinKickSweep).
    struct KickStrike
    {
        Direction mDirection;
        float mTime; ///< seconds into the sequence
    };
    std::vector<KickStrike> kickStrikes(KickKind kind, Direction direction);
    /// An AI kick's kind from the roll that chose the kick (under
    /// `sAiKickChance`): its lowest third is the staff's hilt bash (the player has
    /// no key for it, as in Jedi Academy).
    KickKind chooseAiKickKind(SaberStyle style, float roll, float chance = sAiKickChance);
    /// The sequence of a kick kind (empty for Plain: kickSequence has those).
    std::string kickKindSequence(KickKind kind);
    /// Seconds after the kick starts at which it lands: 0.3 plain; the
    /// hilt comes up at 0.55 s (read off the retail frames with `jediwind-inspect track`).
    float kickHitTime(KickKind kind);
    /// Fatigue the kicker spends: plain 8 (10 in the air), hilt bash 10, spin 12.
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
    /// Seconds a knocked-down NPC lies still between falling and getting up.
    inline constexpr float sKnockdownLieTime = 0.6f;
    /// The player decides when to get up, and lies there for at most this long.
    inline constexpr float sPlayerKnockdownLieTime = 4.f;
    /// How long before the fall ends the player may already get up, by the level of Force jump.
    float knockdownRiseLead(int jumpLevel);

    /// A way up from a knockdown.
    struct GetUp
    {
        std::string mSequence; ///< empty: stays down
        Direction mRoll = Direction::Up; ///< the way it travels
        bool mKicks = false; ///< the feet hit whoever they meet (getUpSweep)
        bool mSprings = false; ///< thrown up by the Force: free to act again before it ends
    };
    /// The player's, by the keys held, as Jedi Academy has it: to a side a roll that way; ahead or
    /// back a roll that way with a kick (Force jump 1); jump a spring to the feet (Force jump 1,
    /// `variant` picks which), without it the slow get-up. Nothing held: none.
    GetUp choosePlayerGetUp(
        std::string_view knockdown, float right, float forward, bool jump, int jumpLevel, unsigned variant);
    /// The spring to the feet: `BOTH_FORCE_GETUP_B1` to `B6` off the back, `F1`, `F2` off the front.
    std::string springUpSequence(std::string_view knockdown, unsigned variant);
    /// When the feet of a get-up with a kick hit (it lasts `duration` seconds).
    FootSweep getUpSweep(float duration);
    /// The share of a spring to the feet after which its owner may move or attack out of it.
    inline constexpr float sSpringUpFree = 0.65f;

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

    // ---- Wall moves ----

    /// The acrobatics off walls, and the long jump. Below Force jump 3 a wall is run along or
    /// flipped off by pressing jump in the air while moving forward next to it (Jediwind design);
    /// the rest are Jedi Academy's.
    enum class WallMove
    {
        None,
        RunLeft, ///< along a wall on the left
        RunRight,
        FlipBack, ///< off a wall ahead, flipping back
        FlipOffLeft, ///< jumping off the wall of a run on the left, away from it
        FlipOffRight,
        FlipAsideLeft, ///< jump with the keys held toward a wall on the left: kicked off it to the right
        FlipAsideRight,
        RunUp, ///< running up a wall ahead
        RunUpFlip, ///< off the wall of a run up it, flipping back
        RunUpOver, ///< over the top of that wall
        GrabAhead, ///< clinging to a wall ahead for a moment, then springing off it
        GrabBack,
        GrabLeft,
        GrabRight,
        LongJump, ///< Force speed, then forward and jump: far and flat
    };
    /// Clinging to a wall.
    bool isWallGrab(WallMove move);
    /// Moves that keep the actor facing the way they began.
    bool wallMoveFixesFacing(WallMove move);
    /// How far a wall may be from the actor's centre for a wall move.
    inline constexpr float sWallReach = 60.f;
    inline constexpr float sWallMoveFatigue = 10.f;
    WallMove chooseWallMove(bool wallLeft, bool wallRight, bool wallAhead, float forwardInput);
    /// Jump pressed on the ground beside a wall, moving that way (Jedi Academy): straight ahead at
    /// one, a run up it (Force jump 3) or a flip back off it (2); straight to a side, a flip off a
    /// wall there (2).
    WallMove chooseGroundWallMove(
        bool wallLeft, bool wallRight, bool wallAhead, float right, float forward, int jumpLevel);
    /// Jump pressed in the air with the keys held toward a wall (Force jump 3): the grab on that
    /// side. The direction alone; whether a wall is there is the caller's to see.
    WallMove wallGrabToward(float right, float forward);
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
    /// Whether the fall after the move keeps its speed (the moves that spring off, and the long jump).
    bool wallMoveKeepsSpeed(WallMove move, float elapsed);
    /// A wall steeper than this (the upward part of its normal) can be grabbed or run up.
    inline constexpr float sWallSlope = 0.2f;
    /// How square the long jump must meet a wall to grab it.
    inline constexpr float sLongJumpGrabFacing = 0.65f;
    /// Seconds a grab clings before it springs off, and how long it then goes uncontrolled.
    inline constexpr float sWallGrabHold = 0.5f;
    inline constexpr float sWallGrabNoControl = 0.5f;
    /// A grab needs this long in the air first, and no more than this height above the take-off.
    inline constexpr float sWallGrabAirTime = 0.25f;
    inline constexpr float sWallGrabHeight = 480.f;
    /// Jump pressed again flips off a run up a wall from this long on.
    inline constexpr float sRunUpFlipFrom = 0.25f;
    /// Jump held on with the keys toward a wall: a run up it or along it still begins this long after
    /// leaving the ground, as the wall comes into reach.
    inline constexpr float sLateWallRun = 0.6f;
    /// Force a wall grab and a long jump take.
    inline constexpr float sWallGrabForce = 10.f;
    inline constexpr float sLongJumpForce = 20.f;
    /// The long jump follows Force speed within this long.
    inline constexpr float sLongJumpWindow = 0.5f;
    /// The level of Force jump these moves need.
    inline constexpr int sWallFlipJumpLevel = 2;
    inline constexpr int sWallGrabJumpLevel = 3;
    /// What an attack turns the long jump into, and its landing.
    inline constexpr std::string_view sLongJumpAttackSequence = "BOTH_FORCELONGLEAP_ATTACK";
    inline constexpr std::string_view sLongJumpLandSequence = "BOTH_FORCELONGLEAP_LAND";
    /// The jump off a wall run (empty for anything else).
    WallMove wallRunFlipOff(WallMove run);

    /// The style's jump attack (empty if none).
    std::string jumpAttackSequence(SaberStyle style);

    /// The player's attack just after leaving the ground, by the movement keys, as Jedi Academy has
    /// it: forward the medium, strong and two-saber styles' jump attack, and the staff's forward
    /// butterfly; back the staff's backflip attack; to a side an aerial with the blade out, the
    /// staff's butterfly. Empty: an ordinary swing, which the fast style always has going forward.
    std::string airAttackSequence(SaberStyle style, float right, float forward);
    /// How soon after leaving the ground that attack must come, seconds.
    inline constexpr float sAirAttackTime = 0.3f;
    inline constexpr float sJumpAttackFatigue = 20.f;
}

#endif
