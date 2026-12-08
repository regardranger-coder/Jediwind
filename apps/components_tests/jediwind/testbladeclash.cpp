#include <components/jediwind/combat/bladeclash.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindBladeClash, segmentRunsAlongWeaponAxis)
    {
        EXPECT_FALSE(segmentAlongY(osg::BoundingBox()).has_value());
        const auto segment = segmentAlongY(osg::BoundingBox(-1, -10, -2, 3, 90, 2));
        ASSERT_TRUE(segment.has_value());
        EXPECT_EQ(segment->mBase, osg::Vec3f(1, -10, 0));
        EXPECT_EQ(segment->mTip, osg::Vec3f(1, 90, 0));
    }

    TEST(JediwindBladeClash, closestPointsOfCrossingSegments)
    {
        // An X seen from above, one blade 3 units over the other.
        const BladeSegment a{ { -10, 0, 3 }, { 10, 0, 3 } };
        const BladeSegment b{ { 0, -10, 0 }, { 0, 10, 0 } };
        osg::Vec3f onA;
        osg::Vec3f onB;
        EXPECT_NEAR(segmentDistance(a, b, &onA, &onB), 3.f, 1e-5f);
        EXPECT_NEAR((onA - osg::Vec3f(0, 0, 3)).length(), 0.f, 1e-5f);
        EXPECT_NEAR((onB - osg::Vec3f(0, 0, 0)).length(), 0.f, 1e-5f);
    }

    TEST(JediwindBladeClash, closestPointsClampToSegmentEnds)
    {
        // b would cross a's line beyond a's tip: the closest point is the tip.
        const BladeSegment a{ { 0, 0, 0 }, { 10, 0, 0 } };
        const BladeSegment b{ { 14, -5, 0 }, { 14, 5, 0 } };
        osg::Vec3f onA;
        EXPECT_NEAR(segmentDistance(a, b, &onA), 4.f, 1e-5f);
        EXPECT_NEAR((onA - osg::Vec3f(10, 0, 0)).length(), 0.f, 1e-5f);

        // Parallel, overlapping: the gap between the lines.
        EXPECT_NEAR(segmentDistance(a, { { 2, 5, 0 }, { 8, 5, 0 } }), 5.f, 1e-5f);
        // Parallel, end to end along the same line.
        EXPECT_NEAR(segmentDistance(a, { { 13, 0, 0 }, { 20, 0, 0 } }), 3.f, 1e-5f);
        // Degenerate segments are points.
        EXPECT_NEAR(segmentDistance({ { 0, 0, 0 }, { 0, 0, 0 } }, { { 0, 3, 4 }, { 0, 3, 4 } }), 5.f, 1e-5f);
        EXPECT_NEAR(segmentDistance({ { 5, 2, 0 }, { 5, 2, 0 } }, a), 2.f, 1e-5f);
    }

    TEST(JediwindBladeClash, sweptTestCatchesBladesThatPassBetweenFrames)
    {
        // A vertical blade sweeps from x = -20 to x = +20 in one frame across a
        // horizontal blade along Y: neither end position is near it, the
        // swept motion is.
        const BladeSegment still{ { 0, -10, 5 }, { 0, 10, 5 } };
        const BladeSegment before{ { -20, 0, 0 }, { -20, 0, 10 } };
        const BladeSegment after{ { 20, 0, 0 }, { 20, 0, 10 } };
        EXPECT_GT(segmentDistance(before, still), 19.f);
        EXPECT_GT(segmentDistance(after, still), 19.f);
        EXPECT_FALSE(sweptContact(before, after, still, still, 4.f, 1).has_value());
        const auto contact = sweptContact(before, after, still, still, 4.f, 8);
        ASSERT_TRUE(contact.has_value());
        EXPECT_NEAR(contact->x(), 0.f, 4.f);
        EXPECT_NEAR(contact->z(), 5.f, 1e-4f);
        // Far apart all the way: no contact.
        const BladeSegment far{ { 0, -10, 50 }, { 0, 10, 50 } };
        EXPECT_FALSE(sweptContact(before, after, far, far, 4.f, 8).has_value());
    }
}
