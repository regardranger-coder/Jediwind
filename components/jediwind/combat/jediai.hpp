#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_JEDIAI_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_JEDIAI_H

#include "duel.hpp"
#include "saberstyle.hpp"

/// How an NPC with a lightsaber fights: the behaviour of Jedi Academy's Reborn and Jedi at its
/// middle difficulty, written anew from how they are seen to act (no code of that game's is
/// used). Two numbers drive it. Rank, 0 to 7, says what a fighter can do at all: the grunt, the
/// acrobat, the Force user, the fencer, then those who do everything. Aggression, 3 to 10, says
/// what it wants right now: low, it hangs back and gives ground; high, it comes in and stays in.
/// Aggression climbs while the fight goes on and falls with what happens to it.
/// Distances are Morrowind's (Jedi Academy's × 2.15), times seconds.
namespace Jediwind::Combat
{
    /// Rank from the skill with the weapon in hand: one for each 12.5 points, 0 to 7.
    int jediRank(float weaponSkill);

    /// Rolls, hops, leaps, flips and vaults: the acrobat (1) and from 4 up.
    bool jediAcrobat(int rank);
    /// Getting out of the way of a blade rather than meeting it: the acrobat and from 3 up.
    bool jediDodges(int rank);
    /// Force push to throw off an attacker: the Force user (2) and from 5 up.
    bool jediPushesAttackers(int rank);
    /// Pull, grip, lightning and drain at a distance: the Force user and from 4 up.
    bool jediUsesRangedForce(int rank);
    /// Throwing the saber: from 3 up.
    bool jediThrowsSaber(int rank);
    /// The style a fighter with one blade uses: fast for the grunt and the fencer (0, 3), medium
    /// for the acrobat and the Force user (1, 2), from 4 up `own`. Other styles stay as they are.
    SaberStyle jediStyle(int rank, SaberStyle own);

    inline constexpr int sJediAggressionMin = 3;
    inline constexpr int sJediAggressionMax = 10;
    /// Aggression as the fight begins: the mean of 3, of what the enemy carries (a saber 7; a gun
    /// within 550 units 8, further off 2; anything else 6) and of its own health (10 when whole).
    int jediStartAggression(bool enemySaber, bool enemyGun, float distance, float healthFraction);
    /// Every 2 to 5 s it grows: against a saber by 1 (by 2 while that saber is off), against
    /// anything else by 1 if the enemy is not attacking and by 1 more within 550 units.
    int jediAggressionTick(int aggression, bool enemySaber, bool enemySaberLit, bool enemyAttacking, float distance);
    float jediAggressionInterval(float roll);
    enum class JediEvent
    {
        SwingEnded, ///< its own swing landed or was parried: half the time 1 less
        HurtBySaber, ///< half the time 1 less
        HurtOtherwise, ///< 1 more
    };
    int jediAggressionEvent(int aggression, JediEvent event, float roll);

    /// What a saber fighter sees when it chooses its next move.
    struct JediInput
    {
        float mPast = 0.f; ///< how far the enemy is beyond its blade's reach (0 or less: it can hit)
        int mAggression = sJediAggressionMin;
        int mRank = 0;
        bool mTargetSwinging = false;
        bool mTargetAirborne = false;
        bool mSaberIncoming = false; ///< a thrown saber is flying at it
        bool mSwinging = false; ///< its own swing is under way
        bool mFacing = true; ///< it faces its enemy
        bool mStrafeDue = false; ///< its wait before the next strafe is over
        bool mCanVault = false; ///< it knows the Force jump and has the Force for one
        float mAcrobatics = 0.f; ///< 0..100
        float mRoll = 0.f; ///< uniform 0..1 draws, independent
        float mRoll2 = 0.f;
        float mRoll3 = 1.f;
        float mRoll4 = 1.f;
    };
    struct JediMove : DuelMove
    {
        bool mPush = false; ///< it answers with a Force push
        float mStrafeWait = -1.f; ///< seconds until it may strafe again (under 0: unchanged)
    };

    /// A swing within this of reaching it gets an answer (80 of Jedi Academy's units).
    inline constexpr float sJediThreatRange = 172.f;
    inline constexpr float sJediThreatClose = 120.f;
    /// How often it reacts to a swing coming at it.
    inline constexpr float sJediReactChance = 0.9f;
    /// The bands of distance past its reach: on top of it, close, near.
    inline constexpr float sJediTooClose = -34.f;
    inline constexpr float sJediClose = 108.f;
    inline constexpr float sJediNear = 550.f;
    /// One time in five that it may, it strafes at a walk for 1 to 3 s, then not for up to 4 s
    /// more; the other four it waits 1 to 3 s before it may again.
    inline constexpr float sJediStrafeChance = 0.2f;
    inline constexpr float sJediStrafeSpeed = 0.5f;
    inline constexpr float sJediStandOffTime = 0.3f;

    /// The next move, first match wins:
    /// - a thrown saber coming: one who dodges rolls aside, others strafe;
    /// - the enemy's swing coming, within sJediThreatRange of reaching it (nine times in ten):
    ///   in mid-swing itself it carries on with aggression in 11, else strafes; otherwise a draw
    ///   up to 16, from 5 if it is turned away, from its aggression less 12 if the swing is
    ///   within sJediThreatClose, else from 2: 3 or less, a Force push (those who do) or ground
    ///   given; 4 to 12, it stands and blocks; 13 or more, it strafes for 0.3 to 1 s, one time in
    ///   six with a hop for an acrobat, and when its aggression is under 4 a third of the time
    ///   it pushes or hops back instead;
    /// - an acrobat past its reach leaps in when its aggression is over 5 (`leapChance`), and
    ///   within reach vaults over (`vaultChance`);
    /// - on top of the enemy: ground given;
    /// - within reach: aggression under 4 steps back, else it stands and strikes;
    /// - close: under 4 steps back, over 5 presses in, 4 and 5 stay;
    /// - near: over 5 comes on (unless the enemy is in the air), else it stands off;
    /// - further: it comes on.
    /// Where it would stay or stand off it may strafe (mStrafeDue, above).
    JediMove chooseJediMove(const JediInput& input);
}

#endif
