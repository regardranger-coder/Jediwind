#include <components/jediwind/retarget/ragdoll.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <optional>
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
        run(ragdoll, 6.f, 0.f, world);
        const auto points = ragdoll.getPoints();
        float furthest = -1000.f;
        for (int p = 0; p < Ragdoll::PointCount; ++p)
        {
            EXPECT_LE(points[p].y(), 20.f - ragdoll.getRadius(p) + 0.5f) << p;
            furthest = std::max(furthest, points[p].y());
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
}
