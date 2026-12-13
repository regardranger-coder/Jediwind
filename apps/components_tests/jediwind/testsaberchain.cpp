#include <components/jediwind/combat/saberchain.hpp>

#include <gtest/gtest.h>

#include <set>
#include <string>
#include <vector>

namespace
{
    using namespace Jediwind::Combat;
    using Q = Quadrant;

    const std::set<std::string, std::less<>> sAll = {
        "BOTH_SABERFAST_STANCE",
        "BOTH_S1_S1_T_",
        "BOTH_S1_S1__L",
        "BOTH_A1_T__B_",
        "BOTH_A1__L__R",
        "BOTH_A1__R__L",
        "BOTH_R1_B__S1",
        "BOTH_R1__R_S1",
        "BOTH_T1__R_T_",
        "BOTH_T1__R_TR",
        "BOTH_T1_BL__L",
        "BOTH_B1__L___",
        "BOTH_R1__L_S1",
        "BOTH_P1_S1_TR",
    };

    bool exists(std::string_view name)
    {
        return sAll.find(name) != sAll.end();
    }

    bool all(std::string_view)
    {
        return true;
    }

    using Phase = SaberChain::Phase;

    /// Plays the chain on to the end of its next swing with the same keys held; the moves played.
    std::vector<std::string> play(SaberChain& chain, float right, float forward, bool attack = true)
    {
        std::vector<std::string> moves;
        for (int i = 0; i < 6; ++i)
        {
            moves.push_back(chain.next(attack, right, forward).mSequence);
            if (chain.getPhase() == Phase::Attacking || chain.getPhase() == Phase::Ready)
                break;
        }
        return moves;
    }

    using Moves = std::vector<std::string>;

    TEST(JediwindSaberChain, directionPicksSwingTowardMovement)
    {
        EXPECT_EQ(swingForDirection(0, 1), (Swing{ Q::Top, Q::Bottom }));
        EXPECT_EQ(swingForDirection(1, 0), (Swing{ Q::Left, Q::Right }));
        EXPECT_EQ(swingForDirection(-1, 0), (Swing{ Q::Right, Q::Left }));
        EXPECT_EQ(swingForDirection(0.7f, 0.7f), (Swing{ Q::TopLeft, Q::BottomRight }));
        EXPECT_EQ(swingForDirection(-0.7f, 0.7f), (Swing{ Q::TopRight, Q::BottomLeft }));
        EXPECT_EQ(swingForDirection(0.7f, -0.7f), (Swing{ Q::BottomLeft, Q::TopRight }));
        EXPECT_EQ(swingForDirection(-0.7f, -0.7f), (Swing{ Q::BottomRight, Q::TopLeft }));
        EXPECT_EQ(swingForDirection(0, -1), (Swing{ Q::Top, Q::Bottom }));
        EXPECT_FALSE(swingForDirection(0.1f, 0.2f));
    }

    TEST(JediwindSaberChain, momentumCountsTheShorterWayRound)
    {
        EXPECT_EQ(momentumAngle(Q::Left, Q::Right), 180);
        EXPECT_EQ(momentumAngle(Q::Right, Q::Right), 0);
        EXPECT_EQ(momentumAngle(Q::Left, Q::TopRight), 135);
        EXPECT_EQ(momentumAngle(Q::Left, Q::BottomRight), 135);
        EXPECT_EQ(momentumAngle(Q::BottomRight, Q::BottomLeft), 90);
        EXPECT_EQ(momentumAngle(Q::Bottom, Q::Top), 180);
        EXPECT_EQ(momentumAngle(Q::TopLeft, Q::Bottom), 135);
    }

    TEST(JediwindSaberChain, sequenceNamesFollowJediAcademyScheme)
    {
        EXPECT_EQ(attackSequence(SaberStyle::Medium, { Q::TopLeft, Q::BottomRight }), "BOTH_A2_TL_BR");
        EXPECT_EQ(attackSequence(SaberStyle::Fast, { Q::Top, Q::Bottom }), "BOTH_A1_T__B_");
        EXPECT_EQ(attackSequence(SaberStyle::Staff, { Q::Left, Q::Right }), "BOTH_A7__L__R");
        EXPECT_EQ(startSequence(SaberStyle::Strong, Q::Right), "BOTH_S1_S1__R");
        EXPECT_EQ(startSequence(SaberStyle::Staff, Q::Top), "BOTH_S7_S7_T_");
        EXPECT_EQ(returnSequence(SaberStyle::Strong, Q::Bottom), "BOTH_R3_B__S1");
        EXPECT_EQ(returnSequence(SaberStyle::Staff, Q::TopLeft), "BOTH_R7_TL_S7");
        EXPECT_EQ(transitionSequence(SaberStyle::Medium, Q::BottomRight, Q::Top), "BOTH_T2_BR_T_");
        EXPECT_EQ(attackSequence(SaberStyle::None, {}), "");
    }

