// Jedi Academy's guns (components/jediwind/weapons): the rules of the trigger and
// the shot, weapons.dat, and MD3 models. Nothing here needs the game installed
// (apps/components_tests/jediwind/testretail.cpp checks the install).

#include <components/jediwind/binaryview.hpp>
#include <components/jediwind/saber/blastermodel.hpp>
#include <components/jediwind/weapons/gun.hpp>
#include <components/jediwind/weapons/md3file.hpp>
#include <components/jediwind/weapons/weapondata.hpp>

#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Weapons;

    TEST(JediwindGuns, everyGunHasANameAndTwoWaysOfFiring)
    {
        ASSERT_EQ(gunSpecs().size(), sGunCount);
        std::set<std::string_view> names;
        for (const GunSpec& spec : gunSpecs())
        {
            EXPECT_TRUE(names.insert(spec.mName).second) << spec.mName;
            EXPECT_EQ(gunFromName(spec.mName), spec.mGun) << spec.mName;
            EXPECT_EQ(&gunSpec(spec.mGun), &spec) << spec.mName;
            EXPECT_EQ(spec.mWeaponType.substr(0, 3), "WP_") << spec.mName;
            EXPECT_FALSE(spec.mWorldModel.empty()) << spec.mName;
            EXPECT_FALSE(spec.mViewModel.empty()) << spec.mName;
            for (const FireMode* mode : { &spec.mPrimary, &spec.mAlt })
            {
                EXPECT_GT(mode->mFireTime, 0.f) << spec.mName;
                EXPECT_GE(mode->mCells, 1) << spec.mName;
                EXPECT_GE(mode->mShots, 1) << spec.mName;
                EXPECT_GT(mode->mSpeed, 0.f) << spec.mName;
                EXPECT_GT(mode->mDamage, 0.f) << spec.mName;
                EXPECT_FALSE(mode->mFireSound.empty()) << spec.mName;
                EXPECT_FALSE(mode->mWallEffect.empty()) << spec.mName;
                EXPECT_EQ(boltColourName(*mode).size(), 6u) << spec.mName;
            }
        }
        EXPECT_FALSE(gunFromName("crossbow").has_value());
        EXPECT_EQ(gunFromName("rifle"), Gun::Blaster);
        EXPECT_EQ(gunFromName("pistol"), Gun::BryarPistol);
    }

    TEST(JediwindGuns, everyGunHasItsOwnPlaceInTheHand)
    {
        for (const GunSpec& spec : gunSpecs())
        {
            const GunHold hold = gunHold(spec.mGun);
            // The palm closes on the grip, below the model's origin: never above it, never far off.
            EXPECT_LE(hold.mOffset.z(), 0.f) << spec.mName;
            EXPECT_LT(hold.mOffset.length(), 10.f) << spec.mName;
            // The hand already points the barrel: a hold turns it little.
            EXPECT_LT(std::abs(hold.mYaw) + std::abs(hold.mPitch) + std::abs(hold.mRoll), 30.f) << spec.mName;
        }
        EXPECT_LT(gunHold(Gun::BryarPistol).mOffset.z(), gunHold(Gun::BlasterPistol).mOffset.z());
    }

    TEST(JediwindGuns, modelPathsNameEveryGun)
    {
        using namespace Jediwind::Saber;
        for (const GunSpec& spec : gunSpecs())
        {
            const std::string world = "meshes/jediwind/blasters/" + std::string(spec.mName) + ".jwblaster";
            EXPECT_EQ(blasterGun(world), spec.mGun) << world;
            EXPECT_TRUE(isBlasterGunModel(world));
            const auto worldName = parseBlasterModelPath(world);
            ASSERT_TRUE(worldName.has_value());
            EXPECT_FALSE(worldName->mView);

            const std::string view = blasterViewModelPath(spec.mGun);
            const auto viewName = parseBlasterModelPath(view);
            ASSERT_TRUE(viewName.has_value()) << view;
            EXPECT_TRUE(viewName->mView);
            EXPECT_EQ(viewName->mGun, spec.mGun);

            const auto bolt = parseBlasterModelPath(blasterBoltModelPath(spec.mAlt));
            ASSERT_TRUE(bolt.has_value()) << blasterBoltModelPath(spec.mAlt);
            EXPECT_FALSE(bolt->mGun.has_value());
            EXPECT_NEAR(bolt->mLength, spec.mAlt.mBoltLength, 0.011f);
            EXPECT_NEAR(bolt->mWidth, spec.mAlt.mBoltWidth, 0.011f);
            EXPECT_FALSE(isBlasterGunModel(blasterBoltModelPath(spec.mAlt)));
        }
        EXPECT_FALSE(blasterGun("meshes/jediwind/blasters/bolt.jwblaster").has_value());
        EXPECT_FALSE(blasterGun("meshes/w/w_crossbow.nif").has_value());
    }

    TriggerInput pull(float duration, bool primary, bool alt, int cells = 100)
    {
        TriggerInput input;
        input.mDuration = duration;
        input.mPrimary = primary;
        input.mAlt = alt;
        input.mCells = cells;
        return input;
    }

    /// Shots over `seconds` of the triggers held, in steps of a sixtieth.
    int shotsHeld(const GunSpec& spec, float seconds, bool primary, bool alt)
    {
        Trigger trigger;
        int shots = 0;
        for (float t = 0.f; t < seconds; t += 1.f / 60.f)
            if (trigger.update(spec, pull(1.f / 60.f, primary, alt)).mShot)
                ++shots;
        return shots;
    }

    TEST(JediwindGunTrigger, firesAtOnceAndAgainWhileHeld)
    {
        const GunSpec& rifle = gunSpec(Gun::Blaster);
        Trigger trigger;
        const TriggerResult first = trigger.update(rifle, pull(1.f / 60.f, true, false));
        ASSERT_TRUE(first.mShot.has_value());
        EXPECT_FALSE(first.mShot->mAlt);
        EXPECT_FLOAT_EQ(first.mShot->mCharge, 0.f);
        EXPECT_GT(trigger.wait(), 0.f);
        EXPECT_FALSE(trigger.update(rifle, pull(1.f / 60.f, true, false)).mShot.has_value());

        // Two seconds held: one shot every fire time.
        const int expected = static_cast<int>(2.f / rifle.mPrimary.mFireTime);
        EXPECT_NEAR(shotsHeld(rifle, 2.f, true, false), expected, 1);
        // The second trigger is the faster, wilder one.
        EXPECT_GT(shotsHeld(rifle, 2.f, false, true), shotsHeld(rifle, 2.f, true, false));
        // Nothing held, nothing fired.
        EXPECT_EQ(shotsHeld(rifle, 2.f, false, false), 0);
    }

    TEST(JediwindGunTrigger, theSecondTriggerWinsAndIsReported)
    {
        const GunSpec& rifle = gunSpec(Gun::Blaster);
        Trigger trigger;
        const TriggerResult both = trigger.update(rifle, pull(1.f / 60.f, true, true));
        ASSERT_TRUE(both.mShot.has_value());
        EXPECT_TRUE(both.mShot->mAlt);
    }

    TEST(JediwindGunTrigger, notReadyDoesNotFire)
    {
        const GunSpec& rifle = gunSpec(Gun::Blaster);
        Trigger trigger;
        TriggerInput input = pull(1.f / 60.f, true, false);
        input.mReady = false;
        for (int i = 0; i < 30; ++i)
            EXPECT_FALSE(trigger.update(rifle, input).mShot.has_value());
    }

    TEST(JediwindGunTrigger, anEmptyGunClicksOnceAPull)
    {
        const GunSpec& rifle = gunSpec(Gun::Blaster);
        Trigger trigger;
        int clicks = 0;
        for (int i = 0; i < 120; ++i)
        {
            const TriggerResult result = trigger.update(rifle, pull(1.f / 60.f, true, false, 0));
            EXPECT_FALSE(result.mShot.has_value());
            clicks += result.mEmpty ? 1 : 0;
        }
        EXPECT_EQ(clicks, 1);
        // Let go, wait, pull again: another click.
        for (int i = 0; i < 60; ++i)
            trigger.update(rifle, pull(1.f / 60.f, false, false, 0));
        EXPECT_TRUE(trigger.update(rifle, pull(1.f / 60.f, true, false, 0)).mEmpty);
    }

    TEST(JediwindGunTrigger, aChargedShotFiresWhenLetGo)
    {
        const GunSpec& pistol = gunSpec(Gun::BryarPistol);
        ASSERT_GT(pistol.mAlt.mChargeTime, 0.f);
        Trigger trigger;
        const TriggerResult start = trigger.update(pistol, pull(1.f / 60.f, false, true));
        EXPECT_FALSE(start.mShot.has_value());
        EXPECT_TRUE(start.mChargeStarted);
        EXPECT_TRUE(trigger.charging());
        const int half = static_cast<int>(pistol.mAlt.mChargeTime * 0.5f * 60.f);
        for (int i = 0; i < half; ++i)
            EXPECT_FALSE(trigger.update(pistol, pull(1.f / 60.f, false, true)).mShot.has_value());
        EXPECT_NEAR(trigger.charge(pistol), 0.5f, 0.06f);
        const TriggerResult release = trigger.update(pistol, pull(1.f / 60.f, false, false));
        ASSERT_TRUE(release.mShot.has_value());
        EXPECT_TRUE(release.mShot->mAlt);
        EXPECT_NEAR(release.mShot->mCharge, 0.5f, 0.06f);
        EXPECT_FALSE(trigger.charging());
        EXPECT_FLOAT_EQ(trigger.charge(pistol), 0.f);

        // Held past full: the charge stops at 1.
        Trigger held;
        for (int i = 0; i < 600; ++i)
            held.update(pistol, pull(1.f / 60.f, false, true));
        EXPECT_FLOAT_EQ(held.charge(pistol), 1.f);
        const TriggerResult full = held.update(pistol, pull(1.f / 60.f, false, false));
        ASSERT_TRUE(full.mShot.has_value());
        EXPECT_FLOAT_EQ(full.mShot->mCharge, 1.f);
    }

    TEST(JediwindGunTrigger, resetLetsGo)
    {
        const GunSpec& pistol = gunSpec(Gun::BryarPistol);
        Trigger trigger;
        trigger.update(pistol, pull(0.2f, false, true));
        ASSERT_TRUE(trigger.charging());
        trigger.reset();
        EXPECT_FALSE(trigger.charging());
        EXPECT_FLOAT_EQ(trigger.wait(), 0.f);
    }

    TEST(JediwindGunShot, chargingAddsDamageBoltsAndCells)
    {
        const FireMode& bryar = gunSpec(Gun::BryarPistol).mAlt;
        EXPECT_FLOAT_EQ(shotDamage(bryar, 0.f), bryar.mDamage);
        EXPECT_FLOAT_EQ(shotDamage(bryar, 1.f), bryar.mDamage * bryar.mChargeDamage);
        EXPECT_GT(shotDamage(bryar, 0.5f), shotDamage(bryar, 0.f));
        EXPECT_LT(shotDamage(bryar, 0.5f), shotDamage(bryar, 1.f));
        EXPECT_EQ(shotCells(bryar, 0.f), bryar.mCells);
        EXPECT_EQ(shotCells(bryar, 1.f), bryar.mCells * 2);

        const FireMode& bowcaster = gunSpec(Gun::Bowcaster).mPrimary;
        EXPECT_EQ(shotCount(bowcaster, 0.f), bowcaster.mShots);
        EXPECT_EQ(shotCount(bowcaster, 1.f), bowcaster.mChargeShots);
        EXPECT_GT(bowcaster.mChargeShots, bowcaster.mShots);

        const Shot shot = makeShot(bryar, 1.f);
        EXPECT_FLOAT_EQ(shot.mDamage, shotDamage(bryar, 1.f));
        EXPECT_FLOAT_EQ(shot.mSpeed, bryar.mSpeed);
        EXPECT_FALSE(shot.mCertain);
        EXPECT_EQ(shot.mWallEffect, bryar.mWallEffect);
        EXPECT_FALSE(Jediwind::Saber::blasterShot(bryar, 1.f).mBoltModel.empty());
    }

    TEST(JediwindGunShot, aSteadyHandShootsStraight)
    {
        EXPECT_FLOAT_EQ(skillSpread(100), 0.f);
        EXPECT_FLOAT_EQ(skillSpread(250), 0.f);
        EXPECT_FLOAT_EQ(skillSpread(0), 2.5f);
        EXPECT_GT(skillSpread(30), skillSpread(60));

        const osg::Vec3f forward(0, 1, 0), right(1, 0, 0), up(0, 0, 1);
        const osg::Vec3f straight = shotDirection(forward, right, up, 0, 1, 0.f, 0.f, 0.3f, 0.8f);
        EXPECT_NEAR((straight - forward).length(), 0.f, 1e-5f);

        // Within the cone, whatever the roll.
        for (float a : { 0.f, 0.25f, 0.5f, 1.f })
            for (float b : { 0.f, 0.4f, 1.f })
            {
                const osg::Vec3f bolt = shotDirection(forward, right, up, 0, 1, 4.f, 0.f, a, b);
                EXPECT_NEAR(bolt.length(), 1.f, 1e-4f);
                EXPECT_LE(std::acos(std::min(1.f, bolt * forward)) * 180.f / 3.14159265f, 4.01f);
            }

        // A fan lays its bolts side by side, evenly about the line of aim.
        const osg::Vec3f left = shotDirection(forward, right, up, 0, 3, 0.f, 5.f, 0.5f, 0.5f);
        const osg::Vec3f middle = shotDirection(forward, right, up, 1, 3, 0.f, 5.f, 0.5f, 0.5f);
        const osg::Vec3f last = shotDirection(forward, right, up, 2, 3, 0.f, 5.f, 0.5f, 0.5f);
        EXPECT_NEAR((middle - forward).length(), 0.f, 1e-5f);
        EXPECT_NEAR(left * right, -(last * right), 1e-5f);
        EXPECT_NEAR(std::abs(left * right), std::sin(5.f * 3.14159265f / 180.f), 1e-4f);
        EXPECT_NEAR(left * up, 0.f, 1e-5f);
    }

    TEST(JediwindGunShot, aBurstFallsOffWithDistance)
    {
        EXPECT_FLOAT_EQ(splashFalloff(0.f, 300.f), 1.f);
        EXPECT_NEAR(splashFalloff(300.f, 300.f), 0.25f, 1e-5f);
        EXPECT_FLOAT_EQ(splashFalloff(301.f, 300.f), 0.f);
        EXPECT_GT(splashFalloff(100.f, 300.f), splashFalloff(200.f, 300.f));
        EXPECT_FLOAT_EQ(splashFalloff(10.f, 0.f), 0.f);
    }

    TEST(JediwindGunShot, aBoltGlancesOffASurfaceAtTheSameSpeed)
    {
        // Down onto a floor at 45 degrees: up again at 45 degrees, still going forward.
        const osg::Vec3f bounced = bounceVelocity(osg::Vec3f(0, 100, -100), osg::Vec3f(0, 0, 2));
        EXPECT_NEAR((bounced - osg::Vec3f(0, 100, 100)).length(), 0.f, 1e-3f);
        // Straight into a wall: straight back.
        const osg::Vec3f back = bounceVelocity(osg::Vec3f(0, 300, 0), osg::Vec3f(0, -1, 0));
        EXPECT_NEAR((back - osg::Vec3f(0, -300, 0)).length(), 0.f, 1e-3f);
        // No surface to speak of: back the way it came.
        EXPECT_NEAR((bounceVelocity(osg::Vec3f(1, 2, 3), osg::Vec3f()) - osg::Vec3f(-1, -2, -3)).length(), 0.f, 1e-5f);

        // Only the bowcaster's second trigger bounces, and the shot carries the count.
        EXPECT_GT(gunSpec(Gun::Bowcaster).mAlt.mBounces, 0);
        EXPECT_EQ(gunSpec(Gun::Bowcaster).mPrimary.mBounces, 0);
        EXPECT_EQ(makeShot(gunSpec(Gun::Bowcaster).mAlt, 0.f).mBounces, gunSpec(Gun::Bowcaster).mAlt.mBounces);
        for (const GunSpec& spec : gunSpecs())
            if (spec.mGun != Gun::Bowcaster)
            {
                EXPECT_EQ(spec.mPrimary.mBounces, 0) << spec.mName;
                EXPECT_EQ(spec.mAlt.mBounces, 0) << spec.mName;
            }
    }

    TEST(JediwindGunShot, aLockedRocketTurnsTowardItsMark)
    {
        const osg::Vec3f velocity(0, 1000, 0);
        // A little at a time: by no more than it may, at the same speed.
        const osg::Vec3f turned = homeToward(velocity, osg::Vec3f(500, 0, 0), 0.1f);
        EXPECT_NEAR(turned.length(), 1000.f, 0.01f);
        EXPECT_NEAR(std::acos(turned * velocity / 1.0e6f), 0.1f, 1e-3f);
        EXPECT_GT(turned.x(), 0.f);
        // Near enough: straight at it.
        const osg::Vec3f onto = homeToward(velocity, osg::Vec3f(1, 10, 0), 0.5f);
        EXPECT_NEAR(onto.x() / onto.y(), 0.1f, 1e-4f);
        EXPECT_NEAR(onto.length(), 1000.f, 0.01f);
        // A mark straight behind is still turned toward.
        const osg::Vec3f round = homeToward(velocity, osg::Vec3f(0, -50, 0), 0.2f);
        EXPECT_NEAR(std::acos(round * velocity / 1.0e6f), 0.2f, 1e-3f);
        // Nothing to seek, or no turning allowed: as it was.
        EXPECT_EQ(homeToward(velocity, osg::Vec3f(), 1.f), velocity);
        EXPECT_EQ(homeToward(velocity, osg::Vec3f(1, 0, 0), 0.f), velocity);
        // Kept turning, it comes round.
        osg::Vec3f v = velocity;
        for (int i = 0; i < 60; ++i)
            v = homeToward(v, osg::Vec3f(-1, 0, 0), 2.4f / 60.f);
        EXPECT_NEAR((v - osg::Vec3f(-1000, 0, 0)).length(), 0.f, 0.5f);

        // The rocket's second trigger seeks; its first, and every other gun, does not.
        EXPECT_GT(gunSpec(Gun::RocketLauncher).mAlt.mHoming, 0.f);
        EXPECT_FLOAT_EQ(gunSpec(Gun::RocketLauncher).mPrimary.mHoming, 0.f);
        EXPECT_FLOAT_EQ(makeShot(gunSpec(Gun::RocketLauncher).mAlt, 0.f).mHoming,
            gunSpec(Gun::RocketLauncher).mAlt.mHoming);
        EXPECT_FLOAT_EQ(gunSpec(Gun::Blaster).mAlt.mHoming, 0.f);
    }

    TEST(JediwindGunShot, boltsGoToWhereTheCrosshairRests)
    {
        const osg::Vec3f forward(0, 1, 0);
        const osg::Vec3f muzzle(7, 18, -7); // beside and below the eye
        // Someone 1000 units down the line of sight: the bolt is sent to that point.
        const osg::Vec3f mark(0, 1000, 0);
        const osg::Vec3f aim = convergedAim(muzzle, forward, mark);
        EXPECT_NEAR(aim.length(), 1.f, 1e-5f);
        const float t = (mark.y() - muzzle.y()) / aim.y();
        EXPECT_NEAR((muzzle + aim * t - mark).length(), 0.f, 1e-2f);
        // Against a wall, or with the mark off to the side or behind: straight ahead.
        EXPECT_EQ(convergedAim(muzzle, forward, osg::Vec3f(0, 60, 0)), forward);
        EXPECT_EQ(convergedAim(muzzle, forward, osg::Vec3f(400, 200, 0)), forward);
        EXPECT_EQ(convergedAim(muzzle, forward, osg::Vec3f(0, -500, 0)), forward);
    }

    TEST(JediwindGunCrosshair, redOverTheHostileGreenOverTheRest)
    {
        // Scenery and the dead: the crosshair's plain self.
        EXPECT_EQ(crosshairMark(false, false, false, false), CrosshairMark::Nothing);
        EXPECT_EQ(crosshairMark(false, false, true, true), CrosshairMark::Nothing);
        EXPECT_EQ(crosshairMark(true, true, true, true), CrosshairMark::Nothing);
        // In a fight with the player, or about to be.
        EXPECT_EQ(crosshairMark(true, false, true, false), CrosshairMark::Hostile);
        EXPECT_EQ(crosshairMark(true, false, false, true), CrosshairMark::Hostile);
        // Anyone else alive.
        EXPECT_EQ(crosshairMark(true, false, false, false), CrosshairMark::Friendly);

        const osg::Vec4f plain = crosshairColour(CrosshairMark::Nothing);
        const osg::Vec4f red = crosshairColour(CrosshairMark::Hostile);
        const osg::Vec4f green = crosshairColour(CrosshairMark::Friendly);
        EXPECT_EQ(plain, osg::Vec4f(1, 1, 1, 1));
        for (const osg::Vec4f& colour : { plain, red, green })
            EXPECT_FLOAT_EQ(colour.a(), 1.f); // always opaque
        EXPECT_GT(red.r(), 0.9f);
        EXPECT_LT(red.g(), 0.3f);
        EXPECT_LT(red.b(), 0.3f);
        EXPECT_GT(green.g(), 0.9f);
        EXPECT_LT(green.r(), 0.3f);
        EXPECT_LT(green.b(), 0.3f);
    }

    TEST(JediwindGunTrigger, theDisruptorsSecondTriggerIsAScope)
    {
        const GunSpec& disruptor = gunSpec(Gun::Disruptor);
        EXPECT_GT(disruptor.mAlt.mScope, 0.f);
        EXPECT_LT(disruptor.mAlt.mScope, 40.f);
        EXPECT_FLOAT_EQ(disruptor.mPrimary.mScope, 0.f);
        EXPECT_GT(disruptor.mAlt.mChargeTime, 0.f); // held, so there is a while to look through it
        Trigger trigger;
        trigger.update(disruptor, pull(1.f / 60.f, false, true));
        EXPECT_TRUE(trigger.charging());
        EXPECT_TRUE(trigger.chargingAlt());
        // The bowcaster charges on its first trigger, and has no scope.
        Trigger bow;
        bow.update(gunSpec(Gun::Bowcaster), pull(1.f / 60.f, true, false));
        EXPECT_TRUE(bow.charging());
        EXPECT_FALSE(bow.chargingAlt());
        for (const GunSpec& spec : gunSpecs())
            if (spec.mGun != Gun::Disruptor)
                EXPECT_FLOAT_EQ(spec.mAlt.mScope + spec.mPrimary.mScope, 0.f) << spec.mName;
    }

    TEST(JediwindGunView, theGunComesUpBobsAndKicks)
    {
        const ViewOffset rest = viewOffset(0.f, 0.f, 1000.f, 1.f, 1.f);
        EXPECT_NEAR(rest.mOffset.length(), 0.f, 1e-5f);
        EXPECT_NEAR(rest.mPitch, 0.f, 1e-5f);

        // Put away: below the view.
        EXPECT_LT(viewOffset(0.f, 0.f, 1000.f, 1.f, 0.f).mOffset.z(), -3.f);

        // Just fired: back toward the eye and nose up, and it settles.
        const ViewOffset kicked = viewOffset(0.f, 0.f, 0.02f, 1.f, 1.f);
        EXPECT_LT(kicked.mOffset.x(), 0.f);
        EXPECT_GT(kicked.mPitch, 0.f);
        EXPECT_LT(std::abs(viewOffset(0.f, 0.f, 0.02f, 2.f, 1.f).mOffset.x() * 0.5f) - std::abs(kicked.mOffset.x()),
            1e-4f);
        EXPECT_LT(std::abs(viewOffset(0.f, 0.f, 0.3f, 1.f, 1.f).mOffset.x()), std::abs(kicked.mOffset.x()));

        // Walking moves it; standing does not.
        bool moved = false;
        for (float t = 0.f; t < 1.f; t += 0.05f)
        {
            moved = moved || viewOffset(t, 1.f, 1000.f, 1.f, 1.f).mOffset.length() > 0.05f;
            EXPECT_NEAR(viewOffset(t, 0.f, 1000.f, 1.f, 1.f).mOffset.length(), 0.f, 1e-5f);
        }
        EXPECT_TRUE(moved);
    }

    // ---- weapons.dat -------------------------------------------------------

    constexpr std::string_view sWeaponText = R"(
