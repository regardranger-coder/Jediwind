#include <components/jediwind/combat/swingmotion.hpp>

#include <gtest/gtest.h>

#include <osg/Math>

#include <algorithm>
#include <cmath>

namespace
{
    using namespace Jediwind::Combat;

    float angleBetween(const osg::Vec3f& a, const osg::Vec3f& b)
    {
        return std::acos(std::clamp((a * b) / (a.length() * b.length()), -1.f, 1.f));
    }

    float angleOf(const osg::Quat& q)
    {
        double angle = 0;
        osg::Vec3d axis;
        q.getRotate(angle, axis);
        if (angle > osg::PI)
            angle -= 2 * osg::PI;
        return static_cast<float>(std::abs(angle));
    }

    /// A direction in the XY plane, `angle` radians from +X.
    osg::Vec3f planar(float angle)
    {
        return { std::cos(angle), std::sin(angle), 0.f };
    }

    TEST(JediwindSwingMotion, middleRollsAndZeroScaleChangeNothing)
    {
        const std::array<float, 6> middle{ 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
        const SwingVariation none = rollSwingVariation(SaberStyle::Medium, middle, 1.f, 1.f);
        EXPECT_TRUE(none.isNone());
        EXPECT_FLOAT_EQ(none.mSpeed, 1.f);

        const std::array<float, 6> high{ 1.f, 1.f, 1.f, 1.f, 1.f, 1.f };
        const SwingVariation off = rollSwingVariation(SaberStyle::Medium, high, 0.f, 1.f);
        EXPECT_TRUE(off.isNone());
        EXPECT_FLOAT_EQ(off.mSpeed, 1.f);
        EXPECT_TRUE(rollSwingVariation(SaberStyle::None, high, 1.f, 1.f).isNone());
    }

    TEST(JediwindSwingMotion, variationStaysWithinItsSpans)
    {
        const std::array<float, 6> high{ 1.f, 1.f, 1.f, 1.f, 1.f, 1.f };
        const std::array<float, 6> low{ 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
        const SwingVariation most = rollSwingVariation(SaberStyle::Medium, high, 1.f, 1.f);
        EXPECT_FLOAT_EQ(most.mTilt, sSwingTiltSpan);
        EXPECT_FLOAT_EQ(most.mYaw, sSwingYawSpan);
        EXPECT_FLOAT_EQ(most.mPitch, sSwingPitchSpan);
        EXPECT_FLOAT_EQ(most.mLean, sSwingLeanSpan);
        EXPECT_FLOAT_EQ(most.mTwist, sSwingTwistSpan);
        EXPECT_FLOAT_EQ(most.mSpeed, 1.f + sSwingSpeedSpan);
        const SwingVariation least = rollSwingVariation(SaberStyle::Medium, low, 1.f, 1.f);
        EXPECT_FLOAT_EQ(least.mTilt, -sSwingTiltSpan);
        EXPECT_FLOAT_EQ(least.mSpeed, 1.f - sSwingSpeedSpan);

        // Rolls outside 0..1 do not pass the spans.
        const std::array<float, 6> wild{ 7.f, -3.f, 2.f, 9.f, -1.f, 4.f };
        const SwingVariation clamped = rollSwingVariation(SaberStyle::Medium, wild, 1.f, 1.f);
        EXPECT_FLOAT_EQ(clamped.mTilt, sSwingTiltSpan);
        EXPECT_FLOAT_EQ(clamped.mYaw, -sSwingYawSpan);

        // Heavy swings wander more than quick ones; a spent fighter half as much again.
        EXPECT_GT(rollSwingVariation(SaberStyle::Strong, high, 1.f, 1.f).mTilt, most.mTilt);
        EXPECT_LT(rollSwingVariation(SaberStyle::Fast, high, 1.f, 1.f).mTilt, most.mTilt);
        const SwingVariation spent = rollSwingVariation(SaberStyle::Medium, high, 1.f, 0.f);
        EXPECT_FLOAT_EQ(spent.mTilt, 1.5f * sSwingTiltSpan);
        EXPECT_FLOAT_EQ(spent.mSpeed, most.mSpeed) << "fatigue already slows swings elsewhere";
    }

    TEST(JediwindSwingMotion, heavierStylesHaveHeavierBlades)
    {
        EXPECT_TRUE(bladeWeight(SaberStyle::None, 1.f, 1.f).isNone());
        EXPECT_TRUE(bladeWeight(SaberStyle::Strong, 0.f, 1.f).isNone());
        const BladeWeight fast = bladeWeight(SaberStyle::Fast, 1.f, 1.f);
        const BladeWeight medium = bladeWeight(SaberStyle::Medium, 1.f, 1.f);
        const BladeWeight strong = bladeWeight(SaberStyle::Strong, 1.f, 1.f);
        EXPECT_GT(fast.mFrequency, medium.mFrequency);
        EXPECT_GT(medium.mFrequency, strong.mFrequency);
        EXPECT_LT(fast.mMaxAngle, medium.mMaxAngle);
        EXPECT_LT(medium.mMaxAngle, strong.mMaxAngle);
        EXPECT_LT(strong.mDamping, fast.mDamping) << "the strong blade runs on furthest";
        // The setting: heavier is slower and strays further; a tired arm is slower.
        const BladeWeight heavy = bladeWeight(SaberStyle::Medium, 2.f, 1.f);
        EXPECT_LT(heavy.mFrequency, medium.mFrequency);
        EXPECT_GT(heavy.mMaxAngle, medium.mMaxAngle);
        EXPECT_FLOAT_EQ(bladeWeight(SaberStyle::Medium, 1.f, 0.f).mFrequency, 0.75f * medium.mFrequency);
    }

    TEST(JediwindSwingMotion, softLimitNeverPassesTheLimit)
    {
        const osg::Vec3f axis(0, 0, 1);
        EXPECT_NEAR(angleOf(softLimit(osg::Quat(0.01, axis), 0.2f)), 0.01f, 1e-4f);
        EXPECT_LT(angleOf(softLimit(osg::Quat(0.2, axis), 0.2f)), 0.2f);
        EXPECT_GT(angleOf(softLimit(osg::Quat(0.2, axis), 0.2f)), 0.14f);
        EXPECT_LT(angleOf(softLimit(osg::Quat(3.0, axis), 0.2f)), 0.2001f);
        EXPECT_TRUE(softLimit(osg::Quat(1.0, axis), 0.f).zeroRotation());
        // The direction of the turn is kept.
        const osg::Vec3f turned = softLimit(osg::Quat(1.0, axis), 0.2f) * osg::Vec3f(1, 0, 0);
        EXPECT_GT(turned.y(), 0.f);
    }

    TEST(JediwindSwingMotion, restingBladeStaysOnItsTarget)
    {
        const BladeWeight weight = bladeWeight(SaberStyle::Strong, 1.f, 1.f);
        BladeInertia blade;
        for (int i = 0; i < 120; ++i)
            EXPECT_LT(angleOf(blade.update(osg::Vec3f(0.3f, -2.f, 1.f), 1.f / 60.f, weight)), 1e-4f);
        // No weight: no offset, and the blade is forgotten.
        EXPECT_TRUE(blade.update(osg::Vec3f(1, 0, 0), 1.f / 60.f, BladeWeight{}).zeroRotation());
        EXPECT_FALSE(blade.isStarted());
    }

    TEST(JediwindSwingMotion, bladeLagsIntoASwingAndRunsOnPastItsEnd)
    {
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong })
        {
            const BladeWeight weight = bladeWeight(style, 1.f, 1.f);
            BladeInertia blade;
            const float dt = 1.f / 60.f;
            const float speed = 12.f; // radians per second: half a turn in a quarter second
            float angle = 0.f;
            for (int i = 0; i < 30; ++i)
                blade.update(planar(angle), dt, weight); // at rest

            // The swing starts at full speed: the blade is behind at first.
            float behind = 0.f, most = 0.f;
            for (int i = 0; i < 15; ++i)
            {
                angle += speed * dt;
                const osg::Vec3f shown = blade.update(planar(angle), dt, weight) * planar(angle);
                const float offset = std::atan2(shown.y(), shown.x()) - angle;
                const float wrapped = std::remainder(offset, 2.f * osg::PIf);
                behind = std::min(behind, wrapped);
                most = std::max(most, std::abs(wrapped));
                EXPECT_NEAR(shown.z(), 0.f, 1e-3f) << "the blade stays in the swing's plane";
            }
            EXPECT_LT(behind, -0.03f) << saberStyleName(style);
            EXPECT_LE(most, weight.mMaxAngle) << saberStyleName(style);

            // It stops dead: the blade runs on past the end, then settles on it.
            float ahead = 0.f;
            for (int i = 0; i < 90; ++i)
            {
                const osg::Vec3f shown = blade.update(planar(angle), dt, weight) * planar(angle);
                const float wrapped = std::remainder(std::atan2(shown.y(), shown.x()) - angle, 2.f * osg::PIf);
                ahead = std::max(ahead, wrapped);
                most = std::max(most, std::abs(wrapped));
            }
            EXPECT_GT(ahead, 0.03f) << saberStyleName(style);
            EXPECT_LE(most, weight.mMaxAngle) << saberStyleName(style);
            EXPECT_LT(angleBetween(blade.getDirection(), planar(angle)), 0.002f) << saberStyleName(style);
        }
    }

