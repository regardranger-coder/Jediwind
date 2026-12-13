#include <components/jediwind/effects/bodymarks.hpp>
#include <components/jediwind/effects/bodysurface.hpp>

#include <osg/Geometry>
#include <osg/Group>
#include <osg/MatrixTransform>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Effects;

    void expectNear(const osg::Vec3f& actual, const osg::Vec3f& expected)
    {
        EXPECT_NEAR(actual.x(), expected.x(), 1e-4f);
        EXPECT_NEAR(actual.y(), expected.y(), 1e-4f);
        EXPECT_NEAR(actual.z(), expected.z(), 1e-4f);
    }

    TEST(JediwindBodyMarks, glowCoolsAndBurnFadesAtTheEnd)
    {
        const BodyMarkTiming timing;
        EXPECT_FLOAT_EQ(bodyMarkGlow(0.f, timing), 1.f);
        EXPECT_FLOAT_EQ(bodyMarkGlow(3.f, timing), 0.25f); // half the glow time: a quarter
        EXPECT_FLOAT_EQ(bodyMarkGlow(7.f, timing), 0.f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(0.f, timing), 1.f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(170.f, timing), 1.f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(175.f, timing), 0.5f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(180.f, timing), 0.f);
        EXPECT_FLOAT_EQ(bodyMarkOpacity(500.f, timing), 0.f);
    }

    TEST(JediwindBodyMarks, surfaceIsSoughtFromTheCutsSideInToTheAxis)
    {
        const SurfaceProbe probe
            = bodySurfaceProbe(osg::Vec3f(110, 200, 95), osg::Vec3f(100, 200, 0), osg::Vec3f(0, 1, 0), 60.f);
        expectNear(probe.mStart, osg::Vec3f(160, 200, 95));
        expectNear(probe.mEnd, osg::Vec3f(100, 200, 95));

        // A cut on the axis itself: the fallback side, flattened.
        const SurfaceProbe onAxis
            = bodySurfaceProbe(osg::Vec3f(0, 0, 50), osg::Vec3f(0, 0, 0), osg::Vec3f(0, 3, 9), 60.f);
        expectNear(onAxis.mStart, osg::Vec3f(0, 60, 50));
        // And with no usable fallback either.
        const SurfaceProbe noSide
            = bodySurfaceProbe(osg::Vec3f(0, 0, 50), osg::Vec3f(0, 0, 0), osg::Vec3f(0, 0, 1), 60.f);
        expectNear(noSide.mStart, osg::Vec3f(60, 0, 50));
    }

    TEST(JediwindBodyMarks, frameLaysTheStreakAlongTheSweepOnTheSurface)
    {
        const osg::Matrixf frame
            = bodyMarkFrame(osg::Vec3f(10, 0, 0), osg::Vec3f(2, 0, 0), osg::Vec3f(1, 0, 1), 0.5f);
        expectNear(osg::Vec3f(0, 0, 0) * frame, osg::Vec3f(10.5f, 0, 0)); // lifted off the surface
        expectNear(osg::Vec3f(1, 0, 0) * frame - osg::Vec3f(0, 0, 0) * frame, osg::Vec3f(0, 0, 1)); // streak
        expectNear(osg::Vec3f(0, 0, 1) * frame - osg::Vec3f(0, 0, 0) * frame, osg::Vec3f(1, 0, 0)); // out

        // A sweep straight into the surface still gives a square frame.
        const osg::Matrixf into = bodyMarkFrame(osg::Vec3f(), osg::Vec3f(1, 0, 0), osg::Vec3f(-3, 0, 0), 0.f);
        const osg::Vec3f u = osg::Vec3f(1, 0, 0) * into;
        const osg::Vec3f v = osg::Vec3f(0, 1, 0) * into;
        EXPECT_NEAR(u.length(), 1.f, 1e-4f);
        EXPECT_NEAR(v.length(), 1.f, 1e-4f);
        EXPECT_NEAR(u * v, 0.f, 1e-4f);
        EXPECT_NEAR(u.x(), 0.f, 1e-4f);
    }

    TEST(JediwindBodyMarks, heatGoesFromWhiteThroughOrangeToDullRed)
    {
        const osg::Vec3f white = heatColour(1.f);
        EXPECT_GT(std::min({ white.x(), white.y(), white.z() }), 1.f);
        const osg::Vec3f orange = heatColour(0.45f);
        EXPECT_GT(orange.x(), 2.f * orange.y());
        EXPECT_GT(orange.y(), 0.1f);
        EXPECT_LT(orange.z(), 0.01f);
        const osg::Vec3f red = heatColour(0.12f);
        EXPECT_GT(red.x(), 0.1f);
        EXPECT_LT(red.y(), 0.01f);
        EXPECT_EQ(heatColour(0.f), osg::Vec3f());
    }

    TEST(JediwindBodyMarks, woundIsABurnedSlashHottestInTheCutAndGoneAtItsEdges)
    {
        for (const CutSurface surface : { CutSurface::Flesh, CutSurface::Cloth, CutSurface::Armor })
            for (unsigned variant = 0; variant < 4; ++variant)
            {
                // The slash wavers, so the hottest place across each of a few sections counts.
                for (const float u : { -0.5f, 0.f, 0.5f })
                {
                    float hottest = 0.f;
                    float burn = 0.f;
                    for (float v = -0.4f; v <= 0.4f; v += 0.02f)
                    {
                        hottest = std::max(hottest, woundTexel(surface, variant, u, v).mHeat);
                        burn = std::max(burn, woundTexel(surface, variant, u, v).mBurn.a());
                    }
                    EXPECT_GT(hottest, 0.75f);
                    EXPECT_GT(burn, 0.9f);
                }
                // Nothing shows where the picture ends, or its edge would be seen on the body.
                for (float along = -1.f; along <= 1.f; along += 0.05f)
                    for (const float edge : { -1.f, 1.f })
                        for (const WoundTexel& texel :
                            { woundTexel(surface, variant, along, edge), woundTexel(surface, variant, edge, along) })
                        {
                            EXPECT_LT(texel.mBurn.a(), 0.01f);
                            EXPECT_LT(texel.mHeat, 0.01f);
                        }
            }
        // Only flesh is raw inside.
        EXPECT_GT(woundTexel(CutSurface::Flesh, 0, 0.f, 0.f).mBurn.r(), 0.08f);
        EXPECT_LT(woundTexel(CutSurface::Armor, 0, 0.f, 0.f).mBurn.r(), 0.08f);
    }

    /// A tube round Z from `low` to `high`, as a limb or a trunk is modelled.
    osg::ref_ptr<osg::Geometry> tube(float radius, float low, float high)
    {
        constexpr int sides = 24;
        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        osg::ref_ptr<osg::DrawElementsUShort> faces = new osg::DrawElementsUShort(GL_TRIANGLES);
        for (int i = 0; i < sides; ++i)
        {
            const float angle = 2.f * 3.14159265f * static_cast<float>(i) / sides;
            const osg::Vec3f out(std::cos(angle), std::sin(angle), 0.f);
            vertices->push_back(out * radius + osg::Vec3f(0, 0, low));
            vertices->push_back(out * radius + osg::Vec3f(0, 0, high));
            normals->push_back(out);
            normals->push_back(out);
            const auto at = [&](int side, int top) { return static_cast<GLushort>((side % sides) * 2 + top); };
            for (const GLushort index : { at(i, 0), at(i + 1, 0), at(i + 1, 1), at(i, 0), at(i + 1, 1), at(i, 1) })
                faces->push_back(index);
        }
        osg::ref_ptr<osg::Geometry> result = new osg::Geometry;
        result->setVertexArray(vertices);
        result->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
        result->addPrimitiveSet(faces);
        return result;
    }

    osg::ref_ptr<osg::MatrixTransform> bone(
        osg::Group& parent, const char* name, const osg::Vec3f& at, std::set<const osg::Node*>& bones)
    {
        osg::ref_ptr<osg::MatrixTransform> result = new osg::MatrixTransform(osg::Matrixf::translate(at));
        result->setName(name);
        parent.addChild(result);
        bones.insert(result);
        return result;
    }

    /// A trunk with an arm held just in front of it, a sword in the hand and an old wound.
    struct DrawnBody
    {
        osg::ref_ptr<osg::Group> mRoot = new osg::Group;
        std::set<const osg::Node*> mBones;
        osg::ref_ptr<osg::MatrixTransform> mSpine = bone(*mRoot, "Bip01 Spine", osg::Vec3f(0, 0, 50), mBones);
        osg::ref_ptr<osg::MatrixTransform> mArm = bone(*mSpine, "Bip01 L Forearm", osg::Vec3f(16, 0, 0), mBones);
        osg::ref_ptr<osg::MatrixTransform> mHand = bone(*mArm, "Weapon Bone", osg::Vec3f(10, 0, 0), mBones);

        DrawnBody()
        {
            mSpine->addChild(tube(9.f, -20.f, 30.f));
            osg::ref_ptr<osg::MatrixTransform> mirrored = new osg::MatrixTransform(osg::Matrixf::scale(1, -1, 1));
            mirrored->addChild(tube(3.f, -3.f, 3.f));
            mArm->addChild(mirrored);
            mHand->addChild(tube(1.f, -40.f, 40.f));
            osg::ref_ptr<osg::Group> effect = new osg::Group;
            effect->setName("Jediwind Body Mark");
            effect->addChild(tube(30.f, -50.f, 50.f));
            mSpine->addChild(effect);
        }

        BodySurface surface() const
        {
            BodySurfaceVisitor visitor(osg::Matrixf::translate(1000, 0, 0),
                [this](const osg::Node& node) { return mBones.count(&node) != 0; });
            mRoot->accept(visitor);
            return visitor.mSurface;
        }
    };

    TEST(JediwindBodySurface, holdsTheBodyInTheWorldWithTheBoneThatMovesEachPart)
    {
        const DrawnBody body;
        const BodySurface surface = body.surface();
        // The trunk and the arm, not the sword or the old wound.
        ASSERT_EQ(surface.mParts.size(), 2u);
        EXPECT_EQ(surface.mTriangles.size(), 96u);
        for (const BodyTriangle& triangle : surface.mTriangles)
        {
            const bool arm = surface.mCarriers[triangle.mCarrier] == body.mArm;
            const osg::Vec3f middle(arm ? 1016.f : 1000.f, 0.f, triangle.mCorners[0].z());
            for (int c = 0; c < 3; ++c)
            {
                osg::Vec3f out = triangle.mCorners[c] - middle;
                out.z() = 0.f;
                EXPECT_NEAR(out.length(), arm ? 3.f : 9.f, 1e-2f);
                EXPECT_GT(out * triangle.mNormals[c], 0.f); // outward on the mirrored arm too
            }
        }
    }

    TEST(JediwindBodySurface, aCutIsFoundOnTheFirstSurfaceOrElseTheNearest)
    {
        const DrawnBody body;
        const BodySurface surface = body.surface();
        // Through the arm at its height, past it above.
        std::optional<SurfacePoint> hit
            = traceSurface(surface.mTriangles, osg::Vec3f(1060, 0, 50), osg::Vec3f(1000, 0, 50));
        ASSERT_TRUE(hit);
        EXPECT_NEAR(hit->mPoint.x(), 1019.f, 0.1f);
        EXPECT_EQ(surface.mCarriers[surface.mTriangles[hit->mTriangle].mCarrier], body.mArm);
        hit = traceSurface(surface.mTriangles, osg::Vec3f(1060, 0, 60), osg::Vec3f(1000, 0, 60));
        ASSERT_TRUE(hit);
        EXPECT_NEAR(hit->mPoint.x(), 1009.f, 0.1f);
        EXPECT_GT(hit->mNormal.x(), 0.99f);
        EXPECT_FALSE(traceSurface(surface.mTriangles, osg::Vec3f(1060, 0, 95), osg::Vec3f(1000, 0, 95)));

        const std::optional<SurfacePoint> near = nearestSurface(surface.mTriangles, osg::Vec3f(1000, 20, 95), 40.f);
        ASSERT_TRUE(near);
        EXPECT_NEAR((near->mPoint - osg::Vec3f(1000, 9, 80)).length(), 0.f, 0.1f); // the trunk's top edge
        EXPECT_FALSE(nearestSurface(surface.mTriangles, osg::Vec3f(1000, 20, 95), 10.f));
    }

    TEST(JediwindBodySurface, woundLiesOnTheBodyAndMovesWithTheRightBone)
    {
        const DrawnBody body;
        const BodySurface surface = body.surface();
        // Above the arm, on the chest: the old marks hung on the arm, the nearest bone.
        const osg::Matrixf frame
            = bodyMarkFrame(osg::Vec3f(1009, 0, 56), osg::Vec3f(1, 0, 0), osg::Vec3f(0, 1, 0), 0.f);
        const std::vector<MarkPatch> patches = wrapMark(surface.mTriangles, frame, 14.f, 4.f, 5.f, 0.25f);
        ASSERT_EQ(patches.size(), 1u);
        EXPECT_EQ(surface.mCarriers[patches[0].mCarrier], body.mSpine);
        ASSERT_FALSE(patches[0].mVertices.empty());
        EXPECT_EQ(patches[0].mVertices.size() % 3, 0u);
        float least = 1.f;
        float most = 0.f;
        for (std::size_t i = 0; i < patches[0].mVertices.size(); ++i)
        {
            // All of it a hair off the round trunk, where a flat square stood off by 4 units.
            const osg::Vec3f from = patches[0].mVertices[i] - osg::Vec3f(1000, 0, 0);
            EXPECT_NEAR(std::sqrt(from.x() * from.x() + from.y() * from.y()), 9.2f, 0.12f);
            EXPECT_LE(std::abs(from.z() - 56.f), 2.01f);
            EXPECT_GE(patches[0].mTexCoords[i].x(), -1e-3f);
            EXPECT_LE(patches[0].mTexCoords[i].x(), 1.001f);
            least = std::min(least, patches[0].mTexCoords[i].x());
            most = std::max(most, patches[0].mTexCoords[i].x());
        }
        EXPECT_LT(least, 0.1f);
        EXPECT_GT(most, 0.9f);

        // Nothing under the box, nothing drawn.
        EXPECT_TRUE(wrapMark(surface.mTriangles, frame * osg::Matrixf::translate(0, 0, 200), 14.f, 4.f, 5.f, 0.25f)
                        .empty());
    }

    /// A shin over a boot with a wider top, each on its own bone; the boot's top is at 30.
    struct DrawnLeg
    {
        osg::ref_ptr<osg::Group> mRoot = new osg::Group;
        std::set<const osg::Node*> mBones;
        osg::ref_ptr<osg::MatrixTransform> mShin = bone(*mRoot, "Bip01 L Calf", osg::Vec3f(0, 0, 0), mBones);
        osg::ref_ptr<osg::MatrixTransform> mFoot = bone(*mRoot, "Bip01 L Foot", osg::Vec3f(0, 0, 0), mBones);

        DrawnLeg()
        {
            for (int band = 0; band < 20; ++band)
            {
                mShin->addChild(tube(6.f, 10.f + band * 2.f, 12.f + band * 2.f));
                if (band < 15)
                    mFoot->addChild(tube(7.f, band * 2.f, 2.f + band * 2.f));
            }
        }

        std::map<const osg::Node*, MarkPatch> wound(float height, BodySurface& surface) const
        {
            BodySurfaceVisitor visitor(
                osg::Matrixf(), [this](const osg::Node& node) { return mBones.count(&node) != 0; });
            mRoot->accept(visitor);
            surface = visitor.mSurface;
            const osg::Matrixf frame
                = bodyMarkFrame(osg::Vec3f(6.5f, 0, height), osg::Vec3f(1, 0, 0), osg::Vec3f(0, 0, 1), 0.f);
            std::map<const osg::Node*, MarkPatch> result;
            for (const MarkPatch& patch : wrapMark(surface.mTriangles, frame, 16.f, 6.f, 5.f, 0.25f))
                EXPECT_TRUE(result.emplace(surface.mCarriers[patch.mCarrier], patch).second);
            return result;
        }
    };

    TEST(JediwindBodySurface, eachPartAWoundCrossesGetsAWholeOneOfItsOwn)
    {
        const DrawnLeg leg;
        BodySurface surface;
        std::map<const osg::Node*, MarkPatch> patches = leg.wound(30.f, surface);
        ASSERT_EQ(patches.size(), 2u);
        for (const auto& [node, patch] : patches)
        {
            // Half the wound lies on each, from one tapered end to the other.
            float least = 1.f, most = 0.f, low = 100.f, high = 0.f;
            for (std::size_t i = 0; i < patch.mVertices.size(); ++i)
            {
                least = std::min(least, patch.mTexCoords[i].x());
                most = std::max(most, patch.mTexCoords[i].x());
                low = std::min(low, patch.mVertices[i].z());
                high = std::max(high, patch.mVertices[i].z());
            }
            EXPECT_NEAR(least, 0.f, 1e-3f);
            EXPECT_NEAR(most, 1.f, 1e-3f);
            // And nothing of it on the shin inside the boot, to come out when the leg bends.
            EXPECT_NEAR(low, node == leg.mShin ? 30.f : 22.f, 1e-2f);
            EXPECT_NEAR(high, node == leg.mShin ? 38.f : 30.f, 1e-2f);
        }
    }

    TEST(JediwindBodySurface, aPartAWoundBarelyTouchesGetsNone)
    {
        const DrawnLeg leg;
        BodySurface surface;
        const std::map<const osg::Node*, MarkPatch> patches = leg.wound(25.f, surface);
        ASSERT_EQ(patches.size(), 1u); // 3 of its 16 units are on the shin
        EXPECT_EQ(patches.begin()->first, leg.mFoot);
        EXPECT_FALSE(patches.begin()->second.mSkinned);
        MarkPatch patch = patches.begin()->second;
        bindMark(surface, patch, [](const osg::Node&) { return osg::Matrixf(); });
        EXPECT_TRUE(patch.mShares.empty()); // rigid: its bone alone moves it
    }

    TEST(JediwindBodyMarks, onSkinItBendsWithItsBonesUntilItIsTakenOff)
    {
        osg::ref_ptr<osg::Group> root = new osg::Group;
        osg::ref_ptr<osg::MatrixTransform> thigh = new osg::MatrixTransform(osg::Matrixf::translate(0, 0, 50));
        osg::ref_ptr<osg::MatrixTransform> calf = new osg::MatrixTransform(osg::Matrixf::translate(0, 0, 30));
        root->addChild(thigh);
        root->addChild(calf);
        MarkPatch patch;
        patch.mVertices = { osg::Vec3f(5, 0, 50), osg::Vec3f(5, 0, 40), osg::Vec3f(5, 0, 30) };
        patch.mNormals.assign(3, osg::Vec3f(1, 0, 0));
        patch.mTexCoords.assign(3, osg::Vec2f(0, 0));
        // The first is the thigh's, the last the calf's, the one between half each.
        patch.mShares = { { { 0, osg::Vec4f(5, 0, 0, 1) } },
            { { 0, osg::Vec4f(2.5f, 0, -5, 0.5f) }, { 1, osg::Vec4f(2.5f, 0, 5, 0.5f) } },
            { { 1, osg::Vec4f(5, 0, 0, 1) } } };
        const osg::ref_ptr<osg::Node> mark = makeBodyMark(patch, osg::Matrixf::translate(0, 0, -50),
            CutSurface::Flesh, 3, bodyMarkTiming(CutSurface::Flesh));
        thigh->addChild(mark);
        bendBodyMark(*mark, patch, { thigh.get(), calf.get() }, *thigh);
        ASSERT_NE(mark->getCullCallback(), nullptr);
        const auto at = [&](unsigned layer, unsigned vertex) {
            return (*static_cast<const osg::Vec3Array*>(
                mark->asGroup()->getChild(layer)->asDrawable()->asGeometry()->getVertexArray()))[vertex];
        };
        osg::NodeVisitor frame;
        const auto draw = [&](unsigned number) {
            frame.setTraversalNumber(number);
            mark->getCullCallback()->run(mark.get(), &frame);
        };
        draw(1);
        expectNear(at(0, 0), osg::Vec3f(5, 0, 0));
        expectNear(at(0, 1), osg::Vec3f(5, 0, -10));
        expectNear(at(0, 2), osg::Vec3f(5, 0, -20));
        // The calf swings back by 8: the end on it goes along, the middle half as far.
        calf->setMatrix(osg::Matrixf::translate(0, -8, 30));
        draw(2);
        expectNear(at(0, 0), osg::Vec3f(5, 0, 0));
        expectNear(at(0, 1), osg::Vec3f(5, -4, -10));
        expectNear(at(1, 2), osg::Vec3f(5, -8, -20));
        // On a limb cut off it keeps its shape.
        thigh->removeChild(mark);
        osg::ref_ptr<osg::Group> piece = new osg::Group;
        piece->addChild(mark);
        calf->setMatrix(osg::Matrixf::translate(0, 0, 0));
        draw(3);
        expectNear(at(0, 2), osg::Vec3f(5, -8, -20));
    }

    TEST(JediwindBodyMarks, markHasTheBurnAndTheGlowInItsBonesFrame)
    {
        MarkPatch patch;
        patch.mVertices = { osg::Vec3f(10, 0, 0), osg::Vec3f(12, 0, 0), osg::Vec3f(10, 2, 0) };
        patch.mNormals.assign(3, osg::Vec3f(0, 0, 1));
        patch.mTexCoords = { osg::Vec2f(0, 0), osg::Vec2f(1, 0), osg::Vec2f(0, 1) };
        const osg::ref_ptr<osg::Node> mark = makeBodyMark(
            patch, osg::Matrixf::translate(-10, 0, 0), CutSurface::Flesh, 3, bodyMarkTiming(CutSurface::Flesh));
        const osg::Group* group = mark->asGroup();
        ASSERT_NE(group, nullptr);
        ASSERT_EQ(group->getNumChildren(), 2u);
        EXPECT_NE(mark->getUpdateCallback(), nullptr);
        const auto* vertices = dynamic_cast<const osg::Vec3Array*>(
            group->getChild(0)->asDrawable()->asGeometry()->getVertexArray());
        ASSERT_NE(vertices, nullptr);
        ASSERT_EQ(vertices->size(), 3u);
        expectNear((*vertices)[1], osg::Vec3f(2, 0, 0));
        EXPECT_GT(bodyMarkTiming(CutSurface::Armor).mGlow, bodyMarkTiming(CutSurface::Cloth).mGlow);
    }
}
