#include <components/jediwind/combat/bladeclash.hpp>
#include <components/jediwind/retarget/ragdoll.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    using namespace Jediwind::Retarget;
    using Jediwind::Ghoul2::Matrix3x4;

    Matrix3x4 at(float x, float y, float z)
    {
        Matrix3x4 m;
        m.at(0, 3) = x;
        m.at(1, 3) = y;
        m.at(2, 3) = z;
        return m;
    }

    // A stick figure in Morrowind's bone names, standing at bind (+Y forward, +Z up).
    struct JediwindRagdoll : ::testing::Test
    {
        Skeleton mSkeleton;

        int add(const char* name, int parent, Matrix3x4 bind)
        {
            mSkeleton.mNames.push_back(name);
            mSkeleton.mParents.push_back(parent);
            mSkeleton.mBindLocal.push_back(bind);
            return static_cast<int>(mSkeleton.mNames.size()) - 1;
        }

        JediwindRagdoll()
        {
            const int top = add("Bip01", -1, at(0, 0, 0));
            const int pelvis = add("Bip01 Pelvis", top, at(0, 0, 60));
            const int spine = add("Bip01 Spine", pelvis, at(0, 0, 5));
            const int spine1 = add("Bip01 Spine1", spine, at(0, 0, 10));
            const int spine2 = add("Bip01 Spine2", spine1, at(0, 0, 10));
            const int neck = add("Bip01 Neck", spine2, at(0, 0, 15));
            add("Bip01 Head", neck, at(0, 0, 6));
            for (const char side : { 'L', 'R' })
            {
                const float x = side == 'L' ? -1.f : 1.f;
                const std::string prefix = std::string("Bip01 ") + side + " ";
                const int clavicle = add((prefix + "Clavicle").c_str(), neck, at(3 * x, 0, -2));
                const int upperArm = add((prefix + "UpperArm").c_str(), clavicle, at(9 * x, 0, 0));
                const int forearm = add((prefix + "Forearm").c_str(), upperArm, at(0, 0, -22));
                add((prefix + "Hand").c_str(), forearm, at(0, 0, -20));
                const int thigh = add((prefix + "Thigh").c_str(), spine, at(6 * x, 0, -5));
                const int calf = add((prefix + "Calf").c_str(), thigh, at(0, 0, -28));
                add((prefix + "Foot").c_str(), calf, at(0, 0, -26));
            }
            mSkeleton.computeModelSpace();
        }

        std::vector<osg::Vec3f> positions(const std::vector<Matrix3x4>& local) const
        {
            std::vector<Matrix3x4> model(local.size());
            std::vector<osg::Vec3f> result;
            for (std::size_t b = 0; b < local.size(); ++b)
            {
                const int parent = mSkeleton.mParents[b];
                model[b] = parent < 0 ? local[b] : model[parent] * local[b];
                result.push_back(model[b].translation());
            }
            return result;
        }

        int bone(const char* name) const { return *mSkeleton.find(name); }

        static Ragdoll::World flat()
        {
            Ragdoll::World world;
            world.mHeightAt = [](float, float) { return 0.f; };
            return world;
        }

        /// Runs the body for `seconds` at 60 frames a second; returns the pose written last.
        std::vector<Matrix3x4> run(Ragdoll& ragdoll, float seconds, float lead, const Ragdoll::World& world)
        {
            std::vector<Matrix3x4> local;
            for (float time = 0.f; time < seconds; time += 1.f / 60.f)
            {
                local = mSkeleton.mBindLocal;
                ragdoll.update(local, 1.f / 60.f, lead, world);
            }
            return local;
        }
    };

    TEST_F(JediwindRagdoll, findsTheBones)
    {
        const auto bones = findRagdollBones(mSkeleton);
        ASSERT_TRUE(bones.has_value());
        EXPECT_EQ(bones->mLegs[1][2], bone("Bip01 R Foot"));
        Skeleton headless = mSkeleton;
        headless.mNames[bone("Bip01 Head")] = "Other";
        EXPECT_FALSE(findRagdollBones(headless).has_value());
    }

    TEST_F(JediwindRagdoll, aLeadingAnimationKeepsItsPose)
    {
        Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
        const auto before = positions(mSkeleton.mBindLocal);
        const auto after = positions(run(ragdoll, 1.f, 1.f, flat()));
        for (std::size_t b = 0; b < before.size(); ++b)
            EXPECT_LT((after[b] - before[b]).length(), 1.f) << mSkeleton.mNames[b];
        EXPECT_FALSE(ragdoll.isAsleep());
    }

    TEST_F(JediwindRagdoll, leftAloneItFallsAndComesToRest)
    {
        Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
        ragdoll.push(osg::Vec3f(0.f, -80.f, 0.f));
        const auto local = run(ragdoll, 8.f, 0.f, flat());
        EXPECT_TRUE(ragdoll.isAsleep());
        const auto points = ragdoll.getPoints();
        for (int p = 0; p < Ragdoll::PointCount; ++p)
        {
            EXPECT_GE(points[p].z(), ragdoll.getRadius(p) - 0.01f) << p;
            EXPECT_LT(points[p].z(), 30.f) << p; // down, not standing
        }
        // The pose follows the body, and its bones keep their lengths.
        const auto joints = positions(local);
        EXPECT_LT((joints[bone("Bip01 Pelvis")] - points[Ragdoll::Pelvis]).length(), 0.1f);
        EXPECT_LT((joints[bone("Bip01 L Foot")] - points[Ragdoll::FootL]).length(), 6.f);
        EXPECT_LT((joints[bone("Bip01 R Hand")] - points[Ragdoll::HandR]).length(), 6.f);
        EXPECT_NEAR((joints[bone("Bip01 L Calf")] - joints[bone("Bip01 L Thigh")]).length(), 28.f, 0.01f);
        EXPECT_NEAR((joints[bone("Bip01 R Hand")] - joints[bone("Bip01 R Forearm")]).length(), 20.f, 0.01f);
        // Asleep, it stays as it lies.
        const auto later = positions(run(ragdoll, 0.5f, 0.f, flat()));
        for (std::size_t b = 0; b < joints.size(); ++b)
            EXPECT_LT((later[b] - joints[b]).length(), 1e-3f) << mSkeleton.mNames[b];
    }

    TEST_F(JediwindRagdoll, itLiesOnASlope)
    {
        Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
        Ragdoll::World world;
        world.mHeightAt = [](float, float y) { return 0.3f * y; };
        ragdoll.push(osg::Vec3f(30.f, -40.f, 0.f));
        run(ragdoll, 8.f, 0.f, world);
        const auto points = ragdoll.getPoints();
        for (int p = 0; p < Ragdoll::PointCount; ++p)
        {
            const float above = points[p].z() - 0.3f * points[p].y();
            EXPECT_GE(above, ragdoll.getRadius(p) - 0.01f) << p;
            EXPECT_LT(above, 30.f) << p;
        }
    }

    TEST_F(JediwindRagdoll, aWallStopsIt)
    {
        Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
        Ragdoll::World world = flat();
        // A wall across y = 20, facing the body.
        world.mSweep = [](const osg::Vec3f& from, const osg::Vec3f& to) -> std::optional<Ragdoll::Contact> {
            if (from.y() >= 20.f || to.y() < 20.f)
                return std::nullopt;
            const float t = (20.f - from.y()) / (to.y() - from.y());
            return Ragdoll::Contact{ from + (to - from) * t, osg::Vec3f(0.f, -1.f, 0.f) };
        };
        ragdoll.push(osg::Vec3f(0.f, 400.f, 0.f));
        float furthest = -1000.f;
        for (int look = 0; look < 60; ++look)
        {
            run(ragdoll, 0.1f, 0.f, world);
            const auto points = ragdoll.getPoints();
            for (int p = 0; p < Ragdoll::PointCount; ++p)
            {
                EXPECT_LE(points[p].y(), 20.f - ragdoll.getRadius(p) + 0.5f) << p;
                furthest = std::max(furthest, points[p].y());
            }
        }
        EXPECT_GT(furthest, 5.f); // it did fall toward the wall
    }

    TEST_F(JediwindRagdoll, aBodyFoundDeadSettlesAtOnce)
    {
        Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
        std::vector<Matrix3x4> local = mSkeleton.mBindLocal;
        ragdoll.push(osg::Vec3f(0.f, 60.f, 0.f));
        ragdoll.settle(local, 8.f, flat());
        EXPECT_TRUE(ragdoll.isAsleep());
        EXPECT_LT(positions(local)[bone("Bip01 Head")].z(), 30.f);
        ragdoll.reset();
        EXPECT_FALSE(ragdoll.isStarted());
    }

    /// A body lying at rest on its back or front.
    struct JediwindRagdollAtRest : JediwindRagdoll
    {
        Ragdoll mRagdoll{ mSkeleton, *findRagdollBones(mSkeleton) };

        JediwindRagdollAtRest()
        {
            mRagdoll.push(osg::Vec3f(0.f, -80.f, 0.f));
            run(mRagdoll, 8.f, 0.f, flat());
        }

        std::vector<osg::Vec3f> points() const
        {
            return { mRagdoll.getPoints().begin(), mRagdoll.getPoints().end() };
        }
    };

    TEST_F(JediwindRagdollAtRest, aBlowMovesThePartItStrikes)
    {
        ASSERT_TRUE(mRagdoll.isAsleep());
        const auto before = points();
        const osg::Vec3f hand = before[Ragdoll::HandR];
        mRagdoll.strike(hand, osg::Vec3f(0.f, 0.f, 220.f));
        EXPECT_FALSE(mRagdoll.isAsleep());
        run(mRagdoll, 0.1f, 0.f, flat());
        const auto during = points();
        EXPECT_GT(during[Ragdoll::HandR].z() - hand.z(), 6.f);
        EXPECT_LT((during[Ragdoll::FootL] - before[Ragdoll::FootL]).length(), 3.f);
        run(mRagdoll, 8.f, 0.f, flat());
        EXPECT_TRUE(mRagdoll.isAsleep());
    }

    TEST_F(JediwindRagdollAtRest, aThrowCarriesTheWholeBody)
    {
        const osg::Vec3f before = points()[Ragdoll::Pelvis];
        mRagdoll.toss(osg::Vec3f(350.f, 0.f, 120.f));
        run(mRagdoll, 8.f, 0.f, flat());
        EXPECT_TRUE(mRagdoll.isAsleep());
        const osg::Vec3f moved = points()[Ragdoll::Pelvis] - before;
        EXPECT_GT(moved.x(), 100.f);
        EXPECT_LT(moved.x(), 400.f);
        EXPECT_LT(std::abs(moved.y()), 50.f);
        for (int p = 0; p < Ragdoll::PointCount; ++p)
            EXPECT_GE(points()[p].z(), mRagdoll.getRadius(p) - 0.01f) << p;
    }

    TEST_F(JediwindRagdollAtRest, heldUpItHangsAndFallsWhenLetGo)
    {
        const osg::Vec3f place(60.f, 40.f, 120.f);
        std::vector<Matrix3x4> local;
        for (int frame = 0; frame < 240; ++frame)
        {
            local = mSkeleton.mBindLocal;
            mRagdoll.hold(&place);
            mRagdoll.update(local, 1.f / 60.f, 0.f, flat());
        }
        EXPECT_LT((points()[Ragdoll::Chest] - place).length(), 25.f);
        EXPECT_LT(points()[Ragdoll::FootL].z(), points()[Ragdoll::Pelvis].z());
        EXPECT_GT(points()[Ragdoll::FootL].z(), 5.f);
        EXPECT_FALSE(mRagdoll.isAsleep());
        mRagdoll.hold(nullptr);
        run(mRagdoll, 8.f, 0.f, flat());
        EXPECT_TRUE(mRagdoll.isAsleep());
        EXPECT_LT(points()[Ragdoll::Chest].z(), 30.f);
    }

    TEST_F(JediwindRagdoll, droppedItComesToRestWithNothingInTheAir)
    {
        // Swung about in a grip and dropped, on level ground and over a hump: it settles by
        // itself, before it is cut off, and no leg or arm stays up.
        for (int way = 0; way < 48; ++way)
        {
            SCOPED_TRACE(way);
            Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
            Ragdoll::World world = flat();
            if (way % 2 == 1)
                world.mHeightAt = [](float x, float y) { return -(x * x + y * y) / 900.f; };
            const float angle = way * 0.7f;
            const osg::Vec3f aside(std::sin(angle), std::cos(angle), 0.f);
            run(ragdoll, 0.5f + 0.05f * way, 0.f, world);
            std::vector<Matrix3x4> local;
            for (int frame = 0; frame < 120; ++frame)
            {
                const osg::Vec3f place
                    = aside * (frame < 70 ? -60.f : -60.f + (frame - 70) * 1.2f) + osg::Vec3f(0.f, 0.f, 80.f + way);
                local = mSkeleton.mBindLocal;
                ragdoll.hold(&place);
                ragdoll.update(local, 1.f / 60.f, 0.f, world);
            }
            ragdoll.hold(nullptr);
            float rest = 0.f;
            for (; rest < 7.f && !ragdoll.isAsleep(); rest += 1.f / 60.f)
                run(ragdoll, 0.01f, 0.f, world);
            float highest = 0.f;
            int which = 0;
            for (int p = 0; p < Ragdoll::PointCount; ++p)
            {
                const osg::Vec3f& point = ragdoll.getPoints()[p];
                const float above = point.z() - world.mHeightAt(point.x(), point.y());
                if (above > highest)
                {
                    highest = above;
                    which = p;
                }
            }
            EXPECT_LT(rest, 4.5f) << "highest " << highest << " point " << which;
            EXPECT_LT(highest, 32.f) << "rest " << rest << " point " << which << [&] {
                std::ostringstream out;
                for (const osg::Vec3f& point : ragdoll.getPoints())
                    out << " (" << point.x() << " " << point.y() << " "
                        << point.z() - world.mHeightAt(point.x(), point.y()) << ")";
                return out.str();
            }();
        }
    }

    TEST_F(JediwindRagdoll, groundMetFromBeneathIsNoCeiling)
    {
        // The ground is a little higher than its sampled heights say: limbs that come up
        // through it are not held under it.
        Ragdoll::World world = flat();
        constexpr float surface = 6.f;
        world.mSweep = [](const osg::Vec3f& from, const osg::Vec3f& to) -> std::optional<Ragdoll::Contact> {
            if ((from.z() - surface) * (to.z() - surface) >= 0.f)
                return std::nullopt;
            const float t = (surface - from.z()) / (to.z() - from.z());
            return Ragdoll::Contact{ from + (to - from) * t, osg::Vec3f(0.f, 0.f, from.z() > surface ? 1.f : -1.f) };
        };
        for (int way = 0; way < 12; ++way)
        {
            SCOPED_TRACE(way);
            Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
            run(ragdoll, 1.f, 0.f, world);
            ragdoll.toss(osg::Vec3f(std::sin(way * 0.52f) * 250.f, std::cos(way * 0.52f) * 250.f, 250.f));
            float rest = 0.f;
            for (; rest < 7.f && !ragdoll.isAsleep(); rest += 1.f / 60.f)
            {
                run(ragdoll, 0.01f, 0.f, world);
                for (int p = 0; p < Ragdoll::PointCount; ++p)
                    ASSERT_GE(ragdoll.getPoints()[p].z(), ragdoll.getRadius(p) - 0.5f) << p << " at " << rest;
            }
            EXPECT_LT(rest, 5.f);
        }
    }

    TEST_F(JediwindRagdollAtRest, heightsThatChangeBesideAWallDoNotThrowIt)
    {
        // Sampled afresh, the heights put the top of a wall over part of the body.
        Ragdoll::World world = flat();
        for (const float edge : { 15.f, 5.f, 0.f, -8.f })
        {
            world.mHeightAt = [edge](float x, float) { return x > edge ? 120.f : 0.f; };
            mRagdoll.toss(osg::Vec3f(60.f, 20.f, 0.f));
            for (int frame = 0; frame < 120; ++frame)
            {
                run(mRagdoll, 0.01f, 0.f, world);
                for (int p = 0; p < Ragdoll::PointCount; ++p)
                    ASSERT_LT(points()[p].z(), 60.f) << p << " edge " << edge << " frame " << frame;
            }
        }
    }

    TEST_F(JediwindRagdollAtRest, aWallBlendedIntoTheHeightsIsNoRamp)
    {
        // Between two samples a wall looks like a slope: thrown at it, the body does not run up it.
        Ragdoll::World world = flat();
        world.mHeightAt = [](float x, float) { return std::clamp((x - 60.f) * 6.f, 0.f, 240.f); };
        for (int way = 0; way < 6; ++way)
        {
            mRagdoll.toss(osg::Vec3f(500.f, way * 40.f - 100.f, 60.f));
            for (int frame = 0; frame < 240; ++frame)
            {
                run(mRagdoll, 0.01f, 0.f, world);
                for (int p = 0; p < Ragdoll::PointCount; ++p)
                    ASSERT_LT(points()[p].z(), 110.f) << p << " way " << way << " frame " << frame;
            }
            // Nor does it stay standing against it.
            run(mRagdoll, 3.f, 0.f, world);
            EXPECT_LT(points()[Ragdoll::Chest].z(), 45.f) << way;
            EXPECT_LT(points()[Ragdoll::Pelvis].z(), 35.f) << way;
        }
    }

    TEST_F(JediwindRagdoll, itIsNotLeftHangingInTheAir)
    {
        Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
        Ragdoll::World deep = flat();
        deep.mHeightAt = [](float, float) { return -15000.f; };
        run(ragdoll, 8.f, 0.f, deep);
        EXPECT_FALSE(ragdoll.isAsleep());
        run(ragdoll, 18.f, 0.f, deep);
        EXPECT_TRUE(ragdoll.isAsleep());
        EXPECT_LT(ragdoll.getPoints()[Ragdoll::Chest].z(), -14950.f);
    }

    TEST_F(JediwindRagdollAtRest, aLegRaisedInThePoseStillComesDown)
    {
        // The pose keeps a leg up in the air: a slack body does not hold it there.
        std::vector<Matrix3x4> raised = mSkeleton.mBindLocal;
        Matrix3x4& thigh = raised[bone("Bip01 L Thigh")];
        thigh = thigh * Matrix3x4::fromRotationTranslation(osg::Quat(1.5f, osg::Vec3f(1.f, 0.f, 0.f)), {});
        const osg::Vec3f up(0.f, 0.f, 200.f);
        mRagdoll.toss(up);
        for (int frame = 0; frame < 420; ++frame)
        {
            std::vector<Matrix3x4> local = raised;
            mRagdoll.update(local, 1.f / 60.f, 0.f, flat());
        }
        EXPECT_TRUE(mRagdoll.isAsleep());
        EXPECT_LT(points()[Ragdoll::FootL].z(), 25.f);
        EXPECT_LT(points()[Ragdoll::KneeL].z(), 32.f);
    }

    TEST_F(JediwindRagdollAtRest, itStaysInTheWorldWhenItsActorMoves)
    {
        const auto before = points();
        const osg::Matrixd change = osg::Matrixd::rotate(0.7, osg::Vec3d(0, 0, 1)) * osg::Matrixd::translate(12, -5, 3);
        mRagdoll.rebase(change);
        const auto after = points();
        for (int p = 0; p < Ragdoll::PointCount; ++p)
            EXPECT_LT((after[p] - osg::Vec3f(osg::Vec3d(before[p]) * change)).length(), 0.01f) << p;
        EXPECT_TRUE(mRagdoll.isAsleep());
    }

    TEST_F(JediwindRagdoll, itsLimbsStayOutOfItsBody)
    {
        // Thrown every way, limbs struck inward: no forearm or calf in the trunk or the head,
        // no elbow or knee folded shut, and no thigh bent far back or up into the belly.
        using Jediwind::Combat::segmentDistance;
        const float size = 60.f;
        for (int way = 0; way < 12; ++way)
        {
            SCOPED_TRACE(way);
            Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
            const float angle = way * 0.5236f;
            const osg::Vec3f thrown(std::sin(angle), std::cos(angle), way % 3 == 0 ? 0.6f : 0.f);
            ragdoll.toss(thrown * (80.f + 40.f * way));
            run(ragdoll, 0.3f, 0.f, flat());
            for (const int limb : { Ragdoll::HandL, Ragdoll::HandR, Ragdoll::FootL, Ragdoll::FootR })
            {
                osg::Vec3f inward = ragdoll.getPoints()[Ragdoll::Chest] - ragdoll.getPoints()[limb];
                inward.normalize();
                ragdoll.strike(ragdoll.getPoints()[limb], inward * 280.f);
            }
            for (int look = 0; look < 40; ++look)
            {
                run(ragdoll, 0.1f, 0.f, flat());
                const auto p = ragdoll.getPoints();
                for (int side = 0; side < 2; ++side)
                {
                    const int elbow = Ragdoll::ElbowL + side, hand = Ragdoll::HandL + side;
                    const int hip = Ragdoll::HipL + side, knee = Ragdoll::KneeL + side, foot = Ragdoll::FootL + side;
                    const int shoulder = Ragdoll::ShoulderL + side;
                    EXPECT_GT(segmentDistance({ p[elbow], p[hand] }, { p[Ragdoll::Pelvis], p[Ragdoll::Chest] }), 0.15f * size);
                    EXPECT_GT(segmentDistance({ p[elbow], p[hand] }, { p[Ragdoll::Chest], p[Ragdoll::Head] }), 0.12f * size);
                    EXPECT_GT(segmentDistance({ p[knee], p[foot] }, { p[Ragdoll::Pelvis], p[Ragdoll::Chest] }), 0.15f * size);
                    EXPECT_GT((p[hand] - p[shoulder]).length(), 0.45f * 42.f);
                    EXPECT_GT((p[foot] - p[hip]).length(), 0.5f * 54.f);
                    osg::Vec3f up = p[Ragdoll::Chest] - p[Ragdoll::Pelvis];
                    up.normalize();
                    osg::Vec3f thigh = p[knee] - p[hip];
                    thigh.normalize();
                    EXPECT_LT(thigh * up, 0.35f);
                }
            }
        }
    }

    TEST_F(JediwindRagdoll, seenAgainItLiesAsItLay)
    {
        Ragdoll first(mSkeleton, *findRagdollBones(mSkeleton));
        first.push(osg::Vec3f(60.f, -80.f, 0.f));
        const auto lay = positions(run(first, 8.f, 0.f, flat()));
        ASSERT_TRUE(first.isAsleep());
        const auto kept = first.getPoints();

        // As a new body, with the same animation: at once, and for good.
        Ragdoll again(mSkeleton, *findRagdollBones(mSkeleton));
        std::vector<Matrix3x4> local = mSkeleton.mBindLocal;
        ASSERT_TRUE(again.lie(local, kept));
        for (int frame = 0; frame < 120; ++frame)
        {
            const auto lies = positions(local);
            for (std::size_t b = 0; b < lay.size(); ++b)
                ASSERT_LT((lies[b] - lay[b]).length(), 0.01f) << mSkeleton.mNames[b] << " in frame " << frame;
            local = mSkeleton.mBindLocal;
            again.fall(local, 1.f / 60.f, flat());
        }
        EXPECT_TRUE(again.isAsleep());
        // It is still a body: a push moves it.
        again.toss(osg::Vec3f(250.f, 0.f, 80.f));
        for (int frame = 0; frame < 60; ++frame)
        {
            local = mSkeleton.mBindLocal;
            again.fall(local, 1.f / 60.f, flat());
        }
        EXPECT_GT(again.getPoints()[Ragdoll::Pelvis].x(), kept[Ragdoll::Pelvis].x() + 20.f);
    }

    TEST_F(JediwindRagdoll, aBodyFromElsewhereIsNotTaken)
    {
        Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
        std::vector<Matrix3x4> local = mSkeleton.mBindLocal;
        EXPECT_FALSE(ragdoll.lie(local, {}));
        EXPECT_FALSE(ragdoll.lie(local, std::vector<osg::Vec3f>(Ragdoll::PointCount)));
        std::vector<osg::Vec3f> far(Ragdoll::PointCount, osg::Vec3f(5000.f, 0.f, 0.f));
        far[Ragdoll::Chest].z() = 35.f;
        EXPECT_FALSE(ragdoll.lie(local, far));
        EXPECT_FALSE(ragdoll.isStarted());
    }

    TEST_F(JediwindRagdoll, settledItIsNotTakenUpByTheAnimationAgain)
    {
        Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
        std::vector<Matrix3x4> local = mSkeleton.mBindLocal;
        ragdoll.settle(local, 8.f, flat());
        ASSERT_TRUE(ragdoll.isAsleep());
        const auto lay = ragdoll.getPoints();
        for (int frame = 0; frame < 120; ++frame)
        {
            local = mSkeleton.mBindLocal;
            ragdoll.fall(local, 1.f / 60.f, flat());
        }
        for (int p = 0; p < Ragdoll::PointCount; ++p)
            EXPECT_LT((ragdoll.getPoints()[p] - lay[p]).length(), 1e-3f) << p;
    }

    TEST_F(JediwindRagdoll, theKillingBlowDecidesWhereItFalls)
    {
        // Blows to the chest from either side, kept while the animation leads, then given.
        for (const float side : { -1.f, 1.f })
        {
            Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
            ragdoll.strike(osg::Vec3f(-5.f * side, 0.f, 95.f), osg::Vec3f(240.f * side, 0.f, 0.f));
            run(ragdoll, 0.2f, 1.f, flat());
            EXPECT_LT(std::abs(ragdoll.getPoints()[Ragdoll::Chest].x()), 1.f);
            run(ragdoll, 8.f, 0.f, flat());
            EXPECT_GT(ragdoll.getPoints()[Ragdoll::Chest].x() * side, 25.f);
        }
    }

    TEST_F(JediwindRagdoll, aHardThrowEndsTheAnimationAtOnce)
    {
        const auto leadAfter = [&](float speed) {
            Ragdoll ragdoll(mSkeleton, *findRagdollBones(mSkeleton));
            ragdoll.toss(osg::Vec3f(speed, 0.f, 0.f));
            for (float time = 0.f; time < 0.5f; time += 1.f / 60.f)
            {
                std::vector<Matrix3x4> local = mSkeleton.mBindLocal;
                ragdoll.fall(local, 1.f / 60.f, flat());
            }
            return ragdoll.getLead();
        };
        EXPECT_EQ(leadAfter(450.f), 0.f);
        EXPECT_EQ(leadAfter(150.f), 1.f);
    }
}
