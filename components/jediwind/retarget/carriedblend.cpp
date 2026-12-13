#include "carriedblend.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Retarget
{
    namespace
    {
        /// Axis times angle of a rotation; the angle is 0..2 pi, by the sign of the quaternion.
        osg::Vec3f turnOf(const osg::Quat& q)
        {
            const osg::Vec3d axis(q.x(), q.y(), q.z());
            const double sine = axis.length();
            if (sine < 1e-9)
                return {};
            return axis * (2.0 * std::atan2(sine, q.w()) / sine);
        }

        osg::Quat negated(const osg::Quat& q)
        {
            return osg::Quat(-q.x(), -q.y(), -q.z(), -q.w());
        }

        /// Keeps a vector's direction and brings its length softly under `most`.
        osg::Vec3f softLimit(const osg::Vec3f& v, float most)
        {
            return v * (1.f / std::sqrt(1.f + v.length2() / (most * most)));
        }
    }

    Momentum measureMomentum(const BoneTransform& before, const BoneTransform& now, float seconds)
    {
        // (osg multiplies quaternions in the order they are applied.)
        osg::Quat turn = before.mRotation.inverse() * now.mRotation;
        if (turn.w() < 0.0)
            turn = negated(turn);
        return { turnOf(turn) / seconds, (now.mTranslation - before.mTranslation) / seconds };
    }

    osg::Quat turnedBy(const osg::Quat& rotation, const osg::Vec3f& turn)
    {
        const float angle = turn.length();
        if (angle < 1e-6f)
            return rotation;
        return rotation * osg::Quat(angle, turn / angle);
    }

    BoneTransform SteadyBlend::blend(const BoneTransform& from, const BoneTransform& to, float amount)
    {
        if (amount <= 0.f || amount >= 1.f)
        {
            reset();
            return amount <= 0.f ? from : to;
        }
        osg::Quat away = from.mRotation.inverse() * to.mRotation;
        if (mHasAway ? away.asVec4() * mAway.asVec4() < 0.0 : away.w() < 0.0)
            away = negated(away);
        mAway = away;
        mHasAway = true;
        return { turnedBy(from.mRotation, turnOf(away) * amount),
            from.mTranslation * (1.f - amount) + to.mTranslation * amount };
    }

    osg::Quat SteadyAim::follow(const osg::Quat& aim, bool settled, float seconds)
    {
        const osg::Vec3d along(0, 1, 0);
        if (mHasLast)
        {
            osg::Quat arc;
            arc.makeRotate(mLast * along, aim * along);
            osg::Quat next = mLast * arc;
            if (settled)
            {
                // What is left between the two is a roll about the blade.
                const osg::Quat roll = aim * next.inverse();
                const double angle = 2.0 * std::atan2(roll.y(), roll.w());
                const double left = std::remainder(angle, 2.0 * osg::PI);
                next = osg::Quat(left * (1.0 - std::exp(-seconds / sRollSeconds)), along) * next;
            }
            mLast = next / next.length();
        }
        else
            mLast = aim;
        mHasLast = true;
        return mLast;
    }

    void CarriedBlend::start(const BoneTransform& from, const Momentum& momentum, float share)
    {
        mFrom = from;
        mTurnLeft = softLimit(momentum.mTurn * (share * sRunDownSeconds), sMostTurn);
        mMoveLeft = momentum.mMove * (share * sRunDownSeconds);
        mWay.reset();
    }

    BoneTransform CarriedBlend::carried(float seconds) const
    {
        const float done = 1.f - std::exp(-std::max(seconds, 0.f) / sRunDownSeconds);
        return { turnedBy(mFrom.mRotation, mTurnLeft * done), mFrom.mTranslation + mMoveLeft * done };
    }

    BoneTransform CarriedBlend::blend(const BoneTransform& target, float seconds, float amount)
    {
        return mWay.blend(carried(seconds), target, amount);
    }
}
