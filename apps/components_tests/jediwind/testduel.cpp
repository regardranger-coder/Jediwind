#include <components/jediwind/combat/duel.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    // An NPC of middling skill at saber range of a target with the same reach.
    DuelInput inReach()
    {
        DuelInput input;
        input.mDistance = 80.f;
        input.mReach = 100.f;
        input.mTargetReach = 100.f;
        input.mSkill = 50.f;
        input.mAcrobatics = 50.f;
        input.mRoll = 0.99f;
        input.mRoll2 = 0.99f;
        return input;
    }

    TEST(JediwindDuel, chancesGrowWithSkill)
    {
        EXPECT_FLOAT_EQ(dodgeChance(0.f, 0.f), 0.1f);
        EXPECT_FLOAT_EQ(dodgeChance(50.f, 50.f), 0.3f);
        EXPECT_FLOAT_EQ(dodgeChance(100.f, 100.f), 0.5f);
        EXPECT_FLOAT_EQ(dodgeChance(300.f, 300.f), 0.5f); // fortified skills do not go past a master
        EXPECT_FLOAT_EQ(circleChance(0.f), 0.25f);
        EXPECT_FLOAT_EQ(circleChance(100.f), 0.6f);
    }

    TEST(JediwindDuel, holdsWhenTheRollsFail)
    {
        const DuelMove move = chooseDuelMove(inReach());
        EXPECT_EQ(move.mStep, DuelStep::Hold);
        EXPECT_FLOAT_EQ(move.mDuration, sHoldTime);
        EXPECT_FLOAT_EQ(move.mRight, 0.f);
        EXPECT_FLOAT_EQ(move.mForward, 0.f);
    }

    TEST(JediwindDuel, rollsClearOfASwing)
    {
        DuelInput input = inReach();
        input.mTargetSwinging = true;
        input.mRoll = 0.2f; // under 0.3
        input.mRoll2 = 0.1f;
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::Dodge);
        EXPECT_EQ(move.mRoll, Direction::Back);
        input.mRoll2 = 0.5f;
        EXPECT_EQ(chooseDuelMove(input).mRoll, Direction::Left);
        input.mRoll2 = 0.9f;
        EXPECT_EQ(chooseDuelMove(input).mRoll, Direction::Right);

        input.mRoll = 0.45f; // missed the roll, inside the step-back band
        move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::StepBack);
        EXPECT_LT(move.mForward, 0.f);
        EXPECT_FLOAT_EQ(move.mDuration, sStepBackTime);
    }

    TEST(JediwindDuel, ignoresASwingOutOfReach)
    {
        DuelInput input = inReach();
        input.mTargetSwinging = true;
        input.mRoll = 0.1f;
        input.mDistance = 120.f; // past 100 x 1.1
        EXPECT_NE(chooseDuelMove(input).mStep, DuelStep::Dodge);
        input.mDistance = 80.f;
        input.mTargetReach = 0.f; // the target has no melee reach
        EXPECT_NE(chooseDuelMove(input).mStep, DuelStep::Dodge);
    }

    TEST(JediwindDuel, rollsSidewaysFromAThrownSaber)
    {
        DuelInput input = inReach();
        input.mDistance = 500.f;
        input.mSaberIncoming = true;
        input.mRoll = 0.4f; // under 0.3 + 0.15
        input.mRoll2 = 0.2f;
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::Dodge);
        EXPECT_EQ(move.mRoll, Direction::Left);
        input.mRoll2 = 0.8f;
        EXPECT_EQ(chooseDuelMove(input).mRoll, Direction::Right);
        input.mRoll = 0.5f;
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Hold); // out of reach and not dodged
    }

    TEST(JediwindDuel, backsOffWhenTired)
    {
        DuelInput input = inReach();
        input.mFatigueFraction = 0.2f;
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::BackOff);
        EXPECT_FLOAT_EQ(move.mDuration, sBackOffTime);
        EXPECT_FLOAT_EQ(move.mForward, -sBackOffSpeed);
        EXPECT_TRUE(movesAway(move.mStep));
    }

    TEST(JediwindDuel, stepsBackAfterItsCombo)
    {
        DuelInput input = inReach();
        input.mJustAttacked = true;
        input.mRoll = 0.3f;
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::StepBack);
        EXPECT_FLOAT_EQ(move.mDuration, sStepBackAfterAttackTime);
        input.mRoll = 0.6f; // stays, and over the circle chance (0.425) too
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Hold);
    }

    TEST(JediwindDuel, circlesAndSometimesSwitchesSides)
    {
        DuelInput input = inReach();
        input.mRoll = 0.3f; // under 0.425
        input.mRoll2 = 0.6f;
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::Circle);
        EXPECT_FLOAT_EQ(move.mRight, sCircleSpeed); // first circle: right for mRoll2 >= 0.5
        EXPECT_FLOAT_EQ(move.mForward, 0.f);
        EXPECT_FLOAT_EQ(move.mDuration, sCircleMinTime + sCircleExtraTime * 0.6f);
        EXPECT_FALSE(movesAway(move.mStep));

        input.mCircleSide = -1;
        EXPECT_FLOAT_EQ(chooseDuelMove(input).mRight, -sCircleSpeed); // keeps its side
        input.mRoll2 = 0.1f;
        EXPECT_FLOAT_EQ(chooseDuelMove(input).mRight, sCircleSpeed); // switches

        input.mDistance = 150.f; // out of its reach: the pursuit closes in instead
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Hold);
    }

    TEST(JediwindDuel, aThreatComesBeforeTiredness)
    {
        DuelInput input = inReach();
        input.mFatigueFraction = 0.1f;
        input.mTargetSwinging = true;
        input.mRoll = 0.1f;
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Dodge);
    }

    TEST(JediwindDuel, statsDecideHopsLeapsAndRollStabs)
    {
        EXPECT_FLOAT_EQ(hopChance(0.f), 0.2f);
        EXPECT_FLOAT_EQ(hopChance(50.f), 0.4f);
        EXPECT_FLOAT_EQ(hopChance(100.f), 0.6f);
        EXPECT_FLOAT_EQ(sideHopChance(100.f), 0.2f);
        EXPECT_FLOAT_EQ(rollStabChance(0.f), 0.1f);
        EXPECT_FLOAT_EQ(rollStabChance(100.f), 0.4f);
        EXPECT_FLOAT_EQ(leapChance(50.f), 0.12f);
        EXPECT_FLOAT_EQ(leapChance(300.f), 0.2f); // fortified skill does not go past a master
    }

    TEST(JediwindDuel, anAgileDuellistHops)
    {
        DuelInput input = inReach();
        input.mTargetSwinging = true;
        input.mRoll = 0.1f;
        input.mRoll2 = 0.8f; // to the right
        input.mAgility = 80.f;
        input.mRoll3 = 0.3f; // under hopChance(80) = 0.52
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::Dodge);
        EXPECT_TRUE(move.mHop);
        EXPECT_FALSE(move.mRollStab);
        EXPECT_EQ(move.mRoll, Direction::Right);

        input.mAgility = 0.f; // hopChance(0) = 0.2: a roll, which may end in a stab
        input.mRoll4 = 0.1f;
        move = chooseDuelMove(input);
        EXPECT_FALSE(move.mHop);
        EXPECT_TRUE(move.mRollStab);

        input.mRoll2 = 0.1f; // a roll back never stabs
        EXPECT_FALSE(chooseDuelMove(input).mRollStab);
    }

    TEST(JediwindDuel, hopsAsideInsteadOfCircling)
    {
        DuelInput input = inReach();
        input.mRoll = 0.1f; // circles
        input.mCircleSide = 1;
        input.mAgility = 50.f;
        input.mRoll3 = 0.05f; // under sideHopChance(50) = 0.125
        const DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::Dodge);
        EXPECT_TRUE(move.mHop);
        EXPECT_EQ(move.mRoll, Direction::Right);
    }

    TEST(JediwindDuel, keepsItsDistanceBehindItsSwings)
    {
        DuelInput input = inReach();
        input.mAttacking = true;
        input.mTargetSwinging = true; // trades blows: no dodge in the middle of its own combo
        input.mRoll = 0.1f;
        input.mDistance = sPressDistance + 10.f;
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::Press);
        EXPECT_GT(move.mForward, 0.f);
        EXPECT_FALSE(movesAway(move.mStep));

        input.mDistance = sCrowdedDistance - 5.f;
        move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::GiveGround);
        EXPECT_LT(move.mForward, 0.f);
        EXPECT_TRUE(movesAway(move.mStep));

        input.mDistance = 0.5f * (sCrowdedDistance + sPressDistance);
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Circle);
    }

    TEST(JediwindDuel, getsClearAfterBeingHit)
    {
        DuelInput input = inReach();
        input.mHurt = true;
        input.mAttacking = true; // even in a combo
        input.mRoll = 0.6f; // under 0.3 + 0.35
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::StepBack);
        EXPECT_FLOAT_EQ(move.mDuration, sGetClearTime);
        input.mRoll3 = 0.1f;
        move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::Dodge);
        EXPECT_TRUE(move.mHop);
        input.mRoll = 0.9f;
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Press); // fights on
    }

    TEST(JediwindDuel, easesOutOfACrowd)
    {
        DuelInput input = inReach();
        input.mDistance = 5.f;
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::GiveGround);
    }

    TEST(JediwindDuel, vaultsOverATargetInReach)
    {
        EXPECT_FLOAT_EQ(vaultChance(0.f), 0.03f);
        EXPECT_FLOAT_EQ(vaultChance(50.f), 0.09f);
        DuelInput input = inReach();
        input.mRoll4 = 0.05f; // under vaultChance(50)
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Hold); // does not know the Force jump
        input.mCanVault = true;
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Vault);
        input.mFatigueFraction = 0.4f;
        EXPECT_NE(chooseDuelMove(input).mStep, DuelStep::Vault);
    }

    TEST(JediwindDuel, combosGrowWithSkill)
    {
        EXPECT_EQ(comboLength(0.f, 8, 0.f), 1u);
        EXPECT_LE(comboLength(0.f, 8, 1.f), 3u);
        EXPECT_EQ(comboLength(100.f, 8, 1.f), 8u);
        EXPECT_EQ(comboLength(100.f, 3, 1.f), 3u);
        EXPECT_EQ(comboLength(0.f, 3, 1.f), 2u);
        EXPECT_EQ(comboLength(100.f, 1, 1.f), 1u);
        EXPECT_GT(attackPauseScale(0.f), attackPauseScale(100.f));
    }

    TEST(JediwindDuel, leapsAtATargetJustOutOfReach)
    {
        DuelInput input = inReach();
        input.mDistance = input.mReach + 150.f;
        input.mAcrobatics = 50.f;
        input.mRoll3 = 0.1f; // under leapChance(50) = 0.12
        DuelMove move = chooseDuelMove(input);
        EXPECT_EQ(move.mStep, DuelStep::Leap);
        EXPECT_FLOAT_EQ(move.mForward, 1.f);
        EXPECT_FLOAT_EQ(move.mDuration, sLeapTime);
        EXPECT_FALSE(movesAway(move.mStep));

        input.mDistance = input.mReach + sLeapRange + 1.f; // too far
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Hold);
        input.mDistance = input.mReach + 150.f;
        input.mFatigueFraction = 0.4f; // too tired to leap
        EXPECT_NE(chooseDuelMove(input).mStep, DuelStep::Leap);
        input.mFatigueFraction = 1.f;
        input.mAcrobatics = 0.f; // leapChance(0) = 0.04
        EXPECT_EQ(chooseDuelMove(input).mStep, DuelStep::Hold);
    }
}
