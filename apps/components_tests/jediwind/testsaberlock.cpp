#include <components/jediwind/combat/saberlock.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindSaberLock, kindAndSequenceNames)
    {
        EXPECT_EQ(lockKind(Quadrant::Top, Quadrant::TopLeft), LockKind::Top);
        EXPECT_EQ(lockKind(Quadrant::TopRight, Quadrant::Left), LockKind::Circle);
        EXPECT_EQ(lockKind(Quadrant::BottomRight, Quadrant::BottomLeft), LockKind::Circle);

        EXPECT_EQ(lockSequence(SaberStyle::Medium, SaberStyle::Fast, LockKind::Top, false), "BOTH_LK_S_S_T_L_1");
        EXPECT_EQ(lockSequence(SaberStyle::Strong, SaberStyle::Medium, LockKind::Top, true), "BOTH_LK_S_S_T_L_2");
        // Mixed pairs: each side uses its own first pose.
        EXPECT_EQ(lockSequence(SaberStyle::Staff, SaberStyle::Fast, LockKind::Circle, true), "BOTH_LK_ST_S_S_L_1");
        EXPECT_EQ(lockSequence(SaberStyle::Staff, SaberStyle::Staff, LockKind::Circle, true), "BOTH_LK_ST_ST_S_L_2");
        EXPECT_EQ(lockBreakSequence(SaberStyle::Fast, SaberStyle::Staff, LockKind::Top, true), "BOTH_LK_S_ST_T_SB_1_W");
        EXPECT_EQ(lockBreakSequence(SaberStyle::Fast, SaberStyle::Fast, LockKind::Circle, false), "BOTH_LK_S_S_S_SB_1_L");
        EXPECT_EQ(lockSequence(SaberStyle::None, SaberStyle::Fast, LockKind::Top, false), "");
    }

    TEST(JediwindSaberLock, powerFollowsSkillStrengthLuckAndFatigue)
    {
        EXPECT_FLOAT_EQ(lockPower(50.f, 40.f, 30.f, 1.f), 61.f);
        EXPECT_FLOAT_EQ(lockPower(50.f, 40.f, 30.f, 0.5f), 30.5f);
        EXPECT_EQ(lockPower(50.f, 40.f, 30.f, -1.f), 0.f);
    }

    TEST(JediwindSaberLock, pressesPushAndTheStrongerDrifts)
    {
        SaberLock pressed(50.f, 50.f);
        pressed.update(0.1f, 3, 0);
        EXPECT_NEAR(pressed.getPosition(), 0.45f, 1e-5f);
        EXPECT_NEAR(pressed.firstPoseProgress(), 0.275f, 1e-5f);
        EXPECT_NEAR(pressed.secondPoseProgress(), 0.725f, 1e-5f);
        pressed.update(0.1f, 4, 0);
        ASSERT_TRUE(pressed.getWinner().has_value());
        EXPECT_EQ(*pressed.getWinner(), 0);
        EXPECT_EQ(pressed.getPosition(), 1.f);

        // Three times as strong (bias 0.5): 0.25 per second toward the first side.
        SaberLock drift(75.f, 25.f);
        drift.update(1.f, 0, 0);
        EXPECT_NEAR(drift.getPosition(), 0.25f, 1e-5f);
        // The weaker side can fight back by pressing.
        drift.update(0.f, 0, 4);
        EXPECT_NEAR(drift.getPosition(), -0.35f, 1e-5f);
        EXPECT_FALSE(drift.getWinner().has_value());
    }

    TEST(JediwindSaberLock, timeoutGoesToTheSideAheadThenTheStronger)
    {
        SaberLock ahead(50.f, 50.f);
        ahead.update(0.f, 0, 1);
        ahead.update(SaberLock::sMaxTime, 0, 0);
        ASSERT_TRUE(ahead.getWinner().has_value());
        EXPECT_EQ(*ahead.getWinner(), 1);

        SaberLock even(40.f, 60.f);
        even.update(0.f, 1, 0); // 0.15 ahead, but drift -0.1/s over 3 s brings it back past 0
        even.update(1.5f, 0, 0);
        EXPECT_NEAR(even.getPosition(), 0.f, 1e-5f);
        even.update(1.5f, 0, 0);
        ASSERT_TRUE(even.getWinner().has_value());
        EXPECT_EQ(*even.getWinner(), 1);
    }
}
