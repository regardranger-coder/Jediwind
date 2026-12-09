#include <components/jediwind/combat/acrobatics.hpp>
#include <components/jediwind/combat/reaction.hpp>
#include <components/jediwind/combat/specialmove.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindAcrobatics, inputDirectionTakesTheDominantAxis)
    {
        EXPECT_EQ(inputDirection(0.f, 0.f), Direction::Up);
        EXPECT_EQ(inputDirection(0.2f, -0.1f), Direction::Up);
        EXPECT_EQ(inputDirection(0.f, 1.f), Direction::Forward);
        EXPECT_EQ(inputDirection(0.4f, -0.9f), Direction::Back);
        EXPECT_EQ(inputDirection(-1.f, 0.5f), Direction::Left);
        EXPECT_EQ(inputDirection(0.8f, 0.f), Direction::Right);
    }

    TEST(JediwindAcrobatics, onlySkilledDirectionalJumpsFlip)
    {
        EXPECT_FALSE(jumpFlips(Direction::Up, 100.f));
        EXPECT_FALSE(jumpFlips(Direction::Forward, sFlipSkill - 1.f));
        EXPECT_TRUE(jumpFlips(Direction::Forward, sFlipSkill));
        EXPECT_TRUE(jumpFlips(Direction::Left, 80.f));
    }

    TEST(JediwindAcrobatics, jumpSequencesFollowTheDirection)
    {
        const JumpSequences up = jumpSequences(Direction::Up, true);
        EXPECT_EQ(up.mStart, "BOTH_JUMP1");
        EXPECT_EQ(up.mInAir, "BOTH_INAIR1");
        EXPECT_EQ(up.mLand, "BOTH_LAND1");
        EXPECT_EQ(jumpSequences(Direction::Back, false).mStart, "BOTH_JUMPBACK1");
        EXPECT_EQ(jumpSequences(Direction::Back, true).mStart, "BOTH_FLIP_B");
        EXPECT_EQ(jumpSequences(Direction::Right, true).mLand, "BOTH_LANDRIGHT1");
        EXPECT_EQ(jumpSequences(Direction::Left, false).mInAir, "BOTH_INAIRLEFT1");
    }

    TEST(JediwindAcrobatics, kickNeedsSneakingOnTheGround)
    {
        EXPECT_EQ(chooseKick(false, false, 1.f, 0.f, false), Direction::Up);
        EXPECT_EQ(chooseKick(true, false, 1.f, 0.f, false), Direction::Right);
        EXPECT_EQ(chooseKick(true, false, -1.f, 0.f, false), Direction::Left);
        EXPECT_EQ(chooseKick(true, false, 0.f, -1.f, true), Direction::Back);
        EXPECT_EQ(chooseKick(true, false, 0.f, -1.f, false), Direction::Forward);
        // Standing still or moving forward stays the kata or the lunge.
        EXPECT_EQ(chooseKick(true, false, 0.f, 0.f, false), Direction::Up);
        EXPECT_EQ(chooseKick(true, false, 0.f, 1.f, false), Direction::Up);
        // In the air no sneaking is needed.
        EXPECT_EQ(chooseKick(false, true, -1.f, 0.f, false), Direction::Left);
        EXPECT_EQ(chooseKick(false, true, 0.f, 1.f, false), Direction::Up);
    }

    TEST(JediwindAcrobatics, kickSequences)
    {
        EXPECT_EQ(kickSequence(Direction::Up, false), "");
        EXPECT_EQ(kickSequence(Direction::Forward, false), "BOTH_A7_KICK_F");
        EXPECT_EQ(kickSequence(Direction::Left, true), "BOTH_A7_KICK_L_AIR");
        EXPECT_EQ(kickSequence(Direction::Back, true), "BOTH_A7_KICK_B_AIR");
    }

    TEST(JediwindAcrobatics, aiKicksOnlyInReach)
    {
        EXPECT_EQ(chooseAiKick(sKickReach, 0.f), Direction::Forward);
        EXPECT_EQ(chooseAiKick(1000.f, 0.f), Direction::Up);
        EXPECT_EQ(chooseAiKick(60.f, sAiKickChance), Direction::Up);
    }

    TEST(JediwindAcrobatics, kickEffectScalesWithStrengthAndAgility)
    {
        const KickEffect average = kickEffect(50.f, 50.f, false);
        EXPECT_FLOAT_EQ(average.mHealth, 3.f);
        EXPECT_FLOAT_EQ(average.mFatigue, 20.f);
        EXPECT_FLOAT_EQ(average.mKnockdownChance, 0.25f);
        EXPECT_GT(kickEffect(100.f, 30.f, false).mKnockdownChance, average.mKnockdownChance);
        EXPECT_GT(kickEffect(50.f, 50.f, true).mKnockdownChance, average.mKnockdownChance);
        EXPECT_FLOAT_EQ(kickEffect(0.f, 200.f, false).mKnockdownChance, 0.05f);
        EXPECT_FLOAT_EQ(kickEffect(300.f, 0.f, true).mKnockdownChance, 0.75f);
        EXPECT_LT(kickFatigueCost(false), kickFatigueCost(true));
    }

    TEST(JediwindAcrobatics, jumpAttacksPerStyle)
    {
        EXPECT_EQ(jumpAttackSequence(SaberStyle::None), "");
        EXPECT_EQ(jumpAttackSequence(SaberStyle::Strong), "BOTH_FORCELEAP2_T__B_");
        EXPECT_EQ(specialSequence(SaberStyle::Medium, SpecialMove::JumpAttack), "BOTH_JUMPFLIPSLASHDOWN1");
        EXPECT_FLOAT_EQ(specialFatigueCost(SpecialMove::JumpAttack), sJumpAttackFatigue);
        EXPECT_EQ(specialSequence(SaberStyle::Fast, SpecialMove::Kick), "");
    }
}

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindAcrobatics, kickStepsInOnlyWhenShort)
    {
        EXPECT_FLOAT_EQ(kickStepSpeed(0.5f * sKickReach), 0.f);
        EXPECT_FLOAT_EQ(kickStepSpeed(0.8f * sKickReach), 0.f);
        EXPECT_FLOAT_EQ(kickStepSpeed(0.8f * sKickReach + 30.f), 30.f / sKickHitTime);
        EXPECT_FLOAT_EQ(kickStepSpeed(1000.f), sKickStep / sKickHitTime);
        EXPECT_EQ(chooseAiKick(sKickReach + sKickStep, 0.f), Direction::Forward);
        EXPECT_EQ(chooseAiKick(sKickReach + sKickStep + 1.f, 0.f), Direction::Up);
    }

    TEST(JediwindAcrobatics, knockdownsFallAwayFromTheBlow)
    {
        EXPECT_EQ(knockdownSequence(false, 0), "BOTH_KNOCKDOWN2");
        EXPECT_EQ(knockdownSequence(false, 1), "BOTH_KNOCKDOWN4");
        EXPECT_EQ(knockdownSequence(true, 2), "BOTH_KNOCKDOWN3");
        EXPECT_EQ(knockdownSequence(true, 3), "BOTH_KNOCKDOWN5");
        EXPECT_EQ(getUpSequence("BOTH_KNOCKDOWN4"), "BOTH_GETUP4");
        EXPECT_EQ(getUpSequence("BOTH_STAND1"), "");
    }
}

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindAcrobatics, aerialsForGreatAcrobatsJumpingSideways)
    {
        EXPECT_FALSE(jumpAerial(Direction::Left, sAerialSkill - 1.f));
        EXPECT_TRUE(jumpAerial(Direction::Left, sAerialSkill));
        EXPECT_FALSE(jumpAerial(Direction::Forward, 100.f));
        EXPECT_EQ(aerialSequence(Direction::Right), "BOTH_ARIAL_RIGHT");
        EXPECT_EQ(aerialSequence(Direction::Back), "");
    }

    TEST(JediwindAcrobatics, rollsAndCartwheels)
    {
        EXPECT_EQ(rollSequence(Direction::Up, 100.f), "");
        EXPECT_EQ(rollSequence(Direction::Forward, 10.f), "BOTH_ROLL_F");
        EXPECT_EQ(rollSequence(Direction::Back, 100.f), "BOTH_ROLL_B");
        EXPECT_EQ(rollSequence(Direction::Left, sAerialSkill - 1.f), "BOTH_ROLL_L");
        EXPECT_EQ(rollSequence(Direction::Left, sAerialSkill), "BOTH_CARTWHEEL_LEFT");
        EXPECT_EQ(rollSequence(Direction::Right, sAerialSkill), "BOTH_CARTWHEEL_RIGHT");
    }

    TEST(JediwindAcrobatics, rollingGetUpsFollowHowTheActorFell)
    {
        EXPECT_EQ(getUpRollSequence("BOTH_KNOCKDOWN2", Direction::Back), "BOTH_GETUP_BROLL_B");
        EXPECT_EQ(getUpRollSequence("BOTH_KNOCKDOWN4", Direction::Left), "BOTH_GETUP_BROLL_L");
        EXPECT_EQ(getUpRollSequence("BOTH_KNOCKDOWN3", Direction::Forward), "BOTH_GETUP_FROLL_F");
        EXPECT_EQ(getUpRollSequence("BOTH_KNOCKDOWN5", Direction::Right), "BOTH_GETUP_FROLL_R");
        EXPECT_EQ(getUpRollSequence("BOTH_KNOCKDOWN2", Direction::Up), "");
        EXPECT_EQ(getUpRollSequence("BOTH_KNOCKDOWN1", Direction::Back), "");
        EXPECT_EQ(getUpRollSequence("BOTH_STAND1", Direction::Back), "");
    }

    TEST(JediwindAcrobatics, butterfliesToTheSide)
    {
        EXPECT_EQ(butterflySequence(Direction::Left), "BOTH_BUTTERFLY_LEFT");
        EXPECT_EQ(butterflySequence(Direction::Right), "BOTH_BUTTERFLY_RIGHT");
        EXPECT_EQ(butterflySequence(Direction::Forward), "");
    }

    TEST(JediwindAcrobatics, wallMovesNeedForwardInputAndAWall)
    {
        EXPECT_EQ(chooseWallMove(true, true, true, 0.f), WallMove::None);
        EXPECT_EQ(chooseWallMove(false, false, false, 1.f), WallMove::None);
        EXPECT_EQ(chooseWallMove(true, false, true, 1.f), WallMove::FlipBack); // a wall ahead wins
        EXPECT_EQ(chooseWallMove(true, false, false, 1.f), WallMove::RunLeft);
        EXPECT_EQ(chooseWallMove(false, true, false, 1.f), WallMove::RunRight);
        EXPECT_EQ(wallMoveSequence(WallMove::RunLeft), "BOTH_WALL_RUN_LEFT");
        EXPECT_EQ(wallMoveSequence(WallMove::FlipBack), "BOTH_WALL_FLIP_BACK1");
        EXPECT_EQ(wallMoveSequence(wallRunFlipOff(WallMove::RunRight)), "BOTH_WALL_RUN_RIGHT_FLIP");
        EXPECT_EQ(wallRunFlipOff(WallMove::FlipBack), WallMove::None);
    }

    TEST(JediwindAcrobatics, wallMoveVelocities)
    {
        const WallVelocity rising = wallMoveVelocity(WallMove::RunLeft, 0.1f);
        EXPECT_GT(rising.mForward, 0.f);
        EXPECT_GT(rising.mUp, 0.f);
        EXPECT_LT(wallMoveVelocity(WallMove::RunLeft, 1.f).mUp, 0.f);
        EXPECT_FLOAT_EQ(wallMoveVelocity(WallMove::RunLeft, wallMoveTime(WallMove::RunLeft)).mForward, 0.f);
        const WallVelocity flip = wallMoveVelocity(WallMove::FlipBack, 0.f);
        EXPECT_LT(flip.mForward, 0.f);
        EXPECT_GT(flip.mUp, 0.f);
        // Leaping off a run goes away from the wall.
        EXPECT_GT(wallMoveVelocity(WallMove::FlipOffLeft, 0.f).mRight, 0.f);
        EXPECT_LT(wallMoveVelocity(WallMove::FlipOffRight, 0.f).mRight, 0.f);
        EXPECT_FLOAT_EQ(wallMoveTime(WallMove::None), 0.f);
    }
}

