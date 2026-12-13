#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_LIMP_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_LIMP_H

#include <osg/Matrixf>
#include <osg/Quat>
#include <osg/Vec3f>

#include <cstddef>
#include <functional>
#include <vector>

namespace Jediwind::Effects
{
    /// One stiff part of a limp piece (an upper arm, a forearm, a trunk): the
    /// points it holds, at least two. Parts that share a point are joined there.
    struct LimpPart
    {
        std::vector<int> mPoints;
    };

    struct LimpPhysics
    {
        float mGravity = 627.f; ///< units per second squared (OpenMW's)
        float mBounce = 0.1f; ///< the share of speed into a surface kept after a touch
        float mFriction = 0.12f; ///< the share of speed along a surface lost each step it is touched
        float mDrag = 0.15f; ///< the share of speed lost per second in the air
        float mGrip = 1.2f; ///< how hard the piece holds to what it lies on, to its weight: 1.2 holds at 50 degrees
        float mDragging = 0.3f; ///< the same for each point that touches, against the others
        float mSlack = 0.06f; ///< the share of a joint's swinging lost each step the piece touches something
        float mRestDistance = 1.f; ///< it is coming to rest while, on something, no point goes further than this
        float mRestTime = 0.5f; ///< seconds of that until it lies still
        float mLongest = 12.f; ///< seconds after which it lies still whatever it does
    };

    /// Whether the segment `from`-`to` meets the world; if so, where and facing which way.
    using LimpSweep
        = std::function<bool(const osg::Vec3f& from, const osg::Vec3f& to, osg::Vec3f& hit, osg::Vec3f& normal)>;

    /// A piece cut off a body that falls limp (Jediwind's own method, after the
    /// whole body's in retarget/ragdoll.hpp): points at its joints and the middles
    /// of its parts, each a ball of its own size that falls and stays out of the
    /// world; the points of one part keep their distances, so the part is stiff
    /// and turns freely about the points it shares with the next.
    class LimpBody
    {
    public:
        static constexpr float sStepSeconds = 1.f / 120.f;

        /// `radii`: how far each point's surface is from it.
        LimpBody(std::vector<osg::Vec3f> points, std::vector<float> radii, std::vector<LimpPart> parts);

        /// The whole of it moves at `velocity` and turns at `spin` (axis times
        /// radians per second) about its middle.
        void give(const osg::Vec3f& velocity, const osg::Vec3f& spin);
        /// The whole of it is put `offset` further on, going as it went.
        void move(const osg::Vec3f& offset);
        void step(float seconds, const LimpPhysics& physics, const LimpSweep& sweep);

        /// Takes a part from where it was when the body was made to where it is now.
        osg::Matrixf getPartMatrix(std::size_t part) const;
        const std::vector<osg::Vec3f>& getPoints() const { return mPosition; }
        const std::vector<LimpPart>& getParts() const { return mParts; }
        osg::Vec3f getMiddle() const;
        osg::Vec3f getVelocity() const;
        bool isAsleep() const { return mAsleep; }

    private:
        struct Link
        {
            int mA;
            int mB;
            float mRest;
        };
        struct Frame
        {
            int mThird = -1; ///< the point that gives its roll; -1: it rolls as little as it can
            osg::Vec3f mAxis; ///< from its first point to its second, now
            osg::Quat mTurn; ///< without a third point: its turn so far
        };

        void advance(const LimpPhysics& physics, const LimpSweep& sweep);
        void follow();

        std::vector<osg::Vec3f> mStart;
        std::vector<osg::Vec3f> mPosition;
        std::vector<osg::Vec3f> mPrevious;
        std::vector<float> mRadius;
        std::vector<LimpPart> mParts;
        std::vector<Link> mLinks;
        std::vector<Frame> mFrames;
        float mAccumulator = 0.f;
        std::vector<osg::Vec3f> mSettled; ///< where it was when last it moved
        float mStill = 0.f;
        float mAge = 0.f;
        bool mAsleep = false;
    };
}

#endif
