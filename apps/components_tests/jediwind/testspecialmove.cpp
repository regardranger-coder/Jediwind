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

        // A downed enemy in front comes first.
        input.mDownedEnemyAhead = true;
        EXPECT_EQ(chooseSpecialMove(SaberStyle::Staff, input), SpecialMove::StabDown);
        EXPECT_EQ(chooseSpecialMove(SaberStyle::None, input), SpecialMove::None);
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
        EXPECT_EQ(specialSequence(SaberStyle::Medium, SpecialMove::BackAttack), "BOTH_A2_STABBACK1");
        EXPECT_EQ(specialSequence(SaberStyle::Strong, SpecialMove::SpinSlash), "BOTH_ALORA_SPIN_SLASH");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::SpinSlash), "BOTH_SPINATTACK7");
        EXPECT_EQ(specialSequence(SaberStyle::Fast, SpecialMove::RollStab), "BOTH_ROLL_STAB");
        EXPECT_EQ(specialSequence(SaberStyle::Medium, SpecialMove::Kata), "BOTH_A2_SPECIAL");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::Kata), "BOTH_A7_SOULCAL");
        EXPECT_EQ(specialSequence(SaberStyle::Staff, SpecialMove::StabDown), "BOTH_STABDOWN_STAFF");
        EXPECT_EQ(specialSequence(SaberStyle::Fast, SpecialMove::BackAttack), "BOTH_ATTACK_BACK");

        EXPECT_GT(specialForwardSpeed(SpecialMove::Lunge, 0.2f), 0.f);
        EXPECT_EQ(specialForwardSpeed(SpecialMove::Lunge, 0.6f), 0.f);
        EXPECT_EQ(specialForwardSpeed(SpecialMove::Kata, 0.2f), 0.f);

        EXPECT_FLOAT_EQ(specialRehitDelay(SpecialMove::Kata), 0.4f);
        EXPECT_TRUE(std::isinf(specialRehitDelay(SpecialMove::Lunge)));

        EXPECT_FLOAT_EQ(specialFirstHitDelay(SpecialMove::Kata), 0.25f);
        EXPECT_LT(specialFirstHitDelay(SpecialMove::Kata), specialRehitDelay(SpecialMove::Kata));
        EXPECT_EQ(specialFirstHitDelay(SpecialMove::Lunge), 0.f);
        EXPECT_EQ(specialFirstHitDelay(SpecialMove::StabDown), 0.f);
    }

    TEST(JediwindSpecialMove, comboMovesByName)
    {
        EXPECT_EQ(specialMoveFromName("kata"), SpecialMove::Kata);
        EXPECT_EQ(specialMoveFromName("lunge"), SpecialMove::Lunge);
        EXPECT_EQ(specialMoveFromName("spinslash"), SpecialMove::SpinSlash);
        EXPECT_EQ(specialMoveFromName("backstab"), SpecialMove::BackAttack);
        EXPECT_EQ(specialMoveFromName("kick"), SpecialMove::None); // kicks keep their own controls
        EXPECT_EQ(specialMoveFromName(""), SpecialMove::None);
    }

    TEST(JediwindSpecialMove, spinSlashAndRollStab)
    {
        EXPECT_FLOAT_EQ(specialRehitDelay(SpecialMove::SpinSlash), 0.35f); // strikes all round
        EXPECT_LT(specialFirstHitDelay(SpecialMove::SpinSlash), specialRehitDelay(SpecialMove::SpinSlash));
        EXPECT_GT(specialForwardSpeed(SpecialMove::RollStab, 0.1f), 0.f);
        EXPECT_EQ(specialForwardSpeed(SpecialMove::RollStab, 0.5f), 0.f);
        EXPECT_TRUE(std::isinf(specialRehitDelay(SpecialMove::RollStab)));
        EXPECT_GT(specialFatigueCost(SpecialMove::SpinSlash), specialFatigueCost(SpecialMove::RollStab));
        SpecialInput input;
        input.mFatigue = 100.f;
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Strong, input, 100.f, 0.13f), SpecialMove::SpinSlash);
        EXPECT_EQ(chooseAiSpecialMove(SaberStyle::Strong, input, 200.f, 0.13f), SpecialMove::None); // out of reach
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
