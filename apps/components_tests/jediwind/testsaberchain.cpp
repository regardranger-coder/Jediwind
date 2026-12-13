#include <components/jediwind/combat/saberchain.hpp>

#include <gtest/gtest.h>

#include <set>
#include <string>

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

    TEST(JediwindSaberChain, directionPicksSwingTowardMovement)
    {
        EXPECT_EQ(swingForDirection(0, 1, SwingKind::Slash, 0), (Swing{ Q::Top, Q::Bottom }));
        EXPECT_EQ(swingForDirection(1, 0, SwingKind::Chop, 0), (Swing{ Q::Left, Q::Right }));
        EXPECT_EQ(swingForDirection(-1, 0, SwingKind::Chop, 0), (Swing{ Q::Right, Q::Left }));
        EXPECT_EQ(swingForDirection(0.7f, 0.7f, SwingKind::Chop, 0), (Swing{ Q::TopLeft, Q::BottomRight }));
        EXPECT_EQ(swingForDirection(-0.7f, 0.7f, SwingKind::Chop, 0), (Swing{ Q::TopRight, Q::BottomLeft }));
        EXPECT_EQ(swingForDirection(0.7f, -0.7f, SwingKind::Chop, 0), (Swing{ Q::BottomLeft, Q::TopRight }));
        EXPECT_EQ(swingForDirection(-0.7f, -0.7f, SwingKind::Chop, 0), (Swing{ Q::BottomRight, Q::TopLeft }));
        EXPECT_NE(swingForDirection(0, -1, SwingKind::Chop, 0), swingForDirection(0, -1, SwingKind::Chop, 1));
        // Small input is ignored: the Morrowind attack type decides.
        EXPECT_EQ(swingForDirection(0.1f, 0.2f, SwingKind::Chop, 0), (Swing{ Q::Top, Q::Bottom }));
        EXPECT_EQ(swingForDirection(0, 0, SwingKind::Thrust, 0), (Swing{ Q::BottomRight, Q::TopLeft }));
        EXPECT_EQ(swingForDirection(0, 0, SwingKind::Slash, 0), (Swing{ Q::Left, Q::Right }));
        EXPECT_EQ(swingForDirection(0, 0, SwingKind::Slash, 1), (Swing{ Q::Right, Q::Left }));
    }

    TEST(JediwindSaberChain, leftRightLeftEndsInACutFromOverhead)
    {
        const Swing left{ Q::Right, Q::Left };
        const Swing right{ Q::Left, Q::Right };
        const Swing overLeft{ Q::TopRight, Q::BottomLeft };
        EXPECT_EQ(comboSwing(left, right, left), overLeft);
        EXPECT_EQ(comboSwing(right, left, right), (Swing{ Q::TopLeft, Q::BottomRight }));
        // Not before the third, nor for anything but three alternating slashes.
        EXPECT_EQ(comboSwing(std::nullopt, right, left), left);
        EXPECT_EQ(comboSwing(std::nullopt, std::nullopt, left), left);
        EXPECT_EQ(comboSwing(Swing{ Q::Top, Q::Bottom }, right, left), left);
        EXPECT_EQ(comboSwing(left, right, { Q::Top, Q::Bottom }), (Swing{ Q::Top, Q::Bottom }));
        // The finisher opens a new combo: two plain slashes come before the next one.
        EXPECT_EQ(comboSwing(right, overLeft, right), right);
        EXPECT_EQ(comboSwing(overLeft, right, left), left);
        EXPECT_EQ(comboSwing(right, left, right), (Swing{ Q::TopLeft, Q::BottomRight }));
    }

    TEST(JediwindSaberChain, aFinisherStartsTheChainAnew)
    {
        SaberChain chain(SaberStyle::Fast, exists);
        chain.windUp({ Q::Right, Q::Left });
        chain.release();
        chain.windUp({ Q::Left, Q::Right });
        chain.release();
        EXPECT_EQ(chain.getChainLength(), 2u);
        EXPECT_EQ(chain.windUp({ Q::TopRight, Q::BottomLeft }, true).mSequence, "BOTH_T1__R_TR");
        EXPECT_EQ(chain.getChainLength(), 1u);
        // The strong style's three swings would end with it; now the next combo flows on.
        SaberChain strong(SaberStyle::Strong, exists);
        strong.windUp({ Q::Right, Q::Left });
        strong.release();
        strong.windUp({ Q::Left, Q::Right });
        strong.release();
        strong.windUp({ Q::TopRight, Q::BottomLeft }, true);
        strong.release();
        EXPECT_TRUE(strong.canChain());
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
        EXPECT_EQ(chain.windUp({ Q::Top, Q::Bottom }).mSequence, "BOTH_S1_S1_T_");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::WindingUp);
        EXPECT_EQ(chain.release().mSequence, "BOTH_A1_T__B_");
        EXPECT_EQ(chain.getChainLength(), 1u);
        EXPECT_EQ(chain.finishSwing().mSequence, "BOTH_R1_B__S1");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Returning);
        const ChainStep stance = chain.ready();
        EXPECT_EQ(stance.mSequence, "BOTH_SABERFAST_STANCE");
        EXPECT_TRUE(stance.mLoop);
        EXPECT_EQ(chain.getChainLength(), 0u);
    }

    TEST(JediwindSaberChain, windUpDuringSwingChainsThroughTransition)
    {
        SaberChain chain(SaberStyle::Fast, exists);
        chain.windUp({ Q::Left, Q::Right });
        chain.release();
        // Ends on the right; the next overhead chop starts at the top.
        EXPECT_EQ(chain.windUp({ Q::Top, Q::Bottom }).mSequence, "BOTH_T1__R_T_");
        EXPECT_EQ(chain.getChainLength(), 2u);
        chain.release();
        // Nothing leaves the bottom: the neighbouring bottom-left corner is used.
        EXPECT_EQ(chain.windUp({ Q::Left, Q::Right }).mSequence, "BOTH_T1_BL__L");
        chain.release();
        // Ends on the right where the next right-to-left slash starts: no motion needed.
        const ChainStep hold = chain.windUp({ Q::Right, Q::Left });
        EXPECT_TRUE(hold.mSequence.empty());
        EXPECT_EQ(chain.getChainLength(), 4u);
    }

    TEST(JediwindSaberChain, canChainUntilTheStyleLimit)
    {
        SaberChain medium(SaberStyle::Medium, [](std::string_view) { return true; });
        EXPECT_FALSE(medium.canChain()); // at the ready pose nothing has been swung
        medium.windUp({ Q::Left, Q::Right });
        medium.release();
        EXPECT_TRUE(medium.canChain());
        medium.windUp({ Q::Right, Q::Left });
        medium.release();
        EXPECT_TRUE(medium.canChain());
        medium.windUp({ Q::Top, Q::Bottom });
        medium.release();
        EXPECT_EQ(medium.getChainLength(), 3u);
        EXPECT_TRUE(medium.canChain());
        medium.windUp({ Q::Left, Q::Right });
        medium.release();
        medium.windUp({ Q::Right, Q::Left });
        medium.release();
        EXPECT_EQ(medium.getChainLength(), chainLimit(SaberStyle::Medium));
        EXPECT_FALSE(medium.canChain()); // five swings: medium must return to the ready pose

        SaberChain strong(SaberStyle::Strong, [](std::string_view) { return true; });
        strong.windUp({ Q::Top, Q::Bottom });
        strong.release();
        EXPECT_TRUE(strong.canChain());
        strong.windUp({ Q::Left, Q::Right });
        strong.release();
        strong.windUp({ Q::Right, Q::Left });
        strong.release();
        EXPECT_FALSE(strong.canChain()); // heavy swings: three and back
        EXPECT_LT(chainLimit(SaberStyle::Strong), chainLimit(SaberStyle::Medium));
        EXPECT_LT(chainLimit(SaberStyle::Medium), chainLimit(SaberStyle::Fast));
    }

    TEST(JediwindSaberChain, aHeldDirectionFlowsWithoutRepeating)
    {
        // Held to the right: across and back.
        const Swing right = swingForDirection(1, 0, SwingKind::Slash, 0);
        const Swing back = flowSwing(right, 1, 0, SwingKind::Slash, 1);
        EXPECT_EQ(back, (Swing{ Q::Right, Q::Left }));
        EXPECT_EQ(flowSwing(back, 1, 0, SwingKind::Slash, 2), right);
        // Held forward: the chop and the two forward diagonals in turn.
        const Swing chop{ Q::Top, Q::Bottom };
        EXPECT_EQ(flowSwing(chop, 0, 1, SwingKind::Slash, 0), (Swing{ Q::TopLeft, Q::BottomRight }));
        EXPECT_EQ(flowSwing(chop, 0, 1, SwingKind::Slash, 1), (Swing{ Q::TopRight, Q::BottomLeft }));
        EXPECT_EQ(flowSwing({ Q::TopLeft, Q::BottomRight }, 0, 1, SwingKind::Slash, 0), chop);
        // A new direction is taken as it is.
        EXPECT_EQ(flowSwing(right, -1, 1, SwingKind::Slash, 0), (Swing{ Q::TopRight, Q::BottomLeft }));
        // Whatever is held, the same swing never comes twice, and every one exists.
        for (int x = -1; x <= 1; ++x)
            for (int y = -1; y <= 1; ++y)
            {
                Swing last = swingForDirection(x, y, SwingKind::Chop, 0);
                for (unsigned i = 1; i < 12; ++i)
                {
                    const Swing next = flowSwing(last, x, y, SwingKind::Chop, i);
                    EXPECT_NE(next, last) << x << ' ' << y;
                    EXPECT_NE(next.mFrom, Q::Bottom);
                    last = next;
                }
            }
    }

    TEST(JediwindSaberChain, movesBetweenSwingsAreCapped)
    {
        SaberChain chain(SaberStyle::Fast, exists);
        EXPECT_FLOAT_EQ(chain.windUp({ Q::Left, Q::Right }).mMaxTime, startTimeLimit(SaberStyle::Fast));
        EXPECT_FLOAT_EQ(chain.release().mMaxTime, 0.f); // the swing itself plays as it is
        EXPECT_FLOAT_EQ(chain.windUp({ Q::Top, Q::Bottom }).mMaxTime, transitionTimeLimit(SaberStyle::Fast));
        chain.release();
        EXPECT_FLOAT_EQ(chain.finishSwing().mMaxTime, returnTimeLimit(SaberStyle::Fast));
        EXPECT_FLOAT_EQ(chain.ready().mMaxTime, 0.f);
        EXPECT_LT(transitionTimeLimit(SaberStyle::Medium), transitionTimeLimit(SaberStyle::Strong));
    }

    TEST(JediwindSaberChain, chainLimitForcesStartFromReadyPose)
    {
        SaberChain chain(SaberStyle::Strong, [](std::string_view) { return true; });
        for (unsigned i = 0; i < chainLimit(SaberStyle::Strong); ++i)
        {
            chain.windUp({ Q::Left, Q::Right });
            chain.release();
        }
        EXPECT_EQ(chain.windUp({ Q::Top, Q::Bottom }).mSequence, "BOTH_S1_S1_T_");
        EXPECT_EQ(chain.getChainLength(), 1u);

        SaberChain fast(SaberStyle::Fast, [](std::string_view) { return true; });
        for (unsigned i = 0; i < chainLimit(SaberStyle::Fast); ++i)
        {
            fast.windUp({ Q::Top, Q::Bottom });
            fast.release();
        }
        EXPECT_EQ(fast.getChainLength(), chainLimit(SaberStyle::Fast));
        EXPECT_EQ(fast.windUp({ Q::Left, Q::Right }).mSequence, "BOTH_S1_S1__L");
        EXPECT_EQ(fast.getChainLength(), 1u);
    }

    TEST(JediwindSaberChain, missingSequencesFallBack)
    {
        SaberChain chain(SaberStyle::Fast, exists);
        // No start for the top-left and no return from the bottom-right.
        EXPECT_TRUE(chain.windUp({ Q::TopLeft, Q::BottomRight }).mSequence.empty());
        EXPECT_EQ(chain.release().mSequence, "BOTH_A1_TL_BR");
        const ChainStep back = chain.finishSwing();
        EXPECT_EQ(back.mSequence, "BOTH_SABERFAST_STANCE");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Ready);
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
        chain.windUp({ Q::Left, Q::Right });
        chain.release();
        EXPECT_EQ(chain.bounce().mSequence, "BOTH_B1__L___");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Attacking);
        EXPECT_EQ(chain.getSwing().mTo, Q::Left);
        // Returns from where the blade bounced to.
        EXPECT_EQ(chain.finishSwing().mSequence, "BOTH_R1__L_S1");
    }

    TEST(JediwindSaberChain, parryDuringReturnStillBounces)
    {
        // Morrowind's hit can come after the short swing has turned into its return.
        SaberChain chain(SaberStyle::Fast, exists);
        chain.windUp({ Q::Left, Q::Right });
        chain.release();
        EXPECT_EQ(chain.finishSwing().mSequence, "BOTH_R1__R_S1");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Returning);
        EXPECT_EQ(chain.bounce().mSequence, "BOTH_B1__L___");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Attacking);
        EXPECT_EQ(chain.finishSwing().mSequence, "BOTH_R1__L_S1");
    }

    TEST(JediwindSaberChain, chainContinuesFromBouncedBlade)
    {
        SaberChain chain(SaberStyle::Fast, exists);
        chain.windUp({ Q::Left, Q::Right });
        chain.release();
        chain.bounce();
        // The blade already rests at the next swing's start: no transition.
        EXPECT_EQ(chain.windUp({ Q::Left, Q::Right }).mSequence, "");
        EXPECT_EQ(chain.getChainLength(), 2u);
    }

    TEST(JediwindSaberChain, parryHoldsGuardUntilReady)
    {
        SaberChain chain(SaberStyle::Medium, exists);
        // An attack from the attacker's top left is met at our top right.
        EXPECT_EQ(chain.parry(Q::TopLeft).mSequence, "BOTH_P1_S1_TR");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Parrying);
        EXPECT_EQ(chain.finishSwing().mSequence, "BOTH_STAND2");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Ready);

        // Our own swing goes on: no guard while winding up or swinging.
        chain.windUp({ Q::Top, Q::Bottom });
        EXPECT_EQ(chain.parry(Q::TopLeft).mSequence, "");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::WindingUp);
        chain.release();
        EXPECT_EQ(chain.parry(Q::TopLeft).mSequence, "");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Attacking);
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
        EXPECT_LT(sGuardBlend, sPlayerGuardPause);
        EXPECT_LT(sPlayerGuardPause, sGuardTime);
        // Between plain attacks the pause is shorter.
        EXPECT_LT(sPlayerAttackPause, sPlayerGuardPause);
    }

    TEST(JediwindSaberChain, aWindUpGivesWayToTheGuardWhenAsked)
    {
        SaberChain chain(SaberStyle::Medium, exists);
        chain.windUp({ Q::Top, Q::Bottom });
        EXPECT_EQ(chain.parry(Q::TopLeft, false, true).mSequence, "BOTH_P1_S1_TR");
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::Parrying);
        // The attack then goes on from the guard; a swing gives way only when asked (it is spent).
        chain.windUp({ Q::Top, Q::Bottom });
        EXPECT_EQ(chain.getPhase(), SaberChain::Phase::WindingUp);
        chain.release();
        EXPECT_EQ(chain.parry(Q::TopLeft).mSequence, "");
        EXPECT_EQ(chain.parry(Q::TopLeft, false, true).mSequence, "BOTH_P1_S1_TR");
        EXPECT_EQ(chain.getChainLength(), 0u);
    }

    TEST(JediwindAttackPause, holdsTheNextAttackBackAndKeepsThePress)
    {
        constexpr float frame = 0.02f;
        AttackPause pause;
        EXPECT_FALSE(pause.update(frame, false));
        EXPECT_TRUE(pause.update(frame, true)); // no pause: at once
        pause.attackStarted();
        EXPECT_FALSE(pause.update(frame, false));

        // Held through the pause: it comes when the pause is over, not before.
        pause.start();
        float waited = 0.f;
        while (!pause.update(frame, true))
            waited += frame;
        EXPECT_NEAR(waited + frame, sPlayerAttackPause, frame + 1e-4f);
        pause.attackStarted();

        // A quick press during the pause is remembered.
        pause.update(frame, false);
        pause.start();
        pause.update(frame, true);
        bool wanted = false;
        for (float t = 0.f; t < sPlayerAttackPause + 2 * frame; t += frame)
            wanted = pause.update(frame, false);
        EXPECT_TRUE(wanted);
        pause.attackStarted();
        EXPECT_FALSE(pause.update(frame, false)); // once

        // No press, no attack; and one that cannot be used lapses.
        pause.start();
        for (int i = 0; i < 30; ++i)
            EXPECT_FALSE(pause.update(frame, false));
        pause.start(true);
        for (int i = 0; i < 40; ++i)
            wanted = pause.update(frame, false);
        EXPECT_FALSE(wanted);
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
