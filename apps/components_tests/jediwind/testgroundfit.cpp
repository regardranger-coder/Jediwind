#include <components/jediwind/retarget/groundfit.hpp>

#include <gtest/gtest.h>

#include <cmath>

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
    struct JediwindGroundFit : ::testing::Test
    {
        Skeleton mSkeleton;
        std::vector<Matrix3x4> mLying;

        void add(const char* name, int parent, Matrix3x4 bind, Matrix3x4 lying)
        {
            mSkeleton.mNames.push_back(name);
            mSkeleton.mParents.push_back(parent);
            mSkeleton.mBindLocal.push_back(bind);
            mLying.push_back(lying);
        }

        JediwindGroundFit()
        {
            add("Bip01", -1, at(0, 0, 0), at(0, 0, 0));
            add("Bip01 Pelvis", 0, at(0, 0, 60), at(0, 0, 10)); // lying face up, head toward +Y
            add("Bip01 Head", 1, at(0, 0, 50), at(0, 60, 0));
            add("Bip01 L Thigh", 1, at(5, 0, 0), at(5, 0, 0));
            add("Bip01 L Foot", 3, at(0, 0, -55), at(0, -80, -5));
            add("Bip01 R Thigh", 1, at(-5, 0, 0), at(-5, 0, 0));
            add("Bip01 R Foot", 5, at(0, 0, -55), at(0, -80, -5));
            add("Bip01 L UpperArm", 2, at(10, 0, -10), at(15, -10, 0));
            add("Bip01 L Hand", 7, at(0, 0, -40), at(30, 0, -5));
            add("Bip01 R UpperArm", 2, at(-10, 0, -10), at(-15, -10, 0));
            add("Bip01 R Hand", 9, at(0, 0, -40), at(-30, 0, -5));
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

        std::vector<osg::Vec3f> fit(std::vector<Matrix3x4> local, const std::function<float(float, float)>& ground)
        {
            const auto bones = findGroundFitBones(mSkeleton);
            EXPECT_TRUE(bones.has_value());
            if (bones)
                fitToGround(mSkeleton, *bones, local, ground, 1.f);
            return positions(local);
        }

        int bone(const char* name) const { return *mSkeleton.find(name); }
    };

    TEST_F(JediwindGroundFit, flatGroundLeavesThePoseAlone)
    {
        const auto before = positions(mLying);
        const auto after = fit(mLying, [](float, float) { return 0.f; });
        for (std::size_t b = 0; b < before.size(); ++b)
            EXPECT_LT((after[b] - before[b]).length(), 0.01f) << mSkeleton.mNames[b];
    }

    TEST_F(JediwindGroundFit, standingIsNotTilted)
    {
        const auto before = positions(mSkeleton.mBindLocal);
        const auto after = fit(mSkeleton.mBindLocal, [](float, float y) { return 0.3f * y; });
        for (std::size_t b = 0; b < before.size(); ++b)
            EXPECT_LT((after[b] - before[b]).length(), 0.01f) << mSkeleton.mNames[b];
    }

    TEST_F(JediwindGroundFit, bodyLyingUpASlopeFollowsIt)
    {
        const auto ground = [](float, float y) { return 0.3f * y; };
        const auto after = fit(mLying, ground);
        for (const char* name : { "Bip01 Pelvis", "Bip01 Head" })
        {
            const osg::Vec3f p = after[bone(name)];
            EXPECT_NEAR(p.z() - ground(p.x(), p.y()), 10.f, 2.f) << name;
        }
        for (const char* name : { "Bip01 L Foot", "Bip01 R Foot", "Bip01 L Hand", "Bip01 R Hand" })
        {
            const osg::Vec3f p = after[bone(name)];
            EXPECT_NEAR(p.z() - ground(p.x(), p.y()), 5.f, 2.f) << name;
        }
    }

    TEST_F(JediwindGroundFit, bodyLyingAcrossASlopeRollsWithIt)
    {
        const auto ground = [](float x, float) { return 0.4f * x; };
        const auto after = fit(mLying, ground);
        for (const char* name : { "Bip01 L Hand", "Bip01 R Hand", "Bip01 L Foot", "Bip01 R Foot" })
        {
            const osg::Vec3f p = after[bone(name)];
            EXPECT_NEAR(p.z() - ground(p.x(), p.y()), 5.f, 3.f) << name;
        }
    }

    TEST_F(JediwindGroundFit, legsOverADropHangDownWithinLimits)
    {
        // The ground falls away 60 units past y = -30: the legs bend down over the edge.
        const auto ground = [](float, float y) { return y < -30.f ? -60.f : 0.f; };
        const auto before = positions(mLying);
        const auto after = fit(mLying, ground);
        const int foot = bone("Bip01 L Foot");
        EXPECT_LT(after[foot].z(), before[foot].z() - 20.f);
        // The trunk tilts no more than its limit (35 degrees).
        const osg::Vec3f trunk = after[bone("Bip01 Head")] - after[bone("Bip01 Pelvis")];
        EXPECT_LT(std::abs(std::asin(trunk.z() / trunk.length())), 0.62f);
    }

    TEST(JediwindGroundGrid, interpolatesAndClampsAtTheEdge)
    {
        GroundGrid grid;
        for (int j = 0; j < GroundGrid::sSize; ++j)
            for (int i = 0; i < GroundGrid::sSize; ++i)
            {
                const osg::Vec2f p = GroundGrid::samplePoint(i, j);
                grid.set(i, j, 0.5f * p.x() - 0.25f * p.y());
            }
        EXPECT_NEAR(grid.heightAt(12.f, -37.f), 6.f + 9.25f, 1e-3f);
        const float edge = GroundGrid::samplePoint(GroundGrid::sSize - 1, 0).x();
        EXPECT_NEAR(grid.heightAt(edge + 500.f, 0.f), 0.5f * edge, 1e-3f);
        grid.set(0, 0, std::nullopt);
        const osg::Vec2f corner = GroundGrid::samplePoint(0, 0);
        EXPECT_NEAR(grid.heightAt(corner.x(), corner.y()), 0.f, 1e-3f);
    }
}
