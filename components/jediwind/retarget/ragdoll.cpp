#include "ragdoll.hpp"

#include <osg/Quat>

#include <components/jediwind/combat/bladeclash.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>

namespace Jediwind::Retarget
{
    namespace
    {
        /// Morrowind's gravity, in its units per second squared.
        constexpr float sGravity = 627.2f;
        /// Share of a point's speed it keeps each step (air and flesh).
        constexpr float sDamping = 0.995f;
        constexpr int sIterations = 10;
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
        /// So is ground that rises more than this for each unit along it.
        constexpr float sSteepest = 1.5f;
        /// (Steeper than this it is a step between two heights, and has no slope to go by.)
        constexpr float sSheer = 30.f;
        /// Ground that turns out higher than it was lifts a point by this much each step.
        constexpr float sLift = 1.5f;
        /// Along the ground a resting point loses this much speed each step
        /// (units per second: about two thirds of its weight), and at least this share.
        constexpr float sDrag = 3.5f;
        constexpr float sDragShare = 0.04f;
        /// Slower than this along the ground, a resting point stops (units per second).
        constexpr float sStickSpeed = 12.f;
        /// The body sleeps once nothing has moved faster than this for a while.
        constexpr float sSleepSpeed = 14.f;
        constexpr float sSleepSeconds = 0.5f;
        constexpr float sMaxAloneSeconds = 6.f;
        /// (Not in the air, unless it has been falling for this long.)
        constexpr float sMaxFallSeconds = 30.f;
        /// No part of the body goes faster than this (units per second).
        constexpr float sMaxSpeed = 1100.f;
        /// The animation has the body toppling once the hips are below this
        /// share of their standing height, or the trunk leans more than this
        /// far over (cosine from upright).
        constexpr float sTopplingHeight = 0.85f;
        constexpr float sTopplingUpright = 0.82f;
        /// It leads at least this long (the blow is seen to land) and at most
        /// this long (a drawn-out stagger is cut short), then lets go over this long.
        constexpr float sLeadAtLeast = 0.1f;
        constexpr float sLeadAtMost = 1.f;
        constexpr float sLetGoSeconds = 0.3f;
        /// A shove or blow is given over about a sixth of a second once the animation lets go.
        constexpr float sPushRate = 6.f;
        /// A blow spreads this far (share of the hips' standing height).
        constexpr float sStrikeSpread = 0.25f;
        /// A blow this fast (units per second) ends the animation's lead at once.
        constexpr float sHardBlow = 300.f;
        /// A held body is drawn to its place at this rate, and no faster than this.
        constexpr float sHoldRate = 7.f;
        constexpr float sMaxHoldSpeed = 500.f;
        /// Share of the way to its place in the animated pose a limb is drawn each
        /// step, as the body lets go and once it has gone slack, over this long.
        constexpr float sStiff = 0.010f;
        constexpr float sSlack = 0.0015f;
        constexpr float sSlackSeconds = 1.5f;
        /// Once slack, that is never stronger than this share of the limb's weight: it
        /// holds nothing up.
        constexpr float sSlackWeight = 0.3f;
        /// Share of their motion along each other that touching limbs lose each step.
        constexpr float sRub = 0.2f;
        /// Limbs still this much closer than they should be after a step are jammed, and give
        /// way by this share a step, down to that share of their thickness.
        constexpr float sJammed = 0.95f;
        constexpr float sGiveWay = 0.004f;
        constexpr float sGiveMost = 0.6f;
        /// Share of its turning a body on the ground loses each step.
        constexpr float sRollDrag = 0.05f;
        /// Share of its motion against the rest of the body a point loses each step.
        constexpr float sCalm = 0.05f;
        /// A wall counts as one when its face leans less than this from upright.
        constexpr float sFloorNormal = 0.7f;
        /// A face looking down more than this may be the underside of the ground.
        constexpr float sBeneath = 0.2f;
        /// A body at rest sitting up, its chest over this share of the hips' standing height,
        /// is tipped onto its back (units per second).
        constexpr float sSittingHeight = 0.6f;
        constexpr float sTip = 120.f;
        /// A body that is put back where it lay is this near its actor (share of the hips'
        /// standing height), or it was another place.
        constexpr float sLiesWithin = 5.f;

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
        mStandingHeight = size;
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
            link(shoulder, hand, 0.55f, -1.f, false, (at[elbow] - at[shoulder]).length() + (at[hand] - at[elbow]).length());
            link(hip, foot, 0.6f, -1.f, false, (at[knee] - at[hip]).length() + (at[foot] - at[knee]).length());
        }
        // Nothing passes through anything else of the body.
        for (int a = 0; a < PointCount; ++a)
            for (int b = a + 1; b < PointCount; ++b)
                if (!linked[a][b])
                    link(a, b, 1.f, -1.f, false,
                        std::min((mRadius[a] + mRadius[b]) * 0.7f, (at[b] - at[a]).length() * 0.9f));

