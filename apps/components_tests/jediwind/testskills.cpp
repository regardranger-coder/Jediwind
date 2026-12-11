#include <components/jediwind/combat/skills.hpp>

#include <gtest/gtest.h>

#include <cmath>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindSkills, swingSpeedIsOneForAnAverageFreshFighter)
    {
        EXPECT_FLOAT_EQ(swingSpeed(1.5f, 50.f, 1.25f), 1.f);
        EXPECT_FLOAT_EQ(swingSpeed(1.4f, 50.f, 1.25f), std::sqrt(1.4f / 1.5f));
    }

    TEST(JediwindSkills, swingSpeedGrowsWithSkill)
    {
        EXPECT_FLOAT_EQ(swingSpeed(1.5f, 0.f, 1.25f), 0.9f);
        EXPECT_FLOAT_EQ(swingSpeed(1.5f, 25.f, 1.25f), 0.95f);
        EXPECT_FLOAT_EQ(swingSpeed(1.5f, 100.f, 1.25f), 1.15f);
        EXPECT_LT(swingSpeed(1.5f, 30.f, 1.25f), swingSpeed(1.5f, 70.f, 1.25f));
        // Fortified skills beyond 100 count as 100.
        EXPECT_FLOAT_EQ(swingSpeed(1.5f, 150.f, 1.25f), swingSpeed(1.5f, 100.f, 1.25f));
    }

    TEST(JediwindSkills, exhaustionSlowsSwings)
    {
        EXPECT_FLOAT_EQ(swingSpeed(1.5f, 50.f, 0.75f), 0.92f);
        EXPECT_LT(swingSpeed(1.5f, 50.f, 1.f), 1.f);
        EXPECT_GT(swingSpeed(1.5f, 50.f, 1.f), 0.92f);
    }

    TEST(JediwindSkills, weaponSpeedCountsWithinLimits)
    {
        // A Morrowind longsword (speed 1) is slower than a saber.
        EXPECT_NEAR(swingSpeed(1.f, 50.f, 1.25f), 0.8165f, 1e-4f);
        // A Morrowind dagger (speed 2.5) and a very slow weapon stay watchable.
        EXPECT_FLOAT_EQ(swingSpeed(2.5f, 50.f, 1.25f), 1.15f);
        EXPECT_FLOAT_EQ(swingSpeed(0.5f, 50.f, 1.25f), 0.8f);
        // Overall limits.
        EXPECT_FLOAT_EQ(swingSpeed(2.5f, 100.f, 1.25f), 1.15f * 1.15f);
        EXPECT_LE(swingSpeed(100.f, 100.f, 1.25f), sSwingSpeedMax);
        EXPECT_FLOAT_EQ(swingSpeed(0.5f, 0.f, 0.75f), sSwingSpeedMin);
        EXPECT_FLOAT_EQ(sSwingSpeedMin, 0.7f);
    }

    TEST(JediwindSkills, movesTrainTheirSkill)
    {
        EXPECT_EQ(trainedSkill(TrainedMove::Flip), TrainedSkill::Acrobatics);
        EXPECT_EQ(trainedSkill(TrainedMove::Aerial), TrainedSkill::Acrobatics);
        EXPECT_EQ(trainedSkill(TrainedMove::Roll), TrainedSkill::Acrobatics);
        EXPECT_EQ(trainedSkill(TrainedMove::WallMove), TrainedSkill::Acrobatics);
        EXPECT_EQ(trainedSkill(TrainedMove::KickHit), TrainedSkill::HandToHand);
        EXPECT_EQ(trainedSkill(TrainedMove::ForcePower), TrainedSkill::Mysticism);
    }

    TEST(JediwindSkills, harderMovesTeachMore)
    {
        EXPECT_LT(trainingFactor(TrainedMove::Roll), trainingFactor(TrainedMove::Flip));
        EXPECT_LT(trainingFactor(TrainedMove::Flip), trainingFactor(TrainedMove::Aerial));
        EXPECT_LT(trainingFactor(TrainedMove::Aerial), trainingFactor(TrainedMove::WallMove));
        EXPECT_FLOAT_EQ(trainingFactor(TrainedMove::KickHit), 1.f);
    }
}
