// Turning blaster bolts with a lightsaber: components/jediwind/combat/deflect.hpp,
// and the two-saber style: components/jediwind/combat/saberstyle.hpp.

#include <components/jediwind/combat/deflect.hpp>
#include <components/jediwind/combat/guard.hpp>
#include <components/jediwind/combat/locomotion.hpp>
#include <components/jediwind/combat/saberchain.hpp>
#include <components/jediwind/combat/saberlock.hpp>
#include <components/jediwind/combat/saberstyle.hpp>

#include <gtest/gtest.h>

#include <cmath>

namespace
{
    using namespace Jediwind::Combat;

    DeflectInput ready(int skill = 50, SaberStyle style = SaberStyle::Medium)
    {
        DeflectInput input;
        input.mSaberReady = true;
        input.mSkill = skill;
        input.mStyle = style;
        return input;
    }

    TEST(JediwindDeflect, needsALitSaberAndAFighterOnTheirFeet)
    {
        EXPECT_TRUE(canDeflect(ready()));
        DeflectInput input = ready();
        input.mSaberReady = false;
        EXPECT_FALSE(canDeflect(input));
        EXPECT_EQ(deflectChance(input), 0);
        input = ready();
        input.mHelpless = true;
        EXPECT_FALSE(canDeflect(input));
        EXPECT_EQ(deflectChance(input), 0);
        EXPECT_FALSE(canDeflect(ready(50, SaberStyle::None)));
    }

    TEST(JediwindDeflect, onlyShotsFromTheFrontTwoSabersAndAStaffReachFurtherRound)
    {
        DeflectInput input = ready();
        input.mFacing = 0.05f;
        EXPECT_TRUE(canDeflect(input));
        input.mFacing = -0.05f;
        EXPECT_FALSE(canDeflect(input));
        input.mStyle = SaberStyle::Dual;
        EXPECT_TRUE(canDeflect(input));
        input.mStyle = SaberStyle::Staff;
        EXPECT_TRUE(canDeflect(input));
        input.mFacing = -0.5f;
        EXPECT_FALSE(canDeflect(input));
        input.mFacing = -1.f; // from straight behind: never
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
        {
            input.mStyle = style;
            EXPECT_EQ(deflectChance(input), 0);
        }
    }

    TEST(JediwindDeflect, chanceGrowsWithSkillAndDropsWhileAttackingOrSpent)
    {
        EXPECT_EQ(deflectChance(ready(0)), 40);
        EXPECT_EQ(deflectChance(ready(50)), 70);
        EXPECT_EQ(deflectChance(ready(100)), 100);
        EXPECT_EQ(deflectChance(ready(250)), 100);
        EXPECT_EQ(deflectChance(ready(50, SaberStyle::Dual)), 80);
        EXPECT_EQ(deflectChance(ready(50, SaberStyle::Staff)), 80);
        DeflectInput input = ready(50);
        input.mAttacking = true;
        EXPECT_EQ(deflectChance(input), 35);
        input.mFatigue = 0.1f;
        EXPECT_EQ(deflectChance(input), 21);
        int previous = 0;
        for (int skill = 0; skill <= 100; skill += 5)
        {
            const int chance = deflectChance(ready(skill));
            EXPECT_GE(chance, previous);
            previous = chance;
        }
    }

