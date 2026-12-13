#include "transform.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Ghoul2
{
    Matrix3x4 Matrix3x4::inverse() const
    {
        const double a = at(0, 0), b = at(0, 1), c = at(0, 2);
        const double d = at(1, 0), e = at(1, 1), f = at(1, 2);
        const double g = at(2, 0), h = at(2, 1), i = at(2, 2);
        const double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
        if (std::abs(det) < 1e-12)
            return Matrix3x4{};
        const double s = 1.0 / det;

        Matrix3x4 r;
        r.at(0, 0) = static_cast<float>((e * i - f * h) * s);
        r.at(0, 1) = static_cast<float>((c * h - b * i) * s);
        r.at(0, 2) = static_cast<float>((b * f - c * e) * s);
        r.at(1, 0) = static_cast<float>((f * g - d * i) * s);
        r.at(1, 1) = static_cast<float>((a * i - c * g) * s);
        r.at(1, 2) = static_cast<float>((c * d - a * f) * s);
        r.at(2, 0) = static_cast<float>((d * h - e * g) * s);
        r.at(2, 1) = static_cast<float>((b * g - a * h) * s);
        r.at(2, 2) = static_cast<float>((a * e - b * d) * s);
        const osg::Vec3f t = translation();
        for (int row = 0; row < 3; ++row)
            r.at(row, 3) = -(r.at(row, 0) * t.x() + r.at(row, 1) * t.y() + r.at(row, 2) * t.z());
        return r;
    }

    Matrix3x4 Matrix3x4::fromRotationTranslation(const osg::Quat& q, const osg::Vec3f& t)
    {
        const double x = q.x(), y = q.y(), z = q.z(), w = q.w();
        Matrix3x4 m;
        m.at(0, 0) = static_cast<float>(1 - 2 * (y * y + z * z));
        m.at(0, 1) = static_cast<float>(2 * (x * y - w * z));
        m.at(0, 2) = static_cast<float>(2 * (x * z + w * y));
        m.at(1, 0) = static_cast<float>(2 * (x * y + w * z));
        m.at(1, 1) = static_cast<float>(1 - 2 * (x * x + z * z));
        m.at(1, 2) = static_cast<float>(2 * (y * z - w * x));
        m.at(2, 0) = static_cast<float>(2 * (x * z - w * y));
        m.at(2, 1) = static_cast<float>(2 * (y * z + w * x));
        m.at(2, 2) = static_cast<float>(1 - 2 * (x * x + y * y));
        m.at(0, 3) = t.x();
        m.at(1, 3) = t.y();
        m.at(2, 3) = t.z();
        return m;
    }

    BoneTransform BoneTransform::interpolate(const BoneTransform& a, const BoneTransform& b, float t)
    {
        osg::Quat target = b.mRotation;
        // q and -q are the same rotation; pick the representative on a's hemisphere.
        if (a.mRotation.asVec4() * target.asVec4() < 0.0)
            target = osg::Quat(-target.x(), -target.y(), -target.z(), -target.w());
        BoneTransform r;
        r.mRotation.slerp(t, a.mRotation, target);
        r.mTranslation = a.mTranslation * (1.f - t) + b.mTranslation * t;
        return r;
    }

    namespace
    {
        /// The curve's direction at a key, from the steps into and out of it. Never more than
        /// twice the smaller step: next to a still key it is (nearly) zero.
        template <class Vec>
        Vec tangent(const Vec& in, const Vec& out)
        {
            const Vec mean = (in + out) * 0.5f;
            const double length = mean.length();
            const double most = 2.0 * std::min<double>(in.length(), out.length());
            return length > most ? mean * static_cast<float>(most / length) : mean;
        }

        template <class Vec>
        Vec hermite(const Vec& a, const Vec& b, const Vec& startTangent, const Vec& endTangent, float t)
        {
            const float t2 = t * t;
            const float t3 = t2 * t;
            return a * (2 * t3 - 3 * t2 + 1) + startTangent * (t3 - 2 * t2 + t) + b * (3 * t2 - 2 * t3)
                + endTangent * (t3 - t2);
        }
    }

    BoneTransform BoneTransform::interpolate(const BoneTransform* before, const BoneTransform& a, const BoneTransform& b,
        const BoneTransform* after, float t)
    {
        const auto near = [](const osg::Vec4d& q, const osg::Vec4d& to) { return q * to < 0.0 ? -q : q; };
        const osg::Vec4d qa = a.mRotation.asVec4();
        const osg::Vec4d qb = near(b.mRotation.asVec4(), qa);
        // Keys far apart (over about 130 degrees): a curve through them would not run evenly.
        if (qa * qb < 0.42)
            return interpolate(a, b, t);
        const osg::Vec4d turn = qb - qa;
        const osg::Vec3f move = b.mTranslation - a.mTranslation;
        osg::Vec4d turnIn = turn, turnOut = turn;
        osg::Vec3f moveIn = move, moveOut = move;
        if (before != nullptr)
        {
            turnIn = tangent(osg::Vec4d(qa - near(before->mRotation.asVec4(), qa)), turn);
            moveIn = tangent(osg::Vec3f(a.mTranslation - before->mTranslation), move);
        }
        if (after != nullptr)
        {
            turnOut = tangent(turn, osg::Vec4d(near(after->mRotation.asVec4(), qb) - qb));
            moveOut = tangent(move, osg::Vec3f(after->mTranslation - b.mTranslation));
        }
        osg::Vec4d q = hermite(qa, qb, turnIn, turnOut, t);
        q /= q.length();
        return { osg::Quat(q), hermite(a.mTranslation, b.mTranslation, moveIn, moveOut, t) };
    }
}
