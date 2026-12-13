#include <gtest/gtest.h>

#include <components/jediwind/combat/force.hpp>
#include <components/jediwind/combat/jediai.hpp>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindJediAi, rankGoesBySkillAndSaysWhatAFighterCanDo)
    {
        EXPECT_EQ(jediRank(0), 0);
        EXPECT_EQ(jediRank(12.5f), 1);
        EXPECT_EQ(jediRank(30), 2);
        EXPECT_EQ(jediRank(40), 3);
        EXPECT_EQ(jediRank(50), 4);
        EXPECT_EQ(jediRank(100), 7);
        EXPECT_EQ(jediRank(250), 7);
        // The grunt does nothing fancy; the acrobat tumbles; the Force user pushes and pulls; the
        // fencer dodges and throws; from 4 up everything.
        EXPECT_FALSE(jediAcrobat(0) || jediDodges(0) || jediUsesRangedForce(0) || jediThrowsSaber(0));
        EXPECT_TRUE(jediAcrobat(1) && jediDodges(1));
        EXPECT_FALSE(jediUsesRangedForce(1));
        EXPECT_TRUE(jediUsesRangedForce(2) && jediPushesAttackers(2));
        EXPECT_FALSE(jediAcrobat(2));
        EXPECT_TRUE(jediDodges(3) && jediThrowsSaber(3));
        EXPECT_FALSE(jediAcrobat(3) || jediUsesRangedForce(3));
        for (int rank = 4; rank <= 7; ++rank)
            EXPECT_TRUE(jediAcrobat(rank) && jediDodges(rank) && jediUsesRangedForce(rank) && jediThrowsSaber(rank));
        EXPECT_FALSE(jediPushesAttackers(4));
        EXPECT_TRUE(jediPushesAttackers(5));

        EXPECT_EQ(jediStyle(0, SaberStyle::Strong), SaberStyle::Fast);
        EXPECT_EQ(jediStyle(3, SaberStyle::Medium), SaberStyle::Fast);
        EXPECT_EQ(jediStyle(1, SaberStyle::Strong), SaberStyle::Medium);
        EXPECT_EQ(jediStyle(2, SaberStyle::Fast), SaberStyle::Medium);
        EXPECT_EQ(jediStyle(5, SaberStyle::Strong), SaberStyle::Strong);
        EXPECT_EQ(jediStyle(0, SaberStyle::Staff), SaberStyle::Staff);
        EXPECT_EQ(jediStyle(2, SaberStyle::Dual), SaberStyle::Dual);
    }

    TEST(JediwindJediAi, aggressionClimbsWithTheFightAndFallsWithWhatHappens)
    {
        EXPECT_EQ(jediStartAggression(true, false, 300, 1.f), 7); // (3 + 7 + 10) / 3
        EXPECT_EQ(jediStartAggression(false, true, 2000, 1.f), 5); // a gun far off: it hangs back
        EXPECT_EQ(jediStartAggression(false, true, 300, 1.f), 7);
        EXPECT_EQ(jediStartAggression(true, false, 300, 0.f), 3);
        EXPECT_EQ(jediAggressionTick(5, true, true, true, 300), 6);
        EXPECT_EQ(jediAggressionTick(5, true, false, false, 300), 7);
        EXPECT_EQ(jediAggressionTick(5, false, false, false, 300), 7);
        EXPECT_EQ(jediAggressionTick(5, false, false, true, 2000), 5);
        EXPECT_EQ(jediAggressionTick(10, true, true, true, 300), 10);
        EXPECT_EQ(jediAggressionEvent(5, JediEvent::SwingEnded, 0.2f), 4);
        EXPECT_EQ(jediAggressionEvent(5, JediEvent::SwingEnded, 0.7f), 5);
        EXPECT_EQ(jediAggressionEvent(3, JediEvent::HurtBySaber, 0.2f), 3);
        EXPECT_EQ(jediAggressionEvent(5, JediEvent::HurtOtherwise, 0.9f), 6);
        EXPECT_NEAR(jediAggressionInterval(0.f), 2.f, 1e-5f);
        EXPECT_NEAR(jediAggressionInterval(1.f), 5.f, 1e-5f);
    }

    JediInput calm(float past, int aggression, int rank = 4)
    {
        JediInput in;
        in.mPast = past;
        in.mAggression = aggression;
        in.mRank = rank;
        in.mRoll = 0.99f; // no reaction, no strafe
        in.mRoll2 = 0.5f;
        return in;
    }

    TEST(JediwindJediAi, itsDistanceGoesByItsAggression)
    {
        // Near: the timid stand off, the bold come on.
        EXPECT_EQ(chooseJediMove(calm(300, 4)).mStep, DuelStep::StandOff);
        EXPECT_EQ(chooseJediMove(calm(300, 6)).mStep, DuelStep::Hold);
        JediInput air = calm(300, 8);
        air.mTargetAirborne = true;
        EXPECT_EQ(chooseJediMove(air).mStep, DuelStep::StandOff);
        // Close: under 4 back, 4 and 5 stay, over 5 in.
        EXPECT_EQ(chooseJediMove(calm(60, 3)).mStep, DuelStep::StepBack);
        EXPECT_EQ(chooseJediMove(calm(60, 5)).mStep, DuelStep::StandOff);
        EXPECT_EQ(chooseJediMove(calm(60, 6)).mStep, DuelStep::Press);
        // Within reach: under 4 back, else it stands and strikes.
        EXPECT_EQ(chooseJediMove(calm(-10, 3)).mStep, DuelStep::StepBack);
        EXPECT_EQ(chooseJediMove(calm(-10, 4)).mStep, DuelStep::Hold);
        // On top of the enemy: ground given, whatever it wants.
        EXPECT_EQ(chooseJediMove(calm(-50, 10)).mStep, DuelStep::GiveGround);
        // Far: it comes on.
        EXPECT_EQ(chooseJediMove(calm(900, 3)).mStep, DuelStep::Hold);
        EXPECT_TRUE(movesAway(DuelStep::StandOff));
    }

    TEST(JediwindJediAi, standingOffItStrafesNowAndThen)
    {
        JediInput in = calm(300, 4);
        in.mStrafeDue = true;
        in.mRoll = 0.1f;
        in.mRoll2 = 0.5f;
        in.mRoll3 = 0.2f;
        in.mRoll4 = 0.5f;
        const JediMove strafe = chooseJediMove(in);
        EXPECT_EQ(strafe.mStep, DuelStep::Circle);
        EXPECT_NEAR(strafe.mRight, -sJediStrafeSpeed, 1e-5f);
        EXPECT_NEAR(strafe.mDuration, 2.f, 1e-5f);
        EXPECT_NEAR(strafe.mStrafeWait, 4.f, 1e-5f);
        in.mRoll = 0.5f;
        const JediMove wait = chooseJediMove(in);
        EXPECT_EQ(wait.mStep, DuelStep::StandOff);
        EXPECT_NEAR(wait.mStrafeWait, 2.f, 1e-5f);
        in.mStrafeDue = false;
        EXPECT_LT(chooseJediMove(in).mStrafeWait, 0.f);
    }

    TEST(JediwindJediAi, aSwingComingGetsAnAnswerByRank)
    {
        JediInput in = calm(40, 6, 5);
        in.mTargetSwinging = true;
        in.mRoll = 0.5f;
        // A low draw: the high rank pushes, the fencer gives ground.
        in.mRoll2 = 0.f; // 6 - 12 = -6
        EXPECT_TRUE(chooseJediMove(in).mPush);
        in.mRank = 3;
        EXPECT_FALSE(chooseJediMove(in).mPush);
        EXPECT_EQ(chooseJediMove(in).mStep, DuelStep::GiveGround);
        // The middle: it stands and meets the blade.
        in.mRoll2 = 0.6f; // -6 + int(0.6 * 23) = 7
        EXPECT_EQ(chooseJediMove(in).mStep, DuelStep::Hold);
        // High: it strafes; an acrobat one time in six hops.
        in.mRoll2 = 0.95f; // -6 + 21 = 15
        in.mRoll3 = 0.5f;
        EXPECT_EQ(chooseJediMove(in).mStep, DuelStep::Circle);
        in.mRank = 4;
        in.mRoll3 = 0.1f;
        const JediMove hop = chooseJediMove(in);
        EXPECT_EQ(hop.mStep, DuelStep::Dodge);
        EXPECT_TRUE(hop.mHop);
        in.mRank = 0;
        EXPECT_EQ(chooseJediMove(in).mStep, DuelStep::Circle);
        // Out of range of the swing: no answer.
        in.mPast = 400;
        in.mRoll = 0.99f;
        EXPECT_EQ(chooseJediMove(in).mStep, DuelStep::Hold);
        // In mid-swing itself: the bold carry on, the others strafe.
        JediInput mid = calm(-10, 10);
        mid.mTargetSwinging = true;
        mid.mSwinging = true;
        mid.mRoll = 0.5f;
        mid.mRoll2 = 0.5f; // under 10 / 11
        EXPECT_EQ(chooseJediMove(mid).mStep, DuelStep::Hold);
        mid.mAggression = 3; // 3 / 11
        EXPECT_EQ(chooseJediMove(mid).mStep, DuelStep::Circle);
    }

    TEST(JediwindJediAi, aThrownSaberIsDodgedByThoseWhoCan)
    {
        JediInput in = calm(300, 5, 3);
        in.mSaberIncoming = true;
        EXPECT_EQ(chooseJediMove(in).mStep, DuelStep::Dodge);
        in.mRank = 2;
        EXPECT_EQ(chooseJediMove(in).mStep, DuelStep::Circle);
    }

    TEST(JediwindJediAi, onlyAcrobatsLeapAndVault)
    {
        JediInput in = calm(150, 7, 1);
        in.mAcrobatics = 100;
        in.mRoll3 = 0.f;
        EXPECT_EQ(chooseJediMove(in).mStep, DuelStep::Leap);
        in.mRank = 2;
        EXPECT_NE(chooseJediMove(in).mStep, DuelStep::Leap);
        in.mRank = 1;
        in.mAggression = 4;
        EXPECT_NE(chooseJediMove(in).mStep, DuelStep::Leap);
        JediInput over = calm(-10, 7, 6);
        over.mCanVault = true;
        over.mAcrobatics = 100;
        over.mRoll4 = 0.f;
        EXPECT_EQ(chooseJediMove(over).mStep, DuelStep::Vault);
        over.mRank = 3;
        EXPECT_EQ(chooseJediMove(over).mStep, DuelStep::Hold);
    }

    TEST(JediwindJediAi, rankSaysWhichAimedPowersAnNpcUses)
    {
        AiForceInput in;
        in.mMysticism = 100;
        setAiForcePowers(in);
        in.mForce = 1000;
        in.mFacing = true;
        in.mSaberDrawn = true;
        in.mDistance = 300;
        const auto has = [&](ForcePower power) {
            for (const AiForceOption& option : aiForceOptions(in))
                if (option.mPower == power)
                    return true;
            return false;
        };
        in.mRank = -1;
        EXPECT_TRUE(has(ForcePower::Grip));
        EXPECT_TRUE(has(ForcePower::SaberThrow));
        in.mRank = 0;
        EXPECT_FALSE(has(ForcePower::Grip) || has(ForcePower::Grip) || has(ForcePower::Lightning)
            || has(ForcePower::SaberThrow));
        in.mRank = 2;
        EXPECT_TRUE(has(ForcePower::Grip));
        EXPECT_FALSE(has(ForcePower::SaberThrow));
        in.mRank = 3;
        EXPECT_FALSE(has(ForcePower::Grip));
        EXPECT_TRUE(has(ForcePower::SaberThrow));
        in.mRank = 6;
        EXPECT_TRUE(has(ForcePower::Grip) && has(ForcePower::SaberThrow));
        in.mDistance = 60;
        EXPECT_TRUE(has(ForcePower::Push));
        in.mRank = 4;
        EXPECT_FALSE(has(ForcePower::Push));
    }
}
