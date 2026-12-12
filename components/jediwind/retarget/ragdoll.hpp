#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_RAGDOLL_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_RAGDOLL_H

#include <components/jediwind/retarget/retargeter.hpp>

#include <osg/Matrixd>
#include <osg/Vec3f>

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <utility>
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
    /// out of the ground, off the walls and out of each other: the trunk, the
    /// head and every limb bone have a thickness. Joints resist being bent, so
    /// limbs trail and settle rather than flop. The pose is then turned to follow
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
        void push(const osg::Vec3f& velocity);
        /// A blow: what is at `at` (model space) is knocked away at `velocity`,
        /// the parts around it less the further off they are, and the rest is
        /// dragged along. While the animation leads, the blow is kept and given
        /// as it lets go; a hard one makes it let go at once.
        void strike(const osg::Vec3f& at, const osg::Vec3f& velocity);
        /// The whole body is thrown at `velocity`, turning over a little.
        void toss(const osg::Vec3f& velocity);
        /// Holds the body up by the chest at `at` (model space) for this
        /// update; the rest of it hangs. nullptr: lets go (it keeps its speed).
        void hold(const osg::Vec3f* at);
        /// The model space has moved: `change` takes its old coordinates to the
        /// new ones. The body stays where it is in the world.
        void rebase(const osg::Matrixd& change);
        /// The bones as pairs of points, for what touches the body.
        static std::span<const std::array<int, 2>> bones();
        /// Advances by `seconds` and turns `local` (the animated pose,
        /// parent-relative, one per target bone) to follow the body. `lead`:
        /// how far the animation still leads (1: the body follows it closely,
        /// only kept out of the world; 0: the body is on its own).
        void update(std::span<Matrix3x4> local, float seconds, float lead, const World& world);
        /// A death: the animation leads until it has the body toppling (the
        /// hips dropping or the trunk tipping over), or for a second at most,
        /// then lets go of it within a third of a second and the body falls
        /// the rest of the way by itself.
        void fall(std::span<Matrix3x4> local, float seconds, const World& world);
        /// How far the animation led the body in the last update.
        float getLead() const { return mLead; }
        /// The same for a body found already dead: lets it come to rest at
        /// once (up to `seconds` of falling) instead of in view.
        void settle(std::span<Matrix3x4> local, float seconds, const World& world);
        /// A body that came to rest before: it lies at rest with its points at `points`
        /// (getPoints), whatever way the pose in `local` has it, and that pose is turned to
        /// them. False (nothing done) if they are not those of a body of this size near here.
        bool lie(std::span<Matrix3x4> local, std::span<const osg::Vec3f> points);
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
        /// Two thick bones that stay apart.
        struct Pair
        {
            std::array<int, 2> mA;
            std::array<int, 2> mB;
            float mApart; ///< between their middles
            float mInPose = 0.f; ///< the same in the animated pose
            float mGiven = 1.f; ///< share of mApart left: limbs that stay jammed give way
            bool mTouching = false; ///< this step
            osg::Vec3f mNormal; ///< from B to A
            float mOnA = 0.f; ///< where they touch, along each
            float mOnB = 0.f;
        };
        /// A bone that turns in its socket only so far toward `mAxis` of the trunk.
        struct Socket
        {
            int mJoint;
            int mEnd;
            osg::Vec3f mAxis; ///< right, forward, up of the trunk
            bool mHips; ///< the trunk as the hips have it, or as the shoulders do
            float mMost; ///< share of the bone's length along the axis
            float mInPose = 0.f;
        };
        struct Plane
        {
            bool mActive = false;
            osg::Vec3f mPoint;
            osg::Vec3f mNormal;
        };

        void targets(std::span<const Matrix3x4> local);
        bool toppling() const;
        void advance(std::span<Matrix3x4> local, float seconds, float lead, const World& world);
        void measure();
        void step(float lead, const World& world);
        void sweep(const World& world);
        void keepApart(float lead);
        /// Limbs that touch do not bounce off each other, and rub.
        void dullTouches();
        /// The body's motion this step, as twice its energy.
        float motionEnergy() const;
        /// Joints and contacts only ever take motion away: what they added since `before` goes.
        void addNoSpeed(float before);
        void keepSockets(float lead);
        void stiffen(float strength, float most);
        void calm(float share);
        /// The turn of the whole body (an angle, or a rate) that has the angular momentum the
        /// points have when each moves by `motion` about the body's middle, which is returned too.
        std::pair<osg::Vec3f, osg::Vec3f> turnOf(const std::array<osg::Vec3f, PointCount>& motion) const;
        /// What the body did to itself since `before` must not set the whole of it spinning.
        void takeBackSpin(const std::array<osg::Vec3f, PointCount>& before);
        /// The trunk's right, forward and up, at the hips or the shoulders.
        static std::array<osg::Vec3f, 3> trunkAxes(const std::array<osg::Vec3f, PointCount>& points, bool hips);
        void write(std::span<Matrix3x4> local);
        osg::Vec3f forward() const;
        void give(const std::array<osg::Vec3f, PointCount>& velocity);

        const Skeleton& mTarget;
        RagdollBones mBones;
        std::array<int, PointCount> mPointBone{};
        std::array<osg::Vec3f, PointCount> mPointOffset; ///< in the bone's frame
        std::array<float, PointCount> mRadius{};
        std::array<float, PointCount> mInverseMass{};
        std::array<float, PointCount> mPushShare{};
        std::vector<Link> mLinks;
        std::vector<Pair> mPairs;
        std::vector<Socket> mSockets;
        osg::Vec3f mBindUp; ///< pelvis to neck and hip to hip at bind, where forward is +Y
        osg::Vec3f mBindSide;
        float mStandingHeight = 0.f; ///< of the hips at bind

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
        /// Each point's last floor (its z with the point on it), while it has had one.
        std::array<std::optional<float>, PointCount> mFloor;
        std::array<osg::Vec3f, PointCount> mPush; ///< speed still to be given to each point
        std::optional<osg::Vec3f> mHeldAt;
        bool mHard = false; ///< a blow that the animation does not outlast
        float mAccumulator = 0.f;
        float mStill = 0.f; ///< seconds the body has barely moved
        float mAlone = 0.f; ///< seconds without the animation's lead, on the ground
        float mAloft = 0.f; ///< the same with nothing of it touching the ground
        float mLimp = 0.f; ///< the same, not begun again by a blow: the limbs go slack
        float mFalling = 0.f; ///< seconds since fall() began
        float mLetGo = -1.f; ///< seconds since the animation began to let go; below 0: it leads
        float mLead = 1.f;
        bool mStarted = false;
        bool mAsleep = false;
    };
}

#endif
