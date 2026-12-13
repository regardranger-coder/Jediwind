#ifndef OPENMW_COMPONENTS_JEDIWIND_GHOUL2_TRANSFORM_H
#define OPENMW_COMPONENTS_JEDIWIND_GHOUL2_TRANSFORM_H

#include <osg/Matrixf>
#include <osg/Quat>
#include <osg/Vec3f>

#include <array>

namespace Jediwind::Ghoul2
{
    /// Affine 3x4 transform in Ghoul2's on-disk convention: row-major, column
    /// vectors, translation in the fourth column:  p' = R * p + t.
    struct Matrix3x4
    {
        std::array<float, 12> mValues{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };

        float& at(int row, int column) { return mValues[row * 4 + column]; }
        float at(int row, int column) const { return mValues[row * 4 + column]; }

        osg::Vec3f translation() const { return { at(0, 3), at(1, 3), at(2, 3) }; }

        osg::Vec3f transformPoint(const osg::Vec3f& p) const
        {
            return { at(0, 0) * p.x() + at(0, 1) * p.y() + at(0, 2) * p.z() + at(0, 3),
                at(1, 0) * p.x() + at(1, 1) * p.y() + at(1, 2) * p.z() + at(1, 3),
                at(2, 0) * p.x() + at(2, 1) * p.y() + at(2, 2) * p.z() + at(2, 3) };
        }

        /// this * rhs (apply rhs first).
        Matrix3x4 operator*(const Matrix3x4& rhs) const
        {
            Matrix3x4 r;
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 4; ++j)
                {
                    float s = at(i, 0) * rhs.at(0, j) + at(i, 1) * rhs.at(1, j) + at(i, 2) * rhs.at(2, j);
                    if (j == 3)
                        s += at(i, 3);
                    r.at(i, j) = s;
                }
            return r;
        }

        /// General affine inverse (handles non-rigid matrices). Returns identity
        /// for singular input, which callers treat as "no transform".
        Matrix3x4 inverse() const;

        static Matrix3x4 fromRotationTranslation(const osg::Quat& q, const osg::Vec3f& t);

        /// Same transform expressed in OSG's row-vector convention.
        osg::Matrixf toOsg() const
        {
            return osg::Matrixf(at(0, 0), at(1, 0), at(2, 0), 0.f, at(0, 1), at(1, 1), at(2, 1), 0.f, at(0, 2),
                at(1, 2), at(2, 2), 0.f, at(0, 3), at(1, 3), at(2, 3), 1.f);
        }

        static Matrix3x4 fromOsg(const osg::Matrixf& m)
        {
            Matrix3x4 r;
            for (int i = 0; i < 3; ++i)
            {
                for (int j = 0; j < 3; ++j)
                    r.at(i, j) = m(j, i);
                r.at(i, 3) = m(3, i);
            }
            return r;
        }
    };

    /// A rigid transform (rotation then translation): p' = q * p + t.
    struct BoneTransform
    {
        osg::Quat mRotation;
        osg::Vec3f mTranslation;

        Matrix3x4 toMatrix() const { return Matrix3x4::fromRotationTranslation(mRotation, mTranslation); }

        /// Interpolates along the shortest rotation arc.
        static BoneTransform interpolate(const BoneTransform& a, const BoneTransform& b, float t);

        /// Interpolates between `a` and `b` along a curve that also heeds the keys on either
        /// side, so that the motion does not change its speed at once at every key.
        /// Null: no key there. The curve does not swing out past keys that stand still.
        static BoneTransform interpolate(const BoneTransform* before, const BoneTransform& a, const BoneTransform& b,
            const BoneTransform* after, float t);
    };
}

#endif
