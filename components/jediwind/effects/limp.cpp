#include "limp.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace Jediwind::Effects
{
    namespace
    {
        const osg::Vec3f sUp(0.f, 0.f, 1.f);

        /// Rows: the axes of a frame whose first axis is `along` and whose third is square to `toward`.
        bool frameOf(const osg::Vec3f& along, const osg::Vec3f& toward, osg::Matrixf& frame)
        {
            osg::Vec3f x = along;
            if (x.normalize() < 1e-4f)
                return false;
            osg::Vec3f z = x ^ toward;
            if (z.normalize() < 1e-4f)
                return false;
            const osg::Vec3f y = z ^ x;
            frame.set(x.x(), x.y(), x.z(), 0.f, y.x(), y.y(), y.z(), 0.f, z.x(), z.y(), z.z(), 0.f, 0.f, 0.f, 0.f, 1.f);
            return true;
        }
    }

    LimpBody::LimpBody(std::vector<osg::Vec3f> points, std::vector<float> radii, std::vector<LimpPart> parts)
        : mStart(points)
        , mPosition(points)
        , mPrevious(std::move(points))
        , mRadius(std::move(radii))
        , mParts(std::move(parts))
    {
        mRadius.resize(mPosition.size(), 2.f);
        const int count = static_cast<int>(mPosition.size());
        std::set<std::pair<int, int>> linked;
        for (LimpPart& part : mParts)
        {
            std::erase_if(part.mPoints, [count](int point) { return point < 0 || point >= count; });
            for (std::size_t i = 0; i < part.mPoints.size(); ++i)
                for (std::size_t k = i + 1; k < part.mPoints.size(); ++k)
                {
                    const int a = std::min(part.mPoints[i], part.mPoints[k]);
                    const int b = std::max(part.mPoints[i], part.mPoints[k]);
                    if (a != b && linked.emplace(a, b).second)
                        mLinks.push_back({ a, b, (mPosition[b] - mPosition[a]).length() });
                }
            Frame frame;
            if (part.mPoints.size() >= 2)
            {
                const osg::Vec3f from = mPosition[part.mPoints[0]];
                frame.mAxis = mPosition[part.mPoints[1]] - from;
                const float length = frame.mAxis.normalize();
                // The point furthest off its axis gives its roll, if it is off it at all.
                float most = std::max(1.5f, length * 0.1f);
                for (std::size_t i = 2; i < part.mPoints.size(); ++i)
                {
                    const osg::Vec3f to = mPosition[part.mPoints[i]] - from;
                    const float off = (to - frame.mAxis * (to * frame.mAxis)).length();
                    if (off > most)
                    {
                        most = off;
                        frame.mThird = part.mPoints[i];
                    }
                }
            }
            mFrames.push_back(frame);
        }
    }

    void LimpBody::give(const osg::Vec3f& velocity, const osg::Vec3f& spin)
    {
        const osg::Vec3f middle = getMiddle();
        for (std::size_t i = 0; i < mPosition.size(); ++i)
            mPrevious[i] = mPosition[i] - (velocity + (spin ^ (mPosition[i] - middle))) * sStepSeconds;
        mAsleep = false;
        mStill = 0.f;
    }

    osg::Vec3f LimpBody::getMiddle() const
    {
        osg::Vec3f sum;
        for (const osg::Vec3f& point : mPosition)
            sum += point;
        return mPosition.empty() ? sum : sum / static_cast<float>(mPosition.size());
    }

    osg::Vec3f LimpBody::getVelocity() const
    {
        if (mAsleep || mPosition.empty())
            return osg::Vec3f();
        osg::Vec3f sum;
        for (std::size_t i = 0; i < mPosition.size(); ++i)
            sum += mPosition[i] - mPrevious[i];
        return sum / (static_cast<float>(mPosition.size()) * sStepSeconds);
    }

    void LimpBody::move(const osg::Vec3f& offset)
    {
        for (osg::Vec3f& point : mPosition)
            point += offset;
        for (osg::Vec3f& point : mPrevious)
            point += offset;
    }

    void LimpBody::step(float seconds, const LimpPhysics& physics, const LimpSweep& sweep)
    {
        if (mAsleep || seconds <= 0.f || mPosition.empty())
            return;
        mAccumulator += std::min(seconds, 0.1f);
        while (mAccumulator >= sStepSeconds && !mAsleep)
        {
            mAccumulator -= sStepSeconds;
            advance(physics, sweep);
        }
        follow();
    }

    void LimpBody::advance(const LimpPhysics& physics, const LimpSweep& sweep)
    {
        const float h = sStepSeconds;
        const std::vector<osg::Vec3f> before = mPosition;
        const float kept = std::max(0.f, 1.f - physics.mDrag * h);
        for (std::size_t i = 0; i < mPosition.size(); ++i)
        {
            mPosition[i] += (mPosition[i] - mPrevious[i]) * kept;
            mPosition[i].z() -= physics.mGravity * h * h;
        }
        mPrevious = before;

        bool touching = false;
        for (int pass = 0; pass < 2; ++pass)
        {
            for (int iteration = 0; iteration < 6; ++iteration)
                for (const Link& link : mLinks)
                {
                    osg::Vec3f apart = mPosition[link.mB] - mPosition[link.mA];
                    const float length = apart.length();
                    if (length < 1e-5f)
                        continue;
                    apart *= 0.5f * (length - link.mRest) / length;
                    mPosition[link.mA] += apart;
                    mPosition[link.mB] -= apart;
                }
            if (!sweep)
                break;
            // Each point is a ball that stays out of the world: what it runs into on its way, and
            // what is under it where it ends up (the others may have pulled it down).
            for (std::size_t i = 0; i < mPosition.size(); ++i)
            {
                const float radius = mRadius[i];
                osg::Vec3f path = mPosition[i] - before[i];
                const float length = path.normalize();
                osg::Vec3f hit;
                osg::Vec3f normal;
                bool touched = length > 1e-4f && sweep(before[i], mPosition[i] + path * radius, hit, normal);
                if (!touched)
                    touched = sweep(mPosition[i] + sUp * radius, mPosition[i] - sUp * radius, hit, normal);
                if (!touched || normal.normalize() <= 0.f)
                    continue;
                const osg::Vec3f out = hit + normal * radius;
                if ((out - mPosition[i]) * normal > 0.f)
                    mPosition[i] = out;
                touching = true;
                if (pass != 0)
                    continue;
                const osg::Vec3f motion = mPosition[i] - before[i];
                const float into = motion * normal;
                const osg::Vec3f across = motion - normal * into;
                mPrevious[i] = mPosition[i]
                    - (across * (1.f - physics.mFriction) - normal * (std::min(into, 0.f) * physics.mBounce));
            }
        }

        mAge += h;
        float fastest = 0.f;
        for (std::size_t i = 0; i < mPosition.size(); ++i)
            fastest = std::max(fastest, (mPosition[i] - mPrevious[i]).length2());
        const float rest = physics.mRestSpeed * h;
        mStill = touching && fastest < rest * rest ? mStill + h : 0.f;
        if (mStill >= physics.mRestTime || mAge >= physics.mLongest)
        {
            mAsleep = true;
            mPrevious = mPosition;
        }
    }

    void LimpBody::follow()
    {
        for (std::size_t i = 0; i < mParts.size(); ++i)
        {
            const LimpPart& part = mParts[i];
            Frame& frame = mFrames[i];
            if (part.mPoints.size() < 2)
                continue;
            osg::Vec3f axis = mPosition[part.mPoints[1]] - mPosition[part.mPoints[0]];
            if (axis.normalize() < 1e-4f)
                continue;
            osg::Quat turn;
            turn.makeRotate(frame.mAxis, axis);
            frame.mTurn = frame.mTurn * turn;
            frame.mAxis = axis;
        }
    }

    osg::Matrixf LimpBody::getPartMatrix(std::size_t index) const
    {
        if (index >= mParts.size() || mParts[index].mPoints.empty())
            return osg::Matrixf();
        const LimpPart& part = mParts[index];
        const Frame& frame = mFrames[index];
        const int first = part.mPoints[0];
        const osg::Matrixf back = osg::Matrixf::translate(-mStart[first]);
        const osg::Matrixf out = osg::Matrixf::translate(mPosition[first]);
        if (part.mPoints.size() < 2)
            return back * out;
        const int second = part.mPoints[1];
        if (frame.mThird >= 0)
        {
            osg::Matrixf was;
            osg::Matrixf now;
            if (frameOf(mStart[second] - mStart[first], mStart[frame.mThird] - mStart[first], was)
                && frameOf(mPosition[second] - mPosition[first], mPosition[frame.mThird] - mPosition[first], now))
                return back * osg::Matrixf::inverse(was) * now * out;
        }
        return back * osg::Matrixf::rotate(frame.mTurn) * out;
    }
}
