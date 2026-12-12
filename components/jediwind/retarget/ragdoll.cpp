#include "ragdoll.hpp"

#include <osg/Quat>

#include <algorithm>
#include <cmath>
#include <string_view>

namespace Jediwind::Retarget
{
    namespace
    {
        /// Morrowind's gravity, in its units per second squared.
        constexpr float sGravity = 627.2f;
        /// Share of a point's speed it keeps each step (air and flesh).
        constexpr float sDamping = 0.995f;
        constexpr int sIterations = 6;
        constexpr int sMaxStepsPerUpdate = 12;
        /// The animation holds each point by a spring, damped so that it does not
        /// swing: at full lead this stiff (radians per second, so a point sags
        /// under its weight by gravity over its square: a third of a unit), and
        /// less by the lead, until the weight wins.
        constexpr float sLeadRate = 40.f;
        /// The animation's own speed is followed up to this (units per second).
        constexpr float sMaxGoalSpeed = 600.f;
        /// Ground rising more than this in one step of a point is a thing in
        /// the way, not ground to climb.
        constexpr float sStepHeight = 18.f;
        /// Share of its speed along the ground a resting point loses each step.
        constexpr float sFriction = 0.3f;
        /// Slower than this along the ground, a resting point stops (units per second).
        constexpr float sStickSpeed = 8.f;
        /// The body sleeps once nothing has moved faster than this for a while.
        constexpr float sSleepSpeed = 8.f;
        constexpr float sSleepSeconds = 0.5f;
        constexpr float sMaxAloneSeconds = 6.f;
        /// The shove is given over about a third of a second once the animation lets go.
        constexpr float sPushRate = 3.f;
        /// A wall counts as one when its face leans less than this from upright.
        constexpr float sFloorNormal = 0.7f;

        Matrix3x4 rotation(const osg::Quat& q)
        {
            return Matrix3x4::fromRotationTranslation(q, {});
        }

        osg::Vec3f rotate(const Matrix3x4& m, const osg::Vec3f& v)
        {
            return m.transformPoint(v) - m.translation();
        }

        void setTranslation(Matrix3x4& m, const osg::Vec3f& t)
        {
            m.at(0, 3) = t.x();
            m.at(1, 3) = t.y();
            m.at(2, 3) = t.z();
        }

        /// The rotation that takes the frame (upA, sideA) onto (upB, sideB).
        Matrix3x4 frameDelta(osg::Vec3f upA, const osg::Vec3f& sideA, osg::Vec3f upB, const osg::Vec3f& sideB)
        {
            if (upA.normalize() < 1e-4f || upB.normalize() < 1e-4f)
                return {};
            osg::Quat first;
            first.makeRotate(upA, upB);
            osg::Vec3f from = first * sideA;
            from -= upB * (from * upB);
            osg::Vec3f to = sideB - upB * (sideB * upB);
            if (from.normalize() < 1e-4f || to.normalize() < 1e-4f)
                return rotation(first);
            const float angle = std::atan2((from ^ to) * upB, from * to);
            return rotation(osg::Quat(angle, upB)) * rotation(first);
        }

        /// A bone that pointed along `before` when its parent had turned by
        /// `parent` now points along `after`: its own turn, by the shortest way.
        Matrix3x4 limbTurn(const Matrix3x4& parent, const osg::Vec3f& before, const osg::Vec3f& after)
        {
            const osg::Vec3f carried = rotate(parent, before);
            if (carried.length2() < 1e-6f || after.length2() < 1e-6f)
                return parent;
            osg::Quat arc;
            arc.makeRotate(carried, after);
            return rotation(arc) * parent;
        }
    }

