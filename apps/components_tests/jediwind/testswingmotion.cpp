#include <components/jediwind/combat/swingmotion.hpp>

#include <gtest/gtest.h>

#include <osg/Math>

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
}
