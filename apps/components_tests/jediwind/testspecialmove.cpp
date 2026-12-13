#include <components/jediwind/combat/specialmove.hpp>

#include <cmath>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    SpecialInput rested()
    {
        SpecialInput input;
        input.mFatigue = 100.f;
        return input;
    }

    TEST(JediwindSpecialMove, playerControls)
    {
        SpecialInput input = rested();
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Medium, input), SpecialMove::None); // a plain attack

        input.mSneaking = true;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Strong, input), SpecialMove::None); // crouching still: no kata
        input.mForward = 1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Fast, input), SpecialMove::Lunge);
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Medium, input), SpecialMove::None); // only the fast style lunges
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Dual, input), SpecialMove::Twirl);
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Staff, input), SpecialMove::Twirl);
        input.mForward = 0.f;
        input.mRight = 1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Fast, input), SpecialMove::None);

        // Attack and alternate attack together: the kata, whatever else is held.
        input = rested();
        input.mAltAttack = true;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Strong, input), SpecialMove::Kata);
        input.mForward = 1.f;
        input.mSneaking = true;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Fast, input), SpecialMove::Kata);

        input = rested();
        input.mForward = -1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Fast, input), SpecialMove::None); // nobody behind
        input.mEnemyBehind = true;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Fast, input), SpecialMove::BackAttack);

        input.mRight = 1.f; // a diagonal is a swing
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Fast, input), SpecialMove::None);

        // A downed enemy in front is stabbed going at it.
        input = rested();
        input.mDownedEnemyAhead = true;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Staff, input), SpecialMove::None);
        input.mForward = 1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Staff, input), SpecialMove::StabDown);
        EXPECT_EQ(chooseSpecialMove(SaberStyle::None, input), SpecialMove::None);
    }

    TEST(JediwindSpecialMove, twoSabersStrikeBothWays)
    {
        SpecialInput input = rested();
        input.mEnemyLeft = input.mEnemyRight = true;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Dual, input), SpecialMove::None);
        input.mRight = -1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Dual, input), SpecialMove::StrikeSides);
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Medium, input), SpecialMove::None);
        input.mForward = 1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Dual, input), SpecialMove::None);
        input = rested();
        input.mEnemyAhead = input.mEnemyBehind = true;
        input.mForward = 1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Dual, input), SpecialMove::StrikeFrontBack);
        input.mForward = -1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Dual, input), SpecialMove::StrikeFrontBack);
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Strong, input), SpecialMove::BackAttack);
        EXPECT_EQ(specialSequence(SaberStyle::Dual, SpecialMove::StrikeSides), "BOTH_A6_LR");
        EXPECT_EQ(specialSequence(SaberStyle::Dual, SpecialMove::StrikeFrontBack), "BOTH_A6_FB");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::StrikeSides), "");
    }

    TEST(JediwindSpecialMove, fatigueGatesTheMoves)
    {
        SpecialInput input = rested();
        input.mAltAttack = true;
        input.mFatigue = 29.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Medium, input), SpecialMove::None); // the kata costs 30
        input.mAltAttack = false;
        input.mSneaking = true;
        input.mForward = 1.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Fast, input), SpecialMove::Lunge); // the lunge 15
        input.mFatigue = 14.f;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Fast, input), SpecialMove::None);
    }

    TEST(JediwindSpecialMove, aiChoices)
    {
        SpecialInput input = rested();
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Fast, input, 150.f, 0.1f), SpecialMove::Lunge);
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Fast, input, 80.f, 0.1f), SpecialMove::None); // too close to lunge
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Fast, input, 80.f, 0.05f), SpecialMove::Kata);
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Medium, input, 150.f, 0.1f), SpecialMove::None);
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Medium, input, 150.f, 0.5f), SpecialMove::None);
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Staff, input, 100.f, 0.1f), SpecialMove::Twirl);
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Dual, input, 100.f, 0.1f), SpecialMove::Twirl);
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Dual, input, 240.f, 0.1f), SpecialMove::None); // out of its reach
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Staff, input, 100.f, 0.2f), SpecialMove::None);
        input.mEnemyBehind = true;
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Medium, input, 150.f, 0.9f), SpecialMove::BackAttack);
        input.mDownedEnemyAhead = true;
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Medium, input, 50.f, 0.9f), SpecialMove::StabDown);
    }

    TEST(JediwindSpecialMove, sequencesSpeedAndRehits)
    {
        EXPECT_EQ(specialSequence(SaberStyle::Fast, SpecialMove::Lunge), "BOTH_LUNGE2_B__T_");
        EXPECT_EQ(specialSequence(SaberStyle::Strong, SpecialMove::Lunge), "BOTH_LUNGE2_B__T_"); // through a combo
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::Lunge), "");
        EXPECT_EQ(specialSequence(SaberStyle::Medium, SpecialMove::BackAttack), "BOTH_ATTACK_BACK");
        EXPECT_EQ(specialSequence(SaberStyle::Medium, SpecialMove::BackAttack, true), "BOTH_CROUCHATTACKBACK1");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::BackAttack, true), "BOTH_A2_STABBACK1");
        EXPECT_EQ(specialSequence(SaberStyle::Fast, SpecialMove::PullAttack), "BOTH_PULL_IMPALE_STAB");
        EXPECT_EQ(specialSequence(SaberStyle::Medium, SpecialMove::PullAttack), "BOTH_PULL_IMPALE_SWING");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::PullAttack), "");
        EXPECT_EQ(specialSequence(SaberStyle::Fast, SpecialMove::RollStab), "BOTH_ROLL_STAB");
        EXPECT_EQ(specialSequence(SaberStyle::Medium, SpecialMove::Kata), "BOTH_A2_SPECIAL");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::Kata), "BOTH_A7_SOULCAL");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::StabDown), "BOTH_STABDOWN_STAFF");
        EXPECT_EQ(specialSequence(SaberStyle::Fast, SpecialMove::BackAttack), "BOTH_A2_STABBACK1");

        EXPECT_EQ(specialSequence(SaberStyle::Dual, SpecialMove::Twirl), "BOTH_SPINATTACK6");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::Twirl), "BOTH_SPINATTACK7");
        EXPECT_EQ(specialSequence(SaberStyle::Medium, SpecialMove::Twirl), "");
        EXPECT_EQ(specialSequence(SaberStyle::Dual, SpecialMove::Lunge), "");

        EXPECT_GT(specialForwardSpeed(SaberStyle::Fast, SpecialMove::Lunge, 0.2f), 0.f);
        EXPECT_EQ(specialForwardSpeed(SaberStyle::Fast, SpecialMove::Lunge, 0.6f), 0.f);
        EXPECT_EQ(specialForwardSpeed(SaberStyle::Medium, SpecialMove::Kata, 0.2f), 0.f);
        // The staff's kata walks in at first.
        EXPECT_GT(specialForwardSpeed(SaberStyle::Staff, SpecialMove::Kata, 1.f), 0.f);
        EXPECT_EQ(specialForwardSpeed(SaberStyle::Staff, SpecialMove::Kata, 1.5f), 0.f);

        EXPECT_FLOAT_EQ(specialFatigueCost(SpecialMove::Twirl), specialFatigueCost(SpecialMove::Lunge));
        EXPECT_LT(specialFirstHitDelay(SpecialMove::Twirl), specialRehitDelay(SpecialMove::Twirl));
        EXPECT_FALSE(std::isinf(specialRehitDelay(SpecialMove::Twirl)));

        EXPECT_FLOAT_EQ(specialRehitDelay(SpecialMove::Kata), 0.4f);
        EXPECT_TRUE(std::isinf(specialRehitDelay(SpecialMove::Lunge)));

        EXPECT_FLOAT_EQ(specialFirstHitDelay(SpecialMove::Kata), 0.25f);
        EXPECT_LT(specialFirstHitDelay(SpecialMove::Kata), specialRehitDelay(SpecialMove::Kata));
        EXPECT_EQ(specialFirstHitDelay(SpecialMove::Lunge), 0.f);
        EXPECT_EQ(specialFirstHitDelay(SpecialMove::StabDown), 0.f);
    }

    TEST(JediwindSpecialMove, theStaffKataIsRolledOutOfNearItsEnd)
    {
        EXPECT_FALSE(specialRollsOut(SaberStyle::Staff, SpecialMove::Kata, 2.f));
        EXPECT_TRUE(specialRollsOut(SaberStyle::Staff, SpecialMove::Kata, 0.5f));
        EXPECT_FALSE(specialRollsOut(SaberStyle::Staff, SpecialMove::Kata, 0.1f));
        EXPECT_FALSE(specialRollsOut(SaberStyle::Dual, SpecialMove::Kata, 0.5f));
        EXPECT_FALSE(specialRollsOut(SaberStyle::Staff, SpecialMove::Twirl, 0.5f));
    }

    TEST(JediwindSpecialMove, comboMovesByName)
    {
        EXPECT_EQ(specialMoveFromName("twirl"), SpecialMove::Twirl);
        EXPECT_EQ(specialMoveFromName("kata"), SpecialMove::Kata);
        EXPECT_EQ(specialMoveFromName("lunge"), SpecialMove::Lunge);
        EXPECT_EQ(specialMoveFromName("spinslash"), SpecialMove::None); // removed
        EXPECT_EQ(specialMoveFromName("backstab"), SpecialMove::BackAttack);
        EXPECT_EQ(specialMoveFromName("kick"), SpecialMove::Kick);
        EXPECT_EQ(specialMoveFromName(""), SpecialMove::None);
    }

    TEST(JediwindSpecialMove, rollStab)
    {
        EXPECT_GT(specialForwardSpeed(SaberStyle::Medium, SpecialMove::RollStab, 0.1f), 0.f);
        EXPECT_EQ(specialForwardSpeed(SaberStyle::Medium, SpecialMove::RollStab, 0.5f), 0.f);
        EXPECT_TRUE(std::isinf(specialRehitDelay(SpecialMove::RollStab)));
    }

    TEST(JediwindSpecialMove, aiChancesFollowWeaponSkill)
    {
        EXPECT_FLOAT_EQ(aiSkillFactor(0.f), 0.5f);
        EXPECT_FLOAT_EQ(aiSkillFactor(50.f), 1.f);
        EXPECT_FLOAT_EQ(aiSkillFactor(200.f), 1.5f);
        SpecialInput input;
        input.mFatigue = 100.f;
        input.mSkill = 0.f;
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Medium, input, 80.f, 0.05f), SpecialMove::None); // kata under 0.04
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Medium, input, 80.f, 0.03f), SpecialMove::Kata);
        input.mSkill = 100.f;
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Medium, input, 80.f, 0.11f), SpecialMove::Kata); // under 0.12
        // A master of the medium or strong style lunges too, as the player can with a combo.
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Strong, input, 150.f, 0.07f), SpecialMove::Lunge);
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Staff, input, 150.f, 0.07f), SpecialMove::Kata);
        input.mSkill = 50.f;
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Strong, input, 150.f, 0.07f), SpecialMove::Kata);
    }
}
