#include <components/jediwind/combat/force.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindForce, namesRoundTrip)
    {
        for (ForcePower power : { ForcePower::Push, ForcePower::Pull, ForcePower::Jump, ForcePower::Heal })
            EXPECT_EQ(forcePowerFromName(forcePowerName(power)), power);
        EXPECT_EQ(forcePowerFromName("lightning"), ForcePower::None);
        EXPECT_EQ(forcePowerFromName(""), ForcePower::None);
        EXPECT_TRUE(forcePowerName(ForcePower::None).empty());
    }

    TEST(JediwindForce, poolGrowsWithWillpowerAndMysticism)
    {
        EXPECT_FLOAT_EQ(maxForce(0.f, 0.f), 50.f);
        EXPECT_FLOAT_EQ(maxForce(50.f, 50.f), 100.f);
        EXPECT_FLOAT_EQ(maxForce(100.f, 100.f), 150.f);
        EXPECT_FLOAT_EQ(maxForce(-20.f, -20.f), 50.f); // drained attributes
    }

    TEST(JediwindForce, regenFillsAnAveragePoolInAboutTenSeconds)
    {
        EXPECT_FLOAT_EQ(forceRegen(50.f), 10.f);
        EXPECT_FLOAT_EQ(forceRegen(0.f), 5.f);
        EXPECT_NEAR(maxForce(50.f, 50.f) / forceRegen(50.f), 10.f, 1e-4f);
    }

    TEST(JediwindForce, costs)
    {
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Push), 20.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Pull), 20.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Jump), 15.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Heal), 35.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::None), 0.f);
    }

    TEST(JediwindForce, sequences)
    {
        EXPECT_EQ(forcePowerSequence(ForcePower::Push), "BOTH_FORCEPUSH");
        EXPECT_EQ(forcePowerSequence(ForcePower::Pull), "BOTH_FORCEPULL");
        EXPECT_EQ(forcePowerSequence(ForcePower::Heal), "BOTH_FORCEHEAL_QUICK");
        EXPECT_EQ(forcePowerSequence(ForcePower::Jump), "BOTH_FORCEJUMP1");
        EXPECT_EQ(forcePowerSequence(ForcePower::Jump, Direction::Forward), "BOTH_FORCEJUMP1");
        const JumpSequences back = forceJumpSequences(Direction::Back);
        EXPECT_EQ(back.mStart, "BOTH_FORCEJUMPBACK1");
        EXPECT_EQ(back.mInAir, "BOTH_FORCEINAIRBACK1");
        EXPECT_EQ(back.mLand, "BOTH_FORCELANDBACK1");
        EXPECT_EQ(forceJumpSequences(Direction::Right).mStart, "BOTH_FORCEJUMPRIGHT1");
        EXPECT_EQ(forceJumpSequences(Direction::Left).mLand, "BOTH_FORCELANDLEFT1");
        EXPECT_TRUE(forcePowerSequence(ForcePower::None).empty());
    }

    TEST(JediwindForce, reachAndKnockdown)
    {
        EXPECT_FLOAT_EQ(forceReach(0.f), 300.f);
        EXPECT_FLOAT_EQ(forceReach(100.f), 600.f);
        EXPECT_FLOAT_EQ(forceReach(200.f), 600.f);
        EXPECT_FLOAT_EQ(forceKnockdownChance(50.f, 50.f), 0.5f);
        EXPECT_FLOAT_EQ(forceKnockdownChance(80.f, 50.f), 0.8f);
        EXPECT_FLOAT_EQ(forceKnockdownChance(100.f, 0.f), 0.9f);
        EXPECT_FLOAT_EQ(forceKnockdownChance(0.f, 100.f), 0.1f);
    }

    TEST(JediwindForce, shoves)
    {
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Push, 100.f), sForceShoveTime);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Push, 500.f), sForceShoveTime);
        // A pull stops short of the caster.
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Pull, sForcePullStop), 0.f);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Pull, 50.f), 0.f);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Pull, sForcePullStop + 70.f), 0.2f);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Pull, 1000.f), sForceShoveTime);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Heal, 100.f), 0.f);
    }

    TEST(JediwindForce, healAndRelease)
    {
        EXPECT_FLOAT_EQ(forceHealAmount(0.f), 10.f);
        EXPECT_FLOAT_EQ(forceHealAmount(100.f), 50.f);
        EXPECT_GT(forcePowerReleaseTime(ForcePower::Push), 0.f);
        EXPECT_GT(forcePowerReleaseTime(ForcePower::Heal), 0.f);
        EXPECT_FLOAT_EQ(forcePowerReleaseTime(ForcePower::Jump), 0.f);
    }

    TEST(JediwindForce, forceJumpVelocity)
    {
        const WallVelocity up = forceJumpVelocity(Direction::Up, 0.f);
        EXPECT_FLOAT_EQ(up.mUp, 450.f);
        EXPECT_FLOAT_EQ(up.mForward, 0.f);
        EXPECT_FLOAT_EQ(up.mRight, 0.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Up, 100.f).mUp, 650.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Forward, 50.f).mForward, 250.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Back, 50.f).mForward, -250.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Left, 50.f).mRight, -250.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Right, 50.f).mRight, 250.f);
    }

    TEST(JediwindForce, aiChoice)
    {
        const float reach = 450.f;
        // Hurt: heal half the time, if affordable.
        EXPECT_EQ(chooseAiForcePower(200.f, reach, 0.2f, 100.f, 0.4f), ForcePower::Heal);
        EXPECT_NE(chooseAiForcePower(200.f, reach, 0.2f, 100.f, 0.6f), ForcePower::Heal);
        EXPECT_NE(chooseAiForcePower(200.f, reach, 0.2f, 30.f, 0.1f), ForcePower::Heal);
        // Close: push; further: pull; out of reach: nothing.
        EXPECT_EQ(chooseAiForcePower(200.f, reach, 1.f, 100.f, 0.1f), ForcePower::Push);
        EXPECT_EQ(chooseAiForcePower(400.f, reach, 1.f, 100.f, 0.05f), ForcePower::Pull);
        EXPECT_EQ(chooseAiForcePower(600.f, reach, 1.f, 100.f, 0.0f), ForcePower::None);
        // Most of the time, nothing.
        EXPECT_EQ(chooseAiForcePower(200.f, reach, 1.f, 100.f, 0.5f), ForcePower::None);
        // Too little Force.
        EXPECT_EQ(chooseAiForcePower(200.f, reach, 1.f, 10.f, 0.0f), ForcePower::None);
    }
}