    TEST(JediwindSwingMotion, heavierBladeStraysFurther)
    {
        const auto mostBehind = [](SaberStyle style) {
            const BladeWeight weight = bladeWeight(style, 1.f, 1.f);
            BladeInertia blade;
            const float dt = 1.f / 60.f;
            float angle = 0.f, most = 0.f;
            blade.update(planar(angle), dt, weight);
            for (int i = 0; i < 20; ++i)
            {
                angle += 10.f * dt;
                most = std::max(most, angleOf(blade.update(planar(angle), dt, weight)));
            }
            return most;
        };
        EXPECT_GT(mostBehind(SaberStyle::Medium), mostBehind(SaberStyle::Fast));
        EXPECT_GT(mostBehind(SaberStyle::Strong), mostBehind(SaberStyle::Medium));
    }

    TEST(JediwindSwingMotion, steadySwingIsFollowedWithoutLag)
    {
        const BladeWeight weight = bladeWeight(SaberStyle::Medium, 1.f, 1.f);
        BladeInertia blade;
        const float dt = 1.f / 60.f;
        float angle = 0.f;
        osg::Quat offset;
        for (int i = 0; i < 120; ++i)
        {
            angle += 3.f * dt;
            offset = blade.update(planar(angle), dt, weight);
        }
        EXPECT_LT(angleOf(offset), 0.01f);
    }

