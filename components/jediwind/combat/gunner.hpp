#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_GUNNER_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_GUNNER_H

#include <components/jediwind/weapons/gun.hpp>

/// How an NPC with a gun fights: the behaviour of Jedi Academy's troopers at its middle
/// difficulty, written anew from how they are seen to act (no code of that game's is used).
/// They stand their ground and shoot rather than circle or charge; their first shots go wide
/// and get truer the longer they keep the enemy in sight; they aim at where the enemy is, not
/// where it will be, with slow bolts, so a moving target is missed; each gun has its own pace.
/// Distances are Morrowind's (Jedi Academy's × 2.15), times seconds.
namespace Jediwind::Combat
{
    /// The pace of a gun in an NPC's hands.
    struct GunnerCadence
    {
        float mInterval = 0.75f; ///< from one shot (or one burst's shot) to the next
        float mJitter = 0.15f; ///< each interval is longer or shorter by up to this
        int mBurstMin = 1; ///< shots in a burst
        int mBurstMax = 1;
        float mBurstPause = 0.f; ///< from a burst's last shot to the next burst
    };
    GunnerCadence gunnerCadence(Weapons::Gun gun);
    /// Shots in the next burst, by a roll in [0, 1).
    int gunnerBurst(const GunnerCadence& cadence, float roll);
    /// The time to the next shot: inside a burst the interval, after its last shot the pause
    /// (or the interval, for a gun without bursts), with the jitter by a roll in [0, 1).
    float gunnerNextShot(const GunnerCadence& cadence, int leftInBurst, float roll);

    /// After catching sight of its enemy a gunner takes 0.5 to 2.5 s before its first shot.
    float gunnerFirstShotDelay(float roll);

    /// Jedi Academy's aim stat, 1 (poor) to 5, from Marksman: 1 at 0, 3 at 50, 5 at 100.
    int gunnerAimStat(float marksman);
    /// The lowest the running aim falls.
    inline constexpr int sGunnerAimFloor = -30;
    /// The running aim as the enemy is first seen: well under the stat, by a roll in [0, 1):
    /// 6 to 24 under it, or 10 to 30 for the green (Marksman under 25).
    int gunnerStartAim(float marksman, float roll);
    /// The running aim one step on: 2 better with a clear shot, 1 better seeing the enemy with
    /// something in the way, 1 worse out of sight; never over the stat nor under the floor.
    int gunnerAimStep(int current, float marksman, bool sees, bool clearShot);
    /// Seconds from one such step to the next, 0.7 to 1.7.
    float gunnerAimInterval(float roll);
    /// How far a shot may leave the line of aim, degrees either way, up and across alike.
    float gunnerSpread(Weapons::Gun gun, int currentAim);
    /// How near its enemy may be before the gun's own blast would catch the gunner too (0: no blast).
    float gunnerBlastReach(Weapons::Gun gun);
    /// How long a gunner holds its fire over that, backing off, before it shoots all the same.
    inline constexpr float sGunnerBlastPatience = 3.f;
    /// Whether it holds its fire, the enemy at `distance` and within the blast's reach for `held` seconds.
    bool gunnerHoldsFire(Weapons::Gun gun, float distance, float held);
    /// A gunner's flinch: its gun is up again after this.
    inline constexpr float sGunnerFlinchTime = 0.6f;
    /// An NPC's bolts fly at half the speed of the player's.
    inline constexpr float sGunnerBoltSpeed = 0.5f;

    // ---- where it stands ---------------------------------------------------

    /// What a gunner does about where it stands.
    enum class GunnerStep
    {
        Stand, ///< stay and shoot
        Crouch, ///< stay, down on one knee
        BackAway, ///< the enemy is on top of it: back off, facing it
        Seek, ///< it has not seen the enemy for a while: go and find it
    };
    struct GunnerInput
    {
        float mDistance = 0.f; ///< to the enemy
        float mBlastReach = 0.f; ///< how far its gun's own blast reaches (gunnerBlastReach)
        bool mSees = false; ///< line of sight
        float mUnseen = 0.f; ///< seconds without it
        float mBlindWait = 5.f; ///< how long it waits unseeing before it moves (gunnerBlindWait)
        bool mCrowdedDue = false; ///< time to think again about an enemy this close
        bool mSettled = false; ///< it has just come to a stop where it will stand
        bool mCrouching = false;
        bool mHurt = false; ///< just hit
        float mRoll = 0.f; ///< a uniform 0..1 draw
    };
    /// An enemy nearer than this is on top of a gunner (128 of Jedi Academy's units).
    inline constexpr float sGunnerCrowded = 275.f;
    /// How long it waits out of sight of its enemy before going after it, 3 to 7 s.
    float gunnerBlindWait(float roll);
    /// How often it thinks again about an enemy on top of it, 1 to 6 s.
    float gunnerCrowdedWait(float roll);
    /// How long it backs away, 0.5 to 1 s.
    float gunnerBackAwayTime(float roll);
    /// One in four go down on one knee where they stop, for 5 to 10 s.
    inline constexpr float sGunnerCrouchChance = 0.25f;
    float gunnerCrouchTime(float roll);
    /// Hit while crouching, it stands and stays up this long.
    inline constexpr float sGunnerStandAfterHit = 2.f;

    /// The step, first match wins: hurt while crouching, it stands; unseen for its wait, it
    /// seeks; the enemy on top of it (or within its own blast) and the time due, it backs away; just settled, it crouches
    /// with sGunnerCrouchChance; else it stays as it is.
    GunnerStep chooseGunnerStep(const GunnerInput& input);
}

#endif
