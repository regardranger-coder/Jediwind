#include "gunner.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    namespace
    {
        float between(float low, float high, float roll)
        {
            return low + (high - low) * std::clamp(roll, 0.f, 1.f);
        }
    }

    GunnerCadence gunnerCadence(Weapons::Gun gun)
    {
        using Weapons::Gun;
        GunnerCadence cadence;
        switch (gun)
        {
            case Gun::Repeater:
                cadence.mInterval = 0.1f;
                cadence.mJitter = 0.f;
                cadence.mBurstMin = 3;
                cadence.mBurstMax = 10;
                cadence.mBurstPause = 1.f;
                break;
            case Gun::Flechette:
            case Gun::Disruptor:
            case Gun::TuskenRifle:
                cadence.mInterval = 1.f;
                break;
            case Gun::RocketLauncher:
                cadence.mInterval = 2.f;
                break;
            case Gun::Concussion:
                cadence.mInterval = 1.8f;
                break;
            case Gun::BryarPistol:
            case Gun::BlasterPistol:
            case Gun::Blaster:
            case Gun::Bowcaster:
            case Gun::Demp2:
                break; // 0.75 s
        }
        return cadence;
    }

    int gunnerBurst(const GunnerCadence& cadence, float roll)
    {
        const int span = std::max(cadence.mBurstMax - cadence.mBurstMin + 1, 1);
        return cadence.mBurstMin + std::min(static_cast<int>(std::clamp(roll, 0.f, 1.f) * span), span - 1);
    }

    float gunnerNextShot(const GunnerCadence& cadence, int leftInBurst, float roll)
    {
        const float base = leftInBurst > 0 || cadence.mBurstPause <= 0.f ? cadence.mInterval : cadence.mBurstPause;
        const bool jitters = leftInBurst <= 0 || cadence.mBurstMax <= 1;
        return std::max(0.f, base + (jitters ? between(-cadence.mJitter, cadence.mJitter, roll) : 0.f));
    }

    float gunnerFirstShotDelay(float roll)
    {
        return between(0.5f, 2.5f, roll);
    }

    int gunnerAimStat(float marksman)
    {
        return std::clamp(1 + static_cast<int>(std::floor(std::clamp(marksman, 0.f, 100.f) / 25.f)), 1, 5);
    }

    int gunnerStartAim(float marksman, float roll)
    {
        // Twice the error at this difficulty: 3 to 12 for most, 5 to 15 for the green.
        const bool green = marksman < 25.f;
        const float least = green ? 10.f : 6.f;
        const float most = green ? 30.f : 24.f;
        const int under = static_cast<int>(std::lround(between(most, least, roll)));
        return std::max(gunnerAimStat(marksman) - under, sGunnerAimFloor);
    }

    int gunnerAimStep(int current, float marksman, bool sees, bool clearShot)
    {
        const int step = sees ? (clearShot ? 2 : 1) : -1;
        return std::clamp(current + step, sGunnerAimFloor, gunnerAimStat(marksman));
    }

    float gunnerAimInterval(float roll)
    {
        return between(0.7f, 1.7f, roll);
    }

    float gunnerSpread(Weapons::Gun gun, int currentAim)
    {
        using Weapons::Gun;
        const float off = static_cast<float>(6 - std::clamp(currentAim, sGunnerAimFloor, 5));
        switch (gun)
        {
            case Gun::Repeater:
                return 0.7f + off * 0.25f;
            case Gun::BryarPistol:
            case Gun::BlasterPistol:
                return std::max(0.f, (off - 1.f) * 0.25f);
            default:
                return 0.5f + off * 0.25f;
        }
    }

    float gunnerBlastReach(Weapons::Gun gun)
    {
        // Measured to the enemy's far side: the shot bursts on the near one, and both of them move.
        constexpr float margin = 25.f;
        const float splash = Weapons::gunSpec(gun).mPrimary.mSplash; // NPCs use the first trigger
        return splash > 0.f ? splash + margin : 0.f;
    }

    bool gunnerHoldsFire(Weapons::Gun gun, float distance, float held)
    {
        return distance < gunnerBlastReach(gun) && held < sGunnerBlastPatience;
    }

    float gunnerBlindWait(float roll)
    {
        return between(3.f, 7.f, roll);
    }

    float gunnerCrowdedWait(float roll)
    {
        return between(1.f, 6.f, roll);
    }

    float gunnerBackAwayTime(float roll)
    {
        return between(0.5f, 1.f, roll);
    }

    float gunnerCrouchTime(float roll)
    {
        return between(5.f, 10.f, roll);
    }

    GunnerStep chooseGunnerStep(const GunnerInput& in)
    {
        if (in.mCrouching && in.mHurt)
            return GunnerStep::Stand;
        if (!in.mSees && in.mUnseen >= in.mBlindWait)
            return GunnerStep::Seek;
        if (in.mSees && in.mDistance < std::max(sGunnerCrowded, in.mBlastReach) && in.mCrowdedDue)
            return GunnerStep::BackAway;
        if (in.mSettled && !in.mCrouching && in.mRoll < sGunnerCrouchChance)
            return GunnerStep::Crouch;
        return in.mCrouching ? GunnerStep::Crouch : GunnerStep::Stand;
    }
}