        // The bones are thick: limbs lie against the body and each other, not in them.
        // (No further apart than they are standing.)
        struct Thick
        {
            std::array<int, 2> mEnds;
            float mRadius;
        };
        const auto apart = [&](const Thick& a, const Thick& b) {
            const float standing = Combat::segmentDistance(
                { at[a.mEnds[0]], at[a.mEnds[1]] }, { at[b.mEnds[0]], at[b.mEnds[1]] });
            mPairs.push_back({ a.mEnds, b.mEnds, std::min((a.mRadius + b.mRadius) * size, standing) });
        };
        const Thick spine{ { Pelvis, Chest }, 0.15f };
        const Thick shoulders{ { ShoulderL, ShoulderR }, 0.11f };
        const Thick hips{ { HipL, HipR }, 0.13f };
        const Thick head{ { Chest, Head }, 0.12f };
        const std::array<Thick, 2> upperArms{ { { { ShoulderL, ElbowL }, 0.07f }, { { ShoulderR, ElbowR }, 0.07f } } };
        const std::array<Thick, 2> forearms{ { { { ElbowL, HandL }, 0.06f }, { { ElbowR, HandR }, 0.06f } } };
        const std::array<Thick, 2> thighs{ { { { HipL, KneeL }, 0.10f }, { { HipR, KneeR }, 0.10f } } };
        const std::array<Thick, 2> calves{ { { { KneeL, FootL }, 0.07f }, { { KneeR, FootR }, 0.07f } } };
        for (int side = 0; side < 2; ++side)
        {
            for (const Thick& part : { spine, shoulders, hips, head, thighs[0], thighs[1], calves[0], calves[1] })
                apart(forearms[side], part);
            apart(forearms[side], upperArms[1 - side]);
            apart(upperArms[side], spine);
            apart(upperArms[side], head);
            for (const Thick& part : { spine, shoulders, hips, head, thighs[1 - side] })
                apart(calves[side], part);
        }
        apart(forearms[0], forearms[1]);
        apart(thighs[0], thighs[1]);
        apart(calves[0], calves[1]);

