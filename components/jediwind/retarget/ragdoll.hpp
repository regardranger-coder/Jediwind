#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_RAGDOLL_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_RAGDOLL_H

#include <components/jediwind/retarget/retargeter.hpp>

#include <osg/Vec3f>

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace Jediwind::Retarget
{
    /// Bones of the target skeleton the ragdoll reads and turns, found by
    /// Morrowind's names.
    struct RagdollBones
    {
        int mTop = -1; ///< moved as a whole (Bip01)
        int mPelvis = -1;
        int mSpine1 = -1; ///< optional: takes half of the chest's turn
        int mSpine2 = -1; ///< optional: takes the chest's turn
        int mNeck = -1;
        int mHead = -1;
        std::array<int, 2> mClavicles{ -1, -1 }; ///< optional
        std::array<std::array<int, 3>, 2> mArms{}; ///< left, right: upper arm, forearm, hand
        std::array<std::array<int, 3>, 2> mLegs{}; ///< left, right: thigh, calf, foot
        std::vector<int> mOrder; ///< parents before children
    };
    std::optional<RagdollBones> findRagdollBones(const Skeleton& target);

    /// A body that falls by itself, mixed with the animation it dies with
    /// (Jediwind's own method; Jedi Academy has the idea behind its
    /// `broadsword` switch).
    ///
    /// The body is fifteen points at the joints (pelvis, hips, knees, ankles,
    /// base of the neck, head, shoulders, elbows, wrists), held together by
    /// the lengths between them in the animated pose. Each step the points
    /// fall, are held to where the animation has them by a damped spring as
    /// stiff as the animation still leads, keep their lengths and joint limits, and stay
    /// out of the ground and off the walls. The pose is then turned to follow
    /// the points: the trunk as a whole, each limb bone along its two points.
    /// So the animation's own motion carries into the fall, and the body ends
    /// where the ground and the walls let it, limbs settled on what is there.
    ///
    /// Everything is in the target skeleton's model space (+Z up, the ground
    /// the animation was made for at z = 0).
    class Ragdoll
    {
    public:
        enum Point
        {
            Pelvis,
            Chest,
            Head,
            ShoulderL,
            ShoulderR,
            ElbowL,
            ElbowR,
            HandL,
            HandR,
            HipL,
            HipR,
            KneeL,
            KneeR,
            FootL,
            FootR,
            PointCount
        };

        struct Contact
        {
            osg::Vec3f mPoint;
            osg::Vec3f mNormal; ///< unit, away from the surface
        };
        struct World
        {
            /// Height of the ground at (x, y).
            std::function<float(float x, float y)> mHeightAt;
            /// What a point moving from `from` to `to` runs into (walls); may be empty.
            std::function<std::optional<Contact>(const osg::Vec3f& from, const osg::Vec3f& to)> mSweep;
        };

        static constexpr float sStepSeconds = 1.f / 120.f;

        Ragdoll(const Skeleton& target, const RagdollBones& bones);

        /// Back to not started: the next update starts from the animated pose.
        void reset();
        bool isStarted() const { return mStarted; }
        /// A shove (units per second) that carries the body as the animation
        /// lets go of it, the upper body more than the legs; it dies away.
        void push(const osg::Vec3f& velocity) { mPush = velocity; }
        /// Advances by `seconds` and turns `local` (the animated pose,
        /// parent-relative, one per target bone) to follow the body. `lead`:
        /// how far the animation still leads (1: the body follows it closely,
        /// only kept out of the world; 0: the body is on its own).
        void update(std::span<Matrix3x4> local, float seconds, float lead, const World& world);
        /// The same for a body found already dead: lets it come to rest at
        /// once (up to `seconds` of falling) instead of in view.
        void settle(std::span<Matrix3x4> local, float seconds, const World& world);
        /// At rest: update only turns the pose, until wake().
        bool isAsleep() const { return mAsleep; }
        void wake();

        std::span<const osg::Vec3f> getPoints() const { return mPosition; }
        float getRadius(int point) const { return mRadius[point]; }

    private:
        struct Link
        {
            int mA;
            int mB;
            float mMin; ///< as a share of mRest
            float mMax; ///< the same; below 0: no upper limit
            bool mFollowsPose; ///< mRest is the distance in the animated pose
            float mRest = 0.f;
        };
        struct Plane
        {
            bool mActive = false;
            osg::Vec3f mPoint;
            osg::Vec3f mNormal;
        };

        void targets(std::span<const Matrix3x4> local);
        void measure();
        void step(float lead, const World& world);
        void sweep(const World& world);
        void write(std::span<Matrix3x4> local);
        osg::Vec3f forward() const;

        const Skeleton& mTarget;
        RagdollBones mBones;
        std::array<int, PointCount> mPointBone{};
        std::array<osg::Vec3f, PointCount> mPointOffset; ///< in the bone's frame
        std::array<float, PointCount> mRadius{};
        std::array<float, PointCount> mInverseMass{};
        std::array<float, PointCount> mPushShare{};
        std::vector<Link> mLinks;
        osg::Vec3f mBindUp; ///< pelvis to neck and hip to hip at bind, where forward is +Y
        osg::Vec3f mBindSide;

        std::vector<Matrix3x4> mModel; ///< the animated pose, model space
        std::vector<Matrix3x4> mNew; ///< the pose written, model space
        std::vector<Matrix3x4> mTurn; ///< per bone: its turn from the animated pose
        std::vector<char> mHasTurn;
        std::array<osg::Vec3f, PointCount> mGoal; ///< where the animation has the points
        std::array<osg::Vec3f, PointCount> mGoalBefore; ///< the same, an update ago
        std::array<osg::Vec3f, PointCount> mGoalStep; ///< how far the animation moves them in one step
        std::array<osg::Vec3f, PointCount> mPosition;
        std::array<osg::Vec3f, PointCount> mPrevious;
        std::array<osg::Vec3f, PointCount> mFrameStart;
        std::array<Plane, PointCount> mPlanes;
        std::array<char, PointCount> mTouching{};
        osg::Vec3f mPush;
        float mAccumulator = 0.f;
        float mStill = 0.f; ///< seconds the body has barely moved
        float mAlone = 0.f; ///< seconds without the animation's lead
        bool mStarted = false;
        bool mAsleep = false;
    };
}

#endif
