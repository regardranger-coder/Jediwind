#include <components/jediwind/combat/guard.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindGuardTest, swingsHaveAFixedStrengthPerStyle)
    {
        EXPECT_LT(styleAttackStrength(SaberStyle::Fast), styleAttackStrength(SaberStyle::Staff));
        EXPECT_LT(styleAttackStrength(SaberStyle::Staff), styleAttackStrength(SaberStyle::Medium));
        EXPECT_LT(styleAttackStrength(SaberStyle::Medium), styleAttackStrength(SaberStyle::Strong));
        EXPECT_FLOAT_EQ(styleAttackStrength(SaberStyle::Strong), 1.f);
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff })
        {
            EXPECT_GT(styleAttackStrength(style), 0.f);
            EXPECT_LE(styleAttackStrength(style), 1.f);
        }
    }

    TEST(JediwindGuardTest, quadrantsHaveSides)
    {
        EXPECT_EQ(quadrantSide(Quadrant::TopLeft), -1);
        EXPECT_EQ(quadrantSide(Quadrant::Left), -1);
        EXPECT_EQ(quadrantSide(Quadrant::BottomLeft), -1);
        EXPECT_EQ(quadrantSide(Quadrant::TopRight), 1);
        EXPECT_EQ(quadrantSide(Quadrant::Right), 1);
        EXPECT_EQ(quadrantSide(Quadrant::BottomRight), 1);
        EXPECT_EQ(quadrantSide(Quadrant::Top), 0);
        EXPECT_EQ(quadrantSide(Quadrant::Bottom), 0);
    }

    TEST(JediwindGuardTest, repeatsAreReadAndSideSwitchesSlipPast)
    {
        EXPECT_EQ(guardRead(std::nullopt, Quadrant::Left), 0);
        EXPECT_EQ(guardRead(Quadrant::Left, Quadrant::Left), 25);
        EXPECT_EQ(guardRead(Quadrant::Left, Quadrant::Right), -20);
        EXPECT_EQ(guardRead(Quadrant::TopRight, Quadrant::BottomLeft), -20);
        EXPECT_EQ(guardRead(Quadrant::Top, Quadrant::Left), -10);
        EXPECT_EQ(guardRead(Quadrant::TopLeft, Quadrant::Left), -10);
        EXPECT_GT(guardRead(Quadrant::Top, Quadrant::Top), guardRead(Quadrant::Top, Quadrant::TopLeft));
    }

    TEST(JediwindGuardTest, backAndForthIsAPattern)
    {
        // Left, right, left: no longer a mix-up, though not as plain as a repeat.
        EXPECT_EQ(guardRead(Quadrant::Right, Quadrant::Left, Quadrant::Left), 10);
        EXPECT_EQ(guardRead(Quadrant::TopLeft, Quadrant::Top, Quadrant::Top), 10);
        // A third opening breaks it, and a repeat stays a repeat.
        EXPECT_EQ(guardRead(Quadrant::Right, Quadrant::TopLeft, Quadrant::Left), -20);
        EXPECT_EQ(guardRead(Quadrant::Left, Quadrant::Left, Quadrant::Left), 25);
    }

    TEST(JediwindGuardTest, heavyStylesAreHarderToParry)
    {
        EXPECT_GT(styleParryModifier(SaberStyle::Fast), styleParryModifier(SaberStyle::Medium));
        EXPECT_GT(styleParryModifier(SaberStyle::Medium), styleParryModifier(SaberStyle::Strong));
        EXPECT_GT(styleParryModifier(SaberStyle::Staff), styleParryModifier(SaberStyle::Medium));
    }

    TEST(JediwindGuardTest, parryChanceWeighsTheReadOverSkill)
    {
        // Equal fighters: 50% before reads.
        EXPECT_EQ(saberParryChance(50.f, 50.f, 0, 0), 50);
        // A repeated opening against a fast fighter is parried far more often than a mix-up.
        const int repeat = saberParryChance(50.f, 50.f, guardRead(Quadrant::Left, Quadrant::Left),
            styleParryModifier(SaberStyle::Fast));
        const int mixUp = saberParryChance(50.f, 50.f, guardRead(Quadrant::Left, Quadrant::Right),
            styleParryModifier(SaberStyle::Fast));
        EXPECT_EQ(repeat, 85);
        EXPECT_EQ(mixUp, 40);
        // Twenty points of skill are worth ten of chance, less than one good read.
        EXPECT_EQ(saberParryChance(70.f, 50.f, 0, 0), 60);
        // Skill counts for at most 20 points: against a far better fighter a
        // mix-up still lands half the time, and a repeat is still read.
        EXPECT_EQ(saberParryChance(100.f, 5.f, 0, 0), 70);
        EXPECT_EQ(saberParryChance(100.f, 5.f, guardRead(Quadrant::Left, Quadrant::Right), 0), 50);
        EXPECT_EQ(saberParryChance(5.f, 100.f, guardRead(Quadrant::Left, Quadrant::Left), 0), 55);
        // Limits.
        EXPECT_EQ(saberParryChance(300.f, 0.f, 25, 10), sParryMaxChance);
        EXPECT_EQ(saberParryChance(0.f, 300.f, -35, -15), sParryMinChance);
        EXPECT_LT(sParryMaxChance, 100);
    }
}