        // How far thighs and upper arms turn in their sockets.
        for (int side = 0; side < 2; ++side)
        {
            const float out = side == 0 ? -1.f : 1.f;
            const int hip = HipL + side, knee = KneeL + side, shoulder = ShoulderL + side, elbow = ElbowL + side;
            mSockets.push_back({ hip, knee, osg::Vec3f(0.f, 0.f, 1.f), true, 0.1f }); // up to the belly
            mSockets.push_back({ hip, knee, osg::Vec3f(0.f, -1.f, 0.f), true, 0.3f }); // back
            mSockets.push_back({ hip, knee, osg::Vec3f(out, 0.f, 0.f), true, 0.65f }); // apart
            mSockets.push_back({ hip, knee, osg::Vec3f(-out, 0.f, 0.f), true, 0.2f }); // across
            mSockets.push_back({ shoulder, elbow, osg::Vec3f(0.f, -1.f, 0.f), false, 0.5f }); // back
            mSockets.push_back({ shoulder, elbow, osg::Vec3f(-out, 0.f, 0.f), false, 0.4f }); // across
        }
    }

    std::array<osg::Vec3f, 3> Ragdoll::trunkAxes(const std::array<osg::Vec3f, PointCount>& points, bool hips)
    {
        osg::Vec3f up = points[Chest] - points[Pelvis];
        up.normalize();
        osg::Vec3f right = hips ? points[HipR] - points[HipL] : points[ShoulderR] - points[ShoulderL];
        right -= up * (right * up);
        right.normalize();
        return { right, up ^ right, up };
    }

    void Ragdoll::keepApart(float lead)
    {
        for (Pair& pair : mPairs)
        {
            // The animation may cross them; they part as it lets go.
            const float apart = pair.mApart * pair.mGiven;
            const float wanted = apart + (std::min(apart, pair.mInPose) - apart) * lead;
            osg::Vec3f& a0 = mPosition[pair.mA[0]];
            osg::Vec3f& a1 = mPosition[pair.mA[1]];
            osg::Vec3f& b0 = mPosition[pair.mB[0]];
            osg::Vec3f& b1 = mPosition[pair.mB[1]];
            osg::Vec3f onA;
            osg::Vec3f onB;
            const float distance = Combat::segmentDistance({ a0, a1 }, { b0, b1 }, &onA, &onB);
            if (distance >= wanted || distance < 1e-3f)
                continue;
            const auto share = [](const osg::Vec3f& from, const osg::Vec3f& to, const osg::Vec3f& at) {
                const osg::Vec3f along = to - from;
                return std::clamp(((at - from) * along) / std::max(along.length2(), 1e-4f), 0.f, 1.f);
            };
            const float s = share(a0, a1, onA);
            const float t = share(b0, b1, onB);
            const std::array<float, 4> weight{ 1.f - s, s, 1.f - t, t };
            const std::array<float, 4> inverse{ mInverseMass[pair.mA[0]], mInverseMass[pair.mA[1]],
                mInverseMass[pair.mB[0]], mInverseMass[pair.mB[1]] };
            float total = 0.f;
            for (int i = 0; i < 4; ++i)
                total += inverse[i] * weight[i] * weight[i];
            if (total < 1e-5f)
                continue;
            const osg::Vec3f push = (onA - onB) * ((wanted - distance) / (distance * total));
            a0 += push * (inverse[0] * weight[0]);
            a1 += push * (inverse[1] * weight[1]);
            b0 -= push * (inverse[2] * weight[2]);
            b1 -= push * (inverse[3] * weight[3]);
            pair.mTouching = true;
            pair.mNormal = (onA - onB) / distance;
            pair.mOnA = s;
            pair.mOnB = t;
        }
    }

    void Ragdoll::dullTouches()
    {
        for (Pair& pair : mPairs)
        {
            if (!std::exchange(pair.mTouching, false))
                continue;
            const std::array<int, 4> points{ pair.mA[0], pair.mA[1], pair.mB[0], pair.mB[1] };
            const std::array<float, 4> weight{ 1.f - pair.mOnA, pair.mOnA, pair.mOnB - 1.f, -pair.mOnB };
            osg::Vec3f parting;
            float total = 0.f;
            for (int i = 0; i < 4; ++i)
            {
                parting += (mPosition[points[i]] - mPrevious[points[i]]) * weight[i];
                total += mInverseMass[points[i]] * weight[i] * weight[i];
            }
            if (total < 1e-5f)
                continue;
            if (Combat::segmentDistance({ mPosition[points[0]], mPosition[points[1]] },
                    { mPosition[points[2]], mPosition[points[3]] })
                < pair.mApart * pair.mGiven * sJammed)
                pair.mGiven = std::max(pair.mGiven - sGiveWay, sGiveMost);
            const float apart = parting * pair.mNormal;
            const osg::Vec3f along = parting - pair.mNormal * apart;
            const osg::Vec3f taken = (pair.mNormal * std::max(apart, 0.f) + along * sRub) / total;
            for (int i = 0; i < 4; ++i)
                mPrevious[points[i]] += taken * (mInverseMass[points[i]] * weight[i]);
        }
    }

    void Ragdoll::keepSockets(float lead)
    {
        const std::array<std::array<osg::Vec3f, 3>, 2> axes{ trunkAxes(mPosition, false), trunkAxes(mPosition, true) };
        const std::array<osg::Vec3f, PointCount> before = mPosition;
        bool turned = false;
        for (const Socket& socket : mSockets)
        {
            const auto& [right, ahead, up] = axes[socket.mHips ? 1 : 0];
            const osg::Vec3f axis = right * socket.mAxis.x() + ahead * socket.mAxis.y() + up * socket.mAxis.z();
            const osg::Vec3f bone = mPosition[socket.mEnd] - mPosition[socket.mJoint];
            const float most = socket.mMost + (std::max(socket.mMost, socket.mInPose) - socket.mMost) * lead;
            const float over = bone * axis - most * bone.length();
            if (over <= 0.f)
                continue;
            turned = true;
            const float a = mInverseMass[socket.mJoint];
            const float b = mInverseMass[socket.mEnd];
            mPosition[socket.mJoint] += axis * (over * a / (a + b));
            mPosition[socket.mEnd] -= axis * (over * b / (a + b));
        }
        if (turned)
            takeBackSpin(before);
    }

    void Ragdoll::stiffen(float strength, float most)
    {
        // Each limb bone is drawn to where the pose has it from its joint, as the trunk has turned.
        const std::array<osg::Vec3f, PointCount> before = mPosition;
        const auto& now = mPosition;
        const auto& was = mGoal;
        const Matrix3x4 hipsTurn = frameDelta(
            was[Chest] - was[Pelvis], was[HipR] - was[HipL], now[Chest] - now[Pelvis], now[HipR] - now[HipL]);
        const Matrix3x4 chestTurn = frameDelta(was[Chest] - was[Pelvis], was[ShoulderR] - was[ShoulderL],
            now[Chest] - now[Pelvis], now[ShoulderR] - now[ShoulderL]);
        const auto draw = [&](const Matrix3x4& turn, int joint, int end) {
            const osg::Vec3f place = mPosition[joint] + rotate(turn, was[end] - was[joint]);
            osg::Vec3f change = (place - mPosition[end]) * strength;
            if (const float length = change.length(); length > most)
                change *= most / length;
            const float a = mInverseMass[joint];
            const float b = mInverseMass[end];
            mPosition[end] += change * (b / (a + b));
            mPosition[joint] -= change * (a / (a + b));
        };
        for (int side = 0; side < 2; ++side)
        {
            const int shoulder = ShoulderL + side, elbow = ElbowL + side, hand = HandL + side;
            const int hip = HipL + side, knee = KneeL + side, foot = FootL + side;
            const Matrix3x4 arm = limbTurn(chestTurn, was[elbow] - was[shoulder], now[elbow] - now[shoulder]);
            const Matrix3x4 thigh = limbTurn(hipsTurn, was[knee] - was[hip], now[knee] - now[hip]);
            draw(arm, elbow, hand);
            draw(thigh, knee, foot);
            draw(chestTurn, shoulder, elbow);
            draw(hipsTurn, hip, knee);
        }
        takeBackSpin(before);
    }

    void Ragdoll::calm(float share)
    {
        // The body's motion as one rigid thing is kept; what its parts do against that is damped.
        std::array<osg::Vec3f, PointCount> motion;
        osg::Vec3f drift;
        float mass = 0.f;
        for (int p = 0; p < PointCount; ++p)
        {
            motion[p] = mPosition[p] - mPrevious[p];
            drift += motion[p] / mInverseMass[p];
            mass += 1.f / mInverseMass[p];
        }
        drift /= mass;
        const auto [turn, centre] = turnOf(motion);
        // Lying on several points, it does not roll on like a log.
        const auto resting = std::count(mTouching.begin(), mTouching.end(), char(1));
        const float roll = resting >= 4 ? sRollDrag : 0.f;
        for (int p = 0; p < PointCount; ++p)
        {
            const osg::Vec3f turning = turn ^ (mPosition[p] - centre);
            mPrevious[p] -= (drift + turning - motion[p]) * share - turning * roll;
        }
    }

    float Ragdoll::motionEnergy() const
    {
        float energy = 0.f;
        for (int p = 0; p < PointCount; ++p)
            energy += (mPosition[p] - mPrevious[p]).length2() / mInverseMass[p];
        return energy;
    }

    void Ragdoll::addNoSpeed(float before)
    {
        const float now = motionEnergy();
        if (now <= before || now < 1e-8f)
            return;
        const float share = std::sqrt(before / now);
        for (int p = 0; p < PointCount; ++p)
            mPrevious[p] = mPosition[p] - (mPosition[p] - mPrevious[p]) * share;
    }

    void Ragdoll::takeBackSpin(const std::array<osg::Vec3f, PointCount>& before)
    {
        std::array<osg::Vec3f, PointCount> motion;
        for (int p = 0; p < PointCount; ++p)
            motion[p] = mPosition[p] - before[p];
        const auto [turn, centre] = turnOf(motion);
        for (int p = 0; p < PointCount; ++p)
            mPosition[p] -= turn ^ (mPosition[p] - centre);
    }

    std::pair<osg::Vec3f, osg::Vec3f> Ragdoll::turnOf(const std::array<osg::Vec3f, PointCount>& motion) const
    {
        osg::Vec3f centre;
        float mass = 0.f;
        for (int p = 0; p < PointCount; ++p)
        {
            centre += mPosition[p] / mInverseMass[p];
            mass += 1.f / mInverseMass[p];
        }
        centre /= mass;
        osg::Vec3f spin;
        float xx = 0.f, yy = 0.f, zz = 0.f, xy = 0.f, xz = 0.f, yz = 0.f;
        for (int p = 0; p < PointCount; ++p)
        {
            const float m = 1.f / mInverseMass[p];
            const osg::Vec3f arm = mPosition[p] - centre;
            spin += (arm ^ motion[p]) * m;
            xx += m * (arm.y() * arm.y() + arm.z() * arm.z());
            yy += m * (arm.x() * arm.x() + arm.z() * arm.z());
            zz += m * (arm.x() * arm.x() + arm.y() * arm.y());
            xy -= m * arm.x() * arm.y();
            xz -= m * arm.x() * arm.z();
            yz -= m * arm.y() * arm.z();
        }
        // Solve inertia * turn = spin (symmetric, by cofactors).
        const osg::Vec3f a(yy * zz - yz * yz, xz * yz - xy * zz, xy * yz - xz * yy);
        const osg::Vec3f b(a.y(), xx * zz - xz * xz, xy * xz - xx * yz);
        const osg::Vec3f c(a.z(), b.z(), xx * yy - xy * xy);
        const float determinant = xx * a.x() + xy * a.y() + xz * a.z();
        if (std::abs(determinant) < 1e-3f)
            return { osg::Vec3f(), centre };
        return { osg::Vec3f(a * spin, b * spin, c * spin) / determinant, centre };
    }

    void Ragdoll::reset()
    {
        mStarted = false;
        mAsleep = false;
        mFalling = 0.f;
        mLetGo = -1.f;
        mLead = 1.f;
        mPush = {};
        mHeldAt.reset();
        mHard = false;
        mLimp = 0.f;
        for (Pair& pair : mPairs)
            pair.mGiven = 1.f;
    }

    std::span<const std::array<int, 2>> Ragdoll::bones()
    {
        static constexpr std::array<std::array<int, 2>, 10> sBones{ { { Pelvis, Chest }, { Chest, Head },
            { ShoulderL, ElbowL }, { ShoulderR, ElbowR }, { ElbowL, HandL }, { ElbowR, HandR }, { HipL, KneeL },
            { HipR, KneeR }, { KneeL, FootL }, { KneeR, FootR } } };
        return sBones;
    }

    void Ragdoll::give(const std::array<osg::Vec3f, PointCount>& velocity)
    {
        const bool alone = mStarted && mLead <= 0.f;
        for (int p = 0; p < PointCount; ++p)
            if (alone)
                mPrevious[p] -= velocity[p] * sStepSeconds;
            else
                mPush[p] += velocity[p];
        for (Pair& pair : mPairs)
            pair.mGiven = 1.f;
        wake();
    }

    void Ragdoll::push(const osg::Vec3f& velocity)
    {
        std::array<osg::Vec3f, PointCount> each;
        for (int p = 0; p < PointCount; ++p)
            each[p] = velocity * mPushShare[p];
        give(each);
    }

    void Ragdoll::strike(const osg::Vec3f& at, const osg::Vec3f& velocity)
    {
        // Before the body has started it stands at bind, near enough.
        std::array<osg::Vec3f, PointCount> where = mPosition;
        if (!mStarted)
            for (int p = 0; p < PointCount; ++p)
                where[p] = mTarget.mBindModel[mPointBone[p]].transformPoint(mPointOffset[p]);
        float nearest = std::numeric_limits<float>::max();
        for (const osg::Vec3f& point : where)
            nearest = std::min(nearest, (point - at).length2());
        const float spread = mStandingHeight * sStrikeSpread;
        std::array<osg::Vec3f, PointCount> each;
        for (int p = 0; p < PointCount; ++p)
            each[p] = velocity * std::exp((nearest - (where[p] - at).length2()) / (2.f * spread * spread));
        mHard = mHard || velocity.length() >= sHardBlow;
        give(each);
    }

    void Ragdoll::toss(const osg::Vec3f& velocity)
    {
        std::array<osg::Vec3f, PointCount> each;
        for (int p = 0; p < PointCount; ++p)
            each[p] = velocity * (0.85f + 0.15f * mPushShare[p]);
        mHard = mHard || velocity.length() >= sHardBlow;
        give(each);
    }

    void Ragdoll::hold(const osg::Vec3f* at)
    {
        if (at != nullptr)
        {
            mHeldAt = *at;
            mHard = true;
            wake();
        }
        else
            mHeldAt.reset();
    }

    void Ragdoll::rebase(const osg::Matrixd& change)
    {
        if (!mStarted)
            return;
        const auto move = [&](osg::Vec3f& v) { v = osg::Vec3f(osg::Vec3d(v) * change); };
        for (int p = 0; p < PointCount; ++p)
        {
            const osg::Vec3f at = mPosition[p];
            move(mPosition[p]);
            move(mPrevious[p]);
            move(mFrameStart[p]);
            move(mGoalBefore[p]);
            mPush[p] = osg::Vec3f(osg::Matrixd::transform3x3(osg::Vec3d(mPush[p]), change));
            if (mFloor[p])
            {
                osg::Vec3f floor(at.x(), at.y(), *mFloor[p]);
                move(floor);
                mFloor[p] = floor.z();
            }
            move(mPlanes[p].mPoint);
            mPlanes[p].mNormal = osg::Vec3f(osg::Matrixd::transform3x3(osg::Vec3d(mPlanes[p].mNormal), change));
            mPlanes[p].mNormal.normalize();
        }
    }

    void Ragdoll::wake()
    {
        mAsleep = false;
        mStill = 0.f;
        mAlone = 0.f;
        mAloft = 0.f;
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
        for (Pair& pair : mPairs)
            pair.mInPose = Combat::segmentDistance(
                { mGoal[pair.mA[0]], mGoal[pair.mA[1]] }, { mGoal[pair.mB[0]], mGoal[pair.mB[1]] });
        const std::array<std::array<osg::Vec3f, 3>, 2> axes{ trunkAxes(mGoal, false), trunkAxes(mGoal, true) };
        for (Socket& socket : mSockets)
        {
            const auto& [right, ahead, up] = axes[socket.mHips ? 1 : 0];
            osg::Vec3f bone = mGoal[socket.mEnd] - mGoal[socket.mJoint];
            bone.normalize();
            socket.mInPose
                = bone * (right * socket.mAxis.x() + ahead * socket.mAxis.y() + up * socket.mAxis.z());
        }
    }

    osg::Vec3f Ragdoll::forward() const
    {
        return rotate(frameDelta(mBindUp, mBindSide, mPosition[Chest] - mPosition[Pelvis],
                          mPosition[HipR] - mPosition[HipL]),
            osg::Vec3f(0.f, 1.f, 0.f));
    }

    bool Ragdoll::toppling() const
    {
        osg::Vec3f trunk = mGoal[Chest] - mGoal[Pelvis];
        trunk.normalize();
        return mGoal[Pelvis].z() < mStandingHeight * sTopplingHeight || trunk.z() < sTopplingUpright;
    }

    void Ragdoll::fall(std::span<Matrix3x4> local, float seconds, const World& world)
    {
        targets(local);
        mFalling += seconds;
        if (mLetGo >= 0.f)
            mLetGo += seconds;
        else if (mHard || mFalling >= sLeadAtMost || (mFalling >= sLeadAtLeast && toppling()))
            mLetGo = 0.f;
        const float t = std::clamp(mLetGo / sLetGoSeconds, 0.f, 1.f);
        advance(local, seconds, 1.f - t * t * (3.f - 2.f * t), world);
    }

    void Ragdoll::update(std::span<Matrix3x4> local, float seconds, float lead, const World& world)
    {
        targets(local);
        advance(local, seconds, lead, world);
    }

    void Ragdoll::advance(std::span<Matrix3x4> local, float seconds, float lead, const World& world)
    {
        lead = mLead = std::clamp(lead, 0.f, 1.f);
        if (!mStarted)
        {
            mPosition = mPrevious = mFrameStart = mGoalBefore = mGoal;
            mPlanes = {};
            mFloor = {};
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
                    // (Its time to settle runs only while something of it touches the ground.)
                    const bool resting = std::count(mTouching.begin(), mTouching.end(), char(1)) > 0;
                    (resting ? mAlone : mAloft) += time;
                    mStill = fastest < sSleepSpeed ? mStill + time : 0.f;
                    if (mAlone >= sMaxAloneSeconds || mAloft >= sMaxFallSeconds)
                        mAsleep = true;
                    else if (mStill >= sSleepSeconds)
                    {
                        const osg::Vec3f& chest = mPosition[Chest];
                        // Away from its knees: the other way its hips hold it up.
                        osg::Vec3f lean = mPosition[Pelvis] - (mPosition[KneeL] + mPosition[KneeR]) * 0.5f;
                        lean.z() = 0.f;
                        if (chest.z() - world.mHeightAt(chest.x(), chest.y()) > mStandingHeight * sSittingHeight
                            && lean.normalize() > 1e-3f)
                        {
                            // (The arms as well: it may be propped up on them.)
                            for (const int p : { Chest, Head, ShoulderL, ShoulderR, ElbowL, ElbowR, HandL, HandR })
                                mPrevious[p] -= lean * (sTip * sStepSeconds);
                            mStill = 0.f;
                        }
                        else
                            mAsleep = true;
                    }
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
        mLetGo = sLetGoSeconds; // the animation does not take it up again
    }

    bool Ragdoll::lie(std::span<Matrix3x4> local, std::span<const osg::Vec3f> points)
    {
        if (points.size() != PointCount)
            return false;
        for (const osg::Vec3f& point : points)
            if (!point.valid() || point.length() > mStandingHeight * sLiesWithin)
                return false;
        const float trunk = (points[Chest] - points[Pelvis]).length();
        targets(local);
        const float posed = (mGoal[Chest] - mGoal[Pelvis]).length();
        if (trunk < posed * 0.5f || trunk > posed * 2.f)
            return false;
        measure();
        std::copy(points.begin(), points.end(), mPosition.begin());
        mPrevious = mFrameStart = mPosition;
        mGoalBefore = mGoal;
        mPlanes = {};
        mFloor = {};
        mAccumulator = 0.f;
        mStarted = true;
        wake();
        mAsleep = true;
        mLead = 0.f;
        mLetGo = sLetGoSeconds;
        mLimp = sSlackSeconds;
        write(local);
        return true;
    }

    void Ragdoll::step(float lead, const World& world)
    {
        const float h = sStepSeconds;
        const float rate = sLeadRate * lead * h;
        const float spring = std::min(1.f, rate * rate);
        const float damper = std::min(1.f, 2.f * rate);
        const float free = 1.f - lead;
        const float given = 1.f - std::exp(-sPushRate * free * h);
        if (free > 0.f)
        {
            if (lead <= 0.f)
                mLimp += h;
            const float slack = std::min(1.f, mLimp / sSlackSeconds);
            calm(sCalm * free);
            // (Until it is slack the limit opens up to four times its weight.)
            const float weight = 4.f + (sSlackWeight - 4.f) * slack;
            stiffen((sStiff + (sSlack - sStiff) * slack) * free, weight * sGravity * h * h);
        }
        for (int p = 0; p < PointCount; ++p)
        {
            osg::Vec3f velocity = (mPosition[p] - mPrevious[p]) * sDamping;
            velocity += (mGoalStep[p] - velocity) * damper + mPush[p] * (given * h);
            mPush[p] *= 1.f - given;
            if (p == Chest && mHeldAt)
            {
                osg::Vec3f pull = (*mHeldAt - mPosition[p]) * sHoldRate;
                if (const float speed = pull.length(); speed > sMaxHoldSpeed)
                    pull *= sMaxHoldSpeed / speed;
                velocity = pull * h;
                velocity.z() += sGravity * h * h;
            }
            if (const float length = velocity.length(); length > sMaxSpeed * h)
                velocity *= sMaxSpeed * h / length;
            mPrevious[p] = mPosition[p];
            mPosition[p] += velocity;
            mPosition[p].z() -= sGravity * h * h;
            mPosition[p] += (mGoal[p] - mPosition[p]) * spring;
            mTouching[p] = 0;
        }

        const float energy = motionEnergy();
        for (int iteration = 0; iteration < sIterations; ++iteration)
        {
            for (const Link& link : mLinks)
            {
                const osg::Vec3f between = mPosition[link.mB] - mPosition[link.mA];
                const float length = between.length();
                if (length < 1e-4f)
                    continue;
                float wanted;
                float least = link.mRest * link.mMin;
                if (link.mMax < 0.f && lead > 0.f)
                    // The animation may fold it further; it opens as the animation lets go.
                    least += (std::min(least, (mGoal[link.mB] - mGoal[link.mA]).length()) - least) * lead;
                if (length < least)
                    wanted = least;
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

            keepSockets(lead);
            keepApart(lead);

            // Knees bend one way: a knee stays in front of the line from hip to ankle.
            const osg::Vec3f ahead = forward();
            const std::array<osg::Vec3f, PointCount> before = mPosition;
            bool bent = false;
            for (int side = 0; side < 2; ++side)
            {
                const osg::Vec3f hip = mPosition[HipL + side];
                const osg::Vec3f leg = mPosition[FootL + side] - hip;
                const float length2 = leg.length2();
                if (length2 < 1.f)
                    continue;
                // (Pushed forward with the ends pushed back as much, or the body would be lifted by its knees.)
                osg::Vec3f& knee = mPosition[KneeL + side];
                const float w = mInverseMass[KneeL + side];
                const float wHip = mInverseMass[HipL + side];
                const float wFoot = mInverseMass[FootL + side];
                const float along = std::clamp(((knee - hip) * leg) / length2, 0.f, 1.f);
                const float bend = (knee - (hip + leg * along)) * ahead;
                if (bend < -1.f)
                {
                    bent = true;
                    const float total = w + wHip * (1.f - along) * (1.f - along) + wFoot * along * along;
                    const osg::Vec3f push = ahead * ((-1.f - bend) / total);
                    knee += push * w;
                    mPosition[HipL + side] -= push * (wHip * (1.f - along));
                    mPosition[FootL + side] -= push * (wFoot * along);
                }
            }
            if (bent)
                takeBackSpin(before);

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
                const osg::Vec3f& previous = mPrevious[p];
                const float run = osg::Vec2f(position.x() - previous.x(), position.y() - previous.y()).length();
                // (Heights between two samples are blended, which makes a ramp of a wall. It
                // carries nothing: a point in it goes out sideways, down the ramp, and falls.)
                const osg::Vec2f rise(
                    world.mHeightAt(position.x() + 1.f, position.y()) - world.mHeightAt(position.x() - 1.f, position.y()),
                    world.mHeightAt(position.x(), position.y() + 1.f) - world.mHeightAt(position.x(), position.y() - 1.f));
                const float slope = rise.length() * 0.5f;
                if (slope > sSteepest && slope < sSheer)
                {
                    if (ground <= position.z())
                        continue;
                    const float out = std::min((ground - position.z()) / slope, sLift) / rise.length();
                    position.x() -= rise.x() * out;
                    position.y() -= rise.y() * out;
                    if (mFloor[p] && *mFloor[p] > position.z())
                    {
                        position.z() = *mFloor[p];
                        mTouching[p] = 1;
                    }
                    continue;
                }
                const bool steep = ground > position.z()
                    && ground - world.mHeightAt(previous.x(), previous.y()) - radius > run * sSteepest + 0.5f;
                if (!steep && ground - position.z() <= sStepHeight)
                    mFloor[p] = ground;
                if (ground <= position.z())
                    continue;
                if (steep || ground - position.z() > sStepHeight)
                {
                    // Something tall the point has run into from the side: it stays
                    // where it was. (Already inside it, as the heights beside a wall may
                    // say: it stays on the floor it had. Lifted out, it would throw the body.)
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
                    if (mFloor[p])
                    {
                        if (*mFloor[p] > position.z())
                        {
                            position.z() = *mFloor[p];
                            mTouching[p] = 1;
                        }
                        continue;
                    }
                }
                // (Ground found higher than it was lifts the point, and does not kick it.)
                position.z() = std::min(ground, std::max(position.z(), previous.z() + run * sSteepest + sLift));
                mTouching[p] = 1;
            }
        }
        if (lead <= 0.f)
            addNoSpeed(energy);

        dullTouches();

        // What rests on the ground does not sink or bounce, and drags.
        for (int p = 0; p < PointCount; ++p)
        {
            if (!mTouching[p])
                continue;
            osg::Vec3f velocity = mPosition[p] - mPrevious[p];
            velocity.z() = 0.f;
            const float speed = velocity.length() / h;
            if (speed < sStickSpeed)
                velocity.set(0.f, 0.f, 0.f);
            else
                velocity *= 1.f - std::min(1.f, std::max(sDrag / speed, sDragShare));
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
            if (normal.z() < -sBeneath
                && hit->mPoint.z() < world.mHeightAt(hit->mPoint.x(), hit->mPoint.y()) + sStepHeight)
                continue; // ground too, met from beneath (the heights are coarser): not a ceiling to stay under
            plane.mActive = true;
            plane.mPoint = hit->mPoint;
            plane.mNormal = normal;
            const float distance = (position - plane.mPoint) * normal - radius;
            if (distance < 0.f)
                position -= normal * distance;
            // In a corner, held off one wall it may still be through the other: it stays where it was.
            const auto other = world.mSweep(mFrameStart[p], position);
            if (other && std::abs(other->mNormal.z()) < sFloorNormal)
                position = mPrevious[p] = mFrameStart[p];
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
            if (b == mBones.mPelvis)
            {
                // The whole pose hangs from the pelvis. (The root over it is not the
                // ragdoll's: the game resets it every frame.)
                mNew[b] = pelvisTurn * mModel[b];
                setTranslation(mNew[b], now[Pelvis]);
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
