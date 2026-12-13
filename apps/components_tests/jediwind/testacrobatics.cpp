#include <components/jediwind/combat/acrobatics.hpp>
#include <components/jediwind/combat/locomotion.hpp>
#include <components/jediwind/combat/reaction.hpp>
#include <components/jediwind/combat/specialmove.hpp>

#include <gtest/gtest.h>

#include <cmath>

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

    TEST(JediwindLocomotion, theEightKeyDirectionsPickALoopAndTurnTheLegs)
    {
        constexpr float deg = 3.14159265f / 180.f;
        const auto expect = [&](float right, float forward, Direction direction, float yawDegrees) {
            const LocomotionHeading heading = locomotionHeading(Gait::Run, right, forward);
            EXPECT_EQ(heading.mDirection, direction) << right << ", " << forward;
            EXPECT_NEAR(heading.mLegsYaw, yawDegrees * deg, 1e-4f) << right << ", " << forward;
        };
        expect(0.f, 1.f, Direction::Forward, 0.f);
        expect(1.f, 1.f, Direction::Forward, -45.f); // forward and right: the legs turn right
        expect(-1.f, 1.f, Direction::Forward, 45.f);
        expect(1.f, 0.f, Direction::Right, 0.f);
        expect(-1.f, 0.f, Direction::Left, 0.f);
        expect(0.f, -1.f, Direction::Back, 0.f);
        expect(1.f, -1.f, Direction::Back, 45.f); // backing off to the right: the legs turn left
        expect(-1.f, -1.f, Direction::Back, -45.f);
        // The speed does not matter, only the direction.
        expect(300.f, 300.f, Direction::Forward, -45.f);
    }

    TEST(JediwindLocomotion, theLoopTravelsWhereTheActorGoes)
    {
        // Each loop's own travel (forward +Y, back -Y, right +X, left -X), turned by the
        // legs' yaw about +Z, points along the travel asked for, for any stick angle.
        for (int step = 0; step < 72; ++step)
        {
            const float bearing = (step * 5 - 180) * 3.14159265f / 180.f;
            const float right = std::sin(bearing);
            const float forward = std::cos(bearing);
            const LocomotionHeading heading = locomotionHeading(Gait::Walk, right, forward);
            float x = 0.f, y = 0.f;
            switch (heading.mDirection)
            {
                case Direction::Forward:
                    y = 1.f;
                    break;
                case Direction::Back:
                    y = -1.f;
                    break;
                case Direction::Right:
                    x = 1.f;
                    break;
                case Direction::Left:
                    x = -1.f;
                    break;
                case Direction::Up:
                    FAIL() << "no loop for bearing " << step * 5 - 180;
                    break;
            }
            const float c = std::cos(heading.mLegsYaw);
            const float s = std::sin(heading.mLegsYaw);
            EXPECT_NEAR(c * x - s * y, right, 1e-3f) << "bearing " << step * 5 - 180;
            EXPECT_NEAR(s * x + c * y, forward, 1e-3f) << "bearing " << step * 5 - 180;
            EXPECT_LE(std::abs(heading.mLegsYaw), sMaxLegsYaw + 1e-4f);
        }
    }

    TEST(JediwindLocomotion, aLoopInUseIsKeptJustPastItsSector)
    {
        constexpr float deg = 3.14159265f / 180.f;
        const auto at = [&](float bearingDegrees, Direction previous) {
            return locomotionHeading(
                Gait::Run, std::sin(bearingDegrees * deg), std::cos(bearingDegrees * deg), previous)
                .mDirection;
        };
        EXPECT_EQ(at(64.f, Direction::Up), Direction::Right);
        EXPECT_EQ(at(64.f, Direction::Forward), Direction::Forward);
        EXPECT_EQ(at(56.f, Direction::Right), Direction::Right);
        EXPECT_EQ(at(70.f, Direction::Forward), Direction::Right);
        EXPECT_EQ(at(-124.f, Direction::Left), Direction::Left);
        EXPECT_EQ(at(-130.f, Direction::Left), Direction::Back);
    }

    TEST(JediwindLocomotion, crouchedThereIsNoStrafeAndStandingNoHeading)
    {
        const LocomotionHeading side = locomotionHeading(Gait::Sneak, 1.f, 0.f);
        EXPECT_EQ(side.mDirection, Direction::Forward);
        EXPECT_FLOAT_EQ(side.mLegsYaw, -sMaxSneakLegsYaw);
        EXPECT_EQ(locomotionHeading(Gait::Sneak, -1.f, -0.5f).mDirection, Direction::Back);
        EXPECT_EQ(locomotionHeading(Gait::Stand, 1.f, 1.f).mDirection, Direction::Up);
        EXPECT_EQ(locomotionHeading(Gait::Turn, 1.f, 1.f).mDirection, Direction::Up);
        EXPECT_EQ(locomotionHeading(Gait::Run, 0.f, 0.f).mDirection, Direction::Up);
        const LocomotionHeading swim = locomotionHeading(Gait::Swim, 1.f, 1.f);
        EXPECT_EQ(swim.mDirection, Direction::Forward);
        EXPECT_FLOAT_EQ(swim.mLegsYaw, 0.f);
    }

    TEST(JediwindAcrobatics, hopsAreQuickerAndShorterThanRolls)
    {
        EXPECT_EQ(hopSequence(Direction::Up), "");
        EXPECT_EQ(hopSequence(Direction::Forward), "BOTH_HOP_F");
        EXPECT_EQ(hopSequence(Direction::Back), "BOTH_HOP_B");
        EXPECT_EQ(hopSequence(Direction::Left), "BOTH_HOP_L");
        EXPECT_EQ(hopSequence(Direction::Right), "BOTH_HOP_R");
        EXPECT_LT(sHopSpeed * sHopMoveTime, sRollSpeed * sRollMoveTime);
        EXPECT_LT(sHopMoveTime, sRollMoveTime);
        EXPECT_LT(sHopFatigue, sRollFatigue);
        // The retail hops run 0.65 s and more: the early exit comes after the travel, before the end.
        EXPECT_GE(sHopCancelTime, sHopMoveTime);
        EXPECT_LT(sHopCancelTime, 0.65f);
    }

    TEST(JediwindAcrobatics, aThirdOfAiStaffKicksAreHiltBashes)
    {
        EXPECT_EQ(chooseAiKickKind(SaberStyle::Medium, 0.f), KickKind::Plain);
        EXPECT_EQ(chooseAiKickKind(SaberStyle::Staff, 0.f), KickKind::HiltBash);
        EXPECT_EQ(chooseAiKickKind(SaberStyle::Medium, sAiKickChance / 3.f), KickKind::Plain);
        EXPECT_EQ(chooseAiKickKind(SaberStyle::Staff, sAiKickChance * 0.9f), KickKind::Plain);
    }

    TEST(JediwindAcrobatics, kickKindsHaveTheirOwnSequenceTimingAndCost)
    {
        EXPECT_EQ(kickKindSequence(KickKind::Plain), "");
        EXPECT_EQ(kickKindSequence(KickKind::HiltBash), "BOTH_A7_HILT");
        EXPECT_FLOAT_EQ(kickHitTime(KickKind::Plain), sKickHitTime);
        EXPECT_FLOAT_EQ(kickHitTime(KickKind::HiltBash), 0.55f);
        EXPECT_FLOAT_EQ(kickKindFatigueCost(KickKind::Plain, false), kickFatigueCost(false));
        EXPECT_FLOAT_EQ(kickKindFatigueCost(KickKind::Plain, true), kickFatigueCost(true));
        EXPECT_GT(kickKindFatigueCost(KickKind::HiltBash, false), kickFatigueCost(false));
        EXPECT_EQ(kickKindSequence(KickKind::Spin), "BOTH_A7_KICK_S");
        EXPECT_GT(kickKindFatigueCost(KickKind::Spin, false), kickFatigueCost(false));
        // It hits whoever the foot meets on the way, so it has no strikes of its own.
        EXPECT_TRUE(kickStrikes(KickKind::Spin, Direction::Forward).empty());
        EXPECT_FALSE(sSpinKickSweep.isNone());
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

    TEST(JediwindAcrobatics, theStaffKicksWhereItIsTold)
    {
        const auto kick = [](float x, float y, int ahead, int behind, int left, int right, bool inAir = false) {
            NearbyEnemies enemies;
            // The nearest first: those ahead, then left, right and behind.
            for (int i = 0; i < ahead; ++i)
                enemies.add(0.2f, 1.f, 50.f);
            for (int i = 0; i < left; ++i)
                enemies.add(-1.f, 0.2f, 60.f);
            for (int i = 0; i < right; ++i)
                enemies.add(1.f, -0.2f, 70.f);
            for (int i = 0; i < behind; ++i)
                enemies.add(0.f, -1.f, 80.f);
            const KickChoice choice = chooseStaffKick(x, y, enemies, inAir);
            return std::pair(choice.mDirection, choice.mKind);
        };
        // The keys decide, wherever the enemies are.
        EXPECT_EQ(kick(1, 0, true, true, true, true), std::pair(Direction::Right, KickKind::Plain));
        EXPECT_EQ(kick(-1, 1, false, false, false, false), std::pair(Direction::Left, KickKind::Plain));
        EXPECT_EQ(kick(0, -1, true, false, false, false), std::pair(Direction::Back, KickKind::Plain));
        // Standing, it goes at whoever is there.
        EXPECT_EQ(kick(0, 0, false, false, false, false), std::pair(Direction::Forward, KickKind::Plain));
        EXPECT_EQ(kick(0, 0, false, true, false, false), std::pair(Direction::Back, KickKind::Plain));
        EXPECT_EQ(kick(0, 0, false, false, true, false), std::pair(Direction::Left, KickKind::Plain));
        // Surrounded, and not just on two opposite sides: the spin kick.
        EXPECT_EQ(kick(0, 0, false, true, true, false).second, KickKind::Spin);
        EXPECT_EQ(kick(0, 0, true, true, true, true).second, KickKind::Spin);
        EXPECT_EQ(kick(0, 0, true, true, true, false).second, KickKind::Spin);
        EXPECT_EQ(kick(0, 0, 2, 1, 1, 0).second, KickKind::FrontBack); // most of them ahead and behind
        EXPECT_EQ(kick(0, 0, false, false, true, true).second, KickKind::Split);
        EXPECT_EQ(kick(0, 0, true, true, false, false).second, KickKind::FrontBack);
        // Not both ways in the air.
        EXPECT_EQ(kick(0, 0, true, true, true, true, true), std::pair(Direction::Forward, KickKind::Plain));
    }

    TEST(JediwindAcrobatics, twoWayKicksLandOnceEachWay)
    {
        const auto plain = kickStrikes(KickKind::Plain, Direction::Left);
        ASSERT_EQ(plain.size(), 1u);
        EXPECT_EQ(plain[0].mDirection, Direction::Left);
        EXPECT_FLOAT_EQ(plain[0].mTime, sKickHitTime);
        EXPECT_FLOAT_EQ(kickStrikes(KickKind::HiltBash, Direction::Forward)[0].mTime, kickHitTime(KickKind::HiltBash));
        for (KickKind kind : { KickKind::Split, KickKind::FrontBack })
        {
            const auto strikes = kickStrikes(kind, Direction::Forward);
            ASSERT_EQ(strikes.size(), 2u);
            EXPECT_NE(strikes[0].mDirection, strikes[1].mDirection);
            EXPECT_LE(strikes[0].mTime, strikes[1].mTime);
        }
    }

    TEST(JediwindAcrobatics, attacksOffTheGroundFollowTheDirection)
    {
        EXPECT_EQ(airAttackSequence(SaberStyle::Fast, 0, 1), ""); // an ordinary swing
        EXPECT_EQ(airAttackSequence(SaberStyle::Medium, 0, 1), "BOTH_JUMPFLIPSLASHDOWN1");
        EXPECT_EQ(airAttackSequence(SaberStyle::Strong, 0, 1), "BOTH_FORCELEAP2_T__B_");
        EXPECT_EQ(airAttackSequence(SaberStyle::Dual, 0, 1), "BOTH_JUMPATTACK6");
        EXPECT_EQ(airAttackSequence(SaberStyle::Staff, 0, 1), "BOTH_BUTTERFLY_FR1");
        EXPECT_EQ(airAttackSequence(SaberStyle::Staff, 0, -1), "BOTH_JUMPATTACK7");
        EXPECT_EQ(airAttackSequence(SaberStyle::Medium, 0, -1), "");
        EXPECT_EQ(airAttackSequence(SaberStyle::Fast, 1, 0), "BOTH_ARIAL_RIGHT");
        EXPECT_EQ(airAttackSequence(SaberStyle::Dual, -1, 0), "BOTH_ARIAL_LEFT");
        EXPECT_EQ(airAttackSequence(SaberStyle::Staff, -1, 0), "BOTH_BUTTERFLY_LEFT");
        EXPECT_EQ(airAttackSequence(SaberStyle::Strong, 0, 0), "");
        EXPECT_EQ(airAttackSequence(SaberStyle::None, 0, 1), "");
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
        EXPECT_EQ(getUpRollSequence("BOTH_KNOCKDOWN1", Direction::Back), "BOTH_GETUP_BROLL_B");
        EXPECT_EQ(getUpRollSequence("BOTH_KNOCKDOWN7", Direction::Back), "");
        EXPECT_EQ(getUpRollSequence("BOTH_STAND1", Direction::Back), "");
    }

    TEST(JediwindAcrobatics, thePlayerChoosesTheWayUp)
    {
        const char* back = "BOTH_KNOCKDOWN2";
        const char* front = "BOTH_KNOCKDOWN3";
        EXPECT_TRUE(choosePlayerGetUp(back, 0.f, 0.f, false, 3, 0).mSequence.empty()); // stays down
        // Jump: a spring to the feet, with the Force jump.
        const GetUp spring = choosePlayerGetUp(back, 0.f, 0.f, true, 1, 5);
        EXPECT_EQ(spring.mSequence, "BOTH_FORCE_GETUP_B6");
        EXPECT_TRUE(spring.mSprings);
        EXPECT_EQ(choosePlayerGetUp(front, 0.f, 0.f, true, 3, 3).mSequence, "BOTH_FORCE_GETUP_F2");
        EXPECT_EQ(choosePlayerGetUp(back, 0.f, 0.f, true, 0, 0).mSequence, "BOTH_GETUP2");
        // Ahead or back: a roll that kicks, with the Force jump.
        const GetUp kick = choosePlayerGetUp(back, 0.f, 1.f, true, 1, 0);
        EXPECT_EQ(kick.mSequence, "BOTH_GETUP_BROLL_F");
        EXPECT_TRUE(kick.mKicks);
        EXPECT_EQ(choosePlayerGetUp(front, 0.f, -1.f, false, 1, 0).mSequence, "BOTH_GETUP_FROLL_B");
        EXPECT_TRUE(choosePlayerGetUp(back, 0.f, 1.f, false, 0, 0).mSequence.empty());
        // To a side: a plain roll, for anyone.
        const GetUp side = choosePlayerGetUp(back, -1.f, 0.f, false, 0, 0);
        EXPECT_EQ(side.mSequence, "BOTH_GETUP_BROLL_L");
        EXPECT_EQ(side.mRoll, Direction::Left);
        EXPECT_FALSE(side.mKicks);
        // The better the jump, the sooner.
        EXPECT_FLOAT_EQ(knockdownRiseLead(0), 0.f);
        EXPECT_LT(knockdownRiseLead(1), knockdownRiseLead(2));
        EXPECT_LT(knockdownRiseLead(2), knockdownRiseLead(3));
        EXPECT_FALSE(getUpSweep(1.3f).isNone());
        EXPECT_TRUE(getUpSweep(0.4f).isNone());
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

    TEST(JediwindAcrobatics, jumpingOffTheGroundAtAWall)
    {
        EXPECT_EQ(chooseGroundWallMove(false, false, true, 0.f, 1.f, 1), WallMove::None);
        EXPECT_EQ(chooseGroundWallMove(false, false, true, 0.f, 1.f, 2), WallMove::FlipBack);
        EXPECT_EQ(chooseGroundWallMove(false, false, true, 0.f, 1.f, 3), WallMove::RunUp);
        EXPECT_EQ(chooseGroundWallMove(false, false, false, 0.f, 1.f, 3), WallMove::None);
        EXPECT_EQ(chooseGroundWallMove(true, true, true, 0.f, 0.f, 3), WallMove::None); // a jump on the spot
        EXPECT_EQ(chooseGroundWallMove(true, false, false, -1.f, 0.f, 2), WallMove::FlipAsideLeft);
        EXPECT_EQ(chooseGroundWallMove(true, false, false, 1.f, 0.f, 2), WallMove::None); // away from it
        EXPECT_EQ(chooseGroundWallMove(false, true, false, 1.f, 0.f, 3), WallMove::FlipAsideRight);
        EXPECT_EQ(chooseGroundWallMove(false, true, true, 1.f, 1.f, 3), WallMove::None);
        EXPECT_GT(wallMoveVelocity(WallMove::FlipAsideLeft, 0.f).mRight, 0.f);
        EXPECT_LT(wallMoveVelocity(WallMove::FlipAsideRight, 0.f).mRight, 0.f);
    }

    TEST(JediwindAcrobatics, aGrabbedWallIsSprungOffOf)
    {
        EXPECT_EQ(wallGrabToward(0.f, 0.f), WallMove::None);
        EXPECT_EQ(wallGrabToward(0.f, 1.f), WallMove::GrabAhead);
        EXPECT_EQ(wallGrabToward(0.f, -1.f), WallMove::GrabBack);
        EXPECT_EQ(wallGrabToward(-1.f, 0.f), WallMove::GrabLeft);
        EXPECT_EQ(wallGrabToward(1.f, 0.f), WallMove::GrabRight);
        const float springs = sWallGrabHold + 0.01f;
        for (WallMove move : { WallMove::GrabAhead, WallMove::GrabBack, WallMove::GrabLeft, WallMove::GrabRight })
        {
            EXPECT_TRUE(isWallGrab(move));
            EXPECT_TRUE(wallMoveFixesFacing(move));
            const WallVelocity held = wallMoveVelocity(move, 0.1f);
            const WallVelocity off = wallMoveVelocity(move, springs);
            EXPECT_FLOAT_EQ(held.mUp, 0.f);
            EXPECT_GT(off.mUp, 0.f);
            EXPECT_LT(held.mRight * off.mRight + held.mForward * off.mForward, 0.f); // the other way
            EXPECT_FALSE(wallMoveKeepsSpeed(move, 0.1f));
            EXPECT_TRUE(wallMoveKeepsSpeed(move, springs));
        }
        EXPECT_LT(wallMoveVelocity(WallMove::GrabLeft, 0.1f).mRight, 0.f);
        EXPECT_FALSE(isWallGrab(WallMove::RunUp));
    }

    TEST(JediwindAcrobatics, theRunUpAWallAndTheLongJump)
    {
        const WallVelocity up = wallMoveVelocity(WallMove::RunUp, 0.5f);
        EXPECT_GT(up.mUp, 400.f);
        EXPECT_GT(up.mForward, 0.f);
        EXPECT_LT(wallMoveVelocity(WallMove::RunUpFlip, 0.f).mForward, 0.f);
        EXPECT_GT(wallMoveVelocity(WallMove::RunUpOver, 0.f).mForward, 0.f);
        const WallVelocity leap = wallMoveVelocity(WallMove::LongJump, 0.f);
        EXPECT_GT(leap.mUp, 0.f);
        EXPECT_FLOAT_EQ(wallMoveVelocity(WallMove::LongJump, 1.f).mUp, 0.f); // level
        EXPECT_FLOAT_EQ(wallMoveVelocity(WallMove::LongJump, 1.f).mForward, leap.mForward);
        EXPECT_GT(wallMoveTime(WallMove::LongJump), 2.f);
        EXPECT_TRUE(wallMoveKeepsSpeed(WallMove::LongJump, 1.f));
        EXPECT_FALSE(wallMoveFixesFacing(WallMove::FlipAsideLeft));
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

    TEST(JediwindKick, aiKickChanceFollowsHandToHand)
    {
        EXPECT_FLOAT_EQ(aiKickChance(50.f), sAiKickChance);
        EXPECT_FLOAT_EQ(aiKickChance(0.f), sAiKickChance * 0.5f);
        EXPECT_FLOAT_EQ(aiKickChance(150.f), sAiKickChance * 1.5f);
        EXPECT_EQ(chooseAiKick(60.f, 0.2f, aiKickChance(100.f)), Direction::Forward);
        EXPECT_EQ(chooseAiKick(60.f, 0.2f, aiKickChance(50.f)), Direction::Up);
        EXPECT_EQ(chooseAiKickKind(SaberStyle::Staff, 0.07f, aiKickChance(100.f)), KickKind::HiltBash);
    }
}
