#include "gun.hpp"

#include <components/misc/strings/algorithm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace Jediwind::Weapons
{
    namespace
    {
        // Jedi Academy units a second to Morrowind's (x 2.15, as lengths are).
        constexpr float sBeam = 30000.f; ///< a shot that is there at once: a disruptor's, a concussion rifle's beam

        constexpr GunSpec makeBryar(Gun gun, std::string_view name, std::string_view type, std::string_view world,
            std::string_view view, std::uint32_t colour)
        {
            GunSpec spec;
            spec.mGun = gun;
            spec.mName = name;
            spec.mWeaponType = type;
            spec.mGrip = GunGrip::Pistol;
            spec.mWorldModel = world;
            spec.mViewModel = view;
            spec.mSelectSound = "sound/weapons/bryar/select";
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.4f;
            p.mSpeed = 3870.f;
            p.mColour = colour;
            p.mBoltLength = 0.8f;
            p.mFireSound = "sound/weapons/bryar/fire";
            p.mHitSound = "sound/weapons/bryar/hit_wall";
            p.mMuzzleEffect = "effects/bryar/muzzle_flash.efx";
            p.mWallEffect = "effects/bryar/wall_impact.efx";
            p.mFleshEffect = "effects/bryar/flesh_impact.efx";
            // The second trigger is held to charge the shot: up to five times as strong.
            FireMode& a = spec.mAlt;
            a = p;
            a.mChargeTime = 1.f;
            a.mChargeDamage = 5.f;
            a.mAuto = false;
            a.mBoltWidth = 1.6f;
            a.mKick = 1.6f;
            a.mFireSound = "sound/weapons/bryar/alt_fire";
            a.mMuzzleEffect = "effects/bryar/altmuzzle_flash.efx";
            a.mWallEffect = "effects/bryar/wall_impact3.efx";
            return spec;
        }

        constexpr GunSpec makeBlaster()
        {
            GunSpec spec;
            spec.mGun = Gun::Blaster;
            spec.mName = "rifle";
            spec.mWeaponType = "WP_BLASTER";
            spec.mWorldModel = "models/weapons2/blaster_r/blaster_w.glm";
            spec.mViewModel = "models/weapons2/blaster_r/blaster.md3";
            spec.mSelectSound = "sound/weapons/blaster/select";
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.35f;
            p.mSpeed = 4945.f;
            p.mSpread = 0.3f;
            p.mColour = 0xff5926;
            p.mFireSound = "sound/weapons/blaster/fire";
            p.mHitSound = "sound/weapons/blaster/hit_wall";
            p.mMuzzleEffect = "effects/blaster/muzzle_flash.efx";
            p.mWallEffect = "effects/blaster/wall_impact.efx";
            p.mFleshEffect = "effects/blaster/flesh_impact.efx";
            // The second trigger sprays: more than twice as fast, and wide.
            FireMode& a = spec.mAlt;
            a = p;
            a.mFireTime = 0.15f;
            a.mSpread = 1.8f;
            a.mKick = 0.7f;
            a.mFireSound = "sound/weapons/blaster/alt_fire";
            a.mMuzzleEffect = "effects/blaster/altmuzzle_flash.efx";
            return spec;
        }

        constexpr GunSpec makeDisruptor()
        {
            GunSpec spec;
            spec.mGun = Gun::Disruptor;
            spec.mName = "disruptor";
            spec.mWeaponType = "WP_DISRUPTOR";
            spec.mWorldModel = "models/weapons2/disruptor/disruptor_w.glm";
            spec.mViewModel = "models/weapons2/disruptor/disruptor.md3";
            spec.mSelectSound = "sound/weapons/disruptor/select";
            // A beam: it is there at once, and nothing sees it coming.
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.6f;
            p.mCells = 2;
            p.mSpeed = sBeam;
            p.mColour = 0xff8040;
            p.mBoltLength = 6.f;
            p.mBoltWidth = 0.6f;
            p.mKick = 1.3f;
            p.mFireSound = "sound/weapons/disruptor/fire";
            p.mHitSound = "sound/weapons/disruptor/hit_wall";
            p.mMuzzleEffect = "effects/disruptor/muzzle_flash.efx";
            p.mWallEffect = "effects/disruptor/wall_impact.efx";
            p.mFleshEffect = "effects/disruptor/flesh_impact.efx";
            // The sniper's shot: held to charge, up to four times as strong.
            FireMode& a = spec.mAlt;
            a = p;
            a.mFireTime = 1.3f;
            a.mChargeTime = 1.5f;
            a.mChargeDamage = 4.f;
            a.mAuto = false;
            a.mScope = 22.f; // through the scope while it is held
            a.mBoltWidth = 1.f;
            a.mKick = 2.2f;
            a.mFireSound = "sound/weapons/disruptor/alt_fire";
            a.mMuzzleEffect = "effects/disruptor/altmuzzle_flash.efx";
            a.mWallEffect = "effects/disruptor/alt_miss.efx";
            a.mFleshEffect = "effects/disruptor/alt_hit.efx";
            return spec;
        }

        constexpr GunSpec makeBowcaster()
        {
            GunSpec spec;
            spec.mGun = Gun::Bowcaster;
            spec.mName = "bowcaster";
            spec.mWeaponType = "WP_BOWCASTER";
            spec.mWorldModel = "models/weapons2/bowcaster/bowcaster_w.glm";
            spec.mViewModel = "models/weapons2/bowcaster/bowcaster.md3";
            spec.mSelectSound = "sound/weapons/bowcaster/select";
            // Held, it gathers up to five bolts and lets them go side by side.
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.75f;
            p.mCells = 2;
            p.mSpeed = 2800.f;
            p.mFan = 3.5f;
            p.mChargeTime = 1.f;
            p.mChargeShots = 5;
            p.mAuto = false;
            p.mColour = 0x40ff50;
            p.mBoltWidth = 1.5f;
            p.mKick = 1.5f;
            p.mFireSound = "sound/weapons/bowcaster/fire";
            p.mHitSound = "sound/weapons/bowcaster/hit_wall";
            p.mMuzzleEffect = "effects/bowcaster/muzzle_flash.efx";
            p.mWallEffect = "effects/bowcaster/explosion.efx";
            p.mFleshEffect = "effects/bowcaster/explosion.efx";
            // The second trigger: one bolt at a time, quickly.
            FireMode& a = spec.mAlt;
            a = p;
            a.mFireTime = 0.4f;
            a.mChargeTime = 0.f;
            a.mChargeShots = 1;
            a.mAuto = true;
            a.mKick = 1.f;
            a.mBounces = 3; // it glances off walls and floors
            a.mFireSound = "sound/weapons/bowcaster/alt_fire";
            a.mMuzzleEffect = "effects/bowcaster/altmuzzle_flash.efx";
            return spec;
        }

        constexpr GunSpec makeRepeater()
        {
            GunSpec spec;
            spec.mGun = Gun::Repeater;
            spec.mName = "repeater";
            spec.mWeaponType = "WP_REPEATER";
            spec.mWorldModel = "models/weapons2/heavy_repeater/heavy_repeater_w.glm";
            spec.mViewModel = "models/weapons2/heavy_repeater/heavy_repeater.md3";
            spec.mSelectSound = "sound/weapons/repeater/select";
            // A stream of small bolts.
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.1f;
            p.mSpeed = 3440.f;
            p.mSpread = 1.4f;
            p.mColour = 0xffe060;
            p.mBoltLength = 0.6f;
            p.mBoltWidth = 0.7f;
            p.mKick = 0.5f;
            p.mFireSound = "sound/weapons/repeater/fire";
            p.mHitSound = "sound/weapons/repeater/hit_wall";
            p.mMuzzleEffect = "effects/repeater/muzzle_flash.efx";
            p.mWallEffect = "effects/repeater/wall_impact.efx";
            p.mFleshEffect = "effects/repeater/flesh_impact.efx";
            // The second trigger lobs a charge that bursts where it lands.
            FireMode& a = spec.mAlt;
            a = p;
            a.mFireTime = 0.8f;
            a.mCells = 5;
            a.mSpeed = 2365.f;
            a.mSpread = 0.f;
            a.mGravity = 0.5f;
            a.mDamage = 6.f;
            a.mSplash = 275.f;
            a.mColour = 0x60a0ff;
            a.mBoltLength = 0.4f;
            a.mBoltWidth = 3.f;
            a.mKick = 2.f;
            a.mFireSound = "sound/weapons/repeater/alt_fire";
            a.mHitSound = "sound/weapons/repeater/alt_explode";
            a.mMuzzleEffect = "effects/repeater/altmuzzle_flash.efx";
            a.mWallEffect = "effects/repeater/concussion.efx";
            a.mFleshEffect = "effects/repeater/concussion.efx";
            return spec;
        }

        constexpr GunSpec makeDemp2()
        {
            GunSpec spec;
            spec.mGun = Gun::Demp2;
            spec.mName = "demp2";
            spec.mWeaponType = "WP_DEMP2";
            spec.mWorldModel = "models/weapons2/demp2/demp2_w.glm";
            spec.mViewModel = "models/weapons2/demp2/demp2.md3";
            spec.mSelectSound = "sound/weapons/demp2/select";
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.45f;
            p.mCells = 2;
            p.mSpeed = 3870.f;
            p.mColour = 0x80b8ff;
            p.mBoltWidth = 1.8f;
            p.mBoltLength = 0.6f;
            p.mFireSound = "sound/weapons/demp2/fire";
            p.mHitSound = "sound/weapons/demp2/hitwall";
            p.mMuzzleEffect = "effects/demp2/muzzle_flash.efx";
            p.mWallEffect = "effects/demp2/wall_impact.efx";
            p.mFleshEffect = "effects/demp2/flesh_impact.efx";
            // Held to charge: a burst that takes in everything around where it lands.
            FireMode& a = spec.mAlt;
            a = p;
            a.mFireTime = 1.2f;
            a.mCells = 3;
            a.mChargeTime = 1.2f;
            a.mChargeDamage = 3.f;
            a.mAuto = false;
            a.mSplash = 330.f;
            a.mBoltWidth = 3.f;
            a.mKick = 2.f;
            a.mFireSound = "sound/weapons/demp2/altfire";
            a.mMuzzleEffect = "effects/demp2/altmuzzle_flash.efx";
            a.mWallEffect = "effects/demp2/altdetonate.efx";
            a.mFleshEffect = "effects/demp2/altdetonate.efx";
            return spec;
        }

        constexpr GunSpec makeFlechette()
        {
            GunSpec spec;
            spec.mGun = Gun::Flechette;
            spec.mName = "flechette";
            spec.mWeaponType = "WP_FLECHETTE";
            spec.mWorldModel = "models/weapons2/golan_arms/golan_arms_w.glm";
            spec.mViewModel = "models/weapons2/golan_arms/golan_arms.md3";
            spec.mSelectSound = "sound/weapons/flechette/select";
            // Five shards at once, scattered.
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.55f;
            p.mCells = 2;
            p.mShots = 5;
            p.mSpread = 4.f;
            p.mSpeed = 7525.f;
            p.mColour = 0xffd890;
            p.mBoltLength = 0.5f;
            p.mBoltWidth = 0.6f;
            p.mKick = 1.8f;
            p.mFireSound = "sound/weapons/flechette/fire";
            p.mHitSound = "sound/weapons/flechette/ricochet1";
            p.mMuzzleEffect = "effects/flechette/muzzle_flash.efx";
            p.mWallEffect = "effects/flechette/wall_impact.efx";
            p.mFleshEffect = "effects/flechette/flesh_impact.efx";
            // Two charges lobbed side by side, which burst where they land.
            FireMode& a = spec.mAlt;
            a = p;
            a.mFireTime = 0.8f;
            a.mCells = 4;
            a.mShots = 2;
            a.mSpread = 0.f;
            a.mFan = 6.f;
            a.mSpeed = 1700.f;
            a.mGravity = 0.6f;
            a.mDamage = 3.f;
            a.mSplash = 215.f;
            a.mBoltLength = 0.4f;
            a.mBoltWidth = 2.5f;
            a.mFireSound = "sound/weapons/flechette/alt_fire";
            a.mHitSound = "sound/weapons/flechette/shot_death";
            a.mMuzzleEffect = "effects/flechette/altmuzzle_flash.efx";
            a.mWallEffect = "effects/flechette/alt_blow.efx";
            a.mFleshEffect = "effects/flechette/alt_blow.efx";
            return spec;
        }

        constexpr GunSpec makeRocket()
        {
            GunSpec spec;
            spec.mGun = Gun::RocketLauncher;
            spec.mName = "rocket";
            spec.mWeaponType = "WP_ROCKET_LAUNCHER";
            spec.mWorldModel = "models/weapons2/merr_sonn/merr_sonn_w.glm";
            spec.mViewModel = "models/weapons2/merr_sonn/merr_sonn.md3";
            spec.mSelectSound = "sound/weapons/rocket/select";
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.6f;
            p.mCells = 5;
            p.mSpeed = 1935.f;
            p.mSplash = 345.f;
            p.mAuto = false;
            p.mColour = 0xffc060;
            p.mBoltLength = 0.7f;
            p.mBoltWidth = 3.f;
            p.mKick = 3.f;
            p.mFireSound = "sound/weapons/rocket/fire";
            p.mHitSound = "sound/weapons/rocket/hit_wall";
            p.mMuzzleEffect = "effects/rocket/muzzle_flash2.efx";
            p.mWallEffect = "effects/rocket/explosion.efx";
            p.mFleshEffect = "effects/rocket/explosion.efx";
            // The second trigger: a slower rocket with a wider burst, which seeks whoever the
            // crosshair was on when it left (Jedi Academy's seeks what the launcher locked on to).
            FireMode& a = spec.mAlt;
            a = p;
            a.mFireTime = 1.f;
            a.mSpeed = 1100.f;
            a.mSplash = 430.f;
            a.mHoming = 2.4f;
            a.mFireSound = "sound/weapons/rocket/alt_fire";
            a.mMuzzleEffect = "effects/rocket/altmuzzle_flash.efx";
            return spec;
        }

        constexpr GunSpec makeConcussion()
        {
            GunSpec spec;
            spec.mGun = Gun::Concussion;
            spec.mName = "concussion";
            spec.mWeaponType = "WP_CONCUSSION";
            spec.mWorldModel = "models/weapons2/concussion/c_rifle_w.glm";
            spec.mViewModel = "models/weapons2/concussion/c_rifle.md3";
            spec.mSelectSound = "sound/weapons/concussion/select";
            FireMode& p = spec.mPrimary;
            p.mFireTime = 0.8f;
            p.mCells = 6;
            p.mSpeed = 6450.f;
            p.mSplash = 400.f;
            p.mAuto = false;
            p.mColour = 0xc060ff;
            p.mBoltLength = 1.2f;
            p.mBoltWidth = 3.f;
            p.mKick = 3.5f;
            p.mFireSound = "sound/weapons/concussion/fire";
            p.mHitSound = "sound/weapons/concussion/explosion";
            p.mMuzzleEffect = "effects/concussion/muzzle_flash.efx";
            p.mWallEffect = "effects/concussion/explosion.efx";
            p.mFleshEffect = "effects/concussion/explosion.efx";
            // The second trigger: a beam, there at once, that hurts only what it strikes.
            FireMode& a = spec.mAlt;
            a = p;
            a.mFireTime = 1.2f;
            a.mCells = 8;
            a.mSpeed = sBeam;
            a.mSplash = 0.f;
            a.mDamage = 0.7f;
            a.mBoltLength = 6.f;
            a.mBoltWidth = 1.4f;
            a.mFireSound = "sound/weapons/concussion/alt_fire";
            a.mHitSound = "sound/weapons/concussion/alt_hit";
            a.mMuzzleEffect = "effects/concussion/altmuzzle_flash.efx";
            a.mWallEffect = "effects/concussion/alt_miss.efx";
            a.mFleshEffect = "effects/concussion/alt_hit.efx";
            return spec;
        }

        constexpr GunSpec makeTusken()
        {
            GunSpec spec;
            spec.mGun = Gun::TuskenRifle;
            spec.mName = "tusken";
            spec.mWeaponType = "WP_TUSKEN_RIFLE";
            spec.mWorldModel = "models/weapons2/tusken_rifle/tusken_rifle_w.glm";
            spec.mViewModel = "models/weapons2/tusken_rifle/tusken_rifle.md3";
            spec.mSelectSound = "sound/weapons/disruptor/select";
            // A slug rifle: one hard shot, slowly.
            FireMode& p = spec.mPrimary;
            p.mFireTime = 1.f;
            p.mCells = 1;
            p.mSpeed = 6000.f;
            p.mAuto = false;
            p.mColour = 0xffc850;
            p.mBoltLength = 0.5f;
            p.mBoltWidth = 0.6f;
            p.mKick = 2.5f;
            p.mFireSound = "sound/weapons/tusken_rifle/fire_gun";
            p.mHitSound = "sound/weapons/tusken_rifle/hit_surface";
            p.mMuzzleEffect = "effects/tusken/muzzle_flash.efx";
            p.mWallEffect = "effects/tusken/hitwall.efx";
            p.mFleshEffect = "effects/tusken/hit.efx";
            spec.mAlt = p;
            return spec;
        }

        constexpr std::array<GunSpec, sGunCount> sSpecs{
            makeBryar(Gun::BryarPistol, "pistol", "WP_BRYAR_PISTOL", "models/weapons2/briar_pistol/briar_pistol_w.glm",
                "models/weapons2/briar_pistol/briar_pistol.md3", 0xffb040),
            makeBryar(Gun::BlasterPistol, "dl44", "WP_BLASTER_PISTOL",
                "models/weapons2/blaster_pistol/blaster_pistol_w.glm",
                "models/weapons2/blaster_pistol/blaster_pistol.md3", 0xff5926),
            makeBlaster(),
            makeDisruptor(),
            makeBowcaster(),
            makeRepeater(),
            makeDemp2(),
            makeFlechette(),
            makeRocket(),
            makeConcussion(),
            makeTusken(),
        };

        const FireMode& modeOf(const GunSpec& gun, int which)
        {
            return which == 2 ? gun.mAlt : gun.mPrimary;
        }
    }

    std::span<const GunSpec> gunSpecs()
    {
        return sSpecs;
    }

    const GunSpec& gunSpec(Gun gun)
    {
        const std::size_t index = static_cast<std::size_t>(gun);
        if (index >= sSpecs.size())
            throw std::out_of_range("Jediwind: no such gun");
        return sSpecs[index];
    }

    std::optional<Gun> gunFromName(std::string_view name)
    {
        for (const GunSpec& spec : sSpecs)
            if (Misc::StringUtils::ciEqual(spec.mName, name))
                return spec.mGun;
        return std::nullopt;
    }

    osg::Vec4f boltColour(const FireMode& mode)
    {
        return osg::Vec4f(((mode.mColour >> 16) & 0xff) / 255.f, ((mode.mColour >> 8) & 0xff) / 255.f,
            (mode.mColour & 0xff) / 255.f, 1.f);
    }

    std::string boltColourName(const FireMode& mode)
    {
        char text[8];
        std::snprintf(text, sizeof(text), "%06x", static_cast<unsigned>(mode.mColour & 0xffffff));
        return text;
    }

    void Trigger::reset()
    {
        mHeld = 0.f;
        mCharging = 0;
        mWasPrimary = false;
        mWasAlt = false;
        mClicked = false;
    }

    float Trigger::charge(const GunSpec& gun) const
    {
        if (mCharging == 0)
            return 0.f;
        const FireMode& mode = modeOf(gun, mCharging);
        return mode.mChargeTime > 0.f ? std::clamp(mHeld / mode.mChargeTime, 0.f, 1.f) : 0.f;
    }

    TriggerResult Trigger::update(const GunSpec& gun, const TriggerInput& input)
    {
        TriggerResult result;
        mWait = std::max(0.f, mWait - input.mDuration);
        if (!input.mReady)
        {
            // Put away in the middle of a charge: the charge is lost. The triggers count as
            // still held, so a gun does not go off on its own as it comes up.
            mCharging = 0;
            mHeld = 0.f;
            mWasPrimary = input.mPrimary;
            mWasAlt = input.mAlt;
            return result;
        }
        const bool newPrimary = input.mPrimary && !mWasPrimary;
        const bool newAlt = input.mAlt && !mWasAlt;
        mWasPrimary = input.mPrimary;
        mWasAlt = input.mAlt;
        if (!input.mPrimary && !input.mAlt)
            mClicked = false;

        if (mCharging != 0)
        {
            const bool held = mCharging == 2 ? input.mAlt : input.mPrimary;
            const FireMode& mode = modeOf(gun, mCharging);
            if (held)
            {
                mHeld += input.mDuration;
                return result;
            }
            result.mShot = TriggerShot{ mCharging == 2, charge(gun) };
            mCharging = 0;
            mHeld = 0.f;
            mWait = mode.mFireTime;
            return result;
        }

        if (mWait > 0.f)
            return result;
        // The second trigger wins when both are held, as in Jedi Academy.
        const int which = input.mAlt ? 2 : input.mPrimary ? 1 : 0;
        if (which == 0)
            return result;
        const FireMode& mode = modeOf(gun, which);
        const bool pressed = which == 2 ? newAlt : newPrimary;
        if (!mode.mAuto && !pressed)
            return result;
        if (input.mCells < mode.mCells)
        {
            if (!mClicked)
            {
                mClicked = true;
                result.mEmpty = true;
                mWait = 0.3f;
            }
            return result;
        }
        if (mode.mChargeTime > 0.f)
        {
            mCharging = which;
            mHeld = 0.f;
            result.mChargeStarted = true;
            return result;
        }
        result.mShot = TriggerShot{ which == 2, 0.f };
        mWait = mode.mFireTime;
        return result;
    }

    int shotCount(const FireMode& mode, float charge)
    {
        const int most = std::max(mode.mShots, mode.mChargeShots);
        const float t = std::clamp(charge, 0.f, 1.f);
        return mode.mShots + static_cast<int>(std::floor(t * static_cast<float>(most - mode.mShots) + 1e-3f));
    }

    float shotDamage(const FireMode& mode, float charge)
    {
        return mode.mDamage * (1.f + std::clamp(charge, 0.f, 1.f) * (mode.mChargeDamage - 1.f));
    }

    int shotCells(const FireMode& mode, float charge)
    {
        if (mode.mChargeTime <= 0.f)
            return mode.mCells;
        return mode.mCells + static_cast<int>(std::floor(std::clamp(charge, 0.f, 1.f) * mode.mCells + 1e-3f));
    }

    float skillSpread(int marksman)
    {
        return 2.5f * std::clamp(1.f - static_cast<float>(marksman) / 100.f, 0.f, 1.f);
    }

    osg::Vec3f shotDirection(const osg::Vec3f& forward, const osg::Vec3f& right, const osg::Vec3f& up, int index,
        int count, float spread, float fan, float roll1, float roll2)
    {
        constexpr float toRadians = 3.14159265f / 180.f;
        float side = 0.f;
        float lift = 0.f;
        if (fan > 0.f && count > 1)
            side += std::tan((static_cast<float>(index) - 0.5f * static_cast<float>(count - 1)) * fan * toRadians);
        if (spread > 0.f)
        {
            // Evenly over the disc of the cone.
            const float radius = std::tan(spread * toRadians) * std::sqrt(std::clamp(roll1, 0.f, 1.f));
            const float turn = 2.f * 3.14159265f * roll2;
            side += radius * std::cos(turn);
            lift += radius * std::sin(turn);
        }
        osg::Vec3f direction = forward + right * side + up * lift;
        direction.normalize();
        return direction;
    }

    osg::Vec3f bounceVelocity(const osg::Vec3f& velocity, const osg::Vec3f& normal)
    {
        osg::Vec3f n = normal;
        if (n.normalize() < 1e-6f)
            return -velocity;
        return velocity - n * (2.f * (velocity * n));
    }

    osg::Vec3f homeToward(const osg::Vec3f& velocity, const osg::Vec3f& toMark, float maxTurn)
    {
        osg::Vec3f from = velocity;
        const float speed = from.normalize();
        osg::Vec3f to = toMark;
        if (speed < 1e-6f || to.normalize() < 1e-6f || maxTurn <= 0.f)
            return velocity;
        const float angle = std::acos(std::clamp(from * to, -1.f, 1.f));
        if (angle <= maxTurn)
            return to * speed;
        // Turn about the axis that carries one onto the other; straight behind, any side will do.
        osg::Vec3f axis = from ^ to;
        if (axis.normalize() < 1e-5f)
        {
            axis = from ^ (std::abs(from.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0));
            axis.normalize();
        }
        const osg::Vec3f side = axis ^ from;
        osg::Vec3f turned = from * std::cos(maxTurn) + side * std::sin(maxTurn);
        turned.normalize();
        return turned * speed;
    }

    osg::Vec3f convergedAim(const osg::Vec3f& muzzle, const osg::Vec3f& forward, const osg::Vec3f& mark)
    {
        osg::Vec3f direction = mark - muzzle;
        const float distance = direction.normalize();
        if (distance < sConvergeNearest || direction * forward < 0.9f)
            return forward;
        return direction;
    }

    CrosshairMark crosshairMark(bool actor, bool dead, bool fighting, bool aggressive)
    {
        if (!actor || dead)
            return CrosshairMark::Nothing;
        return fighting || aggressive ? CrosshairMark::Hostile : CrosshairMark::Friendly;
    }

    osg::Vec4f crosshairColour(CrosshairMark mark)
    {
        switch (mark)
        {
            case CrosshairMark::Hostile:
                return osg::Vec4f(1.f, 0.12f, 0.1f, 1.f);
            case CrosshairMark::Friendly:
                return osg::Vec4f(0.15f, 1.f, 0.2f, 1.f);
            case CrosshairMark::Nothing:
                break;
        }
        return osg::Vec4f(1.f, 1.f, 1.f, 1.f);
    }

    float splashFalloff(float distance, float radius)
    {
        if (radius <= 0.f || distance > radius)
            return 0.f;
        return 1.f - 0.75f * std::max(distance, 0.f) / radius;
    }

    ViewOffset viewOffset(float bobTime, float speed, float sinceShot, float kick, float raised)
    {
        constexpr float twoPi = 6.2831853f;
        ViewOffset view;
        const float pace = std::clamp(speed, 0.f, 1.f);
        // The walk: a slow sway from side to side, a dip with every step.
        view.mOffset.y() += std::sin(bobTime * twoPi * 0.9f) * 0.22f * pace;
        view.mOffset.z() -= std::abs(std::sin(bobTime * twoPi * 0.9f)) * 0.16f * pace;
        // The shot: back and up at once, then home again.
        constexpr float kickTime = 0.2f;
        if (sinceShot >= 0.f && sinceShot < kickTime)
        {
            const float left = 1.f - sinceShot / kickTime;
            const float e = left * left;
            view.mOffset.x() -= 1.1f * kick * e;
            view.mOffset.z() += 0.12f * kick * e;
            view.mPitch += 2.2f * kick * e;
        }
        // Coming up from below.
        const float down = 1.f - std::clamp(raised, 0.f, 1.f);
        view.mOffset.z() -= 9.f * down * down;
        view.mPitch -= 30.f * down;
        return view;
    }
}

