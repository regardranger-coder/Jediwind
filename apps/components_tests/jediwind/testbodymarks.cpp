#include <components/jediwind/effects/bodymarks.hpp>

#include <osg/Group>

#include <cmath>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Effects;

    void expectNear(const osg::Vec3f& actual, const osg::Vec3f& expected)
    {
        EXPECT_NEAR(actual.x(), expected.x(), 1e-4f);
        EXPECT_NEAR(actual.y(), expected.y(), 1e-4f);
        EXPECT_NEAR(actual.z(), expected.z(), 1e-4f);
    }

    TEST(JediwindBodyMarks, glowCoolsAndBurnFadesAtTheEnd)
    {
        const BodyMarkTiming timing;
        EXPECT_FLOAT_EQ(bodyMarkGlow(0.f, timing), 1.f);
        EXPECT_FLOAT_EQ(bodyMarkGlow(1.25f, timing), 0.25f); // half the glow time: a quarter
        EXPECT_FLOAT_EQ(bodyMarkGlow(3.f, timing), 0.f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(0.f, timing), 1.f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(170.f, timing), 1.f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(175.f, timing), 0.5f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(180.f, timing), 0.f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(500.f, timing), 0.f);
    }

    TEST(JediwindBodyMarks, surfaceIsSoughtFromTheCutsSideInToTheAxis)
    {
        const SurfaceProbe probe
            = bodySurfaceProbe(osg::Vec3f(110, 200, 95), osg::Vec3f(100, 200, 0), osg::Vec3f(0, 1, 0), 60.f);
        expectNear(probe.mStart, osg::Vec3f(160, 200, 95));
        expectNear(probe.mEnd, osg::Vec3f(100, 200, 95));

        // A cut on the axis itself: the fallback side, flattened.
        const SurfaceProbe onAxis
            = bodySurfaceProbe(osg::Vec3f(0, 0, 50), osg::Vec3f(0, 0, 0), osg::Vec3f(0, 3, 9), 60.f);
        expectNear(onAxis.mStart, osg::Vec3f(0, 60, 50));
        // And with no usable fallback either.
        const SurfaceProbe noSide
            = bodySurfaceProbe(osg::Vec3f(0, 0, 50), osg::Vec3f(0, 0, 0), osg::Vec3f(0, 0, 1), 60.f);
        expectNear(noSide.mStart, osg::Vec3f(60, 0, 50));
    }

    TEST(JediwindBodyMarks, frameLaysTheStreakAlongTheSweepOnTheSurface)
    {
        const osg::Matrixf frame
            = bodyMarkFrame(osg::Vec3f(10, 0, 0), osg::Vec3f(2, 0, 0), osg::Vec3f(1, 0, 1), 0.5f);
        expectNear(osg::Vec3f(0, 0, 0) * frame, osg::Vec3f(10.5f, 0, 0)); // lifted off the surface
        expectNear(osg::Vec3f(1, 0, 0) * frame - osg::Vec3f(0, 0, 0) * frame, osg::Vec3f(0, 0, 1)); // streak
        expectNear(osg::Vec3f(0, 0, 1) * frame - osg::Vec3f(0, 0, 0) * frame, osg::Vec3f(1, 0, 0)); // out

        // A sweep straight into the surface still gives a square frame.
        const osg::Matrixf into = bodyMarkFrame(osg::Vec3f(), osg::Vec3f(1, 0, 0), osg::Vec3f(-3, 0, 0), 0.f);
        const osg::Vec3f u = osg::Vec3f(1, 0, 0) * into;
        const osg::Vec3f v = osg::Vec3f(0, 1, 0) * into;
        EXPECT_NEAR(u.length(), 1.f, 1e-4f);
        EXPECT_NEAR(v.length(), 1.f, 1e-4f);
        EXPECT_NEAR(u * v, 0.f, 1e-4f);
        EXPECT_NEAR(u.x(), 0.f, 1e-4f);
    }

    TEST(JediwindBodyMarks, nearestBoneIsTheNearestSegment)
    {
        const std::vector<BoneSegment> bones = {
            { osg::Vec3f(0, 0, 0), osg::Vec3f(0, 0, 50) }, // spine
            { osg::Vec3f(20, 0, 40), osg::Vec3f(20, 0, 10) }, // arm, hanging
            { osg::Vec3f(0, 0, 60), osg::Vec3f(0, 0, 60) }, // head, a point
        };
        EXPECT_EQ(nearestBoneSegment(osg::Vec3f(17, 0, 15), bones), 1u); // by the forearm, far from its joint
        EXPECT_EQ(nearestBoneSegment(osg::Vec3f(4, 0, 20), bones), 0u);
        EXPECT_EQ(nearestBoneSegment(osg::Vec3f(0, 3, 66), bones), 2u);
        EXPECT_EQ(nearestBoneSegment(osg::Vec3f(), {}), 0u);
    }

    TEST(JediwindBodyMarks, markHasTheBurnAndTheGlowAndItsOwnClock)
    {
        const osg::ref_ptr<osg::Node> mark
            = makeBodyMark(new osg::Texture2D, new osg::Texture2D, 7.f, 3, BodyMarkTiming{});
        const osg::Group* group = mark->asGroup();
        ASSERT_NE(group, nullptr);
        EXPECT_EQ(group->getNumChildren(), 2u);
        EXPECT_NE(mark->getUpdateCallback(), nullptr);
        EXPECT_NEAR(group->getBound().radius() * 2.f, std::sqrt(2.f) * 7.f, 1e-3f); // a 7 by 7 square

        const osg::ref_ptr<osg::Node> bare = makeBodyMark(nullptr, nullptr, 7.f, 3, BodyMarkTiming{});
        EXPECT_EQ(bare->asGroup()->getNumChildren(), 0u);
    }
}
