#include "swingmotion.hpp"

#include <osg/Math>

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    float swingVariationFactor(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
                return 0.8f;
            case SaberStyle::Medium:
                return 1.f;
            case SaberStyle::Strong:
                return 1.15f;
            case SaberStyle::Staff:
                return 0.8f;
            case SaberStyle::Dual:
                return 0.9f;
            case SaberStyle::None:
                break;
        }
        return 0.f;
    }

    SwingVariation rollSwingVariation(SaberStyle style, const std::array<float, 6>& rolls, float scale, float fatigue)
    {
        SwingVariation result;
        const float factor = swingVariationFactor(style);
        if (!(scale > 0.f) || factor <= 0.f)
            return result;
        const float tired = 1.f + 0.5f * (1.f - std::clamp(fatigue, 0.f, 1.f));
        const float amount = std::min(scale, 2.f) * factor * tired;
        const auto signedRoll = [&](int i) { return 2.f * std::clamp(rolls[i], 0.f, 1.f) - 1.f; };
        result.mTilt = sSwingTiltSpan * amount * signedRoll(0);
        result.mYaw = sSwingYawSpan * amount * signedRoll(1);
        result.mPitch = sSwingPitchSpan * amount * signedRoll(2);
        result.mLean = sSwingLeanSpan * amount * signedRoll(3);
        result.mTwist = sSwingTwistSpan * amount * signedRoll(4);
        result.mSpeed = 1.f + sSwingSpeedSpan * std::min(scale, 2.f) * signedRoll(5);
        return result;
    }

    BladeWeight bladeWeight(SaberStyle style, float scale, float fatigue)
    {
        BladeWeight result;
        if (!(scale > 0.f))
            return result;
        const float degrees = osg::PIf / 180.f;
        switch (style)
        {
            case SaberStyle::Fast:
                result = { 9.f, 0.75f, 9.f * degrees, 0.3f };
                break;
            case SaberStyle::Medium:
                result = { 7.f, 0.65f, 12.f * degrees, 0.35f };
                break;
            case SaberStyle::Strong:
                result = { 5.f, 0.55f, 16.f * degrees, 0.4f };
                break;
            case SaberStyle::Staff:
                result = { 7.5f, 0.7f, 10.f * degrees, 0.2f };
                break;
            case SaberStyle::Dual:
                result = { 8.f, 0.7f, 10.f * degrees, 0.3f };
                break;
            case SaberStyle::None:
                return result;
        }
        const float heavy = std::clamp(scale, 0.25f, 2.f);
        result.mFrequency *= (0.75f + 0.25f * std::clamp(fatigue, 0.f, 1.f)) / std::sqrt(heavy);
        result.mMaxAngle = std::min(result.mMaxAngle * std::min(scale, 2.f), 26.f * degrees);
        return result;
    }

    osg::Quat softLimit(const osg::Quat& turn, float limit)
    {
        if (!(limit > 0.f))
            return osg::Quat();
        double angle = 0;
        osg::Vec3d axis;
        turn.getRotate(angle, axis);
        if (angle > osg::PI)
            angle -= 2 * osg::PI;
        if (std::abs(angle) < 1e-6)
            return osg::Quat();
        return osg::Quat(limit * std::tanh(angle / limit), axis);
    }

    osg::Quat BladeInertia::update(const osg::Vec3f& towards, float seconds, const BladeWeight& weight)
    {
        osg::Vec3f target = towards;
        if (!(target.normalize() > 0.f) || weight.isNone())
        {
            reset();
            return osg::Quat();
        }
        if (!mStarted || !(seconds < sLongestFrame))
        {
            mStarted = true;
            mRebase = false;
            mTarget = mDirection = target;
            mVelocity = mTargetVelocity = osg::Vec3f();
            return osg::Quat();
        }
        if (seconds > 0.f)
        {
            if (mRebase)
            {
                // The offset and the speed relative to the target go over to the new target.
                osg::Quat carry;
                carry.makeRotate(mTarget, target);
                mDirection = carry * mDirection;
                mVelocity = carry * (mVelocity - mTargetVelocity);
                mTarget = target;
            }
            const osg::Vec3f targetVelocity = (target - mTarget) / seconds;
            const float omega = 2.f * osg::PIf * weight.mFrequency;
            const float spring = omega * omega;
            const float damper = 2.f * weight.mDamping * omega;
            const int steps = std::max(1, static_cast<int>(std::ceil(seconds / sStep)));
            const float step = seconds / steps;
            for (int i = 1; i <= steps; ++i)
            {
                // Where the target is as this step starts: the blade at rest on a steadily moving
                // target then stays on it exactly.
                osg::Vec3f at = mTarget + (target - mTarget) * (static_cast<float>(i - 1) / steps);
                at.normalize();
                // The damper works on the speed relative to the target, so a steady swing is
                // followed without lag: only speeding up and stopping show.
                const osg::Vec3f pull = (at - mDirection) * spring + (targetVelocity - mVelocity) * damper;
                mVelocity += pull * step;
                mDirection += mVelocity * step;
                mDirection.normalize();
                mVelocity -= mDirection * (mVelocity * mDirection);
            }
            // The blade never strays far past what is shown, so it is soon back.
            const float most = 2.5f * weight.mMaxAngle;
            const float angle = std::acos(std::clamp(mDirection * target, -1.f, 1.f));
            if (angle > most)
            {
                osg::Quat full;
                full.makeRotate(target, mDirection);
                double fullAngle = 0;
                osg::Vec3d axis;
                full.getRotate(fullAngle, axis);
                mDirection = osg::Quat(most, axis) * target;
                mDirection.normalize();
                osg::Vec3f outward = mDirection - target * (mDirection * target);
                if (outward.normalize() > 0.f)
                {
                    osg::Vec3f relative = mVelocity - targetVelocity;
                    relative -= outward * std::max(0.f, relative * outward);
                    mVelocity = targetVelocity + relative;
                }
            }
            mTarget = target;
            mTargetVelocity = targetVelocity;
        }
        mRebase = false;
        osg::Quat turn;
        turn.makeRotate(target, mDirection);
        return softLimit(turn, weight.mMaxAngle);
    }
}
