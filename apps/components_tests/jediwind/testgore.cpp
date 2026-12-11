#include <components/esm3/loadarmo.hpp>
#include <components/jediwind/effects/gore.hpp>

#include <osg/Geometry>
#include <osg/Group>
#include <osg/Matrixf>

#include <cmath>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Effects;

    constexpr unsigned part(ESM::PartReferenceType type)
    {
        return 1u << static_cast<unsigned>(type);
    }

    /// A flat floor at height 0 and, if `wallX` is set, a wall facing -X at that x.
    GoreSweep floorAndWall(float wallX = 1e9f)
    {
        return [wallX](const osg::Vec3f& from, const osg::Vec3f& to, osg::Vec3f& hit, osg::Vec3f& normal) {
            float best = 2.f;
            if (to.x() >= wallX && from.x() < wallX)
            {
                const float t = (wallX - from.x()) / (to.x() - from.x());
                best = t;
                normal = osg::Vec3f(-1, 0, 0);
            }
            if (to.z() <= 0.f && from.z() > 0.f)
            {
                const float t = from.z() / (from.z() - to.z());
                if (t < best)
                {
                    best = t;
                    normal = osg::Vec3f(0, 0, 1);
                }
            }
            if (best > 1.f)
                return false;
            hit = from + (to - from) * best;
            return true;
        };
    }

    TEST(JediwindGore, limbsTakeTheirPartsAndWhatTheHandHolds)
    {
        const GoreLimbInfo& head = goreLimbInfo(GoreLimb::Head);
        // The neck goes with the head: the cut is low on it, carried by the neck bone.
        EXPECT_EQ(head.mParts, part(ESM::PRT_Head) | part(ESM::PRT_Hair) | part(ESM::PRT_Neck));
        EXPECT_EQ(head.mRootBone, "Head");
        EXPECT_EQ(head.mNearBone, "Neck");
        EXPECT_GT(head.mCutAlong, 0.f);
        EXPECT_LT(head.mCutAlong, 1.f);

        const GoreLimbInfo& forearm = goreLimbInfo(GoreLimb::RightForearm);
        EXPECT_NE(forearm.mParts & part(ESM::PRT_Weapon), 0u);
        EXPECT_NE(forearm.mParts & part(ESM::PRT_RHand), 0u);
        EXPECT_EQ(forearm.mParts & part(ESM::PRT_RUpperarm), 0u);
        EXPECT_EQ(forearm.mParts & part(ESM::PRT_Shield), 0u);

        const GoreLimbInfo& left = goreLimbInfo(GoreLimb::LeftArm);
        EXPECT_NE(left.mParts & part(ESM::PRT_Shield), 0u);
        EXPECT_NE(left.mParts & part(ESM::PRT_LUpperarm), 0u);
        EXPECT_EQ(left.mParts & part(ESM::PRT_LPauldron), 0u); // the shoulder piece stays on the body

        const GoreLimbInfo& shin = goreLimbInfo(GoreLimb::LeftShin);
        EXPECT_EQ(shin.mParts, part(ESM::PRT_LKnee) | part(ESM::PRT_LAnkle) | part(ESM::PRT_LFoot));

        // Nothing comes off the chest or groin, and only the head takes the neck.
        unsigned all = 0;
        for (int i = 1; i < static_cast<int>(GoreLimb::Count); ++i)
        {
            const GoreLimbInfo& info = goreLimbInfo(static_cast<GoreLimb>(i));
            EXPECT_EQ(info.mLimb, static_cast<GoreLimb>(i));
            EXPECT_FALSE(info.mRootBone.empty());
            EXPECT_GT(info.mStumpRadius, 0.f);
            EXPECT_GT(info.mCutAlong, 0.f);
            EXPECT_LE(info.mCutAlong, 1.f);
            if (info.mLimb != GoreLimb::Head)
            {
                EXPECT_EQ(info.mParts & part(ESM::PRT_Neck), 0u);
                EXPECT_EQ(info.mCutAlong, 1.f); // limbs come off at their joint
            }
            all |= info.mParts;
        }
        EXPECT_EQ(all & (part(ESM::PRT_Cuirass) | part(ESM::PRT_Groin)), 0u);

        EXPECT_EQ(goreSeveredParts(0), 0u);
        EXPECT_EQ(goreSeveredParts(goreLimbBit(GoreLimb::Head) | goreLimbBit(GoreLimb::LeftShin)),
            head.mParts | shin.mParts);
        EXPECT_EQ(goreLimbInfo(static_cast<GoreLimb>(99)).mLimb, GoreLimb::None);
    }

    TEST(JediwindGore, theCutTakesTheNearestLimbWithinReach)
    {
        const std::vector<GoreLimbSegment> limbs = {
            { GoreLimb::Head, osg::Vec3f(0, 0, 110), osg::Vec3f(0, 0, 130) },
            { GoreLimb::RightForearm, osg::Vec3f(20, 0, 80), osg::Vec3f(22, 0, 60) },
            { GoreLimb::None, osg::Vec3f(0, 0, 90), osg::Vec3f(0, 0, 91) }, // never picked
        };
        EXPECT_EQ(nearestGoreLimb(osg::Vec3f(3, 0, 120), limbs, 14.f), GoreLimb::Head);
        EXPECT_EQ(nearestGoreLimb(osg::Vec3f(25, 2, 70), limbs, 14.f), GoreLimb::RightForearm);
        // The belly: too far from either.
        EXPECT_EQ(nearestGoreLimb(osg::Vec3f(-5, 8, 88), limbs, 14.f), GoreLimb::None);
        EXPECT_EQ(nearestGoreLimb(osg::Vec3f(3, 0, 120), {}, 14.f), GoreLimb::None);
    }

    TEST(JediwindGore, aFallingPieceStopsOnTheFloorAndNeverSinksIntoIt)
    {
        GoreBody body;
        body.mPosition = osg::Vec3f(0, 0, 50);
        body.mVelocity = osg::Vec3f(80, 0, 150);
        body.mSpin = osg::Vec3f(0, 6, 0);
        body.mRadius = 1.5f;
        const GorePhysics physics;
        const GoreSweep sweep = floorAndWall();
        bool bounced = false;
        float lowest = 1e9f;
        for (int frame = 0; frame < 600 && !body.mResting; ++frame)
        {
            const float before = body.mVelocity.z();
            stepGoreBody(body, 1.f / 60.f, physics, sweep);
            bounced = bounced || (before < 0.f && body.mVelocity.z() > 0.f);
            lowest = std::min(lowest, body.mPosition.z());
        }
        EXPECT_TRUE(body.mResting);
        EXPECT_TRUE(bounced);
        EXPECT_GE(lowest, body.mRadius - 1e-3f);
        EXPECT_NEAR(body.mPosition.z(), body.mRadius, 1e-3f);
        EXPECT_GT(body.mPosition.x(), 50.f); // it went on the way it was thrown
        EXPECT_EQ(body.mVelocity.length(), 0.f);
        EXPECT_EQ(body.mSpin.length(), 0.f);

        // At rest it stays put.
        const osg::Vec3f rest = body.mPosition;
        stepGoreBody(body, 1.f, physics, sweep);
        EXPECT_EQ(body.mPosition, rest);
    }

    TEST(JediwindGore, aPieceBouncesBackOffAWall)
    {
        GoreBody body;
        body.mPosition = osg::Vec3f(0, 0, 60);
        body.mVelocity = osg::Vec3f(300, 0, 0);
        body.mRadius = 2.f;
        const GoreSweep sweep = floorAndWall(30.f);
        for (int frame = 0; frame < 20; ++frame)
            stepGoreBody(body, 1.f / 60.f, GorePhysics(), sweep);
        EXPECT_LT(body.mVelocity.x(), 0.f);
        EXPECT_LE(body.mPosition.x(), 28.f + 1e-3f);
        EXPECT_FALSE(body.mResting); // a wall is not a floor

        // Without a sweep nothing is met: it falls through.
        GoreBody free;
        free.mPosition = osg::Vec3f(0, 0, 10);
        for (int frame = 0; frame < 60; ++frame)
            stepGoreBody(free, 1.f / 60.f, GorePhysics(), GoreSweep());
        EXPECT_LT(free.mPosition.z(), -100.f);
    }

    TEST(JediwindGore, aStoppedLimbLiesDownOnItsSide)
    {
        GoreBody body;
        body.mResting = true;
        body.mLongAxis = osg::Vec3f(0, 0, 1); // standing on its end
        body.mRotation = osg::Quat(0.3, osg::Vec3f(0, 0, 1));
        for (int frame = 0; frame < 60; ++frame)
            stepGoreBody(body, 1.f / 60.f, GorePhysics(), GoreSweep());
        const osg::Vec3f axis = body.mRotation * body.mLongAxis;
        EXPECT_NEAR(axis.length(), 1.f, 1e-4f);
        EXPECT_LT(std::abs(axis.z()), 0.03f);

        // A round piece has no long axis and does not turn.
        GoreBody round;
        round.mResting = true;
        const osg::Quat start = round.mRotation;
        stepGoreBody(round, 1.f, GorePhysics(), GoreSweep());
        EXPECT_EQ(round.mRotation, start);
    }

    TEST(JediwindGore, theNodesTurnAsThePieceDoes)
    {
        // The node's matrix (osg::Matrix::rotate) and the smoke's point (the quaternion
        // on a vector) turn the same way.
        const osg::Quat turn(1.1, osg::Vec3f(0.3f, -0.5f, 0.8f) / osg::Vec3f(0.3f, -0.5f, 0.8f).length());
        const osg::Vec3f point(4, -2, 7);
        const osg::Vec3f byMatrix = point * osg::Matrixf::rotate(turn);
        const osg::Vec3f byQuat = turn * point;
        EXPECT_NEAR(byMatrix.x(), byQuat.x(), 1e-4f);
        EXPECT_NEAR(byMatrix.y(), byQuat.y(), 1e-4f);
        EXPECT_NEAR(byMatrix.z(), byQuat.z(), 1e-4f);

        // A product turns by its left side first, then its right (each about the world's
        // axes): a turn added to a piece already turned goes on the right.
        const osg::Quat first(osg::PI_2, osg::Vec3f(0, 0, 1)); // x to y
        const osg::Quat then(osg::PI_2, osg::Vec3f(1, 0, 0)); // y to z
        const osg::Vec3f both = (first * then) * osg::Vec3f(1, 0, 0);
        EXPECT_NEAR(both.x(), 0.f, 1e-4f);
        EXPECT_NEAR(both.y(), 0.f, 1e-4f);
        EXPECT_NEAR(both.z(), 1.f, 1e-4f);
    }

    TEST(JediwindGore, burnedSurfacesCool)
    {
        EXPECT_FLOAT_EQ(goreGlow(0.f, 4.f), 1.f);
        EXPECT_FLOAT_EQ(goreGlow(2.f, 4.f), 0.25f);
        EXPECT_FLOAT_EQ(goreGlow(4.f, 4.f), 0.f);
        EXPECT_FLOAT_EQ(goreGlow(10.f, 4.f), 0.f);
        EXPECT_FLOAT_EQ(goreGlow(-1.f, 4.f), 1.f);
        EXPECT_FLOAT_EQ(goreGlow(0.f, 0.f), 0.f);
    }

    TEST(JediwindGore, chunksFlyOutOfTheBodyAndUp)
    {
        const osg::Vec3f out(1, 0, 0);
        const osg::Vec3f swing(0, 1, 0);
        const std::vector<GoreLaunch> burst = goreBurst(out, swing, 40, 1.f, 7u);
        ASSERT_EQ(burst.size(), 40u);
        float outward = 0.f;
        for (const GoreLaunch& launch : burst)
        {
            EXPECT_GT(launch.mVelocity.z(), 20.f);
            EXPECT_GE(launch.mSize, 2.4f);
            EXPECT_LE(launch.mSize, 5.6f);
            EXPECT_GT(launch.mSpin.length(), 3.9f);
            outward += launch.mVelocity * out;
        }
        EXPECT_GT(outward / 40.f, 60.f);
        // The same seed throws them the same way; size scales.
        const std::vector<GoreLaunch> again = goreBurst(out, swing, 40, 0.5f, 7u);
        EXPECT_EQ(again.front().mVelocity, burst.front().mVelocity);
        EXPECT_FLOAT_EQ(again.front().mSize, burst.front().mSize * 0.5f);
        EXPECT_TRUE(goreBurst(out, swing, 0, 1.f, 7u).empty());
        // No direction given: they still go up.
        for (const GoreLaunch& launch : goreBurst(osg::Vec3f(), osg::Vec3f(), 10, 1.f, 3u))
            EXPECT_GT(launch.mVelocity.z(), 20.f);
    }

    TEST(JediwindGore, aChunkIsALumpWithGlowingCracks)
    {
        const GoreChunkMesh mesh = makeGoreChunkMesh(3.f, true, 11u);
        ASSERT_NE(mesh.mChar, nullptr);
        ASSERT_NE(mesh.mGlow, nullptr);
        const auto* vertices = static_cast<const osg::Vec3Array*>(mesh.mChar->getVertexArray());
        EXPECT_EQ(vertices->size(), 240u); // 80 faces, each its own corners for flat shading
        float furthest = 0.f;
        for (const osg::Vec3f& vertex : *vertices)
            furthest = std::max(furthest, vertex.length());
        EXPECT_GT(furthest, 0.5f);
        EXPECT_LT(furthest, 3.f * 0.5f * 1.25f * 1.12f + 1e-3f);
        const auto* glow = static_cast<const osg::Vec3Array*>(mesh.mGlow->getVertexArray());
        EXPECT_GT(glow->size(), 0u);
        EXPECT_LT(glow->size(), vertices->size());
        EXPECT_EQ(glow->size() % 3, 0u);
    }

    TEST(JediwindGore, aCapIsADiscWithAGlowThatStartsColdWhenAsked)
    {
        const osg::ref_ptr<osg::Group> hot = makeGoreCap(4.f, 6.f, false, 5u);
        ASSERT_EQ(hot->getNumChildren(), 2u);
        EXPECT_NE(hot->getChild(1)->getNodeMask(), 0u);
        EXPECT_NE(hot->getUpdateCallback(), nullptr);
        const osg::BoundingBox box = static_cast<osg::Geometry*>(hot->getChild(0))->getBoundingBox();
        EXPECT_GT(box.xMax(), 4.f * 0.86f - 1e-3f); // ragged, but about as wide as asked
        EXPECT_LT(box.xMax(), 4.f * 1.08f + 1e-3f);
        EXPECT_LT(box.zMax(), 4.f * 0.2f); // a low dome

        const osg::ref_ptr<osg::Group> cold = makeGoreCap(4.f, 6.f, true, 5u);
        EXPECT_EQ(cold->getChild(1)->getNodeMask(), 0u);

        // Its frame faces the way it is told, from the joint.
        const osg::Matrixf frame = goreCapFrame(osg::Vec3f(1, 2, 3), osg::Vec3f(0, -2, 0));
        const osg::Vec3f origin = osg::Vec3f() * frame;
        const osg::Vec3f facing = osg::Matrixf::transform3x3(osg::Vec3f(0, 0, 1), frame);
        EXPECT_NEAR((origin - osg::Vec3f(1, 2, 3)).length(), 0.f, 1e-4f);
        EXPECT_NEAR(facing.y(), -1.f, 1e-4f);
    }

    TEST(JediwindGore, theSystemKeepsALimitAndClearsUp)
    {
        osg::ref_ptr<osg::Group> parent = new osg::Group;
        int prepared = 0;
        {
            GoreSystem gore(parent.get(), [&prepared](osg::Node&) { ++prepared; });
            EXPECT_EQ(parent->getNumChildren(), 1u);
            gore.setSweep(floorAndWall());
            gore.addChunks(osg::Vec3f(0, 0, 80), osg::Vec3f(1, 0, 0), osg::Vec3f(0, 1, 0), 10, 1.f);
            EXPECT_EQ(gore.getChunkCount(), 10u);
            for (int i = 0; i < 12; ++i)
                gore.addChunks(osg::Vec3f(0, 0, 80), osg::Vec3f(1, 0, 0), osg::Vec3f(), 10, 1.f);
            EXPECT_EQ(gore.getChunkCount(), GoreSystem::sMaxChunks);

            osg::ref_ptr<osg::Group> piece = new osg::Group;
            piece->addChild(makeGoreChunkMesh(10.f, false, 1u).mChar);
            gore.addLimb(piece, osg::Vec3f(0, 0, 90), osg::Vec3f(0, 0, 1), osg::Vec3f(0, 0, -1), 3.f,
                osg::Vec3f(50, 0, 100), osg::Vec3f(0, 4, 0));
            EXPECT_EQ(gore.getLimbCount(), 1u);
            gore.addSizzle(osg::Vec3f(0, 0, 80), osg::Vec3f(1, 0, 0), 1.f);

            // Everything lands and, its time over, sinks away.
            for (int frame = 0; frame < 60 * 60; ++frame)
                gore.update(1.f / 60.f);
            EXPECT_EQ(gore.getChunkCount(), 0u);
            EXPECT_EQ(gore.getLimbCount(), 1u); // a limb lies longer
            gore.clear();
            EXPECT_EQ(gore.getLimbCount(), 0u);
        }
        EXPECT_EQ(parent->getNumChildren(), 0u);
        EXPECT_GT(prepared, 0);
    }

    TEST(JediwindGore, smokeAndEmbersDieAway)
    {
        GoreParticles particles;
        particles.puff(osg::Vec3f(0, 0, 10), osg::Vec3f(0, 0, 10), 2.f, 1.f, 0.5f);
        particles.ember(osg::Vec3f(0, 0, 10), osg::Vec3f(10, 0, 40), 0.5f);
        EXPECT_EQ(particles.getCount(), 2u);
        particles.update(0.1f);
        const auto* smoke = static_cast<const osg::Geometry*>(particles.getNode()->getChild(0));
        EXPECT_EQ(static_cast<const osg::Vec3Array*>(smoke->getVertexArray())->size(), 18u); // three crossed squares
        particles.update(0.6f);
        EXPECT_EQ(particles.getCount(), 1u); // the ember is out
        particles.update(1.f);
        EXPECT_EQ(particles.getCount(), 0u);
        for (std::size_t i = 0; i < GoreParticles::sMaxSmoke + 20; ++i)
            particles.puff(osg::Vec3f(), osg::Vec3f(), 1.f, 5.f, 0.5f);
        EXPECT_EQ(particles.getCount(), GoreParticles::sMaxSmoke);
        particles.clear();
        EXPECT_EQ(particles.getCount(), 0u);
    }
}
