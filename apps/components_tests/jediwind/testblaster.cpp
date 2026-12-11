#include <components/esm3/loadweap.hpp>
#include <components/jediwind/combat/blaster.hpp>
#include <components/jediwind/combat/saberstyle.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindBlaster, bowsArePistolsAndCrossbowsRifles)
    {
        EXPECT_EQ(blasterGripForWeaponType(ESM::Weapon::MarksmanBow), BlasterGrip::Pistol);
        EXPECT_EQ(blasterGripForWeaponType(ESM::Weapon::MarksmanCrossbow), BlasterGrip::Rifle);
    }

    TEST(JediwindBlaster, nothingElseIsABlaster)
    {
        for (int type = ESM::Weapon::PickProbe; type <= ESM::Weapon::Bolt; ++type)
        {
            if (type == ESM::Weapon::MarksmanBow || type == ESM::Weapon::MarksmanCrossbow)
                continue;
            EXPECT_EQ(blasterGripForWeaponType(type), BlasterGrip::None) << "weapon type " << type;
        }
    }

    TEST(JediwindBlaster, blastersAreNeverSabers)
    {
        // The two paths never compete for the same weapon.
        for (int type = ESM::Weapon::PickProbe; type <= ESM::Weapon::Bolt; ++type)
            if (blasterGripForWeaponType(type) != BlasterGrip::None)
                EXPECT_EQ(styleForWeaponType(type), SaberStyle::None) << "weapon type " << type;
    }

    TEST(JediwindBlaster, posesAndShotsPerGrip)
    {
        EXPECT_EQ(blasterPoseSequence(BlasterGrip::Pistol, false), "TORSO_WEAPONIDLE2");
        EXPECT_EQ(blasterPoseSequence(BlasterGrip::Pistol, true), "TORSO_WEAPONREADY2");
        EXPECT_EQ(blasterPoseSequence(BlasterGrip::Rifle, false), "TORSO_WEAPONIDLE3");
        EXPECT_EQ(blasterPoseSequence(BlasterGrip::Rifle, true), "TORSO_WEAPONREADY3");
        EXPECT_EQ(blasterFireSequence(BlasterGrip::Pistol), "BOTH_ATTACK2");
        EXPECT_EQ(blasterFireSequence(BlasterGrip::Rifle), "BOTH_ATTACK3");
        EXPECT_TRUE(blasterPoseSequence(BlasterGrip::None, true).empty());
        EXPECT_TRUE(blasterFireSequence(BlasterGrip::None).empty());
    }

    TEST(JediwindBlaster, onlyBlasterSequencesTurnTheGrip)
    {
        for (const BlasterGrip grip : { BlasterGrip::Pistol, BlasterGrip::Rifle })
        {
            EXPECT_TRUE(isBlasterSequence(blasterPoseSequence(grip, false)));
            EXPECT_TRUE(isBlasterSequence(blasterPoseSequence(grip, true)));
            EXPECT_TRUE(isBlasterSequence(blasterFireSequence(grip)));
        }
        EXPECT_FALSE(isBlasterSequence("BOTH_STAND2"));
        EXPECT_FALSE(isBlasterSequence("BOTH_A2_T__B_"));
        EXPECT_FALSE(isBlasterSequence(""));
    }
}