namespace Jediwind::Weapons
{
    Shot makeShot(const FireMode& mode, float charge)
    {
        Shot shot;
        shot.mColour = boltColour(mode);
        shot.mSpeed = mode.mSpeed;
        shot.mGravity = mode.mGravity;
        shot.mDamage = shotDamage(mode, charge);
        shot.mSplash = mode.mSplash;
        shot.mBounces = mode.mBounces;
        shot.mHoming = mode.mHoming;
        shot.mHitSound = std::string(mode.mHitSound);
        shot.mWallEffect = std::string(mode.mWallEffect);
        shot.mFleshEffect = std::string(mode.mFleshEffect);
        return shot;
    }
}

namespace Jediwind::Weapons
{
    GunHold gunHold(Gun gun)
    {
        switch (gun)
        {
            // Each model's origin lies at the top of its grip; the palm closes lower on it, by more the
            // longer the grip hangs below the body.
            case Gun::BryarPistol: // a long, heavy body over its grip
                return { osg::Vec3f(0.f, 0.f, -5.f) };
            case Gun::BlasterPistol: // the DL-44: its origin is already in the grip
                return {};
            case Gun::Blaster:
            case Gun::Disruptor:
            case Gun::Repeater:
            case Gun::Demp2:
            case Gun::Concussion:
            case Gun::TuskenRifle:
                return { osg::Vec3f(0.f, 0.f, -3.f) };
            case Gun::Bowcaster: // no grip to speak of below the body: the hand lies under it
            case Gun::Flechette:
            case Gun::RocketLauncher:
                return { osg::Vec3f(0.f, 0.f, -2.f) };
        }
        return {};
    }

    GunHold gunMeshHold(GunGrip)
    {
        return {};
    }
}