    std::optional<RagdollBones> findRagdollBones(const Skeleton& target)
    {
        RagdollBones bones;
        const auto find = [&](std::string_view name, int& out) {
            const auto index = target.find(name);
            out = index ? *index : -1;
            return index.has_value();
        };
        if (!find("Bip01", bones.mTop) || !find("Bip01 Pelvis", bones.mPelvis) || !find("Bip01 Neck", bones.mNeck)
            || !find("Bip01 Head", bones.mHead))
            return std::nullopt;
        find("Bip01 Spine1", bones.mSpine1);
        find("Bip01 Spine2", bones.mSpine2);
        find("Bip01 L Clavicle", bones.mClavicles[0]);
        find("Bip01 R Clavicle", bones.mClavicles[1]);
        const std::array<std::array<std::string_view, 6>, 2> limbs{ {
            { "Bip01 L UpperArm", "Bip01 L Forearm", "Bip01 L Hand", "Bip01 L Thigh", "Bip01 L Calf", "Bip01 L Foot" },
            { "Bip01 R UpperArm", "Bip01 R Forearm", "Bip01 R Hand", "Bip01 R Thigh", "Bip01 R Calf", "Bip01 R Foot" },
        } };
        for (int side = 0; side < 2; ++side)
            for (int part = 0; part < 3; ++part)
                if (!find(limbs[side][part], bones.mArms[side][part])
                    || !find(limbs[side][part + 3], bones.mLegs[side][part]))
                    return std::nullopt;
        bones.mOrder = target.topologicalOrder();
        return bones;
    }

    Ragdoll::Ragdoll(const Skeleton& target, const RagdollBones& bones)
        : mTarget(target)
        , mBones(bones)
    {
        const auto& bind = target.mBindModel;
        mPointBone = { bones.mPelvis, bones.mNeck, bones.mHead, bones.mArms[0][0], bones.mArms[1][0],
            bones.mArms[0][1], bones.mArms[1][1], bones.mArms[0][2], bones.mArms[1][2], bones.mLegs[0][0],
            bones.mLegs[1][0], bones.mLegs[0][1], bones.mLegs[1][1], bones.mLegs[0][2], bones.mLegs[1][2] };

        // Sizes go by the height of the hips when standing.
        float size = bind[bones.mPelvis].translation().z();
        if (size <= 1.f)
            size = 65.f;
        // The head's point is the middle of the skull, a little above its joint.
        osg::Vec3f up = bind[bones.mHead].translation() - bind[bones.mNeck].translation();
        if (up.normalize() < 1e-3f)
            up.set(0.f, 0.f, 1.f);
        mPointOffset[Head]
            = bind[bones.mHead].inverse().transformPoint(bind[bones.mHead].translation() + up * (size * 0.1f));

        const std::array<float, PointCount> radius{ 0.13f, 0.13f, 0.12f, 0.08f, 0.08f, 0.06f, 0.06f, 0.05f, 0.05f,
            0.10f, 0.10f, 0.07f, 0.07f, 0.06f, 0.06f };
        // The trunk is heavy and the hands are light.
        mInverseMass = { 0.4f, 0.4f, 1.f, 0.6f, 0.6f, 1.2f, 1.2f, 2.f, 2.f, 0.6f, 0.6f, 1.f, 1.f, 1.5f, 1.5f };
        mPushShare = { 0.5f, 1.f, 1.f, 1.f, 1.f, 0.7f, 0.7f, 0.7f, 0.7f, 0.5f, 0.5f, 0.2f, 0.2f, 0.1f, 0.1f };
        std::array<osg::Vec3f, PointCount> at;
        for (int p = 0; p < PointCount; ++p)
        {
            mRadius[p] = radius[p] * size;
            at[p] = bind[mPointBone[p]].transformPoint(mPointOffset[p]);
        }
        mBindUp = at[Chest] - at[Pelvis];
        mBindSide = at[HipR] - at[HipL];

        std::array<std::array<char, PointCount>, PointCount> linked{};
        const auto link = [&](int a, int b, float min, float max, bool followsPose, float rest = 0.f) {
            mLinks.push_back({ a, b, min, max, followsPose, rest });
            linked[a][b] = linked[b][a] = 1;
        };
        // The trunk keeps the shape the animation gives it.
        const std::array<int, 6> trunk{ Pelvis, Chest, ShoulderL, ShoulderR, HipL, HipR };
        for (std::size_t i = 0; i < trunk.size(); ++i)
            for (std::size_t j = i + 1; j < trunk.size(); ++j)
                link(trunk[i], trunk[j], 1.f, 1.f, true);
        // The head nods and rolls a little on the neck.
        link(Chest, Head, 1.f, 1.f, true);
        link(Head, ShoulderL, 0.8f, 1.12f, true);
        link(Head, ShoulderR, 0.8f, 1.12f, true);
        for (int side = 0; side < 2; ++side)
        {
            const int shoulder = ShoulderL + side, elbow = ElbowL + side, hand = HandL + side;
            const int hip = HipL + side, knee = KneeL + side, foot = FootL + side;
            link(shoulder, elbow, 1.f, 1.f, true);
            link(elbow, hand, 1.f, 1.f, true);
            link(hip, knee, 1.f, 1.f, true);
            link(knee, foot, 1.f, 1.f, true);
            // Elbows and knees do not fold shut.
            link(shoulder, hand, 0.3f, -1.f, false, (at[elbow] - at[shoulder]).length() + (at[hand] - at[elbow]).length());
            link(hip, foot, 0.4f, -1.f, false, (at[knee] - at[hip]).length() + (at[foot] - at[knee]).length());
        }
        // Nothing passes through anything else of the body.
        for (int a = 0; a < PointCount; ++a)
            for (int b = a + 1; b < PointCount; ++b)
                if (!linked[a][b])
                    link(a, b, 1.f, -1.f, false,
                        std::min((mRadius[a] + mRadius[b]) * 0.7f, (at[b] - at[a]).length() * 0.9f));
    }

