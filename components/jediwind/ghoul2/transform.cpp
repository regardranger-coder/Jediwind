#include "transform.hpp"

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
}
