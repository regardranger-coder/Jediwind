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
        // Too close for the circle's blades to meet: always high.
        EXPECT_EQ(lockKind(Quadrant::BottomRight, Quadrant::BottomLeft, 70.f), LockKind::Top);
        EXPECT_EQ(lockKind(Quadrant::BottomRight, Quadrant::BottomLeft, 120.f), LockKind::Circle);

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
        EXPECT_NEAR(pressed.getPosition(), 0.3f, 1e-5f);
        pressed.update(0.1f, 8, 0);
        ASSERT_TRUE(pressed.getWinner().has_value());
        EXPECT_EQ(*pressed.getWinner(), 0);
        EXPECT_EQ(pressed.getPosition(), 1.f);

        // Three times as strong (bias 0.5): 0.175 per second toward the first side.
        SaberLock drift(75.f, 25.f);
        drift.update(1.f, 0, 0);
        EXPECT_NEAR(drift.getPosition(), 0.175f, 1e-5f);
        // The weaker side can fight back by pressing.
        drift.update(0.f, 0, 4);
        EXPECT_NEAR(drift.getPosition(), -0.225f, 1e-5f);
        EXPECT_FALSE(drift.getWinner().has_value());
    }

    TEST(JediwindSaberLock, posesGlideAfterThePresses)
    {
        SaberLock lock(50.f, 50.f);
        lock.update(1.f / 60.f, 3, 0);
        EXPECT_NEAR(lock.getPosition(), 0.3f, 1e-5f);
        EXPECT_LT(lock.getShownPosition(), 0.05f); // no jump
        float last = lock.getShownPosition();
        for (int i = 0; i < 60; ++i)
        {
            lock.update(1.f / 60.f, 0, 0);
            EXPECT_GE(lock.getShownPosition(), last);
            last = lock.getShownPosition();
        }
        EXPECT_NEAR(last, 0.3f, 0.01f);
    }

    TEST(JediwindSaberLock, pairedPosesRunInStepExceptTwoStaffs)
    {
        const auto pair = [](SaberStyle a, SaberStyle b, float advantage) {
            return std::pair{ lockPoseProgress(a, b, false, advantage), lockPoseProgress(b, a, true, -advantage) };
        };
        for (const float advantage : { -1.f, -0.3f, 0.f, 0.6f, 1.f })
        {
            for (const auto& [a, b] : { std::pair{ SaberStyle::Fast, SaberStyle::Strong },
                     std::pair{ SaberStyle::Medium, SaberStyle::Staff }, std::pair{ SaberStyle::Staff, SaberStyle::Fast } })
            {
                const auto [first, second] = pair(a, b, advantage);
                EXPECT_FLOAT_EQ(first, second);
            }
            const auto [first, second] = pair(SaberStyle::Staff, SaberStyle::Staff, advantage);
            EXPECT_FLOAT_EQ(first, 1.f - second);
            EXPECT_GE(first, 0.1f - 1e-5f);
            EXPECT_LE(first, 0.9f + 1e-5f);
        }
    }

    TEST(JediwindSaberLock, npcsPushFasterTheBetterTheyAre)
    {
        EXPECT_FLOAT_EQ(lockPressRate(0.f), 2.5f);
        EXPECT_FLOAT_EQ(lockPressRate(100.f), 4.5f);
        EXPECT_FLOAT_EQ(lockPressRate(300.f), 4.5f);
    }

    TEST(JediwindSaberLock, timeoutGoesToTheSideAheadThenTheStronger)
    {
        SaberLock ahead(50.f, 50.f);
        ahead.update(0.f, 0, 1);
        ahead.update(SaberLock::sMaxTime, 0, 0);
        ASSERT_TRUE(ahead.getWinner().has_value());
        EXPECT_EQ(*ahead.getWinner(), 1);

        SaberLock even(40.f, 60.f);
        even.update(0.f, 1, 0); // 0.1 ahead, but drift -0.07/s over 5 s brings it back past 0
        even.update(0.1f / 0.07f, 0, 0);
        EXPECT_NEAR(even.getPosition(), 0.f, 1e-5f);
        EXPECT_FALSE(even.getWinner().has_value());
        even.update(SaberLock::sMaxTime, 0, 0);
        ASSERT_TRUE(even.getWinner().has_value());
        EXPECT_EQ(*even.getWinner(), 1);
    }
}
