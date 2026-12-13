#include <components/jediwind/ghoul2/playback.hpp>
#include <components/jediwind/ghoul2/transform.hpp>
#include <components/jediwind/retarget/carriedblend.hpp>

#include <gtest/gtest.h>

#include <osg/Math>

#include <algorithm>
#include <cmath>

namespace
{
    using namespace Jediwind::Retarget;
    using Jediwind::Ghoul2::AnimationSequence;
    using Jediwind::Ghoul2::sampleSequence;

    const osg::Vec3f sUp(0, 0, 1);

    BoneTransform heading(float radians, const osg::Vec3f& at = {})
    {
        return { osg::Quat(radians, sUp), at };
    }

    /// Radians about the vertical from where `from` points to where `to` does, -pi..pi.
    float turned(const osg::Quat& from, const osg::Quat& to)
    {
        const osg::Vec3f a = from * osg::Vec3f(1, 0, 0);
        const osg::Vec3f b = to * osg::Vec3f(1, 0, 0);
        return std::atan2((a ^ b) * sUp, a * b);
    }

    float eased(float t)
    {
        return t * t * (3.f - 2.f * t);
    }

    TEST(JediwindCarriedBlend, measuresHowABoneMoves)
    {
        const Momentum momentum = measureMomentum(heading(0.2f), heading(0.3f, osg::Vec3f(2, 0, 0)), 0.05f);
        EXPECT_NEAR(momentum.mTurn.z(), 2.f, 1e-3f);
        EXPECT_NEAR(momentum.mMove.x(), 40.f, 1e-3f);
        // The same rotation written with the other sign is no turn.
        const osg::Quat q(0.2f, sUp);
        const Momentum still = measureMomentum({ q, {} }, { osg::Quat(-q.x(), -q.y(), -q.z(), -q.w()), {} }, 0.05f);
        EXPECT_NEAR(still.mTurn.length(), 0.f, 1e-3f);
    }

    TEST(JediwindCarriedBlend, leavesAtTheSpeedItHadAndArrivesExactly)
    {
        constexpr float speed = 4.f, length = 0.12f, dt = 0.001f;
        CarriedBlend blend;
        blend.start(heading(0.5f), { sUp * speed, {} });
        const BoneTransform target = heading(1.5f, osg::Vec3f(0, 3, 0));
        EXPECT_NEAR(turned(heading(0.5f).mRotation, blend.blend(target, 0.f, 0.f).mRotation), 0.f, 1e-4f);
        const BoneTransform soon = blend.blend(target, dt, eased(dt / length));
        EXPECT_NEAR(turned(heading(0.5f).mRotation, soon.mRotation) / dt, speed, speed * 0.1f);
        const BoneTransform end = blend.blend(target, length, 1.f);
        EXPECT_NEAR(turned(target.mRotation, end.mRotation), 0.f, 1e-4f);
        EXPECT_NEAR(end.mTranslation.y(), 3.f, 1e-4f);
    }

    TEST(JediwindCarriedBlend, aBlowStopsItAndAFastSwingIsHeldIn)
    {
        CarriedBlend stopped;
        stopped.start(heading(0.5f), { sUp * 20.f, osg::Vec3f(50, 0, 0) }, 0.f);
        EXPECT_NEAR(turned(heading(0.5f).mRotation, stopped.carried(0.2f).mRotation), 0.f, 1e-4f);
        EXPECT_NEAR(stopped.carried(0.2f).mTranslation.x(), 0.f, 1e-4f);

        CarriedBlend fast;
        fast.start(heading(0.f), { sUp * 200.f, {} });
        EXPECT_LE(turned(heading(0.f).mRotation, fast.carried(1.f).mRotation), CarriedBlend::sMostTurn + 1e-3f);
    }

    TEST(JediwindCarriedBlend, keepsItsWayRoundWhenTheTargetPassesBehind)
    {
        // The target turns on past the far side half way through: the shorter way is now the other.
        CarriedBlend blend;
        blend.start(heading(0.f), {});
        osg::Quat before = blend.blend(heading(2.8f), 0.f, 0.f).mRotation;
        for (int i = 1; i <= 100; ++i)
        {
            const float t = i / 100.f;
            const osg::Quat now = blend.blend(heading(2.8f + 1.0f * t), 0.2f * t, eased(t)).mRotation;
            EXPECT_LT(std::abs(turned(before, now)), 0.1f) << i;
            before = now;
        }
        EXPECT_NEAR(turned(heading(3.8f).mRotation, before), 0.f, 1e-4f);
    }

    TEST(JediwindCarriedBlend, aFadeKeepsItsWayRoundUntilItIsOver)
    {
        // A swing fades in over a still arm and passes its far side on the way.
        SteadyBlend fade;
        osg::Quat before = heading(0.f).mRotation;
        for (int i = 0; i <= 100; ++i)
        {
            const float t = i / 100.f;
            const osg::Quat now = fade.blend(heading(0.f), heading(2.8f * std::min(1.f, 2.f * t) + t), eased(t)).mRotation;
            EXPECT_LT(std::abs(turned(before, now)), 0.15f) << i;
            before = now;
        }
        EXPECT_NEAR(turned(heading(3.8f).mRotation, before), 0.f, 1e-4f);
        // The next one takes the shorter way again.
        EXPECT_NEAR(turned(heading(0.f).mRotation, fade.blend(heading(0.f), heading(3.8f), 0.1f).mRotation),
            0.1f * (3.8f - 2.f * osg::PIf), 1e-3f);
    }