// a comment
{
ammoType		AMMO_BLASTER
}
{
weapontype	WP_BLASTER
weaponclass	weapon_blaster
weaponmodel	models/weapons2/blaster_r/blaster.md3
weaponIcon	gfx/hud/w_icon_blaster
firingsound	sound/weapons/blaster/fire.wav
selectSound	sound/weapons/blaster/select.wav
ammotype	2
energypershot	1
firetime	350 // milliseconds
firetime	250
altfiretime	150
barrelcount	1
muzzleEffect	blaster/muzzle_flash
altmuzzleEffect	blaster/altmuzzle_flash
}
{
WeaponType	wp_repeater
weaponModel	"models/weapons2/heavy_repeater/heavy_repeater.md3"
}
)";

    TEST(JediwindWeaponData, readsBlocksKeysAndComments)
    {
        std::vector<WeaponDataIssue> issues;
        const std::vector<WeaponBlock> blocks = parseWeaponData(sWeaponText, &issues);
        ASSERT_EQ(blocks.size(), 2u);
        const WeaponBlock* blaster = findWeaponBlock(blocks, "WP_BLASTER");
        ASSERT_NE(blaster, nullptr);
        EXPECT_EQ(blaster->viewModel(), "models/weapons2/blaster_r/blaster.md3");
        EXPECT_FLOAT_EQ(blaster->fireTime(false).value_or(0.f), 0.25f); // the last of a repeated key
        EXPECT_FLOAT_EQ(blaster->fireTime(true).value_or(0.f), 0.15f);
        EXPECT_EQ(blaster->barrelCount(), 1);
        EXPECT_EQ(blaster->muzzleEffect(false), "effects/blaster/muzzle_flash.efx");
        EXPECT_EQ(blaster->muzzleEffect(true), "effects/blaster/altmuzzle_flash.efx");
        EXPECT_EQ(blaster->selectSound(), "sound/weapons/blaster/select");
        // Whatever the case of the type or the key.
        const WeaponBlock* repeater = findWeaponBlock(blocks, "wp_repeater");
        ASSERT_NE(repeater, nullptr);
        EXPECT_EQ(repeater->viewModel(), "models/weapons2/heavy_repeater/heavy_repeater.md3");
        EXPECT_EQ(repeater->barrelCount(), 0);
        EXPECT_EQ(findWeaponBlock(blocks, "WP_SABER"), nullptr);
    }

    TEST(JediwindWeaponData, theInstallSetsTheFireTimesAndTheLook)
    {
        const std::vector<WeaponBlock> blocks = parseWeaponData(sWeaponText);
        const GunSpec& spec = gunSpec(Gun::Blaster);
        const GunData with = applyWeaponData(spec, findWeaponBlock(blocks, spec.mWeaponType));
        EXPECT_FLOAT_EQ(with.mSpec.mPrimary.mFireTime, 0.25f);
        EXPECT_FLOAT_EQ(with.mSpec.mAlt.mFireTime, 0.15f);
        EXPECT_EQ(with.mViewModel, "models/weapons2/blaster_r/blaster.md3");
        EXPECT_EQ(with.mBarrels, 1);
        EXPECT_EQ(with.muzzleEffect(false), "effects/blaster/muzzle_flash.efx");
        EXPECT_EQ(with.mSelectSound, "sound/weapons/blaster/select");
        // Everything else stays the gun's own.
        EXPECT_FLOAT_EQ(with.mSpec.mPrimary.mSpeed, spec.mPrimary.mSpeed);

        // Without the file, the gun is as it is written down.
        const GunData without = applyWeaponData(spec, nullptr);
        EXPECT_FLOAT_EQ(without.mSpec.mPrimary.mFireTime, spec.mPrimary.mFireTime);
        EXPECT_EQ(without.mViewModel, spec.mViewModel);
        EXPECT_EQ(without.muzzleEffect(false), spec.mPrimary.mMuzzleEffect);
    }

    TEST(JediwindWeaponData, aBrokenFileIsReportedNotFatal)
    {
        std::vector<WeaponDataIssue> issues;
        const std::vector<WeaponBlock> blocks
            = parseWeaponData("{\nweapontype WP_BLASTER\nfiretime 300\n}\n{\nweapontype WP_BOWCASTER\nfiretime", &issues);
        EXPECT_GE(blocks.size(), 1u);
        EXPECT_NE(findWeaponBlock(blocks, "WP_BLASTER"), nullptr);
        EXPECT_FALSE(issues.empty());
        EXPECT_TRUE(parseWeaponData("").empty());
    }

    // ---- MD3 ---------------------------------------------------------------

    template <class T>
    void put(std::vector<char>& out, std::size_t at, T value)
    {
        if (out.size() < at + sizeof(T))
            out.resize(at + sizeof(T));
        std::memcpy(out.data() + at, &value, sizeof(T));
    }

    void putName(std::vector<char>& out, std::size_t at, std::string_view name, std::size_t size = 64)
    {
        if (out.size() < at + size)
            out.resize(at + size);
        std::memcpy(out.data() + at, name.data(), name.size());
    }

    /// One frame, one tag, one surface of a single triangle.
    std::vector<char> smallMd3()
    {
        std::vector<char> out;
        const std::int32_t frames = 108, tags = frames + 56, surfaces = tags + 112;
        std::memcpy((out.resize(4), out.data()), "IDP3", 4);
        put<std::int32_t>(out, 4, 15);
        putName(out, 8, "models/test.md3");
        put<std::int32_t>(out, 72, 0); // flags
        put<std::int32_t>(out, 76, 1); // frames
        put<std::int32_t>(out, 80, 1); // tags
        put<std::int32_t>(out, 84, 1); // surfaces
        put<std::int32_t>(out, 88, 0); // skins
        put<std::int32_t>(out, 92, frames);
        put<std::int32_t>(out, 96, tags);
        put<std::int32_t>(out, 100, surfaces);
        out.resize(frames + 56);
        // the tag: at (1, 2, 3), axes turned a quarter about Z
        putName(out, tags, "TAG_Flash");
        const float tag[12] = { 1, 2, 3, 0, 1, 0, -1, 0, 0, 0, 0, 1 };
        for (int i = 0; i < 12; ++i)
            put<float>(out, tags + 64 + i * 4, tag[i]);
        // the surface
        const std::int32_t s = surfaces;
        const std::int32_t shaders = 108, triangles = shaders + 68, st = triangles + 12, xyz = st + 24, end = xyz + 24;
        std::memcpy((out.resize(s + 4), out.data() + s), "IDP3", 4);
        putName(out, s + 4, "w_gun");
        put<std::int32_t>(out, s + 68, 0); // flags
        put<std::int32_t>(out, s + 72, 1); // frames
        put<std::int32_t>(out, s + 76, 1); // shaders
        put<std::int32_t>(out, s + 80, 3); // vertices
        put<std::int32_t>(out, s + 84, 1); // triangles
        put<std::int32_t>(out, s + 88, triangles);
        put<std::int32_t>(out, s + 92, shaders);
        put<std::int32_t>(out, s + 96, st);
        put<std::int32_t>(out, s + 100, xyz);
        put<std::int32_t>(out, s + 104, end);
        putName(out, s + shaders, "models/weapons2/test/gun.tga");
        put<std::int32_t>(out, s + shaders + 64, 0);
        for (int i = 0; i < 3; ++i)
            put<std::int32_t>(out, s + triangles + i * 4, i);
        const float coords[6] = { 0, 0, 1, 0, 0, 1 };
        for (int i = 0; i < 6; ++i)
            put<float>(out, s + st + i * 4, coords[i]);
        const std::int16_t points[3][3] = { { 0, 0, 0 }, { 640, 0, 0 }, { 0, 128, -64 } };
        for (int v = 0; v < 3; ++v)
        {
            for (int i = 0; i < 3; ++i)
                put<std::int16_t>(out, s + xyz + v * 8 + i * 2, points[v][i]);
            put<std::uint16_t>(out, s + xyz + v * 8 + 6, 0); // straight up
        }
        put<std::int32_t>(out, 104, s + end); // the file's end
        return out;
    }

    TEST(JediwindMd3, readsTagsAndSurfaces)
    {
        const std::vector<char> bytes = smallMd3();
        const Md3File model = Md3File::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), "test.md3");
        EXPECT_EQ(model.frameCount(), 1u);
        ASSERT_EQ(model.surfaces().size(), 1u);
        const Md3Surface& surface = model.surfaces()[0];
        EXPECT_EQ(surface.mName, "w_gun");
        EXPECT_EQ(surface.mShader, "models/weapons2/test/gun.tga");
        ASSERT_EQ(surface.mTriangles.size(), 1u);
        EXPECT_EQ(surface.mTriangles[0][2], 2u);
        ASSERT_EQ(surface.mTexCoords.size(), 3u);
        ASSERT_EQ(surface.mFrames.size(), 1u);
        ASSERT_EQ(surface.mFrames[0].size(), 3u);
        // Positions are stored in sixty-fourths.
        EXPECT_NEAR(surface.mFrames[0][1].mPosition.x(), 10.f, 1e-5f);
        EXPECT_NEAR(surface.mFrames[0][2].mPosition.y(), 2.f, 1e-5f);
        EXPECT_NEAR(surface.mFrames[0][2].mPosition.z(), -1.f, 1e-5f);
        EXPECT_NEAR(surface.mFrames[0][0].mNormal.z(), 1.f, 1e-4f);

        // Tags are found whatever their case.
        const Md3Tag* flash = model.findTag("tag_flash", 0);
        ASSERT_NE(flash, nullptr);
        EXPECT_EQ(flash->mOrigin, osg::Vec3f(1, 2, 3));
        // A point a unit along the tag's own X is a unit along Y from its origin.
        const osg::Vec3f along = osg::Vec3f(1, 0, 0) * flash->matrix();
        EXPECT_NEAR((along - osg::Vec3f(1, 3, 3)).length(), 0.f, 1e-5f);
        EXPECT_EQ(model.findTag("tag_weapon", 0), nullptr);
        EXPECT_EQ(model.findTag("tag_flash", 5), nullptr);
    }

    TEST(JediwindMd3, normalsAreTwoAngles)
    {
        EXPECT_NEAR(decodeMd3Normal(0).z(), 1.f, 1e-5f);
        // Half a turn of latitude: straight down.
        EXPECT_NEAR(decodeMd3Normal(128).z(), -1.f, 1e-4f);
        // A quarter of latitude, no longitude: along +X; a quarter of longitude: along +Y.
        EXPECT_NEAR(decodeMd3Normal(64).x(), 1.f, 1e-4f);
        EXPECT_NEAR(decodeMd3Normal(static_cast<std::uint16_t>(64 | (64 << 8))).y(), 1.f, 1e-4f);
    }

    TEST(JediwindMd3, rejectsWhatIsNotAModel)
    {
        std::vector<char> bytes = smallMd3();
        const std::vector<char> whole = bytes;
        bytes[0] = 'X';
        EXPECT_THROW(Md3File::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), "bad"), std::exception);
        bytes = whole;
        put<std::int32_t>(bytes, 4, 16);
        EXPECT_THROW(Md3File::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), "bad"), std::exception);
        // Cut short anywhere: an error, never a read past the end.
        for (std::size_t size : { std::size_t(0), std::size_t(50), std::size_t(150), whole.size() - 10 })
            EXPECT_THROW(Md3File::parse(Jediwind::BinaryView(whole.data(), size), "short"), std::exception) << size;
        // A count that cannot fit.
        bytes = whole;
        put<std::int32_t>(bytes, 84, 100000);
        EXPECT_THROW(Md3File::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), "bad"), std::exception);
    }
}
