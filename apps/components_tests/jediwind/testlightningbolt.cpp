#include <components/jediwind/effects/lightningbolt.hpp>

#include <gtest/gtest.h>

#include <cmath>

namespace
{
    using namespace Jediwind::Effects;

    float distanceFromLine(const osg::Vec3f& point, const osg::Vec3f& from, const osg::Vec3f& to)
    {
        osg::Vec3f axis = to - from;
        axis.normalize();
        const osg::Vec3f offset = point - from;
        return (offset - axis * (offset * axis)).length();
    }

    TEST(JediwindLightningBoltTest, mainChannelRunsFromHandToTarget)
    {
        const osg::Vec3f hand(10, 20, 100);
        const osg::Vec3f target(410, 20, 110);
        const BoltShape shape;
        const std::vector<BoltSegment> bolt = makeLightningBolt(hand, target, shape, 7);
        const int main = mainChannelSegments(shape);
        ASSERT_EQ(main, 32);
        ASSERT_GE(static_cast<int>(bolt.size()), main);
        EXPECT_EQ(bolt.front().mFrom, hand);
        EXPECT_EQ(bolt[main - 1].mTo, target);
        for (int i = 0; i + 1 < main; ++i)
            EXPECT_EQ(bolt[i].mTo, bolt[i + 1].mFrom) << "gap after segment " << i;
    }

    TEST(JediwindLightningBoltTest, staysNearTheLineAndIsJagged)
    {
        const osg::Vec3f hand(0, 0, 0);
        const osg::Vec3f target(0, 500, 0);
        const BoltShape shape;
        const std::vector<BoltSegment> bolt = makeLightningBolt(hand, target, shape, 3);
        const int main = mainChannelSegments(shape);
        // The displacements halve at each level, so their sum is under twice the first, on each of two axes.
        const float bound = 2.f * std::sqrt(2.f) * shape.mJitter * 500.f;
        float widest = 0.f;
        for (int i = 0; i < main; ++i)
        {
            const float off = distanceFromLine(bolt[i].mTo, hand, target);
            EXPECT_LE(off, bound);
            widest = std::max(widest, off);
        }
        EXPECT_GT(widest, 5.f); // not a straight line
    }

    TEST(JediwindLightningBoltTest, forksAreThinnerDimmerAndLeaveTheChannel)
    {
        const BoltShape shape;
        const std::vector<BoltSegment> bolt = makeLightningBolt({ 0, 0, 0 }, { 300, 0, 0 }, shape, 11);
        const int main = mainChannelSegments(shape);
        ASSERT_GT(static_cast<int>(bolt.size()), main);
        for (std::size_t i = main; i < bolt.size(); ++i)
        {
            EXPECT_LT(bolt[i].mWidth, bolt[main - 1].mWidth);
            EXPECT_LT(bolt[i].mBrightness, 1.f);
        }
        // The first fork starts on a point of the main channel.
        bool onChannel = false;
        for (int i = 0; i < main; ++i)
            onChannel = onChannel || bolt[main].mFrom == bolt[i].mTo;
        EXPECT_TRUE(onChannel);
        // The channel tapers towards the target.
        EXPECT_GT(bolt[0].mWidth, bolt[main - 1].mWidth);
    }

    TEST(JediwindLightningBoltTest, sameSeedSameBoltOtherSeedOtherBolt)
    {
        const BoltShape shape;
        const auto a = makeLightningBolt({ 0, 0, 0 }, { 0, 0, 300 }, shape, 5);
        const auto b = makeLightningBolt({ 0, 0, 0 }, { 0, 0, 300 }, shape, 5);
        const auto c = makeLightningBolt({ 0, 0, 0 }, { 0, 0, 300 }, shape, 6);
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t i = 0; i < a.size(); ++i)
            EXPECT_EQ(a[i].mTo, b[i].mTo);
        EXPECT_NE(a[3].mTo, c[3].mTo);
    }

    TEST(JediwindLightningBoltTest, degenerateBoltsAreSafe)
    {
        BoltShape shape;
        const auto zero = makeLightningBolt({ 1, 1, 1 }, { 1, 1, 1 }, shape, 1);
        EXPECT_EQ(zero.size(), 1u);
        shape.mDepth = 0;
        shape.mBranches = 0;
        const auto straight = makeLightningBolt({ 0, 0, 0 }, { 10, 0, 0 }, shape, 1);
        ASSERT_EQ(straight.size(), 1u);
        EXPECT_EQ(straight[0].mTo, osg::Vec3f(10, 0, 0));
    }
}