    TEST(JediwindSwingMotion, frameRateHardlyMatters)
    {
        const BladeWeight weight = bladeWeight(SaberStyle::Strong, 1.f, 1.f);
        const auto offsetAfter = [&](int rate) {
            BladeInertia blade;
            const float dt = 1.f / rate;
            float angle = 0.f;
            blade.update(planar(angle), dt, weight);
            osg::Quat offset;
            for (int i = 0; i < rate / 10; ++i) // a tenth of a second of swing
            {
                angle += 10.f * dt;
                offset = blade.update(planar(angle), dt, weight);
            }
            return angleOf(offset);
        };
        EXPECT_NEAR(offsetAfter(30), offsetAfter(120), 0.05f);
        EXPECT_NEAR(offsetAfter(60), offsetAfter(240), 0.03f);
    }

    TEST(JediwindSwingMotion, rebasedBladeDoesNotChaseAJump)
    {
        const BladeWeight weight = bladeWeight(SaberStyle::Medium, 1.f, 1.f);
        const float dt = 1.f / 60.f;
        // Without rebasing, a target that jumps a quarter turn throws the blade to its limit.
        BladeInertia chasing;
        chasing.update(planar(0.f), dt, weight);
        chasing.update(planar(0.f), dt, weight);
        EXPECT_GT(angleOf(chasing.update(planar(1.5f), dt, weight)), 0.5f * weight.mMaxAngle);
        // Rebased, it is simply at the new target.
        BladeInertia rebased;
        rebased.update(planar(0.f), dt, weight);
        rebased.update(planar(0.f), dt, weight);
        rebased.rebase();
        EXPECT_LT(angleOf(rebased.update(planar(1.5f), dt, weight)), 1e-3f);
        for (int i = 0; i < 30; ++i)
            EXPECT_LT(angleOf(rebased.update(planar(1.5f), dt, weight)), 1e-3f);
        // A long gap (a loading screen) starts anew, too.
        EXPECT_TRUE(rebased.update(planar(-2.f), 2.f, weight).zeroRotation());
    }

