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

    float swingViewPitch(float viewPitch)
    {
        return std::clamp(viewPitch, -sMostSwingPitch, sMostSwingPitch);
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
    float bladeMass(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
                return 0.75f;
            case SaberStyle::Medium:
                return 1.f;
            case SaberStyle::Strong:
                return 1.5f;
            case SaberStyle::Staff:
                return 1.1f;
            case SaberStyle::Dual:
                return 0.8f;
            case SaberStyle::None:
                break;
        }
        return 1.f;
    }

    osg::Vec3f bladePointVelocity(
        const BladeSegment& previous, const BladeSegment& current, const osg::Vec3f& at, float seconds)
    {
        if (!(seconds > 0.f))
            return osg::Vec3f();
        const osg::Vec3f along = current.mTip - current.mBase;
        const float length2 = along.length2();
        const float t = length2 > 0.f ? std::clamp(((at - current.mBase) * along) / length2, 0.f, 1.f) : 0.f;
        const osg::Vec3f now = current.mBase + along * t;
        const osg::Vec3f before = previous.mBase + (previous.mTip - previous.mBase) * t;
        return (now - before) / seconds;
    }

    ContactKnock contactKnock(const osg::Vec3f& firstVelocity, float firstMass, const osg::Vec3f& secondVelocity,
        float secondMass, const osg::Vec3f& normal, float restitution)
    {
        ContactKnock result;
        osg::Vec3f n = normal;
        if (!(n.normalize() > 0.f))
            return result;
        const float firstShare = firstMass > 0.f ? 1.f / firstMass : 0.f;
        const float secondShare = secondMass > 0.f ? 1.f / secondMass : 0.f;
        if (!(firstShare + secondShare > 0.f))
            return result;
        // The normal that pushes the first one back is the one they close in along.
        float closing = (secondVelocity - firstVelocity) * n;
        if (closing < 0.f)
        {
            n = -n;
            closing = -closing;
        }
        const float impulse = (1.f + restitution) * closing / (firstShare + secondShare);
        result.mFirst = n * (impulse * firstShare);
        result.mSecond = n * (-impulse * secondShare);
        result.mClosing = closing;
        return result;
    }

    osg::Vec3f crossedBladesNormal(const BladeSegment& a, const BladeSegment& b, const osg::Vec3f& relative)
    {
        osg::Vec3f alongA = a.mTip - a.mBase;
        osg::Vec3f alongB = b.mTip - b.mBase;
        alongA.normalize();
        alongB.normalize();
        osg::Vec3f normal = alongA ^ alongB;
        constexpr float parallel = 0.15f; // about 9 degrees
        if (normal.normalize() > parallel)
            return normal;
        normal = -relative;
        normal.normalize();
        return normal;
    }

    osg::Vec3f knockSpin(const osg::Vec3f& contact, const osg::Vec3f& pivot, const osg::Vec3f& knock)
    {
        // A contact right at the chest has no arm to speak of.
        constexpr float shortest = 20.f;
        const osg::Vec3f arm = contact - pivot;
        const osg::Vec3f spin = (arm ^ knock) / std::max(arm.length2(), shortest * shortest);
        const float speed = spin.length();
        return speed > 0.f ? spin * (sMostKnockSpin * std::tanh(speed / sMostKnockSpin) / speed) : spin;
    }

    osg::Vec3f fleshKnock(const osg::Vec3f& speed, const osg::Vec3f& along, float mass, float roll, float turn)
    {
        const float heavy = std::max(mass, 0.1f);
        osg::Vec3f aside = along ^ speed;
        aside.normalize();
        return (speed * -sFleshDrag + aside * (speed.length() * sFleshTurn * turn * std::clamp(roll, -1.f, 1.f))) / heavy;
    }

    float fleshRate(float mass, float scale)
    {
        return 1.f - std::clamp(0.3f * std::max(scale, 0.f) / std::max(mass, 0.1f), 0.f, 0.6f);
    }

    RecoilSpring recoilSpring(SaberStyle style)
    {
        const float degrees = osg::PIf / 180.f;
        switch (style)
        {
            case SaberStyle::Fast:
                return { 6.5f, 0.65f, 18.f * degrees };
            case SaberStyle::Strong:
                return { 4.5f, 0.6f, 24.f * degrees };
            case SaberStyle::Staff:
            case SaberStyle::Dual:
                return { 6.f, 0.65f, 20.f * degrees };
            case SaberStyle::Medium:
            case SaberStyle::None:
                break;
        }
        return { 5.5f, 0.6f, 22.f * degrees };
    }

    void BladeRecoil::reset()
    {
        mActive = false;
        mTurn = mSpin = osg::Vec3f();
    }

    void BladeRecoil::strike(const osg::Vec3f& spin, const RecoilSpring& spring)
    {
        if (!(spin.length2() > 0.f) || !(spring.mFrequency > 0.f))
            return;
        mSpring = spring;
        mSpin += spin;
        if (const float speed = mSpin.length(); speed > sMostKnockSpin)
            mSpin *= sMostKnockSpin / speed;
        mActive = true;
    }

    void BladeRecoil::update(float seconds)
    {
        if (!mActive || !(seconds > 0.f))
            return;
        constexpr float longestGap = 1.f; // a loading screen: long since settled
        if (seconds > longestGap)
        {
            reset();
            return;
        }
        constexpr float longestStep = 1.f / 240.f;
        const float omega = 2.f * osg::PIf * mSpring.mFrequency;
        const int steps = std::max(1, static_cast<int>(std::ceil(seconds / longestStep)));
        const float step = seconds / steps;
        for (int i = 0; i < steps; ++i)
        {
            mSpin -= (mTurn * (omega * omega) + mSpin * (2.f * mSpring.mDamping * omega)) * step;
            mTurn += mSpin * step;
        }
        if (mTurn.length() < 0.0005f && mSpin.length() < 0.01f)
            reset();
    }

    osg::Quat BladeRecoil::getTurn() const
    {
        osg::Vec3f axis = mTurn;
        const float angle = axis.normalize();
        if (!mActive || !(angle > 0.f) || !(mSpring.mMaxAngle > 0.f))
            return osg::Quat();
        return osg::Quat(mSpring.mMaxAngle * std::tanh(angle / mSpring.mMaxAngle), axis);
    }
}