namespace
{
    using Jediwind::Combat::HitSide;

    TEST(JediwindReaction, sideOfTheAttackerFromTheVictimsFacing)
    {
        using Jediwind::Combat::hitSide;
        // Facing +Y (yaw 0): forward is +Y, right is +X.
        EXPECT_EQ(hitSide(0.f, 0.f, 100.f), HitSide::Front);
        EXPECT_EQ(hitSide(0.f, 0.f, -100.f), HitSide::Back);
        EXPECT_EQ(hitSide(0.f, 100.f, 10.f), HitSide::Right);
        EXPECT_EQ(hitSide(0.f, -100.f, 10.f), HitSide::Left);
        // Turned to face +X: an attacker at +X is in front, at -Y on the right.
        EXPECT_EQ(hitSide(1.5707964f, 100.f, 0.f), HitSide::Front);
        EXPECT_EQ(hitSide(1.5707964f, 0.f, -100.f), HitSide::Right);
        EXPECT_EQ(hitSide(0.f, 0.f, 0.f), HitSide::Front);
    }

    TEST(JediwindReaction, everySideHasFlinchesAndDeaths)
    {
        using namespace Jediwind::Combat;
        for (HitSide side : { HitSide::Front, HitSide::Back, HitSide::Left, HitSide::Right })
        {
            EXPECT_FALSE(painSequences(side).empty());
            EXPECT_FALSE(deathSequences(side).empty());
            EXPECT_EQ(painSequence(side, 0), painSequences(side)[0]);
            EXPECT_EQ(deathSequence(side, unsigned(deathSequences(side).size())), deathSequences(side)[0]);
            for (std::string_view name : deathSequences(side))
                EXPECT_EQ(name.rfind("BOTH_DEATH", 0), 0u) << name;
            for (std::string_view name : painSequences(side))
                EXPECT_EQ(name.rfind("BOTH_PAIN", 0), 0u) << name;
        }
    }
}
