#include <components/jediwind/effects/clashflare.hpp>
#include <components/jediwind/effects/effectinstance.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Effects;

    TEST(JediwindClashFlareTest, growsWithDistanceButShrinksOnScreen)
    {
        EXPECT_GT(flareRadius(400.f), flareRadius(100.f));
        EXPECT_LT(flareRadius(400.f) / 400.f, flareRadius(100.f) / 100.f);
        EXPECT_FLOAT_EQ(flareDistanceFade(200.f), 1.f);
        EXPECT_FLOAT_EQ(flareDistanceFade(10000.f), 0.f);
    }

    TEST(JediwindClashFlareTest, burstStartsFullAndGlowsAddUp)
    {
        EXPECT_FLOAT_EQ(flareEnvelope(FlareKind::Burst, 0.f), 1.f);
        EXPECT_FLOAT_EQ(flareEnvelope(FlareKind::Burst, 1.f), 0.f);
        EXPECT_GT(flareEnvelope(FlareKind::Burst, 0.2f), flareEnvelope(FlareKind::Burst, 0.6f));
        // Glows started half a life apart overlap into an even light.
        for (float t = 0.f; t <= 0.5f; t += 0.1f)
            EXPECT_NEAR(flareEnvelope(FlareKind::Glow, t) + flareEnvelope(FlareKind::Glow, t + 0.5f), 1.f, 1e-5f);
    }

    TEST(JediwindClashFlareTest, livesItsTimeWithoutAnImage)
    {
        ClashFlare flare(nullptr, osg::Vec3f(0.2f, 0.4f, 1.f), 1.f, 0.2f, FlareKind::Burst);
        ASSERT_EQ(flare.getNode()->getNumChildren(), 1u);
        EXPECT_FLOAT_EQ(flare.getBrightness(), 1.f);
        EXPECT_TRUE(flare.update(0.1f));
        EXPECT_LT(flare.getBrightness(), 1.f);
        EXPECT_FALSE(flare.update(0.15f));
        EXPECT_FLOAT_EQ(flare.getBrightness(), 0.f);
    }

    TEST(JediwindClashFlareTest, lockSparksAreLighterThanAClash)
    {
        const osg::Vec3f blue(0.2f, 0.4f, 1.f);
        const EffectFile beat = lockSparksEffect(blue);
        ASSERT_FALSE(beat.mPrimitives.empty());
        EXPECT_LT(beat.mPrimitives.size(), cinematicClashEffect(blue, blue, 1.f).mPrimitives.size());
    }
}
