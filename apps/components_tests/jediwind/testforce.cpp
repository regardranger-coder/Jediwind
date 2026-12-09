#include <components/jediwind/combat/force.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindForce, everyPowerHasANameAndADescription)
    {
        // The magic window's Force Powers tab shows these for every power.
        std::ifstream file(std::filesystem::path{ OPENMW_PROJECT_SOURCE_DIR } / "files" / "data" / "l10n" / "Jediwind"
            / "en.yaml");
        ASSERT_TRUE(file);
        std::stringstream text;
        text << file.rdbuf();
        const std::string strings = text.str();
        for (ForcePower power : allForcePowers())
        {
            const std::string name(forcePowerName(power));
            EXPECT_NE(strings.find("\npower_" + name + ": \""), std::string::npos) << name;
            EXPECT_NE(strings.find("\npowerDesc_" + name + ": \""), std::string::npos) << name;
        }
        for (const char* key : { "level_0", "level_1", "level_2", "level_3", "forceCost", "forceCostPerSecond",
                 "forceSelected", "magicTabSpells", "magicTabForce" })
            EXPECT_NE(strings.find(std::string("\n") + key + ": \""), std::string::npos) << key;
    }

    TEST(JediwindForce, alignmentHasItsStrings)
    {
        // The Stats window's Alignment tab and alignment.lua's messages.
        std::ifstream file(std::filesystem::path{ OPENMW_PROJECT_SOURCE_DIR } / "files" / "data" / "l10n" / "Jediwind"
            / "en.yaml");
        ASSERT_TRUE(file);
        std::stringstream text;
        text << file.rdbuf();
        const std::string strings = text.str();
        for (const char* key : { "statsTabCharacter", "statsTabAlignment", "alignmentTitle", "alignmentLightPoints",
                 "alignmentDarkPoints", "alignmentRating", "alignmentName", "alignmentLight", "alignmentDark",
                 "alignmentNeutral", "alignmentAbout", "alignmentDescription", "alignmentGroup", "alignmentMessages",
                 "alignmentMessages_description", "alignmentLightGained", "alignmentDarkGained",
                 "alignmentReasonMurder", "alignmentReasonAssault", "alignmentReasonPickpocket", "alignmentReasonTheft",
                 "alignmentReasonTrespass", "alignmentReasonAtonement", "alignmentReasonQuest" })
            EXPECT_NE(strings.find(std::string("\n") + key + ": \""), std::string::npos) << key;
    }

    TEST(JediwindForce, namesRoundTrip)
    {
        EXPECT_EQ(allForcePowers().size(), 14u);
        std::set<std::string_view> names;
        for (ForcePower power : allForcePowers())
        {
            EXPECT_EQ(forcePowerFromName(forcePowerName(power)), power);
            names.insert(forcePowerName(power));
        }
        EXPECT_EQ(names.size(), 14u);
        EXPECT_EQ(forcePowerFromName("lightning"), ForcePower::Lightning);
        EXPECT_EQ(forcePowerFromName("saberthrow"), ForcePower::SaberThrow);
        EXPECT_EQ(forcePowerFromName("teamheal"), ForcePower::None);
        EXPECT_EQ(forcePowerFromName(""), ForcePower::None);
        EXPECT_TRUE(forcePowerName(ForcePower::None).empty());
    }

    TEST(JediwindForce, kinds)
    {
        for (ForcePower power : { ForcePower::Grip, ForcePower::Lightning, ForcePower::Drain })
        {
            EXPECT_TRUE(isChannelledForcePower(power));
            EXPECT_TRUE(isHostileForcePower(power));
            EXPECT_GT(forceChannelCost(power), 0.f);
        }
        for (ForcePower power :
            { ForcePower::Speed, ForcePower::Sense, ForcePower::Protect, ForcePower::Absorb, ForcePower::Rage })
        {
            EXPECT_TRUE(isForceBuff(power));
            EXPECT_FALSE(isHostileForcePower(power));
        }
        EXPECT_TRUE(isHostileForcePower(ForcePower::Push));
        EXPECT_TRUE(isHostileForcePower(ForcePower::MindTrick));
        EXPECT_FALSE(isHostileForcePower(ForcePower::Heal));
        EXPECT_FALSE(isChannelledForcePower(ForcePower::Push));
        EXPECT_FLOAT_EQ(forceChannelCost(ForcePower::Push), 0.f);
        EXPECT_TRUE(needsSaber(ForcePower::SaberThrow));
        EXPECT_FALSE(needsSaber(ForcePower::Push));
    }

    TEST(JediwindForce, poolGrowsWithWillpowerAndMysticism)
    {
        EXPECT_FLOAT_EQ(maxForce(0.f, 0.f), 50.f);
        EXPECT_FLOAT_EQ(maxForce(50.f, 50.f), 100.f);
        EXPECT_FLOAT_EQ(maxForce(100.f, 100.f), 150.f);
        EXPECT_FLOAT_EQ(maxForce(-20.f, -20.f), 50.f); // drained attributes
    }

    TEST(JediwindForce, regenFillsAnAveragePoolInAboutTenSeconds)
    {
        EXPECT_FLOAT_EQ(forceRegen(50.f), 10.f);
        EXPECT_FLOAT_EQ(forceRegen(0.f), 5.f);
        EXPECT_NEAR(maxForce(50.f, 50.f) / forceRegen(50.f), 10.f, 1e-4f);
    }

    TEST(JediwindForce, restingRefills)
    {
        // An hour at the default time scale (30) is 120 real seconds: always full.
        EXPECT_GE(forceRestoredByRest(0.f, 3600.f / 30.f), maxForce(100.f, 100.f));
        EXPECT_FLOAT_EQ(forceRestoredByRest(50.f, 2.f), 20.f);
        EXPECT_FLOAT_EQ(forceRestoredByRest(50.f, -1.f), 0.f);
    }

    TEST(JediwindForce, levels)
    {
        // Basic powers: known from the start.
        EXPECT_EQ(forcePowerLevel(ForcePower::Push, 0.f), 1);
        EXPECT_EQ(forcePowerLevel(ForcePower::Push, 39.f), 1);
        EXPECT_EQ(forcePowerLevel(ForcePower::Push, 40.f), 2);
        EXPECT_EQ(forcePowerLevel(ForcePower::Push, 75.f), 3);
        EXPECT_EQ(forcePowerLevel(ForcePower::SaberThrow, 5.f), 1);
        // The others: from Mysticism 25.
        EXPECT_EQ(forcePowerLevel(ForcePower::Lightning, 24.f), 0);
        EXPECT_EQ(forcePowerLevel(ForcePower::Lightning, 25.f), 1);
        EXPECT_EQ(forcePowerLevel(ForcePower::Grip, 50.f), 2);
        EXPECT_EQ(forcePowerLevel(ForcePower::Absorb, 100.f), 3);
        EXPECT_EQ(forcePowerLevel(ForcePower::None, 100.f), 0);
    }

    TEST(JediwindForce, taughtPowersAreKnownAndStillGrowWithMysticism)
    {
        EXPECT_EQ(forcePowerLevel(ForcePower::Lightning, 0.f, true), 1);
        EXPECT_EQ(forcePowerLevel(ForcePower::Lightning, 0.f, false), 0);
        EXPECT_EQ(forcePowerLevel(ForcePower::Lightning, 50.f, true), 2);
        EXPECT_EQ(forcePowerLevel(ForcePower::Absorb, 80.f, true), 3);
        EXPECT_EQ(forcePowerLevel(ForcePower::Push, 0.f, true), 1);
        EXPECT_EQ(forcePowerLevel(ForcePower::None, 100.f, true), 0);
        // Each power its own bit; none for None.
        EXPECT_EQ(forcePowerBit(ForcePower::None), 0u);
        EXPECT_NE(forcePowerBit(ForcePower::Grip), forcePowerBit(ForcePower::Drain));
        unsigned all = 0;
        for (ForcePower power : allForcePowers())
        {
            EXPECT_EQ(all & forcePowerBit(power), 0u);
            all |= forcePowerBit(power);
        }
    }

    TEST(JediwindForce, costs)
    {
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Push), 20.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Pull), 20.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Jump), 15.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Heal), 35.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::Rage), 40.f);
        EXPECT_FLOAT_EQ(forcePowerCost(ForcePower::None), 0.f);
        for (ForcePower power : allForcePowers())
            EXPECT_GT(forcePowerCost(power), 0.f) << forcePowerName(power);
    }

    TEST(JediwindForce, channelTimes)
    {
        EXPECT_FLOAT_EQ(forceChannelTime(ForcePower::Grip, 1), 2.f);
        EXPECT_FLOAT_EQ(forceChannelTime(ForcePower::Grip, 3), 4.f);
        EXPECT_FLOAT_EQ(forceChannelTime(ForcePower::Lightning, 2), 2.f);
        EXPECT_FLOAT_EQ(forceChannelTime(ForcePower::Drain, 1), 1.5f);
        EXPECT_FLOAT_EQ(forceChannelTime(ForcePower::Push, 3), 0.f);
    }

    TEST(JediwindForce, sequences)
    {
        EXPECT_EQ(forcePowerSequence(ForcePower::Push), "BOTH_FORCEPUSH");
        EXPECT_EQ(forcePowerSequence(ForcePower::Pull), "BOTH_FORCEPULL");
        EXPECT_EQ(forcePowerSequence(ForcePower::Heal), "BOTH_FORCEHEAL_QUICK");
        EXPECT_EQ(forcePowerSequence(ForcePower::Jump), "BOTH_FORCEJUMP1");
        EXPECT_EQ(forcePowerSequence(ForcePower::Jump, Direction::Forward), "BOTH_FORCEJUMP1");
        EXPECT_EQ(forcePowerSequence(ForcePower::MindTrick), "BOTH_MINDTRICK1");
        EXPECT_EQ(forcePowerSequence(ForcePower::SaberThrow), "BOTH_SABERTHROW1START");
        EXPECT_EQ(forcePowerSequence(ForcePower::Grip), "BOTH_FORCEGRIP1");
        EXPECT_EQ(forcePowerSequence(ForcePower::Lightning, Direction::Up, 3), "BOTH_FORCE_2HANDEDLIGHTNING_START");
        EXPECT_TRUE(forcePowerSequence(ForcePower::Speed).empty());
        EXPECT_TRUE(forcePowerSequence(ForcePower::Sense).empty());
        const JumpSequences back = forceJumpSequences(Direction::Back);
        EXPECT_EQ(back.mStart, "BOTH_FORCEJUMPBACK1");
        EXPECT_EQ(back.mInAir, "BOTH_FORCEINAIRBACK1");
        EXPECT_EQ(back.mLand, "BOTH_FORCELANDBACK1");
        EXPECT_EQ(forceJumpSequences(Direction::Right).mStart, "BOTH_FORCEJUMPRIGHT1");
        EXPECT_EQ(forceJumpSequences(Direction::Left).mLand, "BOTH_FORCELANDLEFT1");
        EXPECT_TRUE(forcePowerSequence(ForcePower::None).empty());
        const ForceChannelSequences lightning = forceChannelSequences(ForcePower::Lightning, 1);
        EXPECT_EQ(lightning.mHold, "BOTH_FORCELIGHTNING_HOLD");
        EXPECT_EQ(lightning.mRelease, "BOTH_FORCELIGHTNING_RELEASE");
        EXPECT_EQ(forceChannelSequences(ForcePower::Drain, 2).mHold, "BOTH_FORCE_DRAIN_HOLD");
        EXPECT_TRUE(forceChannelSequences(ForcePower::Push, 2).mHold.empty());
    }

    TEST(JediwindForce, sounds)
    {
        for (ForcePower power : allForcePowers())
            EXPECT_FALSE(forcePowerSound(power).empty()) << forcePowerName(power);
        EXPECT_EQ(lightningHitSound(0), "sound/weapons/force/lightninghit1.mp3");
        EXPECT_EQ(lightningHitSound(7), "sound/weapons/force/lightninghit3.mp3");
    }

    TEST(JediwindForce, reachAndKnockdown)
    {
        EXPECT_FLOAT_EQ(forceReach(0.f), 300.f);
        EXPECT_FLOAT_EQ(forceReach(100.f), 600.f);
        EXPECT_FLOAT_EQ(forceReach(200.f), 600.f);
        EXPECT_FLOAT_EQ(forcePowerReach(ForcePower::Push, 50.f, 2), 450.f);
        EXPECT_FLOAT_EQ(forcePowerReach(ForcePower::Grip, 50.f, 2), 225.f);
        EXPECT_FLOAT_EQ(forcePowerReach(ForcePower::Lightning, 50.f, 2), 270.f);
        EXPECT_FLOAT_EQ(forcePowerReach(ForcePower::SaberThrow, 50.f, 2), 800.f);
        EXPECT_FLOAT_EQ(forcePowerConeCos(ForcePower::Lightning, 3), 0.5f);
        EXPECT_FLOAT_EQ(forcePowerConeCos(ForcePower::Lightning, 2), sForceConeCos);
        EXPECT_FALSE(forcePowerTakesAll(ForcePower::Push, 1));
        EXPECT_TRUE(forcePowerTakesAll(ForcePower::Push, 2));
        EXPECT_FALSE(forcePowerTakesAll(ForcePower::MindTrick, 2));
        EXPECT_TRUE(forcePowerTakesAll(ForcePower::MindTrick, 3));
        EXPECT_FALSE(forcePowerTakesAll(ForcePower::Grip, 3));
        EXPECT_FLOAT_EQ(forceKnockdownChance(50.f, 50.f), 0.5f);
        EXPECT_FLOAT_EQ(forceKnockdownChance(80.f, 50.f), 0.8f);
        EXPECT_FLOAT_EQ(forceKnockdownChance(100.f, 0.f), 0.9f);
        EXPECT_FLOAT_EQ(forceKnockdownChance(0.f, 100.f), 0.1f);
    }

    TEST(JediwindForce, resistAndAbsorb)
    {
        EXPECT_TRUE(resistsPush(2, 2));
        EXPECT_TRUE(resistsPush(3, 1));
        EXPECT_FALSE(resistsPush(1, 2));
        EXPECT_FALSE(resistsPush(0, 0));
        EXPECT_TRUE(absorbs(2, 2));
        EXPECT_FALSE(absorbs(1, 3));
        EXPECT_FALSE(absorbs(0, 1));
        EXPECT_FLOAT_EQ(absorbedForce(ForcePower::Lightning), 5.f);
        for (int level = 1; level <= 3; ++level)
        {
            const ForceEffect absorb = forceEffect(ForcePower::Absorb, level);
            ASSERT_EQ(absorb.mParts.size(), 1u);
            EXPECT_EQ(absorbLevelFromMagnitude(absorb.mParts[0].mMagnitude), level);
        }
        EXPECT_EQ(absorbLevelFromMagnitude(0.f), 0);
        EXPECT_EQ(absorbLevelFromMagnitude(500.f), 3);
    }

    TEST(JediwindForce, shoves)
    {
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Push, 100.f), sForceShoveTime);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Push, 500.f), sForceShoveTime);
        // A pull stops short of the caster.
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Pull, sForcePullStop), 0.f);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Pull, 50.f), 0.f);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Pull, sForcePullStop + 70.f), 0.2f);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Pull, 1000.f), sForceShoveTime);
        EXPECT_FLOAT_EQ(forceShoveTime(ForcePower::Heal, 100.f), 0.f);
    }

    TEST(JediwindForce, healAndRelease)
    {
        EXPECT_FLOAT_EQ(forceHealAmount(0.f), 10.f);
        EXPECT_FLOAT_EQ(forceHealAmount(100.f), 50.f);
        EXPECT_GT(forcePowerReleaseTime(ForcePower::Push), 0.f);
        EXPECT_GT(forcePowerReleaseTime(ForcePower::Heal), 0.f);
        EXPECT_GT(forcePowerReleaseTime(ForcePower::SaberThrow), 0.f);
        EXPECT_FLOAT_EQ(forcePowerReleaseTime(ForcePower::Jump), 0.f);
        EXPECT_FLOAT_EQ(forcePowerReleaseTime(ForcePower::Speed), 0.f);
    }

    TEST(JediwindForce, heldPowerDamage)
    {
        EXPECT_FLOAT_EQ(forceGripDamage(1), 0.f);
        EXPECT_FLOAT_EQ(forceGripDamage(2), 8.f);
        EXPECT_FLOAT_EQ(forceGripDamage(3), 16.f);
        EXPECT_FLOAT_EQ(forceLightningDamage(1), 12.f);
        EXPECT_FLOAT_EQ(forceLightningDamage(3), 24.f);
        EXPECT_FLOAT_EQ(forceLightningDamage(0), 0.f);
        EXPECT_FLOAT_EQ(afterShockResistance(20.f, 50.f), 10.f);
        EXPECT_FLOAT_EQ(afterShockResistance(20.f, 150.f), 0.f);
        EXPECT_FLOAT_EQ(afterShockResistance(20.f, -50.f), 30.f); // weakness
        EXPECT_FLOAT_EQ(forceDrainAmount(1), 8.f);
        EXPECT_FLOAT_EQ(forceDrainAmount(3), 16.f);
    }

    TEST(JediwindForce, timedEffects)
    {
        const ForceEffect speed = forceEffect(ForcePower::Speed, 2);
        ASSERT_EQ(speed.mParts.size(), 1u);
        EXPECT_EQ(speed.mParts[0].mEffect, ForceMagicEffect::FortifySpeed);
        EXPECT_FLOAT_EQ(speed.mParts[0].mMagnitude, 90.f);
        EXPECT_FLOAT_EQ(speed.mDuration, 10.f);
        const ForceEffect protect = forceEffect(ForcePower::Protect, 1);
        ASSERT_EQ(protect.mParts.size(), 2u);
        EXPECT_EQ(protect.mParts[0].mEffect, ForceMagicEffect::Shield);
        EXPECT_FLOAT_EQ(protect.mParts[0].mMagnitude, 20.f);
        EXPECT_EQ(protect.mParts[1].mEffect, ForceMagicEffect::ResistShock);
        EXPECT_EQ(forceEffect(ForcePower::Rage, 3).mParts.size(), 3u);
        EXPECT_EQ(forceEffect(ForcePower::Sense, 1).mParts.size(), 2u);
        const ForceEffect trick = forceEffect(ForcePower::MindTrick, 3);
        ASSERT_EQ(trick.mParts.size(), 1u);
        EXPECT_EQ(trick.mParts[0].mEffect, ForceMagicEffect::Calm);
        EXPECT_FLOAT_EQ(trick.mParts[0].mMagnitude, 120.f);
        EXPECT_FLOAT_EQ(trick.mDuration, 20.f);
        EXPECT_TRUE(forceEffect(ForcePower::Push, 3).mParts.empty());
        EXPECT_TRUE(forceEffect(ForcePower::Speed, 0).mParts.empty());
        EXPECT_FLOAT_EQ(mindTrickChance(50.f, 50.f), 0.6f);
        EXPECT_FLOAT_EQ(mindTrickChance(0.f, 100.f), 0.2f);
        EXPECT_FLOAT_EQ(mindTrickChance(100.f, 0.f), 0.95f);
    }

    TEST(JediwindForce, saberThrow)
    {
        EXPECT_FLOAT_EQ(saberThrowDamage(40.f, 1), 30.f);
        EXPECT_FLOAT_EQ(saberThrowDamage(40.f, 3), 50.f);
        EXPECT_FLOAT_EQ(saberThrowDamage(-5.f, 2), 0.f);
        // Out and back at full range fits in the time allowed.
        EXPECT_LT(2.f * forcePowerReach(ForcePower::SaberThrow, 100.f, 3) / sSaberThrowSpeed, sSaberThrowMaxTime);
    }

    TEST(JediwindForce, forceJumpVelocity)
    {
        const WallVelocity up = forceJumpVelocity(Direction::Up, 0.f);
        EXPECT_FLOAT_EQ(up.mUp, 450.f);
        EXPECT_FLOAT_EQ(up.mForward, 0.f);
        EXPECT_FLOAT_EQ(up.mRight, 0.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Up, 100.f).mUp, 650.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Forward, 50.f).mForward, 250.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Back, 50.f).mForward, -250.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Left, 50.f).mRight, -250.f);
        EXPECT_FLOAT_EQ(forceJumpVelocity(Direction::Right, 50.f).mRight, 250.f);
    }

    AiForceInput aiInput(float distance, float health, float force, float roll)
    {
        AiForceInput in;
        in.mDistance = distance;
        in.mFacing = true;
        in.mMysticism = 50.f; // push reach 450, grip and drain 225, lightning 270, throw 800
        in.mHealthFraction = health;
        in.mForce = force;
        in.mBuffed = true;
        in.mRoll = roll;
        return in;
    }

    TEST(JediwindForce, aiChoice)
    {
        // Hurt: heal half the time, if affordable; else drain a close enemy.
        EXPECT_EQ(chooseAiForcePower(aiInput(200.f, 0.2f, 100.f, 0.4f)), ForcePower::Heal);
        EXPECT_EQ(chooseAiForcePower(aiInput(200.f, 0.2f, 100.f, 0.6f)), ForcePower::Drain);
        EXPECT_EQ(chooseAiForcePower(aiInput(200.f, 0.2f, 30.f, 0.1f)), ForcePower::Drain);
        // Close: push, else grip or lightning; further: pull; far: a saber throw.
        EXPECT_EQ(chooseAiForcePower(aiInput(200.f, 1.f, 100.f, 0.1f)), ForcePower::Push);
        EXPECT_EQ(chooseAiForcePower(aiInput(200.f, 1.f, 100.f, 0.2f)), ForcePower::Grip);
        EXPECT_EQ(chooseAiForcePower(aiInput(260.f, 1.f, 100.f, 0.25f)), ForcePower::Lightning);
        EXPECT_EQ(chooseAiForcePower(aiInput(400.f, 1.f, 100.f, 0.05f)), ForcePower::Pull);
        AiForceInput far = aiInput(600.f, 1.f, 100.f, 0.05f);
        EXPECT_EQ(chooseAiForcePower(far), ForcePower::None);
        far.mSaberDrawn = true;
        EXPECT_EQ(chooseAiForcePower(far), ForcePower::SaberThrow);
        far.mDistance = 900.f;
        EXPECT_EQ(chooseAiForcePower(far), ForcePower::None);
        // Not facing the enemy: no aimed power.
        AiForceInput away = aiInput(200.f, 1.f, 100.f, 0.1f);
        away.mFacing = false;
        EXPECT_EQ(chooseAiForcePower(away), ForcePower::None);
        // Not yet buffed: protect when hurt, rage now and then.
        AiForceInput fresh = aiInput(200.f, 0.5f, 100.f, 0.03f);
        fresh.mBuffed = false;
        EXPECT_EQ(chooseAiForcePower(fresh), ForcePower::Protect);
        fresh.mHealthFraction = 1.f;
        EXPECT_EQ(chooseAiForcePower(fresh), ForcePower::Rage);
        // Low Mysticism: only the basic powers.
        AiForceInput novice = aiInput(200.f, 1.f, 100.f, 0.2f);
        novice.mMysticism = 10.f;
        EXPECT_EQ(chooseAiForcePower(novice), ForcePower::None); // no grip yet
        // Most of the time, nothing.
        EXPECT_EQ(chooseAiForcePower(aiInput(200.f, 1.f, 100.f, 0.5f)), ForcePower::None);
        // Too little Force.
        EXPECT_EQ(chooseAiForcePower(aiInput(200.f, 1.f, 4.f, 0.0f)), ForcePower::None);
    }
}