    TEST(JediwindSaberChain, singleAttackStartsSwingsAndReturns)
    {
        SaberChain chain(SaberStyle::Fast, exists);
        EXPECT_EQ(chain.ready().mSequence, "BOTH_SABERFAST_STANCE");
        EXPECT_TRUE(chain.ready().mLoop);
        EXPECT_EQ(chain.next(false, 0, 1).mSequence, ""); // nobody asked
        EXPECT_EQ(chain.getPhase(), Phase::Ready);
        // Without a direction, the overhead chop.
        EXPECT_EQ(chain.next(true, 0, 0).mSequence, "BOTH_S1_S1_T_");
        EXPECT_EQ(chain.getPhase(), Phase::WindingUp);
        EXPECT_TRUE(chain.isOpening());
        // Once begun it is carried through, whatever is held.
        EXPECT_EQ(chain.next(false, 1, 0).mSequence, "BOTH_A1_T__B_");
        EXPECT_EQ(chain.getChainLength(), 1u);
        EXPECT_EQ(chain.next(false, 1, 0).mSequence, "BOTH_R1_B__S1");
        EXPECT_EQ(chain.getPhase(), Phase::Returning);
        const ChainStep stance = chain.next(false, 0, 0);
        EXPECT_EQ(stance.mSequence, "BOTH_SABERFAST_STANCE");
        EXPECT_TRUE(stance.mLoop);
        EXPECT_FLOAT_EQ(stance.mRest, 0.f);
        EXPECT_EQ(chain.getChainLength(), 0u);
    }

    TEST(JediwindSaberChain, heldAttackWithADirectionGoesOnThroughATransition)
    {
        SaberChain chain(SaberStyle::Fast, all);
        EXPECT_EQ(play(chain, 1, 0), (Moves{ "BOTH_S1_S1__L", "BOTH_A1__L__R" }));
        EXPECT_EQ(play(chain, 0, 1), (Moves{ "BOTH_T1__R_T_", "BOTH_A1_T__B_" }));
        // Nothing leaves the bottom: from the corner across from where the blade is going.
        EXPECT_EQ(play(chain, 1, 0), (Moves{ "BOTH_T1_BR__L", "BOTH_A1__L__R" }));
        play(chain, 0, 1);
        EXPECT_EQ(play(chain, -1, -1), (Moves{ "BOTH_T1_BL_BR", "BOTH_A1_BR_TL" }));
        // The same swing again goes back round to its start.
        EXPECT_EQ(play(chain, -1, -1), (Moves{ "BOTH_T1_TL_BR", "BOTH_A1_BR_TL" }));
        EXPECT_EQ(chain.getChainLength(), 6u);
    }