    TEST(JediwindBladeContact, pointVelocityGrowsTowardTheTip)
    {
        const BladeSegment before{ { 0, 0, 0 }, { 100, 0, 0 } };
        const BladeSegment now{ { 0, 0, 0 }, { 100, 10, 0 } };
        EXPECT_NEAR(bladePointVelocity(before, now, now.mTip, 0.1f).y(), 100.f, 0.1f);
        EXPECT_NEAR(bladePointVelocity(before, now, osg::Vec3f(50, 5, 0), 0.1f).y(), 50.f, 0.1f);
        EXPECT_EQ(bladePointVelocity(before, now, now.mTip, 0.f), osg::Vec3f());
    }

    TEST(JediwindBladeContact, knockKeepsMomentumAndThrowsThemApart)
    {
        const osg::Vec3f a(300, 40, 0), b(-200, 0, 10);
        for (const osg::Vec3f normal : { osg::Vec3f(1, 0, 0), osg::Vec3f(-3, 0, 0) }) // either way round
        {
            const ContactKnock knock = contactKnock(a, 1.5f, b, 0.75f, normal, 0.35f);
            EXPECT_NEAR(knock.mClosing, 500.f, 0.1f);
            EXPECT_NEAR((knock.mFirst * 1.5f + knock.mSecond * 0.75f).length(), 0.f, 0.1f);
            const osg::Vec3f after = (a + knock.mFirst) - (b + knock.mSecond);
            EXPECT_NEAR(after.x(), -0.35f * 500.f, 0.1f);
            EXPECT_NEAR(after.y(), 40.f, 0.1f) << "nothing along the surface";
            EXPECT_GT(knock.mSecond.length(), knock.mFirst.length()) << "the lighter blade flies further";
        }
        // A wall does not move; two walls, or no normal, do nothing.
        const ContactKnock wall = contactKnock(a, 1.f, osg::Vec3f(), 0.f, osg::Vec3f(-1, 0, 0), 0.f);
        EXPECT_NEAR((a + wall.mFirst).x(), 0.f, 0.1f);
        EXPECT_EQ(wall.mSecond.length(), 0.f);
        EXPECT_EQ(contactKnock(a, 0.f, b, 0.f, osg::Vec3f(1, 0, 0), 0.f).mFirst.length(), 0.f);
        EXPECT_EQ(contactKnock(a, 1.f, b, 1.f, osg::Vec3f(), 0.f).mFirst.length(), 0.f);
    }

    TEST(JediwindBladeContact, crossedBladesPushSquareToBoth)
    {
        const BladeSegment a{ { 0, 0, 0 }, { 0, 0, 100 } }, b{ { -50, 0, 50 }, { 50, 0, 50 } };
        EXPECT_NEAR(std::abs(crossedBladesNormal(a, b, osg::Vec3f(0, 100, 0)).y()), 1.f, 1e-4f);
        // Along each other: straight against the way they met.
        EXPECT_NEAR(crossedBladesNormal(a, a, osg::Vec3f(200, 0, 0)).x(), -1.f, 1e-4f);
    }