    void Ragdoll::reset()
    {
        mStarted = false;
        mAsleep = false;
        mPush.set(0.f, 0.f, 0.f);
    }

    void Ragdoll::wake()
    {
        mAsleep = false;
        mStill = 0.f;
        mAlone = 0.f;
    }

    void Ragdoll::targets(std::span<const Matrix3x4> local)
    {
        mModel.resize(local.size());
        for (int b : mBones.mOrder)
        {
            const int parent = mTarget.mParents[b];
            mModel[b] = parent < 0 ? local[b] : mModel[parent] * local[b];
        }
        for (int p = 0; p < PointCount; ++p)
            mGoal[p] = mModel[mPointBone[p]].transformPoint(mPointOffset[p]);
    }

    void Ragdoll::measure()
    {
        for (Link& link : mLinks)
            if (link.mFollowsPose)
                link.mRest = (mGoal[link.mB] - mGoal[link.mA]).length();
    }

    osg::Vec3f Ragdoll::forward() const
    {
        return rotate(frameDelta(mBindUp, mBindSide, mPosition[Chest] - mPosition[Pelvis],
                          mPosition[HipR] - mPosition[HipL]),
            osg::Vec3f(0.f, 1.f, 0.f));
    }

    void Ragdoll::update(std::span<Matrix3x4> local, float seconds, float lead, const World& world)
    {
        targets(local);
        lead = std::clamp(lead, 0.f, 1.f);
        if (!mStarted)
        {
            mPosition = mPrevious = mFrameStart = mGoalBefore = mGoal;
            mPlanes = {};
            measure();
            mStarted = true;
            mAccumulator = 0.f;
            wake();
        }
        else if (lead > 0.05f)
            measure();
        if (lead > 0.f)
            mAsleep = false;
        // How far the animation moves each point in one step.
        for (int p = 0; p < PointCount; ++p)
        {
            osg::Vec3f moved = seconds > 1e-5f ? (mGoal[p] - mGoalBefore[p]) * (sStepSeconds / seconds) : osg::Vec3f();
            const float most = sMaxGoalSpeed * sStepSeconds;
            if (moved.length2() > most * most)
                moved *= most / moved.length();
            mGoalStep[p] = moved;
        }
        mGoalBefore = mGoal;

        if (!mAsleep && world.mHeightAt)
        {
            mAccumulator += std::clamp(seconds, 0.f, 0.1f);
            mFrameStart = mPosition;
            int steps = 0;
            for (; mAccumulator >= sStepSeconds && steps < sMaxStepsPerUpdate; ++steps)
            {
                step(lead, world);
                mAccumulator -= sStepSeconds;
            }
            mAccumulator = std::min(mAccumulator, sStepSeconds);
            if (steps > 0)
            {
                if (world.mSweep)
                    sweep(world);
                float fastest = 0.f;
                for (int p = 0; p < PointCount; ++p)
                    fastest = std::max(fastest, (mPosition[p] - mPrevious[p]).length() / sStepSeconds);
                const float time = steps * sStepSeconds;
                if (lead > 0.f)
                    mAlone = mStill = 0.f;
                else
                {
                    mAlone += time;
                    mStill = fastest < sSleepSpeed ? mStill + time : 0.f;
                    if (mStill >= sSleepSeconds || mAlone >= sMaxAloneSeconds)
                        mAsleep = true;
                }
            }
        }
        write(local);
    }

