#include <components/jediwind/effects/slice.hpp>

#include <osg/Vec3f>

#include <cmath>
#include <set>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Effects;

    constexpr float sPi = 3.14159265f;

    /// A blade 50 long turning level about the vertical through `hand`, from `fromAngle` to `toAngle`.
    std::vector<BladeSample> levelSwing(const osg::Vec3f& hand, float fromAngle, float toAngle, int samples,
        double startTime = 0.0, double step = 1.0 / 60.0)
    {
        std::vector<BladeSample> path;
        for (int i = 0; i < samples; ++i)
        {
            const float angle = fromAngle + (toAngle - fromAngle) * static_cast<float>(i) / (samples - 1);
            const osg::Vec3f along(std::cos(angle), std::sin(angle), 0.f);
            path.push_back(BladeSample{ hand + along * 5.f, hand + along * 55.f, startTime + i * step });
        }
        return path;
    }

    /// Morrowind's skeleton, as far as it matters: parents before children.
    struct Skeleton
    {
        std::vector<std::string> mNames;
        std::vector<int> mParents;

        int add(const std::string& name, int parent)
        {
            mNames.push_back(name);
            mParents.push_back(parent);
            return static_cast<int>(mNames.size()) - 1;
        }

        std::vector<BodyBone> bones() const
        {
            std::vector<BodyBone> result;
            for (std::size_t i = 0; i < mNames.size(); ++i)
                result.push_back(BodyBone{ mNames[i], mParents[i] });
            return result;
        }
    };

    Skeleton person()
    {
        Skeleton s;
        const int root = s.add("Bip01", -1);
        const int pelvis = s.add("Bip01 Pelvis", root);
        const int spine = s.add("Bip01 Spine", pelvis);
        const int spine1 = s.add("Bip01 Spine1", spine);
        const int spine2 = s.add("Bip01 Spine2", spine1);
        const int neck = s.add("Bip01 Neck", spine2);
        const int head = s.add("Bip01 Head", neck);
        s.add("Head", head);
        s.add("Chest", spine2);
        for (const char* side : { "L", "R" })
        {
            const std::string bip = std::string("Bip01 ") + side + " ";
            const int clavicle = s.add(bip + "Clavicle", neck);
            const int upperArm = s.add(bip + "UpperArm", clavicle);
            s.add(std::string(side) + " Upper Arm", upperArm);
            const int forearm = s.add(bip + "Forearm", upperArm);
            const int hand = s.add(bip + "Hand", forearm);
            s.add(bip + "Finger0", hand);
            if (side[0] == 'R')
                s.add("Weapon Bone", hand);
            const int thigh = s.add(bip + "Thigh", pelvis);
            const int calf = s.add(bip + "Calf", thigh);
            const int foot = s.add(bip + "Foot", calf);
            s.add(bip + "Toe0", foot);
        }
        return s;
    }

    int segmentNamed(const Skeleton& skeleton, const BodySegments& segments, const std::string& bone)
    {
        for (std::size_t i = 0; i < skeleton.mNames.size(); ++i)
            if (skeleton.mNames[i] == bone)
                return segments.mOfBone[i];
        return -1;
    }

    /// A crossing the blade went clean through, the joint `joint` in front of the plane.
    SegmentCrossing through(float joint, float share = 1.f)
    {
        SegmentCrossing crossing;
        crossing.mLength = 60.f;
        crossing.mCovered = 60.f * share;
        crossing.mFront = 400.f;
        crossing.mBack = 400.f;
        crossing.mJoint = joint;
        return crossing;
    }

    /// A segment the plane does not meet, wholly in front of it (`joint` > 0) or behind.
    SegmentCrossing clear(float joint)
    {
        SegmentCrossing crossing;
        crossing.mFront = joint >= 0.f ? 300.f : 0.f;
        crossing.mBack = joint >= 0.f ? 0.f : 300.f;
        crossing.mJoint = joint;
        return crossing;
    }

    TEST(JediwindSlice, aPathIsDividedWhereTheBladeTurnsOrJumps)
    {
        // Back (a wind-up), forward through the body, back again; then drawn somewhere else.
        std::vector<BladeSample> path = levelSwing({ 0, 0, 100 }, 1.f, 1.6f, 10, 0.0);
        const std::vector<BladeSample> forward = levelSwing({ 0, 0, 100 }, 1.6f, -1.2f, 20, 10.0 / 60.0);
        const std::vector<BladeSample> back = levelSwing({ 0, 0, 100 }, -1.2f, 0.f, 10, 30.0 / 60.0);
        const std::vector<BladeSample> elsewhere = levelSwing({ 900, 0, 100 }, 0.5f, 1.5f, 10, 40.0 / 60.0);
        path.insert(path.end(), forward.begin() + 1, forward.end());
        path.insert(path.end(), back.begin() + 1, back.end());
        path.insert(path.end(), elsewhere.begin(), elsewhere.end());

        const std::vector<SweptStretch> stretches = sweptStretches(path);
        ASSERT_EQ(stretches.size(), 4u);
        EXPECT_EQ(stretches[0].mFirst, 0u);
        EXPECT_EQ(stretches[0].mLast, 9u);
        // From the turning point on, the forward swing whole.
        EXPECT_EQ(stretches[1].mFirst, 9u);
        EXPECT_EQ(stretches[1].mLast, 28u);
        EXPECT_EQ(stretches[2].mFirst, 28u);
        EXPECT_EQ(stretches[2].mLast, 37u);
        // The jump belongs to no stretch.
        EXPECT_EQ(stretches[3].mFirst, 38u);
        EXPECT_EQ(stretches[3].mLast, 47u);

        // A blade held still sweeps nothing.
        std::vector<BladeSample> still(8, BladeSample{ { 0, 0, 0 }, { 0, 50, 0 }, 0.0 });
        for (std::size_t i = 0; i < still.size(); ++i)
            still[i].mTime = i / 60.0;
        EXPECT_TRUE(sweptStretches(still).empty());
        EXPECT_NEAR(bladeDistance(still.front(), { 30, 20, 40 }), 50.f, 1e-4f);
        EXPECT_NEAR(bladeDistance(still.front(), { 0, 80, 0 }), 30.f, 1e-4f);
    }

    TEST(JediwindSlice, aLevelSwingCutsALevelPlane)
    {
        const std::vector<BladeSample> swing = levelSwing({ 0, 0, 100 }, 1.2f, -1.2f, 24);
        const std::optional<SweptCut> cut = fitSweptCut(swing, { 30, 0, 100 }, 60.f);
        ASSERT_TRUE(cut.has_value());
        EXPECT_NEAR(std::abs(cut->mNormal.z()), 1.f, 1e-3f);
        EXPECT_NEAR(cut->distance({ 12, -7, 100 }), 0.f, 1e-2f);
        EXPECT_NEAR(std::abs(cut->distance({ 12, -7, 130 })), 30.f, 1e-2f);
        // It went from +Y round to -Y: at the middle of the swing it was going down Y.
        EXPECT_LT(cut->mDirection.y(), -0.9f);
        // The fan it swept: 5 to 55 from the hand, 1.2 radians either side of +X.
        EXPECT_NEAR(cut->area(), 0.5f * 2.4f * (55.f * 55.f - 5.f * 5.f), 40.f);

        EXPECT_TRUE(cut->covers({ 30, 0, 100 }, 0.f));
        EXPECT_TRUE(cut->covers({ 30, 0, 140 }, 0.f)) << "above the plane, taken onto it";
        EXPECT_TRUE(cut->covers({ 10, 20, 100 }, 0.f));
        EXPECT_FALSE(cut->covers({ 70, 0, 100 }, 0.f)) << "beyond the tip";
        EXPECT_TRUE(cut->covers({ 57, 0, 100 }, 3.f)) << "just beyond the tip, within the margin";
        EXPECT_FALSE(cut->covers({ -30, 0, 100 }, 0.f)) << "behind the hand";
        EXPECT_FALSE(cut->covers({ 2, 0, 100 }, 0.f)) << "between the hand and the emitter";
    }

    TEST(JediwindSlice, aThrustSweepsNoPlane)
    {
        std::vector<BladeSample> thrust;
        for (int i = 0; i < 12; ++i)
            thrust.push_back(BladeSample{ { i * 4.f, 0, 100 }, { 50 + i * 4.f, 0, 100 }, i / 60.0 });
        EXPECT_FALSE(fitSweptCut(thrust, { 60, 0, 100 }, 60.f).has_value());
        EXPECT_FALSE(fitSweptCut({}, {}, 0.f).has_value());
    }

    TEST(JediwindSlice, thePlaneIsThatOfTheBladeAtTheBody)
    {
        // A level swing through the body that then curls upward far away from it.
        std::vector<BladeSample> swing = levelSwing({ 0, 0, 100 }, 0.6f, -1.4f, 22);
        for (int i = 1; i <= 8; ++i)
        {
            const BladeSample& last = swing.back();
            const osg::Vec3f lift(0, -6, 9);
            swing.push_back(BladeSample{ last.mBase + lift, last.mTip + lift * 3.f, last.mTime + 1.0 / 60.0 });
        }
        const std::optional<SweptCut> near = fitSweptCut(swing, { 30, 0, 100 }, 25.f);
        const std::optional<SweptCut> all = fitSweptCut(swing, { 30, 0, 100 }, 0.f);
        ASSERT_TRUE(near.has_value());
        EXPECT_GT(std::abs(near->mNormal.z()), 0.98f);
        EXPECT_TRUE(near->covers({ 30, 0, 100 }, 0.f));
        // All of it taken alike is a surface so bent that it is no plane at all, or a tilted one.
        if (all.has_value())
            EXPECT_LT(std::abs(all->mNormal.z()), std::abs(near->mNormal.z()) - 0.05f);
    }

    TEST(JediwindSlice, aBentSwingIsTakenStretchByStretch)
    {
        // The blade comes down upright in front of the body (sweeping an upright plane, x = 0 to 60 at
        // y = -40), then goes level through it.
        std::vector<BladeSample> swing;
        for (int i = 0; i < 8; ++i)
            swing.push_back(BladeSample{ { i * 8.f, -40, 90 }, { i * 8.f, -40, 140 }, i / 60.0 });
        const std::vector<BladeSample> level = levelSwing({ 0, 0, 100 }, 1.2f, -1.2f, 24, 8.0 / 60.0);
        swing.insert(swing.end(), level.begin(), level.end());

        const std::vector<SweptCut> cuts = sweptCuts(swing, { 30, 0, 100 }, 30.f);
        ASSERT_FALSE(cuts.empty());
        EXPECT_GT(std::abs(cuts.front().mNormal.z()), 0.99f) << "the level stretch went through the body";
        EXPECT_NEAR(cuts.front().distance({ 30, 0, 100 }), 0.f, 0.5f);
        for (const SweptCut& cut : cuts)
            EXPECT_TRUE(std::abs(cut.mNormal.z()) > 0.99f || std::abs(cut.mNormal.y()) > 0.9f);
        // A swing that went nowhere near has made no cut.
        EXPECT_TRUE(sweptCuts(swing, { 30, 0, 400 }, 30.f).empty());
    }

    TEST(JediwindSlice, aPersonsSegments)
    {
        const Skeleton skeleton = person();
        const BodySegments segments = bodySegments(skeleton.bones());
        // The trunk, the head, and three lengths of each of four limbs.
        ASSERT_EQ(segments.mSegments.size(), 14u);
        EXPECT_EQ(segments.mSegments[0].mKind, BodySegmentKind::Trunk);
        EXPECT_EQ(segments.mSegments[0].mParent, -1);

        const int trunk = segmentNamed(skeleton, segments, "Bip01");
        EXPECT_EQ(trunk, 0);
        for (const char* bone : { "Bip01 Pelvis", "Bip01 Spine2", "Bip01 Neck", "Bip01 L Clavicle", "Chest" })
            EXPECT_EQ(segmentNamed(skeleton, segments, bone), trunk) << bone;

        const int head = segmentNamed(skeleton, segments, "Bip01 Head");
        EXPECT_NE(head, trunk);
        EXPECT_EQ(segmentNamed(skeleton, segments, "Head"), head);
        EXPECT_EQ(segments.mSegments[head].mKind, BodySegmentKind::Head);
        EXPECT_EQ(segments.mSegments[head].mParent, trunk);

        const int upperArm = segmentNamed(skeleton, segments, "Bip01 R UpperArm");
        const int forearm = segmentNamed(skeleton, segments, "Bip01 R Forearm");
        const int hand = segmentNamed(skeleton, segments, "Bip01 R Hand");
        EXPECT_EQ(segments.mSegments[upperArm].mParent, trunk);
        EXPECT_EQ(segments.mSegments[forearm].mParent, upperArm);
        EXPECT_EQ(segments.mSegments[hand].mParent, forearm);
        EXPECT_EQ(segmentNamed(skeleton, segments, "R Upper Arm"), upperArm);
        EXPECT_EQ(segmentNamed(skeleton, segments, "Bip01 R Finger0"), hand);
        EXPECT_EQ(segmentNamed(skeleton, segments, "Weapon Bone"), hand);
        EXPECT_NE(segmentNamed(skeleton, segments, "Bip01 L Hand"), hand);

        const int thigh = segmentNamed(skeleton, segments, "Bip01 L Thigh");
        const int foot = segmentNamed(skeleton, segments, "Bip01 L Foot");
        EXPECT_EQ(segments.mSegments[thigh].mParent, trunk);
        EXPECT_EQ(segments.mSegments[foot].mKind, BodySegmentKind::Foot);
        EXPECT_EQ(segmentNamed(skeleton, segments, "Bip01 L Toe0"), foot);
    }

    struct PersonPlan : ::testing::Test
    {
        Skeleton mSkeleton = person();
        BodySegments mSegments = bodySegments(mSkeleton.bones());
        std::vector<SegmentCrossing> mCrossings;

        int segment(const std::string& bone) const { return segmentNamed(mSkeleton, mSegments, bone); }

        /// Everything above the plane's height in front of it, the rest behind: a level cut, front up.
        void levelCutAt(float height)
        {
            const std::map<std::string, float> joints = {
                { "Bip01", 70.f }, { "Bip01 Head", 112.f }, { "Bip01 L UpperArm", 104.f },
                { "Bip01 R UpperArm", 104.f }, { "Bip01 L Forearm", 88.f }, { "Bip01 R Forearm", 88.f },
                { "Bip01 L Hand", 72.f }, { "Bip01 R Hand", 72.f }, { "Bip01 L Thigh", 66.f },
                { "Bip01 R Thigh", 66.f }, { "Bip01 L Calf", 36.f }, { "Bip01 R Calf", 36.f },
                { "Bip01 L Foot", 6.f }, { "Bip01 R Foot", 6.f },
            };
            mCrossings.assign(mSegments.mSegments.size(), SegmentCrossing{});
            for (const auto& [bone, at] : joints)
                mCrossings[segment(bone)] = clear(at - height);
        }
    };

    TEST_F(PersonPlan, noCrossingNoPieces)
    {
        levelCutAt(200.f);
        const SlicePlan plan = planSlice(mSegments.mSegments, mCrossings);
        EXPECT_EQ(plan.mPieces, 1);
        for (std::size_t s = 0; s < mSegments.mSegments.size(); ++s)
        {
            EXPECT_FALSE(plan.mCut[s]);
            EXPECT_EQ(plan.mFront[s], 0);
            EXPECT_EQ(plan.mBack[s], 0);
        }
    }

    TEST_F(PersonPlan, aCutThroughTheWaistTakesTheUpperBodyOffWhole)
    {
        levelCutAt(90.f);
        mCrossings[0] = through(70.f - 90.f);
        const SlicePlan plan = planSlice(mSegments.mSegments, mCrossings);
        ASSERT_EQ(plan.mPieces, 2);
        EXPECT_TRUE(plan.mCut[0]);
        EXPECT_EQ(plan.mBack[0], 0) << "the hips and legs are the body";
        const int upper = plan.mFront[0];
        EXPECT_NE(upper, 0);
        for (const char* bone : { "Bip01 Head", "Bip01 L UpperArm", "Bip01 R UpperArm" })
        {
            EXPECT_EQ(plan.mFront[segment(bone)], upper) << bone;
            EXPECT_EQ(plan.mBack[segment(bone)], upper) << bone;
        }
        // The hands hang below the cut, but by the shoulders: they go with the upper body.
        for (const char* bone : { "Bip01 L Forearm", "Bip01 L Hand", "Bip01 R Hand" })
            EXPECT_EQ(plan.mFront[segment(bone)], upper) << bone;
        for (const char* bone : { "Bip01 L Thigh", "Bip01 R Calf", "Bip01 L Foot" })
            EXPECT_EQ(plan.mFront[segment(bone)], 0) << bone;
    }

    TEST_F(PersonPlan, aBladeThatStoppedPartWayTakesNothingOff)
    {
        levelCutAt(90.f);
        mCrossings[0] = through(70.f - 90.f, 0.5f);
        EXPECT_EQ(planSlice(mSegments.mSegments, mCrossings).mPieces, 1);
        // A graze: next to nothing on one side.
        mCrossings[0] = through(70.f - 90.f);
        mCrossings[0].mFront = 4.f;
        EXPECT_EQ(planSlice(mSegments.mSegments, mCrossings).mPieces, 1);
    }

    TEST_F(PersonPlan, aCutThroughTheWaistAndAnArmMakesThreePieces)
    {
        levelCutAt(90.f);
        mCrossings[0] = through(70.f - 90.f);
        // The right forearm hangs across the cut: its elbow above, its hand below.
        const int forearm = segment("Bip01 R Forearm");
        mCrossings[forearm] = through(98.f - 90.f);
        mCrossings[segment("Bip01 R Hand")] = clear(82.f - 90.f);
        const SlicePlan plan = planSlice(mSegments.mSegments, mCrossings);
        ASSERT_EQ(plan.mPieces, 3);
        const int upper = plan.mFront[0];
        EXPECT_EQ(plan.mFront[forearm], upper) << "the elbow's end stays on the upper body";
        const int lowerArm = plan.mBack[forearm];
        EXPECT_NE(lowerArm, upper);
        EXPECT_NE(lowerArm, 0) << "it is not joined to the legs either";
        EXPECT_EQ(plan.mFront[segment("Bip01 R Hand")], lowerArm);
        EXPECT_EQ(plan.mFront[segment("Bip01 L Hand")], upper);
    }

    TEST_F(PersonPlan, aCutThroughAForearmTakesTheHand)
    {
        levelCutAt(200.f);
        const int forearm = segment("Bip01 L Forearm");
        const int hand = segment("Bip01 L Hand");
        // A plane across the forearm: the elbow behind it, the hand in front.
        mCrossings[forearm] = through(-9.f);
        mCrossings[hand] = clear(8.f);
        const SlicePlan plan = planSlice(mSegments.mSegments, mCrossings);
        ASSERT_EQ(plan.mPieces, 2);
        EXPECT_TRUE(plan.mCut[forearm]);
        EXPECT_EQ(plan.mBack[forearm], 0);
        EXPECT_EQ(plan.mFront[forearm], 1);
        EXPECT_EQ(plan.mFront[hand], 1);
        EXPECT_EQ(plan.mBack[hand], 1);
        EXPECT_EQ(plan.mFront[segment("Bip01 R Hand")], 0);
        EXPECT_FALSE(plan.mCut[0]);
    }

    TEST_F(PersonPlan, aCutThroughTheSkullTakesTheTopOfTheHead)
    {
        levelCutAt(120.f);
        const int head = segment("Bip01 Head");
        mCrossings[head] = through(112.f - 120.f);
        const SlicePlan plan = planSlice(mSegments.mSegments, mCrossings);
        ASSERT_EQ(plan.mPieces, 2);
        EXPECT_EQ(plan.mBack[head], 0) << "the jaw stays";
        EXPECT_EQ(plan.mFront[head], 1) << "the crown comes off";
    }

    TEST_F(PersonPlan, aCutAtTheNeckJointTakesTheHead)
    {
        // Right through the joint: the half on the trunk's side stays on it.
        levelCutAt(112.f);
        const int head = segment("Bip01 Head");
        mCrossings[head] = through(0.5f);
        const SlicePlan plan = planSlice(mSegments.mSegments, mCrossings);
        ASSERT_EQ(plan.mPieces, 2);
        EXPECT_EQ(plan.mBack[head], 0);
        EXPECT_EQ(plan.mFront[head], 1);
    }

    TEST_F(PersonPlan, aChopIntoTheHeadThatStopsInTheChestLeavesItOn)
    {
        // An upright plane down the middle: the head is split, the trunk only cut into.
        levelCutAt(200.f);
        const int head = segment("Bip01 Head");
        mCrossings[head] = through(0.4f);
        mCrossings[0] = through(-0.3f, 0.35f);
        EXPECT_EQ(planSlice(mSegments.mSegments, mCrossings).mPieces, 1);
    }

    TEST_F(PersonPlan, aChopRightDownTheMiddleHalvesTheBody)
    {
        // Left of the plane in front, right behind; head and trunk split, the joints in the plane.
        mCrossings.assign(mSegments.mSegments.size(), SegmentCrossing{});
        for (std::size_t s = 0; s < mSegments.mSegments.size(); ++s)
        {
            const std::string_view name = mSkeleton.mNames[mSegments.mSegments[s].mBone];
            mCrossings[s] = clear(name.find(" L ") != std::string_view::npos ? 12.f : -12.f);
        }
        const int head = segment("Bip01 Head");
        mCrossings[0] = through(0.2f);
        mCrossings[0].mFront = 500.f;
        mCrossings[head] = through(-0.1f);
        const SlicePlan plan = planSlice(mSegments.mSegments, mCrossings);
        ASSERT_EQ(plan.mPieces, 2);
        // The larger half of the trunk is the body; each half keeps its own arm, leg and half a head.
        EXPECT_EQ(plan.mFront[0], 0);
        EXPECT_EQ(plan.mBack[0], 1);
        EXPECT_EQ(plan.mFront[head], 0);
        EXPECT_EQ(plan.mBack[head], 1);
        EXPECT_EQ(plan.mFront[segment("Bip01 L Hand")], 0);
        EXPECT_EQ(plan.mFront[segment("Bip01 R Hand")], 1);
        EXPECT_EQ(plan.mFront[segment("Bip01 L Foot")], 0);
        EXPECT_EQ(plan.mFront[segment("Bip01 R Foot")], 1);
    }

    /// A tube of `sides` round the Z axis from z0 to z1, open at both ends: vertices, then triangles.
    struct Tube
    {
        std::vector<osg::Vec3f> mVertices;
        std::vector<unsigned> mIndices;

        Tube(float radius, float z0, float z1, int sides, int rings)
        {
            for (int r = 0; r <= rings; ++r)
                for (int s = 0; s < sides; ++s)
                {
                    const float angle = 2.f * sPi * s / sides;
                    mVertices.emplace_back(radius * std::cos(angle), radius * std::sin(angle),
                        z0 + (z1 - z0) * r / rings);
                }
            for (int r = 0; r < rings; ++r)
                for (int s = 0; s < sides; ++s)
                {
                    const unsigned a = r * sides + s;
                    const unsigned b = r * sides + (s + 1) % sides;
                    const unsigned c = a + sides;
                    const unsigned d = b + sides;
                    mIndices.insert(mIndices.end(), { a, b, d, a, d, c });
                }
        }
    };

    float areaOf(const std::vector<osg::Vec3f>& vertices, const std::vector<unsigned>& indices,
        const std::vector<SliceVertex>& made)
    {
        const auto at = [&](unsigned index) {
            const SliceVertex& v = made[index];
            return vertices[v.mA] * (1.f - v.mT) + vertices[v.mB] * v.mT;
        };
        float area = 0.f;
        for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
            area += ((at(indices[i + 1]) - at(indices[i])) ^ (at(indices[i + 2]) - at(indices[i]))).length() * 0.5f;
        return area;
    }

    TEST(JediwindSlice, aMeshIsSplitAlongThePlane)
    {
        const Tube tube(5.f, 0.f, 30.f, 12, 3);
        SlicePlan plan;
        plan.mCut = { true };
        plan.mFront = { 1 };
        plan.mBack = { 0 };
        const std::vector<int> segments(tube.mIndices.size() / 3, 0);
        // Front of the plane z = 12.
        const MeshSlice slice = sliceMesh(tube.mVertices.size(), tube.mIndices, segments, plan,
            [&](unsigned vertex, int) { return tube.mVertices[vertex].z() - 12.f; });

        EXPECT_TRUE(slice.mSplit);
        ASSERT_EQ(slice.mTriangles.size(), 2u);
        // Twelve sides, each crossed on its two upright edges and its diagonal: new
        // vertices are shared by the triangles either side of an edge.
        EXPECT_EQ(slice.mVertices.size(), tube.mVertices.size() + 24u);
        EXPECT_EQ(slice.mRim.size(), 24u);
        for (std::size_t i = tube.mVertices.size(); i < slice.mVertices.size(); ++i)
        {
            const SliceVertex& v = slice.mVertices[i];
            const float z = tube.mVertices[v.mA].z() * (1.f - v.mT) + tube.mVertices[v.mB].z() * v.mT;
            EXPECT_NEAR(z, 12.f, 1e-4f);
        }
        // Nothing is lost and nothing overlaps: the two parts' areas are those of the tube below and above.
        const float side = 2.f * 5.f * std::sin(sPi / 12.f) * 12.f;
        EXPECT_NEAR(areaOf(tube.mVertices, slice.mTriangles.at(0), slice.mVertices), side * 12.f, 1e-2f);
        EXPECT_NEAR(areaOf(tube.mVertices, slice.mTriangles.at(1), slice.mVertices), side * 18.f, 1e-2f);
        // Each part lies on its own side.
        for (const auto& [piece, triangles] : slice.mTriangles)
            for (const unsigned index : triangles)
            {
                const SliceVertex& v = slice.mVertices[index];
                const float z = tube.mVertices[v.mA].z() * (1.f - v.mT) + tube.mVertices[v.mB].z() * v.mT;
                if (piece == 1)
                    EXPECT_GE(z, 12.f - 1e-4f);
                else
                    EXPECT_LE(z, 12.f + 1e-4f);
            }
    }

    TEST(JediwindSlice, aSegmentThatIsNotCutGoesWholeToItsPiece)
    {
        const Tube tube(5.f, 0.f, 30.f, 8, 2);
        SlicePlan plan;
        plan.mCut = { false, false };
        plan.mFront = { 0, 2 };
        plan.mBack = { 0, 2 };
        // The upper ring of triangles belongs to another segment, which went with a piece.
        std::vector<int> segments(tube.mIndices.size() / 3, 0);
        for (std::size_t t = segments.size() / 2; t < segments.size(); ++t)
            segments[t] = 1;
        int asked = 0;
        const MeshSlice slice = sliceMesh(tube.mVertices.size(), tube.mIndices, segments, plan, [&](unsigned, int) {
            ++asked;
            return 0.f;
        });
        EXPECT_EQ(asked, 0);
        EXPECT_FALSE(slice.mSplit);
        EXPECT_TRUE(slice.mRim.empty());
        EXPECT_EQ(slice.mVertices.size(), tube.mVertices.size());
        EXPECT_EQ(slice.mTriangles.at(0).size(), tube.mIndices.size() / 2);
        EXPECT_EQ(slice.mTriangles.at(2).size(), tube.mIndices.size() / 2);
    }

    TEST(JediwindSlice, theRimOfACutTubeIsFilledIn)
    {
        const Tube tube(5.f, 0.f, 30.f, 16, 3);
        SlicePlan plan;
        plan.mCut = { true };
        plan.mFront = { 1 };
        plan.mBack = { 0 };
        const std::vector<int> segments(tube.mIndices.size() / 3, 0);
        // A slanting plane through (0, 0, 15).
        osg::Vec3f normal(0.3f, 0.f, 1.f);
        normal.normalize();
        const osg::Vec3f on(0.f, 0.f, 15.f);
        const MeshSlice slice = sliceMesh(tube.mVertices.size(), tube.mIndices, segments, plan,
            [&](unsigned vertex, int) { return (tube.mVertices[vertex] - on) * normal; });
        std::vector<std::pair<osg::Vec3f, osg::Vec3f>> rim;
        const auto at = [&](unsigned index) {
            const SliceVertex& v = slice.mVertices[index];
            return tube.mVertices[v.mA] * (1.f - v.mT) + tube.mVertices[v.mB] * v.mT;
        };
        for (const MeshSlice::Rim& edge : slice.mRim)
            rim.emplace_back(at(edge.mFrom), at(edge.mTo));

        const CutFace face = fillCut(rim, on, normal);
        ASSERT_FALSE(face.mTriangles.empty());
        // A slanted cut of a 16-sided tube: its level cross-section, stretched by the slant.
        const float level = 0.5f * 16.f * 25.f * std::sin(2.f * sPi / 16.f);
        EXPECT_NEAR(face.mArea, level / normal.z(), 0.5f);
        EXPECT_NEAR((face.mCentre - on).length(), 0.f, 0.2f);
        EXPECT_NEAR(face.mRadius, 5.f / normal.z(), 0.3f);
        for (std::size_t i = 0; i + 2 < face.mTriangles.size(); i += 3)
        {
            const osg::Vec3f& a = face.mPoints[face.mTriangles[i]];
            const osg::Vec3f& b = face.mPoints[face.mTriangles[i + 1]];
            const osg::Vec3f& c = face.mPoints[face.mTriangles[i + 2]];
            EXPECT_GE(((b - a) ^ (c - a)) * normal, -1e-4f) << "faces the way asked";
        }
        // Facing the other way, the same face turned over.
        const CutFace other = fillCut(rim, on, -normal);
        EXPECT_NEAR(other.mArea, face.mArea, 1e-2f);
        for (std::size_t i = 0; i + 2 < other.mTriangles.size(); i += 3)
        {
            const osg::Vec3f& a = other.mPoints[other.mTriangles[i]];
            const osg::Vec3f& b = other.mPoints[other.mTriangles[i + 1]];
            const osg::Vec3f& c = other.mPoints[other.mTriangles[i + 2]];
            EXPECT_LE(((b - a) ^ (c - a)) * normal, 1e-4f);
        }
    }

    std::vector<std::pair<osg::Vec3f, osg::Vec3f>> squareRim(float half, float z = 0.f)
    {
        const osg::Vec3f corners[4] = { { -half, -half, z }, { half, -half, z }, { half, half, z }, { -half, half, z } };
        // Out of order and one edge the other way round, as triangles give them.
        return { { corners[2], corners[3] }, { corners[0], corners[1] }, { corners[2], corners[1] },
            { corners[3], corners[0] } };
    }

    TEST(JediwindSlice, outlinesAreJoinedFromLooseEdges)
    {
        const CutFace face = fillCut(squareRim(4.f), {}, { 0, 0, 1 });
        EXPECT_EQ(face.mTriangles.size(), 6u);
        EXPECT_NEAR(face.mArea, 64.f, 1e-3f);
        EXPECT_NEAR(face.mCentre.length(), 0.f, 1e-3f);
    }

    TEST(JediwindSlice, anOutlineInsideAnotherIsLeftOut)
    {
        // A sleeve round an arm: one face, the sleeve's.
        std::vector<std::pair<osg::Vec3f, osg::Vec3f>> rim = squareRim(6.f);
        const std::vector<std::pair<osg::Vec3f, osg::Vec3f>> arm = squareRim(3.f);
        rim.insert(rim.end(), arm.begin(), arm.end());
        const CutFace face = fillCut(rim, {}, { 0, 0, 1 });
        EXPECT_NEAR(face.mArea, 144.f, 1e-3f);
        EXPECT_EQ(face.mTriangles.size(), 6u);

        // Two limbs side by side are both filled.
        std::vector<std::pair<osg::Vec3f, osg::Vec3f>> two = squareRim(3.f);
        for (const auto& [from, to] : squareRim(2.f))
            two.emplace_back(from + osg::Vec3f(20, 0, 0), to + osg::Vec3f(20, 0, 0));
        EXPECT_NEAR(fillCut(two, {}, { 0, 0, 1 }).mArea, 36.f + 16.f, 1e-3f);
    }

    TEST(JediwindSlice, anOutlineWithAGapIsClosedAcrossIt)
    {
        std::vector<std::pair<osg::Vec3f, osg::Vec3f>> rim = squareRim(4.f);
        rim.pop_back();
        const CutFace face = fillCut(rim, {}, { 0, 0, 1 });
        EXPECT_NEAR(face.mArea, 64.f, 1e-3f);
        EXPECT_TRUE(fillCut({}, {}, { 0, 0, 1 }).mTriangles.empty());
    }

    TEST(JediwindSlice, aHollowOutlineIsFilledWithoutSpillingOver)
    {
        // An L: ear clipping must not fill the notch.
        const osg::Vec3f corners[6]
            = { { 0, 0, 0 }, { 10, 0, 0 }, { 10, 4, 0 }, { 4, 4, 0 }, { 4, 10, 0 }, { 0, 10, 0 } };
        std::vector<std::pair<osg::Vec3f, osg::Vec3f>> rim;
        for (int i = 0; i < 6; ++i)
            rim.emplace_back(corners[i], corners[(i + 1) % 6]);
        const CutFace face = fillCut(rim, {}, { 0, 0, 1 });
        EXPECT_NEAR(face.mArea, 64.f, 1e-3f);
        EXPECT_EQ(face.mTriangles.size(), 12u);
    }
}
