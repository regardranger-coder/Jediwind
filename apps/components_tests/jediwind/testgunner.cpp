#include <gtest/gtest.h>

#include <components/jediwind/combat/gunner.hpp>

namespace
{
    using namespace Jediwind::Combat;
    using Jediwind::Weapons::Gun;

    TEST(JediwindGunner, eachGunHasItsPace)
    {
        const GunnerCadence rifle = gunnerCadence(Gun::Blaster);
        EXPECT_NEAR(rifle.mInterval, 0.75f, 1e-5f);
        EXPECT_EQ(gunnerBurst(rifle, 0.9f), 1);
        EXPECT_NEAR(gunnerNextShot(rifle, 0, 0.5f), 0.75f, 1e-5f);
        EXPECT_NEAR(gunnerNextShot(rifle, 0, 0.f), 0.6f, 1e-5f);
        EXPECT_NEAR(gunnerNextShot(rifle, 0, 1.f), 0.9f, 1e-5f);

        const GunnerCadence repeater = gunnerCadence(Gun::Repeater);
        EXPECT_EQ(gunnerBurst(repeater, 0.f), 3);
        EXPECT_EQ(gunnerBurst(repeater, 0.999f), 10);
        EXPECT_NEAR(gunnerNextShot(repeater, 4, 0.9f), 0.1f, 1e-5f); // inside the burst
        EXPECT_NEAR(gunnerNextShot(repeater, 0, 0.5f), 1.f, 1e-5f); // after it

        EXPECT_GT(gunnerCadence(Gun::RocketLauncher).mInterval, gunnerCadence(Gun::Concussion).mInterval);
        EXPECT_NEAR(gunnerFirstShotDelay(0.f), 0.5f, 1e-5f);
        EXPECT_NEAR(gunnerFirstShotDelay(1.f), 2.5f, 1e-5f);
    }

    TEST(JediwindGunner, theFirstShotsGoWideAndGetTruerInSight)
    {
        EXPECT_EQ(gunnerAimStat(0), 1);
        EXPECT_EQ(gunnerAimStat(50), 3);
        EXPECT_EQ(gunnerAimStat(100), 5);
        // Marksman 50: 6 to 24 under its 3.
        EXPECT_EQ(gunnerStartAim(50, 0.f), -21);
        EXPECT_EQ(gunnerStartAim(50, 1.f), -3);
        // The green start worse.
        EXPECT_EQ(gunnerStartAim(10, 0.f), -29);
        EXPECT_EQ(gunnerStartAim(10, 1.f), -9);

        int aim = -21;
        aim = gunnerAimStep(aim, 50, true, true);
        EXPECT_EQ(aim, -19);
        aim = gunnerAimStep(aim, 50, true, false);
        EXPECT_EQ(aim, -18);
        aim = gunnerAimStep(aim, 50, false, false);
        EXPECT_EQ(aim, -19);
        EXPECT_EQ(gunnerAimStep(3, 50, true, true), 3); // never over the stat
        EXPECT_EQ(gunnerAimStep(-30, 50, false, false), -30);

        // A rifle: 1.25 degrees at aim 3, 7.25 at -21, 9.5 at the floor.
        EXPECT_NEAR(gunnerSpread(Gun::Blaster, 3), 1.25f, 1e-5f);
        EXPECT_NEAR(gunnerSpread(Gun::Blaster, -21), 7.25f, 1e-5f);
        EXPECT_NEAR(gunnerSpread(Gun::Blaster, -30), 9.5f, 1e-5f);
        EXPECT_NEAR(gunnerSpread(Gun::BlasterPistol, 5), 0.f, 1e-5f);
        EXPECT_NEAR(gunnerSpread(Gun::BlasterPistol, 3), 0.5f, 1e-5f);
        EXPECT_GT(gunnerSpread(Gun::Repeater, 3), gunnerSpread(Gun::Blaster, 3));
        EXPECT_NEAR(gunnerAimInterval(0.f), 0.7f, 1e-5f);
        EXPECT_NEAR(gunnerAimInterval(1.f), 1.7f, 1e-5f);
    }

    TEST(JediwindGunner, itStandsItsGround)
    {
        GunnerInput in;
        in.mSees = true;
        in.mDistance = 1500;
        in.mRoll = 0.9f;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Stand);
        // One in four kneel where they stop.
        in.mSettled = true;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Stand);
        in.mRoll = 0.1f;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Crouch);
        // Kneeling it stays so, until it is hit.
        in.mSettled = false;
        in.mCrouching = true;
        in.mRoll = 0.9f;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Crouch);
        in.mHurt = true;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Stand);
    }

    TEST(JediwindGunner, itDoesNotShootIntoItsOwnBlast)
    {
        const float reach = gunnerBlastReach(Gun::RocketLauncher);
        EXPECT_GT(reach, sGunnerCrowded);
        EXPECT_TRUE(gunnerHoldsFire(Gun::RocketLauncher, reach - 10.f, 0.f));
        EXPECT_FALSE(gunnerHoldsFire(Gun::RocketLauncher, reach + 10.f, 0.f));
        // Cornered or chased, it shoots all the same after a while.
        EXPECT_FALSE(gunnerHoldsFire(Gun::RocketLauncher, 100.f, sGunnerBlastPatience));
        EXPECT_FALSE(gunnerHoldsFire(Gun::Blaster, 10.f, 0.f)); // bolts burst on nobody else

        GunnerInput in;
        in.mSees = true;
        in.mCrowdedDue = true;
        in.mDistance = reach - 10.f;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Stand);
        in.mBlastReach = reach;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::BackAway);
    }

    TEST(JediwindGunner, itBacksAwayFromAnEnemyOnTopOfItAndSeeksOneItLost)
    {
        GunnerInput in;
        in.mSees = true;
        in.mDistance = 200;
        in.mCrowdedDue = true;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::BackAway);
        in.mCrowdedDue = false;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Stand);
        in.mCrowdedDue = true;
        in.mDistance = 400;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Stand);

        in.mSees = false;
        in.mBlindWait = 5.f;
        in.mUnseen = 3.f;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Stand); // it waits where it is
        in.mUnseen = 5.f;
        EXPECT_EQ(chooseGunnerStep(in), GunnerStep::Seek);
        EXPECT_NEAR(gunnerBlindWait(0.f), 3.f, 1e-5f);
        EXPECT_NEAR(gunnerBlindWait(1.f), 7.f, 1e-5f);
        EXPECT_NEAR(gunnerCrowdedWait(1.f), 6.f, 1e-5f);
        EXPECT_NEAR(gunnerBackAwayTime(0.f), 0.5f, 1e-5f);
        EXPECT_NEAR(gunnerCrouchTime(1.f), 10.f, 1e-5f);
    }
}