    void Ragdoll::settle(std::span<Matrix3x4> local, float seconds, const World& world)
    {
        constexpr float frame = 1.f / 30.f;
        std::vector<Matrix3x4> scratch;
        for (float time = 0.f; time < seconds && !(mStarted && mAsleep); time += frame)
        {
            scratch.assign(local.begin(), local.end());
            update(scratch, frame, 0.f, world);
        }
        update(local, 0.f, 0.f, world);
    }

    void Ragdoll::step(float lead, const World& world)
    {
        const float h = sStepSeconds;
        const float rate = sLeadRate * lead * h;
        const float spring = std::min(1.f, rate * rate);
        const float damper = std::min(1.f, 2.f * rate);
        const float free = 1.f - lead;
        const osg::Vec3f shove = mPush * (sPushRate * free * h * h);
        mPush *= std::exp(-sPushRate * free * h);
        for (int p = 0; p < PointCount; ++p)
        {
            osg::Vec3f velocity = (mPosition[p] - mPrevious[p]) * sDamping;
            velocity += (mGoalStep[p] - velocity) * damper;
            mPrevious[p] = mPosition[p];
            mPosition[p] += velocity + shove * mPushShare[p];
            mPosition[p].z() -= sGravity * h * h;
            mPosition[p] += (mGoal[p] - mPosition[p]) * spring;
            mTouching[p] = 0;
        }

        for (int iteration = 0; iteration < sIterations; ++iteration)
        {
            for (const Link& link : mLinks)
            {
                const osg::Vec3f between = mPosition[link.mB] - mPosition[link.mA];
                const float length = between.length();
                if (length < 1e-4f)
                    continue;
                float wanted;
                if (length < link.mRest * link.mMin)
                    wanted = link.mRest * link.mMin;
                else if (link.mMax >= 0.f && length > link.mRest * link.mMax)
                    wanted = link.mRest * link.mMax;
                else
                    continue;
                const float a = mInverseMass[link.mA];
                const float b = mInverseMass[link.mB];
                const osg::Vec3f change = between * ((length - wanted) / (length * (a + b)));
                mPosition[link.mA] += change * a;
                mPosition[link.mB] -= change * b;
            }

            // Knees bend one way: a knee stays in front of the line from hip to ankle.
            const osg::Vec3f ahead = forward();
            for (int side = 0; side < 2; ++side)
            {
                const osg::Vec3f hip = mPosition[HipL + side];
                const osg::Vec3f leg = mPosition[FootL + side] - hip;
                const float length2 = leg.length2();
                if (length2 < 1.f)
                    continue;
                osg::Vec3f& knee = mPosition[KneeL + side];
                const float along = std::clamp(((knee - hip) * leg) / length2, 0.f, 1.f);
                const float bend = (knee - (hip + leg * along)) * ahead;
                if (bend < -1.f)
                    knee += ahead * (-1.f - bend);
            }

            for (int p = 0; p < PointCount; ++p)
            {
                osg::Vec3f& position = mPosition[p];
                const float radius = mRadius[p];
                if (const Plane& plane = mPlanes[p]; plane.mActive)
                {
                    const float distance = (position - plane.mPoint) * plane.mNormal - radius;
                    if (distance < 0.f)
                        position -= plane.mNormal * distance;
                }
                const float ground = world.mHeightAt(position.x(), position.y()) + radius;
                if (ground <= position.z())
                    continue;
                if (ground - position.z() > sStepHeight)
                {
                    // Something tall the point has run into from the side: it stays
                    // where it was. (Already inside it: out through the top.)
                    const osg::Vec3f& previous = mPrevious[p];
                    const float before = world.mHeightAt(previous.x(), previous.y()) + radius;
                    if (before - position.z() <= sStepHeight)
                    {
                        position.x() = previous.x();
                        position.y() = previous.y();
                        if (before > position.z())
                        {
                            position.z() = before;
                            mTouching[p] = 1;
                        }
                        continue;
                    }
                }
                position.z() = ground;
                mTouching[p] = 1;
            }
        }

        // What rests on the ground does not sink or bounce, and drags.
        for (int p = 0; p < PointCount; ++p)
        {
            if (!mTouching[p])
                continue;
            osg::Vec3f velocity = mPosition[p] - mPrevious[p];
            velocity.z() = 0.f;
            velocity *= 1.f - sFriction;
            if (velocity.length() < sStickSpeed * h)
                velocity.set(0.f, 0.f, 0.f);
            mPrevious[p] = mPosition[p] - velocity;
        }
    }

