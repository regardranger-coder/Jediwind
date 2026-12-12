#include <components/jediwind/combat/bladeclash.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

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

    TEST(JediwindBladeClash, lockSpacingCrossesTheBladesMidLength)
    {
        // Upright blades leaning toward each other, fighters 20 apart: they pass each other by.
        const BladeSegment a{ { 0, 0, 100 }, { 60, 0, 180 } };
        const BladeSegment b{ { 20, 0, 100 }, { -40, 0, 180 } };
        const osg::Vec3f away(1, 0, 0);
        const float shift = crossingShift(a, b, away, 0.f, 100.f);
        EXPECT_NEAR(shift, 40.f, 2.f); // 60 apart: they cross half way up
        const BladeSegment moved{ b.mBase + away * shift, b.mTip + away * shift };
        EXPECT_LT(segmentDistance(a, moved), 2.f);
        // Never outside the range asked for.
        EXPECT_GE(crossingShift(a, b, away, 70.f, 100.f), 70.f);
    }

    TEST(JediwindBladeClash, wristsBringTwoBladesToOnePoint)
    {
        // Hands 80 apart, blades up and leaning in, passing each other 10 apart sideways.
        const HeldBlade a{ { { 0, -10, 0 }, { 0, 50, 60 } }, { 0, 0, 10 } };
        const HeldBlade b{ { { 10, 90, 0 }, { 10, 30, 60 } }, { 10, 80, 10 } };
        const osg::Vec3f at = meetingPoint(a, b);
        EXPECT_NEAR(at.x(), 5.f, 1e-3f);
        const auto turned = [&](const HeldBlade& held, float most) {
            const osg::Vec3f along = held.mBlade.mTip - held.mHand;
            return BladeSegment{ held.mHand, held.mHand + turnToward(along, at - held.mHand, most) * along };
        };
        EXPECT_LT(segmentDistance(turned(a, 1.f), turned(b, 1.f)), 1e-2f);
        // Never further than allowed.
        const osg::Vec3f along = a.mBlade.mTip - a.mHand;
        const osg::Vec3f little = turnToward(along, osg::Vec3f(0, 0, -1), 0.1f) * along;
        EXPECT_NEAR(std::acos(std::min(1.f, (little * along) / along.length2())), 0.1f, 1e-3f);
    }

    TEST(JediwindBladeClash, bladesMeetOffTheHilts)
    {
        // Closest at the hands: they are to meet 0.3 of the way up instead.
        const HeldBlade a{ { { 0, 0, 0 }, { -30, 0, 100 } }, { 0, 0, 0 } };
        const HeldBlade b{ { { 6, 0, 0 }, { 36, 0, 100 } }, { 6, 0, 0 } };
        EXPECT_NEAR(meetingPoint(a, b).z(), 30.f, 1e-3f);
        // A staff held at its middle may meet with its other end.
        const HeldBlade staff{ { { 0, 0, -50 }, { 0, 0, 50 } }, { 0, 0, 0 } };
        const HeldBlade low{ { { 20, 0, -60 }, { 5, 0, -30 } }, { 20, 0, -60 } };
        EXPECT_LT(meetingPoint(staff, low).z(), -25.f);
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

    TEST(JediwindBladeClash, onlyTwoSwingingBladesStopEachOther)
    {
        EXPECT_TRUE(bladesStopEachOther(true, true));
        // A resting blade leaves the swing to the defender's parry roll.
        EXPECT_FALSE(bladesStopEachOther(true, false));
        EXPECT_FALSE(bladesStopEachOther(false, true));
        EXPECT_FALSE(bladesStopEachOther(false, false));
    }

    TEST(JediwindBladeClash, bodyCapsuleFollowsTheCollisionBox)
    {
        const BodyCapsule body = bodyCapsule(osg::Vec3f(100, 0, 10), osg::Vec3f(28, 20, 64));
        EXPECT_FLOAT_EQ(body.mRadius, 20.f); // the narrower side
        EXPECT_EQ(body.mBottom, osg::Vec3f(100, 0, 30));
        EXPECT_EQ(body.mTop, osg::Vec3f(100, 0, 118)); // 10 + 128 - 20
    }

    TEST(JediwindBladeClash, sweptBladeEntersTheBody)
    {
        const BodyCapsule body = bodyCapsule(osg::Vec3f(0, 0, 0), osg::Vec3f(20, 20, 64));
        // A horizontal blade at chest height swings from beside the body across it.
        const BladeSegment before{ { 80, -100, 80 }, { 80, -10, 80 } };
        const BladeSegment after{ { -80, -100, 80 }, { -80, -10, 80 } };
        const std::optional<osg::Vec3f> hit = sweptBodyContact(before, after, body, 8);
        ASSERT_TRUE(hit.has_value());
        EXPECT_NEAR(hit->z(), 80.f, 1e-3f);
        EXPECT_NEAR(hit->y(), -10.f, 1e-3f); // the tip reaches in
        EXPECT_LT(std::abs(hit->x()), 20.f);

        // The same swing a little further away only grazes the air.
        const BladeSegment farBefore{ { 80, -100, 80 }, { 80, -30, 80 } };
        const BladeSegment farAfter{ { -80, -100, 80 }, { -80, -30, 80 } };
        EXPECT_FALSE(sweptBodyContact(farBefore, farAfter, body, 8).has_value());

        // Over the head misses too.
        const BladeSegment highBefore{ { 80, -50, 150 }, { 80, 50, 150 } };
        const BladeSegment highAfter{ { -80, -50, 150 }, { -80, 50, 150 } };
        EXPECT_FALSE(sweptBodyContact(highBefore, highAfter, body, 8).has_value());
    }
}
