#include <components/jediwind/combat/alignment.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindAlignment, powersHaveSides)
    {
        EXPECT_EQ(forcePowerSide(ForcePower::Heal), ForceSide::Light);
        EXPECT_EQ(forcePowerSide(ForcePower::MindTrick), ForceSide::Light);
        EXPECT_EQ(forcePowerSide(ForcePower::Grip), ForceSide::Dark);
        EXPECT_EQ(forcePowerSide(ForcePower::Rage), ForceSide::Dark);
        EXPECT_EQ(forcePowerSide(ForcePower::Push), ForceSide::Neutral);
        EXPECT_EQ(forcePowerSide(ForcePower::SaberThrow), ForceSide::Neutral);
    }

    TEST(JediwindAlignment, sidesStartAtTheThreshold)
    {
        EXPECT_EQ(alignmentSide(75.f), ForceSide::Light);
        EXPECT_EQ(alignmentSide(74.f), ForceSide::Neutral);
        EXPECT_EQ(alignmentSide(-74.f), ForceSide::Neutral);
        EXPECT_EQ(alignmentSide(-75.f), ForceSide::Dark);
    }

    TEST(JediwindAlignment, costsFollowTheSide)
    {
        // Neutral: as listed.
        EXPECT_FLOAT_EQ(alignedForceCost(40.f, ForcePower::Grip, 0.f), 40.f);
        EXPECT_FLOAT_EQ(alignedForceCost(40.f, ForcePower::Heal, 0.f), 40.f);
        // Fully dark: dark powers a quarter less, light a quarter more.
        EXPECT_FLOAT_EQ(alignedForceCost(40.f, ForcePower::Grip, -150.f), 30.f);
        EXPECT_FLOAT_EQ(alignedForceCost(40.f, ForcePower::Heal, -150.f), 50.f);
        EXPECT_FLOAT_EQ(alignedForceCost(40.f, ForcePower::Heal, -400.f), 50.f);
        // Fully light: the other way about.
        EXPECT_FLOAT_EQ(alignedForceCost(40.f, ForcePower::Heal, 150.f), 30.f);
        EXPECT_FLOAT_EQ(alignedForceCost(40.f, ForcePower::Lightning, 150.f), 50.f);
        // Neutral powers never change.
        EXPECT_FLOAT_EQ(alignedForceCost(20.f, ForcePower::Push, -150.f), 20.f);
        EXPECT_FLOAT_EQ(alignedForceCost(20.f, ForcePower::Push, 150.f), 20.f);
    }

    TEST(JediwindAlignment, masteryNeedsTheSide)
    {
        EXPECT_EQ(alignedForcePowerLevel(3, ForcePower::Grip, 0.f), 2);
        EXPECT_EQ(alignedForcePowerLevel(3, ForcePower::Grip, -75.f), 3);
        EXPECT_EQ(alignedForcePowerLevel(3, ForcePower::Grip, 100.f), 2);
        EXPECT_EQ(alignedForcePowerLevel(3, ForcePower::Heal, 75.f), 3);
        EXPECT_EQ(alignedForcePowerLevel(3, ForcePower::Heal, -100.f), 2);
        EXPECT_EQ(alignedForcePowerLevel(1, ForcePower::Heal, -100.f), 1);
        EXPECT_EQ(alignedForcePowerLevel(3, ForcePower::Push, -100.f), 3);
    }

    TEST(JediwindAlignment, aSidesOwnPeopleKnowOnlyTheirPowers)
    {
        EXPECT_EQ(sideOnlyForcePowerLevel(3, ForcePower::Lightning, -150.f), 3);
        EXPECT_EQ(sideOnlyForcePowerLevel(3, ForcePower::Heal, -150.f), 0);
        EXPECT_EQ(sideOnlyForcePowerLevel(2, ForcePower::Grip, 100.f), 0);
        EXPECT_EQ(sideOnlyForcePowerLevel(2, ForcePower::Protect, 100.f), 2);
        EXPECT_EQ(sideOnlyForcePowerLevel(2, ForcePower::Push, 100.f), 2); // neutral powers for all
        EXPECT_EQ(sideOnlyForcePowerLevel(2, ForcePower::Grip, 0.f), 2); // a neutral rating: no limit
    }

    TEST(JediwindAlignment, corruptionGrowsDarkerThanFifty)
    {
        EXPECT_FLOAT_EQ(darkSideCorruption(200.f), 0.f);
        EXPECT_FLOAT_EQ(darkSideCorruption(-50.f), 0.f);
        EXPECT_FLOAT_EQ(darkSideCorruption(-100.f), 0.5f);
        EXPECT_FLOAT_EQ(darkSideCorruption(-150.f), 1.f);
        EXPECT_FLOAT_EQ(darkSideCorruption(-500.f), 1.f);
    }
}