    TEST(JediwindCarriedBlend, anAimPassingTheHandsFarSideDoesNotSpin)
    {
        // The blade swings from one side to the other, a little beside straight back.
        const osg::Vec3d along(0, 1, 0);
        const auto shortest = [&](float angle) {
            osg::Quat q;
            q.makeRotate(along, osg::Vec3d(std::sin(angle), std::cos(angle), 0.02));
            return q;
        };
        SteadyAim aim;
        osg::Quat before = aim.follow(shortest(2.6f), false, 0.004f);
        for (int i = 1; i <= 100; ++i)
        {
            const osg::Quat to = shortest(2.6f + 0.01f * i);
            const osg::Quat now = aim.follow(to, false, 0.004f);
            EXPECT_LT((now * along - to * along).length(), 1e-3) << i; // it points right all the while
            EXPECT_GT(std::abs(before.asVec4() * now.asVec4()), std::cos(0.02)) << i;
            before = now;
        }
        // Once nothing blends its own roll comes back.
        for (int i = 0; i < 200; ++i)
            before = aim.follow(shortest(3.6f), true, 0.004f);
        EXPECT_GT(std::abs(before.asVec4() * shortest(3.6f).asVec4()), std::cos(0.01));
    }

    TEST(JediwindCurvedSampling, speedDoesNotJumpAtAKey)
    {
        const BoneTransform keys[] = { heading(0.f), heading(0.2f, osg::Vec3f(1, 0, 0)),
            heading(0.5f, osg::Vec3f(3, 0, 0)), heading(0.6f, osg::Vec3f(4, 0, 0)) };
        const auto at = [&](int a, float t) {
            return BoneTransform::interpolate(a > 0 ? &keys[a - 1] : nullptr, keys[a], keys[a + 1],
                a + 2 < 4 ? &keys[a + 2] : nullptr, t);
        };
        for (int key = 1; key <= 2; ++key)
        {
            constexpr float h = 0.001f;
            const BoneTransform before = at(key - 1, 1.f - h), on = at(key, 0.f), after = at(key, h);
            EXPECT_NEAR(turned(keys[key].mRotation, on.mRotation), 0.f, 1e-4f); // through the keys
            EXPECT_NEAR(turned(before.mRotation, on.mRotation) / h, turned(on.mRotation, after.mRotation) / h, 0.02f);
            EXPECT_NEAR((on.mTranslation - before.mTranslation).x() / h, (after.mTranslation - on.mTranslation).x() / h,
                0.02f);
        }
    }

    TEST(JediwindCurvedSampling, staysPutBetweenStillKeys)
    {
        // A move that ends in two equal keys does not swing out past them.
        const BoneTransform start = heading(0.f), end = heading(0.6f, osg::Vec3f(5, 0, 0));
        for (float t = 0.f; t <= 1.f; t += 0.1f)
        {
            const BoneTransform held = BoneTransform::interpolate(&start, end, end, nullptr, t);
            EXPECT_NEAR(turned(end.mRotation, held.mRotation), 0.f, 1e-4f);
            EXPECT_NEAR(held.mTranslation.x(), 5.f, 1e-4f);
            const BoneTransform coming = BoneTransform::interpolate(nullptr, start, end, &end, t);
            EXPECT_LE(coming.mTranslation.x(), 5.f + 1e-4f);
        }
    }

    TEST(JediwindCurvedSampling, findsTheFramesOnEitherSide)
    {
        const AnimationSequence once{ "ONCE", 10, 4, -1, 20 };
        EXPECT_EQ(sampleSequence(once, 0.5).mFrameBefore, 10u); // none: the frame itself
        EXPECT_EQ(sampleSequence(once, 0.5).mFrameAfter, 12u);
        EXPECT_EQ(sampleSequence(once, 2.5).mFrameBefore, 11u);
        EXPECT_EQ(sampleSequence(once, 2.5).mFrameAfter, 13u);
        const AnimationSequence loop{ "LOOP", 10, 4, 0, 20 };
        EXPECT_EQ(sampleSequence(loop, 0.5).mFrameBefore, 13u);
        EXPECT_EQ(sampleSequence(loop, 3.5).mFrameB, 10u);
        EXPECT_EQ(sampleSequence(loop, 3.5).mFrameAfter, 11u);
        const AnimationSequence back{ "BACK", 10, 4, -1, -20 };
        EXPECT_EQ(sampleSequence(back, 1.5).mFrameBefore, 13u);
        EXPECT_EQ(sampleSequence(back, 1.5).mFrameAfter, 10u);
    }
}
