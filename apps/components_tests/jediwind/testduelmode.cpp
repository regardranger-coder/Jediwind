#include <components/jediwind/combat/duelmode.hpp>
#include <components/jediwind/combat/acrobatics.hpp>
#include <components/jediwind/combat/force.hpp>
#include <components/jediwind/combat/saberchain.hpp>
#include <components/jediwind/combat/skills.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    int hitsToKill(DuelLethality lethality, SaberStyle style, bool helpless, float full)
    {
        float health = full;
        int hits = 0;
        while (health > 0.f && hits < 10)
        {
            health -= duelDamage(lethality, style, helpless, health, full);
            ++hits;
        }
        return hits;
    }

    TEST(JediwindDuelMode, aDuellistIsQuickWhateverTheStats)
    {
        EXPECT_FLOAT_EQ(duelAgility(5.f), sDuelAgility);
        EXPECT_FLOAT_EQ(duelAgility(100.f), 100.f); // better stats still count
        EXPECT_TRUE(jumpFlips(Direction::Forward, duelAgility(5.f)));
        EXPECT_GT(sDuelSwingSpeed, swingSpeed(sReferenceWeaponSpeed, 100.f, 1.25f));
        EXPECT_LT(sDuelAttackPause, sPlayerAttackPause);
    }

    TEST(JediwindDuelMode, intelligenceAndWillpowerGiveTenTimesTheForce)
    {
        EXPECT_FLOAT_EQ(duelMaxForce(50.f, 50.f, 50.f), 575.f);
        EXPECT_FLOAT_EQ(duelMaxForce(100.f, 100.f, 100.f), 1100.f);
        EXPECT_FLOAT_EQ(duelMaxForce(100.f, 0.f, 0.f), duelMaxForce(0.f, 100.f, 0.f));
        EXPECT_FLOAT_EQ(duelMaxForce(-20.f, -20.f, -20.f), maxForce(0.f, 0.f)); // drained attributes
        EXPECT_FLOAT_EQ(duelForceRegen(50.f, 50.f), 55.f);
        EXPECT_FLOAT_EQ(duelForceRegen(0.f, 0.f), forceRegen(0.f));
    }

    TEST(JediwindDuelMode, oneOrTwoHitsKillWhateverTheHealth)
    {
        for (float full : { 1.f, 8.f, 35.f, 365.f, 5000.f })
        {
            for (SaberStyle style :
                { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            {
                EXPECT_EQ(hitsToKill(DuelLethality::OneHit, style, false, full), 1);
                const bool strong = style == SaberStyle::Strong;
                // One point of health is gone with the first hit anyway.
                EXPECT_EQ(hitsToKill(DuelLethality::ByStyle, style, false, full), strong || full <= 1.f ? 1 : 2);
                EXPECT_EQ(hitsToKill(DuelLethality::ByStyle, style, true, full), 1);
                EXPECT_EQ(hitsToKill(DuelLethality::TwoHits, style, true, full), full <= 1.f ? 1 : 2);
            }
        }
        // Health raised above its full value does not save anyone from a fatal hit.
        EXPECT_GT(duelDamage(DuelLethality::OneHit, SaberStyle::Fast, false, 200.f, 100.f), 200.f);
    }

    TEST(JediwindDuelMode, namesAndDefaults)
    {
        EXPECT_FALSE(DuelRules().mEnabled); // RPG Mode until the player chooses
        EXPECT_EQ(duelLethalityFromName("one"), DuelLethality::OneHit);
        EXPECT_EQ(duelLethalityFromName("style"), DuelLethality::ByStyle);
        EXPECT_EQ(duelLethalityFromName("two"), DuelLethality::TwoHits);
        EXPECT_EQ(duelLethalityFromName("three"), std::nullopt);
        DuelRules wild;
        wild.mAutoBlock = 900;
        wild.mBlockArc = -5.f;
        wild.mGuardWear = -1;
        wild.mOpponentBlock = -1;
        wild = clampDuelRules(wild);
        EXPECT_EQ(wild.mAutoBlock, 100);
        EXPECT_FLOAT_EQ(wild.mBlockArc, 30.f);
        EXPECT_EQ(wild.mGuardWear, 0);
        EXPECT_EQ(wild.mOpponentBlock, 0);
    }

    TEST(JediwindDuelMode, theGuardIsThePlayersChoice)
    {
        DuelRules rules;
        rules.mAutoBlock = 60;
        // Skill does not count for the player.
        EXPECT_EQ(duelGuard(rules, true, false, false, 5.f), 60);
        EXPECT_EQ(duelGuard(rules, true, false, false, 100.f), 60);
        EXPECT_EQ(duelGuard(rules, true, false, true, 5.f), 60);
        rules.mBlockShots = false;
        EXPECT_EQ(duelGuard(rules, true, false, true, 5.f), 0);
        EXPECT_EQ(duelGuard(rules, true, true, true, 5.f), 100); // the key still does
        rules.mAutoBlock = 0;
        EXPECT_EQ(duelGuard(rules, true, false, false, 100.f), 0);
        EXPECT_EQ(duelGuard(rules, true, true, false, 0.f), 100);

        rules.mOpponentBlock = 55;
        EXPECT_EQ(duelGuard(rules, false, false, false, 50.f), 55); // theirs does
        EXPECT_EQ(duelGuard(rules, false, false, false, 100.f), 65);
        EXPECT_EQ(duelGuard(rules, false, false, false, 5.f), 46);
        rules.mOpponentBlock = 0;
        EXPECT_EQ(duelGuard(rules, false, false, false, 100.f), 0);
        rules.mOpponentBlock = 100;
        EXPECT_EQ(duelGuard(rules, false, false, false, 5.f), 100);
    }

    TEST(JediwindDuelMode, theArcIsTheWholeWidth)
    {
        DuelRules rules;
        rules.mBlockArc = 90.f;
        EXPECT_TRUE(duelArcCovers(rules, true, -44.f));
        EXPECT_TRUE(duelArcCovers(rules, true, 44.f));
        EXPECT_FALSE(duelArcCovers(rules, true, 46.f));
        EXPECT_TRUE(duelArcCovers(rules, false, 69.f)); // others keep their own
        EXPECT_FALSE(duelArcCovers(rules, false, -71.f));
        rules.mBlockArc = 360.f;
        EXPECT_TRUE(duelArcCovers(rules, true, 180.f));
    }

    TEST(JediwindDuelMode, pressureWearsAGuardDown)
    {
        EXPECT_EQ(duelBlockChance(0, 25, 10, 0.f), 0); // off is off
        EXPECT_EQ(duelBlockChance(60, 0, 0, 0.f), 60);
        EXPECT_EQ(duelBlockChance(60, 25, 10, 0.f), 77);
        EXPECT_EQ(duelBlockChance(60, -20, -15, 0.f), 43);
        EXPECT_EQ(duelBlockChance(100, -20, -15, 0.f), 100); // a full guard is not fooled
        EXPECT_EQ(duelBlockChance(100, 0, 0, 30.f), 70); // only worn down
        EXPECT_EQ(duelBlockChance(20, -20, -15, 50.f), 0);

        DuelRules rules;
        float wear = 0.f;
        for (int i = 0; i < 3; ++i)
            wear = duelWearAfterBlock(rules, wear);
        EXPECT_FLOAT_EQ(wear, 30.f);
        EXPECT_FLOAT_EQ(duelWearAfterRest(wear, 2.f), 6.f);
        EXPECT_FLOAT_EQ(duelWearAfterRest(wear, 60.f), 0.f);
        for (int i = 0; i < 20; ++i)
            wear = duelWearAfterBlock(rules, wear);
        EXPECT_FLOAT_EQ(wear, sDuelMaxWear);
        rules.mGuardWear = 0;
        EXPECT_FLOAT_EQ(duelWearAfterBlock(rules, 0.f), 0.f);
    }
}