    TEST(JediwindBladeContact, spinMovesTheContactTheWayItWasKnocked)
    {
        const osg::Vec3f pivot(10, 20, 100), contact(10, 100, 100), knock(400, 0, 0);
        const osg::Vec3f moved = knockSpin(contact, pivot, knock) ^ (contact - pivot);
        EXPECT_GT(moved * knock, 0.f);
        EXPECT_NEAR(moved.length(), 400.f, 30.f);
        // However hard, and however close to the chest, it stays within bounds.
        EXPECT_LE(knockSpin(contact, pivot, knock * 100.f).length(), sMostKnockSpin + 1e-3f);
        EXPECT_LE(knockSpin(pivot + osg::Vec3f(0, 1, 0), pivot, knock).length(), sMostKnockSpin);
    }

    TEST(JediwindBladeContact, fleshSlowsTheBladeAndTurnsItADifferentWayEachTime)
    {
        const osg::Vec3f speed(900, 0, 0), along(0, 1, 0);
        const osg::Vec3f straight = fleshKnock(speed, along, 1.f, 0.f);
        EXPECT_NEAR(straight.x(), -sFleshDrag * 900.f, 0.1f);
        EXPECT_NEAR(straight.y(), 0.f, 1e-3f);
        EXPECT_NEAR(straight.z(), 0.f, 1e-3f);
        const osg::Vec3f one = fleshKnock(speed, along, 1.f, 1.f), other = fleshKnock(speed, along, 1.f, -1.f);
        EXPECT_NEAR(one.z(), -other.z(), 0.1f) << "out of the swing's plane, either way";
        EXPECT_GT(std::abs(one.z()), 100.f);
        EXPECT_LT(fleshKnock(speed, along, 1.5f, 1.f).length(), one.length()) << "a heavy blade is bothered less";
        // A special move is turned further, and slowed no more.
        const osg::Vec3f special = fleshKnock(speed, along, 1.f, 1.f, sSpecialFleshTurn);
        EXPECT_NEAR(special.z(), sSpecialFleshTurn * one.z(), 0.1f);
        EXPECT_NEAR(special.x(), one.x(), 0.1f);
        // Slower, never stopped, and not at all with the setting at 0.
        EXPECT_FLOAT_EQ(fleshRate(1.f, 0.f), 1.f);
        EXPECT_NEAR(fleshRate(1.f, 1.f), 0.7f, 1e-4f);
        EXPECT_GT(fleshRate(bladeMass(SaberStyle::Strong), 1.f), fleshRate(bladeMass(SaberStyle::Fast), 1.f));
        EXPECT_GE(fleshRate(bladeMass(SaberStyle::Fast), 2.f), 0.39f);
    }

    TEST(JediwindBladeContact, recoilGivesThenSpringsBack)
    {
        for (SaberStyle style :
            { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            for (int rate : { 20, 60, 240 })
            {
                const RecoilSpring spring = recoilSpring(style);
                BladeRecoil recoil;
                EXPECT_FALSE(recoil.isActive());
                EXPECT_TRUE(recoil.getTurn().zeroRotation());
                // Knocked again and again: never further than its most.
                float most = 0.f;
                for (int i = 0; i < 5; ++i)
                {
                    recoil.strike(osg::Vec3f(0, 0, sMostKnockSpin), spring);
                    recoil.update(1.f / rate);
                    most = std::max(most, angleOf(recoil.getTurn()));
                    EXPECT_GT((recoil.getTurn() * osg::Vec3f(1, 0, 0)).y(), 0.f) << "the way it was knocked";
                }
                for (int i = 0; i < rate; ++i)
                {
                    recoil.update(1.f / rate);
                    most = std::max(most, angleOf(recoil.getTurn()));
                }
                // (At 20 frames a second the peak falls between two frames.)
                EXPECT_GT(most, 4.f * osg::PIf / 180.f) << saberStyleName(style) << " at " << rate;
                EXPECT_LE(most, spring.mMaxAngle + 1e-4f);
                EXPECT_FALSE(recoil.isActive()) << "back within a second";
            }
    }
}
