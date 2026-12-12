#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_EFFECTFILE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_EFFECTFILE_H

#include <osg/Vec3f>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Effects
{
    /// A value picked at random between two bounds (a single number in the
    /// file gives both bounds).
    struct Range
    {
        float mMin = 0.f;
        float mMax = 0.f;

        /// The value at `u` (0..1) between the bounds.
        float pick(float u) const { return mMin + (mMax - mMin) * u; }
        bool operator==(const Range&) const = default;
    };

    /// A vector picked per component between two corners ("x y z" or
    /// "x0 y0 z0 x1 y1 z1").
    struct VecRange
    {
        osg::Vec3f mMin;
        osg::Vec3f mMax;

        osg::Vec3f pick(const osg::Vec3f& u) const
        {
            return osg::Vec3f(mMin.x() + (mMax.x() - mMin.x()) * u.x(), mMin.y() + (mMax.y() - mMin.y()) * u.y(),
                mMin.z() + (mMax.z() - mMin.z()) * u.z());
        }
        bool operator==(const VecRange&) const = default;
    };

    /// How a curve runs from its start value to its end value over a
    /// particle's life (see interpolationFactor()).
    enum class Interpolation
    {
        Constant, ///< no end value: the start value throughout
        Linear, ///< straight from start to end
        NonLinear, ///< start until `parm` percent of the life, then straight to end
    };

    /// A nested block such as `alpha { start 1 end 0 flags linear }`.
    template <class T>
    struct Curve
    {
        T mStart;
        T mEnd;
        Interpolation mInterpolation = Interpolation::Constant;
        float mParm = 0.f; ///< percent of the life (NonLinear), or waves in it
        bool mWave = false; ///< swells from start to end and back (drawn with EffectDetail::Full)
    };
    using ScalarCurve = Curve<Range>;
    using ColorCurve = Curve<VecRange>;

    /// 0 at the start value, 1 at the end value, for `age` = 0..1 of the life.
    float interpolationFactor(Interpolation interpolation, float parm, float age);

    /// 0 at both ends of the life, 1 in the middle of each of `waves` waves (one at least).
    float waveFactor(float waves, float age);

    enum class PrimitiveType
    {
        Particle, ///< a flat sprite
        Tail, ///< a sprite stretched behind its velocity
        Sound, ///< one of `sounds`, picked at random
        Unsupported, ///< any other kind; kept so callers can report it
    };

    /// One block of an effect file. Defaults are Jediwind's reading of a
    /// missing key (see docs/jediwind/formats.md).
    struct Primitive
    {
        PrimitiveType mType = PrimitiveType::Unsupported;
        std::string mTypeName; ///< as written, e.g. "Tail"
        std::string mName; ///< optional `name`

        bool mOrgOnSphere = false; ///< spawn on a sphere of `radius`
        bool mAxisFromSphere = false; ///< velocity x points out of that sphere
        bool mRgbComponentInterpolation = false; ///< pick each colour component on its own

        Range mCount{ 1.f, 1.f };
        Range mLife{ 50.f, 50.f }; ///< milliseconds
        Range mDelay{ 0.f, 0.f }; ///< milliseconds
        Range mRadius;
        Range mIntensity{ 1.f, 1.f };
        Range mGravity; ///< along the effect's x axis, units/s²
        VecRange mOrigin;
        VecRange mVelocity; ///< x is the effect's axis, units/s
        // Drawn only with EffectDetail::Full, as mOrigin is:
        VecRange mAcceleration; ///< units/s^2, same axes
        Range mRotation; ///< degrees a sprite is turned
        Range mRotationDelta; ///< degrees/s it turns
        bool mUseAlpha = false; ///< covers what is behind it instead of adding light

        ScalarCurve mAlpha{ { 1.f, 1.f }, { 1.f, 1.f } };
        ScalarCurve mSize{ { 1.f, 1.f }, { 1.f, 1.f } };
        ScalarCurve mLength{ { 1.f, 1.f }, { 1.f, 1.f } };
        ColorCurve mRgb{ { osg::Vec3f(1, 1, 1), osg::Vec3f(1, 1, 1) }, { osg::Vec3f(1, 1, 1), osg::Vec3f(1, 1, 1) } };

        std::vector<std::string> mShaders; ///< texture names, one picked per particle
        std::vector<std::string> mSounds;
    };

    struct EffectFile
    {
        float mRepeatDelay = 0.f; ///< milliseconds
        std::vector<Primitive> mPrimitives;
    };

    struct EffectParseIssue
    {
        std::size_t mLine = 0; ///< 1-based
        std::string mMessage;
    };

    /// Reads the subset of Jedi Academy's plain-text effect files (`.efx`)
    /// that Jediwind draws. Unknown keys and blocks are skipped and reported
    /// in `issues`; the file is never rejected as a whole.
    EffectFile parseEffectFile(std::string_view text, std::vector<EffectParseIssue>* issues = nullptr);
}

#endif