    TEST(JediwindDeflect, aTurnedBoltFliesBackWithinTheSpreadOfTheSkill)
    {
        EXPECT_GT(deflectSpread(0), deflectSpread(50));
        EXPECT_GT(deflectSpread(50), deflectSpread(100));
        EXPECT_LT(deflectSpread(100), 0.05f);
        const osg::Vec3f toShooter(300.f, -400.f, 50.f);
        osg::Vec3f unit = toShooter;
        unit.normalize();
        for (int skill : { 0, 40, 100 })
            for (float roll1 : { 0.f, 0.3f, 0.99f })
                for (float roll2 : { 0.f, 0.25f, 0.6f, 0.99f })
                {
                    const float spread = deflectSpread(skill);
                    const osg::Vec3f direction = deflectDirection(toShooter, spread, roll1, roll2);
                    EXPECT_NEAR(direction.length(), 1.f, 1e-4f);
                    EXPECT_GE(direction * unit, std::cos(spread) - 1e-4f) << skill << ' ' << roll1 << ' ' << roll2;
                }
        // No spread: straight back.
        const osg::Vec3f straight = deflectDirection(toShooter, 0.f, 0.7f, 0.3f);
        EXPECT_NEAR(straight * unit, 1.f, 1e-5f);
        // Straight up or a zero vector still gives a direction.
        EXPECT_NEAR(deflectDirection(osg::Vec3f(0, 0, 5), 0.2f, 0.5f, 0.5f).length(), 1.f, 1e-4f);
        EXPECT_NEAR(deflectDirection(osg::Vec3f(), 0.2f, 0.5f, 0.5f).length(), 1.f, 1e-4f);
    }

    TEST(JediwindDeflect, theGuardGoesWhereTheBoltArrives)
    {
        // The result is the quadrant a swing would have come from in the attacker's frame:
        // the parry pose is then the mirrored one, on the defender's own side.
        EXPECT_EQ(parryQuadrant(deflectGuardFrom(0.8f, 0.9f)), Quadrant::TopRight);
        EXPECT_EQ(parryQuadrant(deflectGuardFrom(-0.8f, 0.9f)), Quadrant::TopLeft);
        EXPECT_EQ(parryQuadrant(deflectGuardFrom(0.8f, 0.1f)), Quadrant::BottomRight);
        EXPECT_EQ(parryQuadrant(deflectGuardFrom(-0.8f, 0.1f)), Quadrant::BottomLeft);
        EXPECT_EQ(parryQuadrant(deflectGuardFrom(0.f, 0.9f)), Quadrant::Top);
        // Every guard it asks for has a parry sequence in every style.
        for (float side : { -1.f, -0.1f, 0.f, 0.1f, 1.f })
            for (float height : { 0.f, 0.4f, 0.6f, 1.f })
                for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
                    EXPECT_FALSE(parrySequence(style, parryQuadrant(deflectGuardFrom(side, height))).empty());
    }

    TEST(JediwindDualSabers, aSecondSaberMakesASingleBladeStyleDual)
    {
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong })
        {
            EXPECT_TRUE(isSingleBladeStyle(style));
            EXPECT_EQ(withOffhandSaber(style, true), SaberStyle::Dual);
            EXPECT_EQ(withOffhandSaber(style, false), style);
        }
        EXPECT_FALSE(isSingleBladeStyle(SaberStyle::Staff));
        EXPECT_FALSE(isSingleBladeStyle(SaberStyle::None));
        EXPECT_FALSE(isSingleBladeStyle(SaberStyle::Dual));
        EXPECT_EQ(withOffhandSaber(SaberStyle::Staff, true), SaberStyle::Staff);
        EXPECT_EQ(withOffhandSaber(SaberStyle::None, true), SaberStyle::None);
    }

    TEST(JediwindDualSabers, dualHasItsOwnJediAcademySequences)
    {
        EXPECT_EQ(saberStyleName(SaberStyle::Dual), "dual");
        EXPECT_EQ(stanceSequence(SaberStyle::Dual), "BOTH_SABERDUAL_STANCE");
        // Jedi Academy's sixth saber animation set.
        EXPECT_EQ(parrySequence(SaberStyle::Dual, Quadrant::Top).substr(0, 8), "BOTH_P6_");
        // The style key does not choose it: it comes from carrying a second saber.
        EXPECT_NE(nextSaberStyle(SaberStyle::Strong), SaberStyle::Dual);
        EXPECT_EQ(chosenSaberStyle(SaberStyle::Medium, SaberStyle::Dual), SaberStyle::Medium);
    }
}
