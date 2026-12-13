#include "truebalance.hpp"

#include <algorithm>

namespace Jediwind::Combat
{
    namespace
    {
        float ease(float t)
        {
            t = std::clamp(t, 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        }
    }

    bool canStartTrueBalance(float force, float forceMax)
    {
        return forceMax > 0.f && force >= forceMax * sBalanceFullForce;
    }

    void TrueBalance::start(const TrueBalanceRules& rules)
    {
        mRules = rules;
        mRules.mDuration
            = std::clamp(mRules.mDuration, TrueBalanceRules::sShortest, TrueBalanceRules::sLongest);
        mRules.mWorldRate = std::clamp(mRules.mWorldRate, TrueBalanceRules::sSlowest, 1.f);
        mRules.mSlowing = std::max(mRules.mSlowing, 0.f);
        mRules.mResuming = std::max(mRules.mResuming, 0.f);
        mTime = 0.f;
        mActive = true;
    }

    void TrueBalance::update(float seconds)
    {
        if (!mActive)
            return;
        mTime += std::max(seconds, 0.f);
        if (mTime >= getLength())
            mActive = false;
    }

    float TrueBalance::getTimeLeft() const
    {
        return mActive ? std::clamp(mRules.mSlowing + mRules.mDuration - mTime, 0.f, mRules.mDuration) : 0.f;
    }

    float TrueBalance::getWorldRate() const
    {
        if (!mActive)
            return 1.f;
        const float lost = 1.f - mRules.mWorldRate;
        if (mTime < mRules.mSlowing)
            return 1.f - lost * ease(mTime / mRules.mSlowing);
        const float after = mTime - mRules.mSlowing - mRules.mDuration;
        if (after <= 0.f)
            return mRules.mWorldRate;
        return after < mRules.mResuming ? mRules.mWorldRate + lost * ease(after / mRules.mResuming) : 1.f;
    }
}