    TEST(JediwindSaberChain, oppositeDirectionsFanWithNothingBetween)
    {
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Staff, SaberStyle::Dual })
        {
            SaberChain chain(style, all);
            play(chain, 1, 0);
            EXPECT_EQ(play(chain, -1, 0), (Moves{ attackSequence(style, { Q::Right, Q::Left }) }));
            EXPECT_EQ(play(chain, 1, 0), (Moves{ attackSequence(style, { Q::Left, Q::Right }) }));
            play(chain, 1, 1); // to the bottom right
            EXPECT_EQ(play(chain, -1, -1), (Moves{ attackSequence(style, { Q::BottomRight, Q::TopLeft }) }));
        }
        // The strong style's weight will not turn round like that.
        SaberChain strong(SaberStyle::Strong, all);
        play(strong, 1, 0);
        EXPECT_EQ(strong.next(true, -1, 0).mSequence, "BOTH_R3__R_S1");
    }

    TEST(JediwindSaberChain, attackLetGoOrHeldStillReturns)
    {
        SaberChain chain(SaberStyle::Medium, all);
        play(chain, 1, 0);
        EXPECT_EQ(chain.next(false, 1, 0).mSequence, "BOTH_R2__R_S1");
        chain.ready();
        play(chain, 1, 0);
        EXPECT_EQ(chain.next(true, 0, 0).mSequence, "BOTH_R2__R_S1"); // held, but nowhere to go
        // Held still, it starts over from the stance.
        const ChainStep stance = chain.next(true, 0, 0);
        EXPECT_EQ(chain.getPhase(), Phase::Ready);
        EXPECT_FLOAT_EQ(stance.mRest, 0.f);
        EXPECT_EQ(play(chain, 0, 0), (Moves{ "BOTH_S1_S1_T_", "BOTH_A2_T__B_" }));
    }

    TEST(JediwindSaberChain, aDelayedAttackGoesOnFromTheReturn)
    {
        SaberChain chain(SaberStyle::Medium, all);
        play(chain, 0, 1);
        EXPECT_EQ(chain.next(false, 0, 1).mSequence, "BOTH_R2_B__S1");
        // Pressed again as the return ends: no start from the stance, and the chain counts on.
        EXPECT_EQ(play(chain, 1, 0), (Moves{ "BOTH_T2__R__L", "BOTH_A2__L__R" }));
        EXPECT_EQ(chain.getChainLength(), 2u);
        // Returns leave the blade on the right, where a swing to the left begins at once.
        chain.next(false, 0, 0);
        EXPECT_EQ(play(chain, -1, 0), (Moves{ "BOTH_A2__R__L" }));
        EXPECT_EQ(chain.getChainLength(), 3u);
    }

    TEST(JediwindSaberChain, theStrongStyleSwingsThreeTimesAStepAtATime)
    {
        // Left, upper left (its neighbour clockwise), left again: three, and it is spent.
        SaberChain chain(SaberStyle::Strong, all);
        play(chain, -1, 0);
        EXPECT_EQ(play(chain, -1, 1), (Moves{ "BOTH_T3__L_TR", "BOTH_A3_TR_BL" }));
        EXPECT_EQ(play(chain, 0, 1), (Moves{ "BOTH_T3_BL_T_", "BOTH_A3_T__B_" }));
        EXPECT_EQ(chain.getChainLength(), 3u);
        for (int x = -1; x <= 1; ++x)
            for (int y = -1; y <= 1; ++y)
                if (const auto swing = swingForDirection(x, y))
                    EXPECT_FALSE(chain.follows(*swing));
        EXPECT_EQ(chain.next(true, 0, 1).mSequence, "BOTH_R3_B__S1");
        // Still held: a moment in the stance, then a new chain.
        const ChainStep stance = chain.next(true, 0, 1);
        EXPECT_EQ(chain.getPhase(), Phase::Ready);
        EXPECT_FLOAT_EQ(stance.mRest, sChainRest);
        EXPECT_EQ(play(chain, 0, 1), (Moves{ "BOTH_S1_S1_T_", "BOTH_A3_T__B_" }));
    }

    TEST(JediwindSaberChain, theStrongStyleRepeatsASwingOnce)
    {
        SaberChain chain(SaberStyle::Strong, all);
        play(chain, -1, 0);
        EXPECT_EQ(play(chain, -1, 0), (Moves{ "BOTH_T3__L__R", "BOTH_A3__R__L" }));
        EXPECT_FALSE(chain.follows({ Q::Right, Q::Left }));
        EXPECT_TRUE(chain.follows({ Q::TopRight, Q::BottomLeft }));
        EXPECT_TRUE(chain.follows({ Q::BottomRight, Q::TopLeft }));
        EXPECT_FALSE(chain.follows({ Q::Top, Q::Bottom })); // two steps on
    }

    TEST(JediwindSaberChain, theStrongStyleOnlyDelaysTowardTheRight)
    {
        SaberChain chain(SaberStyle::Strong, all);
        play(chain, -1, 0);
        chain.next(false, 0, 0); // the return
        EXPECT_TRUE(chain.follows({ Q::Left, Q::Right }));
        EXPECT_TRUE(chain.follows({ Q::TopLeft, Q::BottomRight }));
        EXPECT_TRUE(chain.follows({ Q::BottomLeft, Q::TopRight }));
        EXPECT_FALSE(chain.follows({ Q::Right, Q::Left }));
        EXPECT_FALSE(chain.follows({ Q::Top, Q::Bottom }));
        EXPECT_EQ(play(chain, 1, 0), (Moves{ "BOTH_T3__R__L", "BOTH_A3__L__R" }));
        // As the third, delayed once more, not that same swing but its neighbours.
        chain.next(false, 0, 0);
        EXPECT_FALSE(chain.follows({ Q::Left, Q::Right }));
        EXPECT_TRUE(chain.follows({ Q::TopLeft, Q::BottomRight }));
    }

    TEST(JediwindSaberChain, theQuickStylesTireByChance)
    {
        // The worst draws there are.
        const auto high = [](int, int most) { return most; };
        const auto low = [](int least, int) { return least; };
        const auto swings = [&](SaberStyle style, SaberChain::Roll roll, bool chops = false) {
            SaberChain chain(style, all, std::move(roll));
            for (int i = 0; i < 20; ++i)
            {
                const unsigned length = chain.getChainLength();
                play(chain, chops ? 0.f : i % 2 ? 1.f : -1.f, chops ? 1.f : 0.f);
                if (chain.getPhase() != Phase::Attacking || chain.getChainLength() <= length)
                    return length;
            }
            return 20u;
        };
        EXPECT_EQ(swings(SaberStyle::Fast, high), 6u);
        EXPECT_EQ(swings(SaberStyle::Fast, low), 20u);
        EXPECT_EQ(swings(SaberStyle::Fast, high, true), 20u); // but not of the overhead chop
        EXPECT_EQ(swings(SaberStyle::Medium, high), 4u);
        EXPECT_EQ(swings(SaberStyle::Medium, low), 3u);
        EXPECT_EQ(swings(SaberStyle::Staff, high), 20u);
        EXPECT_EQ(swings(SaberStyle::Dual, low), 20u);
        EXPECT_EQ(chainLimit(SaberStyle::Strong), 3u);
        EXPECT_LT(chainLimit(SaberStyle::Medium), chainLimit(SaberStyle::Fast));
    }

    TEST(JediwindSaberChain, onlyTransitionsChangePaceWithTheStyle)
    {
        EXPECT_FLOAT_EQ(transitionSpeed(SaberStyle::Fast), 2.f);
        EXPECT_FLOAT_EQ(transitionSpeed(SaberStyle::Medium), 1.f);
        EXPECT_FLOAT_EQ(transitionSpeed(SaberStyle::Strong), 0.8f);
        SaberChain chain(SaberStyle::Fast, all);
        EXPECT_FLOAT_EQ(chain.next(true, 1, 0).mSpeed, 1.f);
        EXPECT_FLOAT_EQ(chain.next(true, 1, 0).mSpeed, 1.f);
        EXPECT_FLOAT_EQ(chain.next(true, 0, 1).mSpeed, 2.f);
        chain.next(true, 0, 1);
        EXPECT_FLOAT_EQ(chain.next(false, 0, 1).mSpeed, 1.f);
    }

    TEST(JediwindSaberChain, missingSequencesFallBack)
    {
        SaberChain chain(SaberStyle::Fast, exists);
        // No start for the top-left and no return from the bottom-right.
        EXPECT_EQ(chain.next(true, 1, 1).mSequence, "BOTH_A1_TL_BR");
        EXPECT_EQ(chain.getPhase(), Phase::Attacking);
        EXPECT_EQ(chain.next(false, 0, 0).mSequence, "BOTH_SABERFAST_STANCE");
        EXPECT_EQ(chain.getPhase(), Phase::Ready);
    }

    TEST(JediwindSaberChain, parryNamesAndGuardQuadrants)
    {
        EXPECT_EQ(bounceSequence(SaberStyle::Medium, Q::Top), "BOTH_B2_T____");
        EXPECT_EQ(bounceSequence(SaberStyle::Fast, Q::Left), "BOTH_B1__L___");
        EXPECT_EQ(bounceSequence(SaberStyle::Staff, Q::BottomRight), "BOTH_B7_BR___");
        EXPECT_EQ(parrySequence(SaberStyle::Strong, Q::TopLeft), "BOTH_P1_S1_TL");
        EXPECT_EQ(parrySequence(SaberStyle::Staff, Q::Top), "BOTH_P7_S7_T_");
        EXPECT_EQ(bounceSequence(SaberStyle::None, Q::Top), "");
        EXPECT_EQ(parrySequence(SaberStyle::None, Q::Top), "");

        // The defender faces the attacker: the attacker's left is its right.
        EXPECT_EQ(mirrored(Q::TopLeft), Q::TopRight);
        EXPECT_EQ(mirrored(Q::Top), Q::Top);
        EXPECT_EQ(parryQuadrant(Q::Top), Q::Top);
        EXPECT_EQ(parryQuadrant(Q::TopLeft), Q::TopRight);
        EXPECT_EQ(parryQuadrant(Q::BottomRight), Q::BottomLeft);
        // No guard pose for the sides: horizontals are met high.
        EXPECT_EQ(parryQuadrant(Q::Left), Q::TopRight);
        EXPECT_EQ(parryQuadrant(Q::Right), Q::TopLeft);
    }

    TEST(JediwindSaberChain, parriedSwingBouncesBackToItsStart)
    {
        SaberChain chain(SaberStyle::Fast, exists);
        EXPECT_EQ(chain.bounce().mSequence, ""); // not swinging
        play(chain, 1, 0);
        EXPECT_EQ(chain.bounce().mSequence, "BOTH_B1__L___");
        EXPECT_EQ(chain.getPhase(), Phase::Bouncing);
        // Returns from where the blade bounced to.
        EXPECT_EQ(chain.next(false, 0, 0).mSequence, "BOTH_R1__L_S1");
    }

    TEST(JediwindSaberChain, parryDuringReturnStillBounces)
    {
        // The hit can be judged after the short swing has turned into its return.
        SaberChain chain(SaberStyle::Fast, exists);
        play(chain, 1, 0);
        EXPECT_EQ(chain.next(false, 0, 0).mSequence, "BOTH_R1__R_S1");
        EXPECT_EQ(chain.bounce().mSequence, "BOTH_B1__L___");
        EXPECT_EQ(chain.getPhase(), Phase::Bouncing);
        EXPECT_EQ(chain.next(false, 0, 0).mSequence, "BOTH_R1__L_S1");
    }

    TEST(JediwindSaberChain, aBouncedBladeGoesRoundToTheOtherSide)
    {
        const auto bounced = [](SaberStyle style, float x, float y) {
            SaberChain chain(style, all);
            play(chain, x, y);
            chain.bounce();
            return chain;
        };
        // No direction, or the swing that was just stopped: round to the other side.
        SaberChain chain = bounced(SaberStyle::Medium, 1, 0);
        EXPECT_EQ(play(chain, 0, 0), (Moves{ "BOTH_T2__L__R", "BOTH_A2__R__L" }));
        EXPECT_EQ(chain.getChainLength(), 2u);
        chain = bounced(SaberStyle::Medium, 1, 0);
        EXPECT_EQ(play(chain, 1, 0), (Moves{ "BOTH_T2__L__R", "BOTH_A2__R__L" }));
        chain = bounced(SaberStyle::Medium, 0, 1);
        EXPECT_EQ(play(chain, 0, 0), (Moves{ "BOTH_T2_T__BL", "BOTH_A2_BL_TR" }));
        // Another direction: that swing, straight from the bounce.
        chain = bounced(SaberStyle::Medium, 1, 0);
        EXPECT_EQ(play(chain, 0, 1), (Moves{ "BOTH_A2_T__B_" }));
        // A blade thrown back to the top comes down on the right.
        chain = bounced(SaberStyle::Medium, 0, 1);
        EXPECT_EQ(chain.next(false, 0, 0).mSequence, "BOTH_R2_TR_S1");
    }

    TEST(JediwindSaberChain, parryHoldsGuardAndAnswersFromIt)
    {
        SaberChain chain(SaberStyle::Medium, all);
        // An attack from the attacker's top left is met at our top right.
        EXPECT_EQ(chain.parry(Q::TopLeft).mSequence, "BOTH_P1_S1_TR");
        EXPECT_EQ(chain.getPhase(), Phase::Parrying);
        EXPECT_EQ(chain.next(false, 0, 1).mSequence, "BOTH_STAND2");
        EXPECT_EQ(chain.getPhase(), Phase::Ready);
        // With attack held the answer comes straight from the guard, whatever the direction.
        chain.parry(Q::TopLeft);
        EXPECT_EQ(chain.next(true, 0, 0).mSequence, "BOTH_A2_TL_BR");
        EXPECT_EQ(chain.getChainLength(), 1u);
        chain.ready();
        chain.parry(Q::Top);
        EXPECT_EQ(chain.next(true, 1, 0).mSequence, "BOTH_A2_T__B_");
        chain.ready();

        // Our own swing goes on: no guard while winding up or swinging.
        chain.next(true, 0, 1);
        EXPECT_EQ(chain.parry(Q::TopLeft).mSequence, "");
        EXPECT_EQ(chain.getPhase(), Phase::WindingUp);
        chain.next(true, 0, 1);
        EXPECT_EQ(chain.parry(Q::TopLeft).mSequence, "");
        EXPECT_EQ(chain.getPhase(), Phase::Attacking);
        // It can be answered sooner than the guard is put away by itself.
        EXPECT_LT(sRiposteTime, sGuardTime);
    }

    TEST(JediwindSaberChain, afterAKnockAwayTheAnswerGoesWhereItIsAimed)
    {
        SaberChain chain(SaberStyle::Fast, all);
        chain.parry(Q::TopLeft, true);
        EXPECT_EQ(play(chain, 1, 0), (Moves{ "BOTH_T1_TR__L", "BOTH_A1__L__R" }));
    }

    TEST(JediwindSaberChain, aParryIsBlendedInAndOut)
    {
        SaberChain chain(SaberStyle::Medium, exists);
        const ChainStep guard = chain.parry(Q::TopLeft);
        EXPECT_FLOAT_EQ(guard.mBlend, sGuardBlend);
        EXPECT_TRUE(guard.mSettle);
        EXPECT_FLOAT_EQ(chain.ready().mBlend, sGuardReturnBlend);
        EXPECT_FLOAT_EQ(chain.ready().mBlend, 0.f); // only on the way back from a guard
        // It is seen whole before the blade comes down or the next attack starts.
        EXPECT_LT(sGuardBlend, sRiposteTime);
    }

    TEST(JediwindSaberChain, aWindUpGivesWayToTheGuardWhenAsked)
    {
        SaberChain chain(SaberStyle::Medium, exists);
        chain.next(true, 0, 1);
        EXPECT_EQ(chain.parry(Q::TopLeft, false, true).mSequence, "BOTH_P1_S1_TR");
        EXPECT_EQ(chain.getPhase(), Phase::Parrying);
        // A swing gives way only when asked (it is spent).
        chain.next(true, 0, 1);
        EXPECT_EQ(chain.getPhase(), Phase::Attacking);
        EXPECT_EQ(chain.parry(Q::TopLeft).mSequence, "");
        EXPECT_EQ(chain.parry(Q::TopLeft, false, true).mSequence, "BOTH_P1_S1_TR");
        EXPECT_EQ(chain.getChainLength(), 0u);
    }

    TEST(JediwindSaberChain, aKnockAwayReplacesTheGuardPoseWhereItExists)
    {
        const auto all = [](std::string_view) { return true; };
        SaberChain chain(SaberStyle::Fast, all);
        EXPECT_EQ(chain.parry(Q::TopLeft, true).mSequence, "BOTH_K1_S1_TR");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Parrying);
        // A horizontal slash is met high on its side, knocked away or not.
        EXPECT_EQ(chain.parry(Q::Right, true).mSequence, "BOTH_K1_S1_TL");
        SaberChain staff(SaberStyle::Staff, all);
        EXPECT_EQ(staff.parry(Q::Top, true).mSequence, "BOTH_K7_S7_T_");
        // Without the knock-away in the library the guard pose plays.
        SaberChain bare(SaberStyle::Fast, [](std::string_view name) { return name.find("_K1_") == std::string_view::npos; });
        EXPECT_EQ(bare.parry(Q::TopLeft, true).mSequence, "BOTH_P1_S1_TR");
    }

    TEST(JediwindSaberChain, brokenParriesStaggerFromTheSwingsStart)
    {
        EXPECT_EQ(brokenParrySequence(SaberStyle::Medium, Q::TopLeft), "BOTH_H1_S1_TL");
        EXPECT_EQ(brokenParrySequence(SaberStyle::Strong, Q::Top), "BOTH_H1_S1_T_");
        // Jedi Academy has no side staggers: high on that side.
        EXPECT_EQ(brokenParrySequence(SaberStyle::Fast, Q::Left), "BOTH_H1_S1_TL");
        EXPECT_EQ(brokenParrySequence(SaberStyle::Fast, Q::Right), "BOTH_H1_S1_TR");
        EXPECT_EQ(brokenParrySequence(SaberStyle::Staff, Q::BottomRight), "BOTH_H7_S7_BR");
        EXPECT_EQ(brokenParrySequence(SaberStyle::None, Q::Top), "");
        EXPECT_EQ(knockAwaySequence(SaberStyle::None, Q::Top), "");
    }
}
