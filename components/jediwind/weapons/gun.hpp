#ifndef OPENMW_COMPONENTS_JEDIWIND_WEAPONS_GUN_H
#define OPENMW_COMPONENTS_JEDIWIND_WEAPONS_GUN_H

#include <osg/Vec3f>
#include <osg/Vec4f>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Jediwind::Weapons
{
    /// Jedi Academy's guns and the way they shoot, for OpenMW.
    ///
    /// What a gun looks and sounds like, and how fast it fires, is read from the
    /// user's Jedi Academy install (ext_data/weapons.dat: weapondata.hpp; the
    /// models: md3file.hpp, viewweapon.hpp). What that file does not hold (how a
    /// shot flies, how many bolts a pull sends, what charging does) is written
    /// down here from how the guns behave in the game. Nothing of the game's
    /// program is copied.
    ///
    /// Shooting is Jedi Academy's rather than Morrowind's: pulling the trigger
    /// fires at once and holding it fires again every "fire time"; the second
    /// trigger is the gun's other way of firing; a bolt hits what it touches,
    /// with no roll of the dice. Morrowind's part: the damage is the item's,
    /// each pull takes power cells, and Marksman steadies the aim.
    enum class Gun
    {
        BryarPistol,
        BlasterPistol,
        Blaster,
        Disruptor,
        Bowcaster,
        Repeater,
        Demp2,
        Flechette,
        RocketLauncher,
        Concussion,
        TuskenRifle,
    };
    inline constexpr std::size_t sGunCount = 11;

    enum class GunGrip
    {
        Pistol,
        Rifle,
    };

    /// One of a gun's two ways of firing.
    struct FireMode
    {
        float mFireTime = 0.4f; ///< seconds from one shot to the next (weapons.dat's, when it is there)
        int mCells = 1; ///< power cells a pull takes
        int mShots = 1; ///< bolts a pull sends
        float mSpread = 0.f; ///< degrees a bolt may leave the line of aim by
        float mFan = 0.f; ///< degrees between bolts laid side by side (0: scattered within mSpread)
        float mSpeed = 4200.f; ///< Morrowind units a second
        float mGravity = 0.f; ///< how much of an arrow's fall the shot has
        float mDamage = 1.f; ///< each bolt's damage, in the item's
        float mSplash = 0.f; ///< radius within which a hit hurts everyone, Morrowind units (0: none)
        float mChargeTime = 0.f; ///< seconds the trigger is held to charge fully (0: fires when pulled)
        float mChargeDamage = 1.f; ///< a full charge's damage, in an uncharged shot's
        int mChargeShots = 1; ///< bolts a full charge sends
        bool mAuto = true; ///< fires again while held
        std::uint32_t mColour = 0xff5926; ///< the bolt, 0xrrggbb
        float mBoltLength = 1.f; ///< the bolt's length and width, in a blaster bolt's
        float mBoltWidth = 1.f;
        float mKick = 1.f; ///< how hard the gun kicks in the hand, in a blaster's
        int mBounces = 0; ///< times a bolt glances off the scenery before it bursts on it (the bowcaster's)
        float mHoming = 0.f; ///< radians a second a shot turns toward what was aimed at (a rocket's lock), 0: none
        float mScope = 0.f; ///< field of view, degrees, while this trigger is held to charge (a scope), 0: none
        std::string_view mFireSound; ///< Jedi Academy paths without extension
        std::string_view mHitSound;
        std::string_view mMuzzleEffect; ///< "effects/..." paths with extension
        std::string_view mWallEffect;
        std::string_view mFleshEffect;
    };

    struct GunSpec
    {
        Gun mGun = Gun::BryarPistol;
        std::string_view mName; ///< in a model path and in Lua: "pistol", "rifle", "bowcaster", ...
        std::string_view mWeaponType; ///< its block in weapons.dat: "WP_BLASTER"
        GunGrip mGrip = GunGrip::Rifle;
        std::string_view mWorldModel; ///< the model in a hand seen from outside (Ghoul2)
        std::string_view mViewModel; ///< the model seen in first person, if weapons.dat names none
        std::string_view mSelectSound;
        FireMode mPrimary;
        FireMode mAlt;
    };

    std::span<const GunSpec> gunSpecs();
    const GunSpec& gunSpec(Gun gun);

    /// How a gun sits in the hand that holds it in third person (Jediwind's own placements, each set by
    /// eye in game): on top of the hand's own turn, which lays the barrel where Jedi Academy's hand
    /// points, the gun is moved by `mOffset` (the gun's axes: +X along the barrel, +Y to its left, +Z
    /// its top; Morrowind units) so the palm closes on its grip, and turned by the angles (degrees:
    /// yaw to the left about its top, pitch muzzle up, roll about the barrel, top to the right).
    struct GunHold
    {
        osg::Vec3f mOffset;
        float mYaw = 0.f;
        float mPitch = 0.f;
        float mRoll = 0.f;
    };
    GunHold gunHold(Gun gun);

    /// The same for a gun that looks like a game mesh (Saber::GunMeshHold), whose file has the hand at its origin.
    GunHold gunMeshHold(GunGrip grip);
    std::optional<Gun> gunFromName(std::string_view name);

    /// A bolt's colour.
    osg::Vec4f boltColour(const FireMode& mode);
    /// The colour as it is written in a bolt's model path: "ff5926".
    std::string boltColourName(const FireMode& mode);

    /// The sound of a trigger pulled on an empty gun.
    inline constexpr std::string_view sEmptySound = "sound/weapons/noammo";

    // ---- the trigger -------------------------------------------------------

    /// What the hand does to a gun over one frame, and what comes of it.
    struct TriggerInput
    {
        float mDuration = 0.f; ///< seconds
        bool mPrimary = false; ///< the trigger is held
        bool mAlt = false; ///< the second trigger is held
        bool mReady = true; ///< the gun is up and may fire
        int mCells = 0; ///< power cells loaded
    };

    struct TriggerShot
    {
        bool mAlt = false;
        float mCharge = 0.f; ///< 0..1 (0 for a mode that does not charge)
    };

    struct TriggerResult
    {
        std::optional<TriggerShot> mShot;
        bool mEmpty = false; ///< pulled with too few cells: the click
        bool mChargeStarted = false; ///< charging began this frame
    };

    /// A gun's trigger: when it fires. One for each gun in a hand.
    class Trigger
    {
    public:
        TriggerResult update(const GunSpec& gun, const TriggerInput& input);

        /// Lets go of everything (the gun was put away or changed).
        void reset();

        /// 0..1 while a charged mode is held, else 0.
        float charge(const GunSpec& gun) const;
        bool charging() const { return mCharging != 0; }
        /// Whether what is charging is the second trigger.
        bool chargingAlt() const { return mCharging == 2; }
        /// Seconds until the gun may fire again.
        float wait() const { return mWait; }

    private:
        float mWait = 0.f;
        float mHeld = 0.f; ///< seconds the charging trigger has been held
        int mCharging = 0; ///< 0 no, 1 primary, 2 alt
        bool mWasPrimary = false;
        bool mWasAlt = false;
        bool mClicked = false; ///< the empty click was played for this pull
    };

    // ---- the shot ----------------------------------------------------------

    /// How many bolts a pull sends, and each one's damage in the item's, at that charge.
    int shotCount(const FireMode& mode, float charge);
    float shotDamage(const FireMode& mode, float charge);
    /// Power cells the pull takes at that charge: a charged shot takes up to twice a plain one.
    int shotCells(const FireMode& mode, float charge);

    /// Degrees added to a mode's spread by an unsteady hand: 2.5 at Marksman 0, none from 100 on.
    float skillSpread(int marksman);

    /// The direction of bolt `index` of `count`. `forward`, `right` and `up` are the
    /// shooter's unit axes; `spread` (degrees) is the cone bolts scatter within and `fan`
    /// (degrees) the angle between bolts laid side by side; `roll1`, `roll2` are in 0..1.
    osg::Vec3f shotDirection(const osg::Vec3f& forward, const osg::Vec3f& right, const osg::Vec3f& up, int index,
        int count, float spread, float fan, float roll1, float roll2);

    /// One bolt on its way: what the projectile carries with it.
    struct Shot
    {
        std::string mBoltModel; ///< the model it flies as (Saber::blasterBoltModelPath)
        osg::Vec4f mColour{ 1.f, 0.35f, 0.15f, 1.f };
        float mSpeed = 4200.f; ///< Morrowind units a second
        float mGravity = 0.f; ///< how much of an arrow's fall it has
        float mDamage = 1.f; ///< in the item's damage
        float mSplash = 0.f; ///< radius, Morrowind units (0: none)
        bool mCertain = false; ///< hits what it touches, with no roll (the player's shots)
        int mBounces = 0; ///< times it still glances off the scenery
        float mHoming = 0.f; ///< radians a second it turns toward its mark, 0: none
        std::string mHitSound; ///< Jedi Academy path without extension
        std::string mWallEffect; ///< "effects/....efx"
        std::string mFleshEffect;
    };

    /// A bolt of that way of firing at that charge (0..1), all but its model.
    Shot makeShot(const FireMode& mode, float charge);

    /// How much of a splash's damage reaches `distance` from its centre: all of it at the
    /// centre, a quarter at the edge, none beyond.
    float splashFalloff(float distance, float radius);

    /// The way a bolt flies on after glancing off a surface: `velocity` mirrored in the
    /// surface's `normal` (need not be unit length), at the same speed.
    osg::Vec3f bounceVelocity(const osg::Vec3f& velocity, const osg::Vec3f& normal);

    /// A homing shot's new velocity: `velocity` turned toward `toMark` (from the shot to
    /// what it seeks) by at most `maxTurn` radians, at the same speed.
    osg::Vec3f homeToward(const osg::Vec3f& velocity, const osg::Vec3f& toMark, float maxTurn);

    /// The direction a bolt leaves the muzzle in so that it lands where the crosshair is:
    /// toward `mark` (the point the line of sight meets), or along `forward` when the mark
    /// is nearer the muzzle than `sConvergeNearest` or well off the line (a gun held against a wall).
    osg::Vec3f convergedAim(const osg::Vec3f& muzzle, const osg::Vec3f& forward, const osg::Vec3f& mark);
    inline constexpr float sConvergeNearest = 120.f;

    // ---- the crosshair -----------------------------------------------------

    /// What the crosshair of a drawn gun rests on, as Jedi Academy colours it: its plain
    /// self over the scenery and the dead, red over someone hostile, green over anyone else.
    enum class CrosshairMark
    {
        Nothing,
        Hostile,
        Friendly,
    };

    /// `actor`: a person or creature is under the crosshair; `dead`: it is dead;
    /// `fighting`: it is in a fight with the player; `aggressive`: it would attack on sight.
    CrosshairMark crosshairMark(bool actor, bool dead, bool fighting, bool aggressive);

    /// The crosshair's colour over that mark: opaque white, red or green.
    osg::Vec4f crosshairColour(CrosshairMark mark);

    /// How far the line of sight is followed for the crosshair, Morrowind units.
    inline constexpr float sCrosshairReach = 12000.f;

    // ---- the gun in view ---------------------------------------------------

    /// Where the gun sits in first person, over and above its place in Jedi Academy's
    /// view: Jedi Academy units along the eye's forward, left and up, and degrees of
    /// pitch up. Made of the walk's bob, the kick of the last shot and the gun coming up.
    struct ViewOffset
    {
        osg::Vec3f mOffset;
        float mPitch = 0.f;
    };

    /// `bobTime`: seconds spent moving; `speed`: 0 standing .. 1 running; `sinceShot`:
    /// seconds since the last shot (large when none); `kick`: that shot's FireMode::mKick;
    /// `raised`: 0 put away .. 1 up.
    ViewOffset viewOffset(float bobTime, float speed, float sinceShot, float kick, float raised);

    /// Seconds a gun takes to come up into view.
    inline constexpr float sRaiseTime = 0.25f;
}

#endif