    void Ragdoll::sweep(const World& world)
    {
        for (int p = 0; p < PointCount; ++p)
        {
            Plane& plane = mPlanes[p];
            const float radius = mRadius[p];
            osg::Vec3f& position = mPosition[p];
            if (plane.mActive)
            {
                // Is the wall still beside the point?
                const auto hit = world.mSweep(position, position - plane.mNormal * (radius + 3.f));
                if (hit)
                    plane.mPoint = hit->mPoint;
                else
                    plane.mActive = false;
            }
            osg::Vec3f travel = position - mFrameStart[p];
            const float length = travel.normalize();
            if (length < 0.25f)
                continue;
            const auto hit = world.mSweep(mFrameStart[p], position + travel * radius);
            if (!hit)
                continue;
            osg::Vec3f normal = hit->mNormal;
            if (normal * travel > 0.f)
                normal = -normal;
            if (normal.z() >= sFloorNormal)
                continue; // ground: the heights have it
            plane.mActive = true;
            plane.mPoint = hit->mPoint;
            plane.mNormal = normal;
            const float distance = (position - plane.mPoint) * normal - radius;
            if (distance < 0.f)
                position -= normal * distance;
        }
    }

    void Ragdoll::write(std::span<Matrix3x4> local)
    {
        const auto& now = mPosition;
        const auto& was = mGoal;
        const Matrix3x4 pelvisTurn = frameDelta(
            was[Chest] - was[Pelvis], was[HipR] - was[HipL], now[Chest] - now[Pelvis], now[HipR] - now[HipL]);
        const Matrix3x4 chestTurn = frameDelta(was[Chest] - was[Pelvis], was[ShoulderR] - was[ShoulderL],
            now[Chest] - now[Pelvis], now[ShoulderR] - now[ShoulderL]);

        mTurn.resize(local.size());
        mHasTurn.assign(local.size(), 0);
        const auto turn = [&](int bone, const Matrix3x4& value) {
            if (bone < 0)
                return;
            mTurn[bone] = value;
            mHasTurn[bone] = 1;
        };
        turn(mBones.mSpine1, blendRigid(pelvisTurn, chestTurn, 0.5f));
        turn(mBones.mSpine2, chestTurn);
        // The neck carries the head; the shoulders stay with the chest whichever bone they hang from.
        turn(mBones.mNeck, limbTurn(chestTurn, was[Head] - was[Chest], now[Head] - now[Chest]));
        turn(mBones.mClavicles[0], chestTurn);
        turn(mBones.mClavicles[1], chestTurn);
        for (int side = 0; side < 2; ++side)
        {
            const int shoulder = ShoulderL + side, elbow = ElbowL + side, hand = HandL + side;
            const Matrix3x4 upperArm = limbTurn(chestTurn, was[elbow] - was[shoulder], now[elbow] - now[shoulder]);
            turn(mBones.mArms[side][0], upperArm);
            turn(mBones.mArms[side][1], limbTurn(upperArm, was[hand] - was[elbow], now[hand] - now[elbow]));
            const int hip = HipL + side, knee = KneeL + side, foot = FootL + side;
            const Matrix3x4 thigh = limbTurn(pelvisTurn, was[knee] - was[hip], now[knee] - now[hip]);
            turn(mBones.mLegs[side][0], thigh);
            turn(mBones.mLegs[side][1], limbTurn(thigh, was[foot] - was[knee], now[foot] - now[knee]));
        }

        mNew.resize(local.size());
        for (int b : mBones.mOrder)
        {
            const int parent = mTarget.mParents[b];
            if (b == mBones.mTop)
            {
                // The whole pose goes with the pelvis.
                mNew[b] = pelvisTurn * mModel[b];
                setTranslation(mNew[b], now[Pelvis] + rotate(pelvisTurn, mModel[b].translation() - was[Pelvis]));
            }
            else if (mHasTurn[b] && parent >= 0)
            {
                // A turned bone stays on its joint.
                const osg::Vec3f joint = mNew[parent].transformPoint(local[b].translation());
                mNew[b] = mTurn[b] * mModel[b];
                setTranslation(mNew[b], joint);
            }
            else
            {
                mNew[b] = parent < 0 ? local[b] : mNew[parent] * local[b];
                continue;
            }
            local[b] = parent < 0 ? mNew[b] : mNew[parent].inverse() * mNew[b];
        }
    }
}
