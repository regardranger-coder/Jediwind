#include <components/jediwind/effects/sabermarks.hpp>
#include <components/jediwind/effects/sabertrail.hpp>

#include <gtest/gtest.h>

#include <osg/BlendFunc>
#include <osg/Geometry>
#include <osg/MatrixTransform>
#include <osgUtil/IntersectionVisitor>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace
{
    using namespace Jediwind::Effects;

    osg::ref_ptr<osg::Texture2D> texture()
    {
        osg::ref_ptr<osg::Image> image = new osg::Image;
        image->allocateImage(2, 2, 1, GL_RGBA, GL_UNSIGNED_BYTE);
        return new osg::Texture2D(image);
    }

    const osg::Vec4f blue(0.15f, 0.4f, 1.f, 1.f);

    TEST(JediwindSaberTrailTest, ribbonJoinsTheBladesPositionsNewestAtUZero)
    {
        SaberTrail trail(texture(), texture(), 0.4f);
        for (int i = 0; i < 4; ++i)
            trail.addSample(osg::Vec3f(0, 0, 0), osg::Vec3f(std::cos(i * 0.3f), std::sin(i * 0.3f), 0) * 40.f, blue,
                i * 0.05f);
        ASSERT_TRUE(trail.update(0.15f));
        EXPECT_EQ(trail.getSampleCount(), 4u);
        EXPECT_EQ(trail.getTriangleCount(), 6u); // two per gap between samples

        const auto* glow = static_cast<const osg::Geometry*>(trail.getNode()->getChild(0));
        const auto* uv = static_cast<const osg::Vec2Array*>(glow->getTexCoordArray(0));
        const auto* colors = static_cast<const osg::Vec4Array*>(glow->getColorArray());
        ASSERT_EQ(uv->size(), 8u);
        EXPECT_FLOAT_EQ((*uv)[6].x(), 0.f); // the blade now
        EXPECT_NEAR((*uv)[0].x(), 0.15f / 0.4f, 1e-5f); // the oldest sample
        EXPECT_FLOAT_EQ((*uv)[0].y(), 0.f); // base
        EXPECT_FLOAT_EQ((*uv)[1].y(), 1.f); // tip
        // The glow takes the blade's colour, a little dimmer.
        EXPECT_GT((*colors)[0].b(), 0.5f);
        EXPECT_FLOAT_EQ((*colors)[0].r() / (*colors)[0].b(), 0.15f);

        // Its image covers what is behind it by its brightness; the core's only adds light.
        const auto alpha = [](const osg::Node* ribbon) {
            const auto* used = static_cast<const osg::Texture2D*>(
                ribbon->getStateSet()->getTextureAttribute(0, osg::StateAttribute::TEXTURE));
            return used->getImage()->getColor(0u, 0u).a();
        };
        osg::ref_ptr<osg::Texture2D> white = texture();
        white->getImage()->setColor(osg::Vec4(1, 1, 1, 1), 0u, 0u);
        const SaberTrail covering(white, white, 0.4f);
        EXPECT_GT(alpha(covering.getNode()->getChild(0)), 0.3f);
        EXPECT_FLOAT_EQ(alpha(covering.getNode()->getChild(1)), 0.f);
    }

    TEST(JediwindSaberTrailTest, fadesOutOnceTheBladeIsNoLongerSampled)
    {
        SaberTrail trail(texture(), texture(), 0.4f);
        trail.addSample(osg::Vec3f(), osg::Vec3f(0, 0, 40), blue, 0.f);
        trail.addSample(osg::Vec3f(), osg::Vec3f(0, 40, 0), blue, 0.1f);
        trail.addSample(osg::Vec3f(), osg::Vec3f(0, 40, 40), blue, 0.3f);
        EXPECT_TRUE(trail.update(0.45f));
        EXPECT_EQ(trail.getSampleCount(), 3u);
        EXPECT_TRUE(trail.update(0.52f));
        EXPECT_EQ(trail.getSampleCount(), 2u); // keeps one sample past its life, so U reaches 1
        EXPECT_FALSE(trail.update(0.75f));
        EXPECT_EQ(trail.getSampleCount(), 0u);
    }

    TEST(JediwindSaberTrailTest, restartsWhenTheBladeJumps)
    {
        SaberTrail trail(texture(), texture(), 0.4f);
        trail.addSample(osg::Vec3f(), osg::Vec3f(0, 0, 40), blue, 0.f);
        trail.addSample(osg::Vec3f(1000, 0, 0), osg::Vec3f(1000, 0, 40), blue, 0.02f);
        trail.update(0.02f);
        EXPECT_EQ(trail.getSampleCount(), 1u);
        EXPECT_EQ(trail.getTriangleCount(), 0u);
    }

    /// A flat rectangle facing up at `z`, from (x0, -50) to (x1, 50).
    void addFloor(std::vector<WorldTriangle>& to, float x0, float x1, float z)
    {
        const osg::Vec3f a(x0, -50, z), b(x1, -50, z), c(x1, 50, z), d(x0, 50, z);
        to.push_back({ { a, b, c }, osg::Vec3f(0, 0, 1) });
        to.push_back({ { a, c, d }, osg::Vec3f(0, 0, 1) });
    }

    const osg::Vec3f up(0, 0, 1);

    TEST(JediwindSaberMarksTest, stripJoinsTheTwoContactsOnTheSurface)
    {
        std::vector<WorldTriangle> floor;
        addFloor(floor, -100, 100, 30);
        SaberMarks marks(texture(), texture(), 8);
        marks.burn({ osg::Vec3f(10, 0, 30), up }, { osg::Vec3f(20, 0, 30), up }, floor);
        ASSERT_EQ(marks.getCount(), 1u);
        osg::BoundingBox box;
        for (const osg::Vec3f& v : marks.getVertices(0))
        {
            EXPECT_NEAR(v.z(), 30.f, 0.1f);
            box.expandBy(v);
        }
        // A little past both ends, and as wide as that.
        const float radius = SaberMarks::getRadius();
        EXPECT_NEAR(box.xMin(), 10.f - radius, 1e-3f);
        EXPECT_NEAR(box.xMax(), 20.f + radius, 1e-3f);
        EXPECT_NEAR(box.yMin(), -radius, 1e-3f);
        EXPECT_NEAR(box.yMax(), radius, 1e-3f);
    }

    TEST(JediwindSaberMarksTest, stripFollowsAStepAndLeavesGapsAndBacksAlone)
    {
        std::vector<WorldTriangle> floor;
        addFloor(floor, -100, 10, 0);
        addFloor(floor, 14, 100, 2); // a gap from 10 to 14, then higher
        addFloor(floor, -100, 100, -1);
        floor[4].mNormal = floor[5].mNormal = -up; // the underside of the floor
        SaberMarks marks(texture(), texture(), 8);
        marks.burn({ osg::Vec3f(0, 0, 0), up }, { osg::Vec3f(24, 0, 2), up }, floor);
        ASSERT_EQ(marks.getCount(), 1u);
        bool low = false;
        bool high = false;
        for (const osg::Vec3f& v : marks.getVertices(0))
        {
            EXPECT_TRUE(v.x() < 10.001f || v.x() > 13.999f);
            EXPECT_NEAR(v.z(), v.x() < 12.f ? 0.f : 2.f, 0.1f);
            (v.x() < 12.f ? low : high) = true;
        }
        EXPECT_TRUE(low);
        EXPECT_TRUE(high);
    }

    TEST(JediwindSaberMarksTest, stripGoesRoundACorner)
    {
        // A floor up to x = 10 and a wall there, facing back over it.
        std::vector<WorldTriangle> room;
        addFloor(room, -100, 10, 0);
        const osg::Vec3f out(-1, 0, 0);
        const osg::Vec3f a(10, -50, 0), b(10, 50, 0), c(10, 50, 100), d(10, -50, 100);
        room.push_back({ { a, b, c }, out });
        room.push_back({ { a, c, d }, out });
        SaberMarks marks(texture(), texture(), 8);
        marks.burn({ osg::Vec3f(4, 0, 0), up }, { osg::Vec3f(10, 0, 6), out }, room);
        ASSERT_EQ(marks.getCount(), 1u);
        float floorTo = -100.f;
        float wallFrom = 100.f;
        for (const osg::Vec3f& v : marks.getVertices(0))
        {
            if (v.x() < 9.5f || v.z() < 0.1f)
                floorTo = std::max(floorTo, v.x());
            if (v.z() > 0.5f || v.x() > 9.9f)
                wallFrom = std::min(wallFrom, v.z());
        }
        EXPECT_NEAR(floorTo, 10.f, 0.1f); // no gap in the corner
        EXPECT_NEAR(wallFrom, 0.f, 0.1f);
    }

    TEST(JediwindSaberMarksTest, stripsOfAStrokeMeetWithoutOverlapOrGap)
    {
        std::vector<WorldTriangle> floor;
        addFloor(floor, -100, 100, 0);
        const auto area = [](const SaberMarks& marks) {
            float sum = 0.f;
            for (std::size_t i = 0; i < marks.getCount(); ++i)
            {
                const std::vector<osg::Vec3f>& v = marks.getVertices(i);
                for (std::size_t k = 0; k + 2 < v.size(); k += 3)
                    sum += ((v[k + 1] - v[k]) ^ (v[k + 2] - v[k])).length() * 0.5f;
            }
            return sum;
        };
        const float width = SaberMarks::getRadius() * 2.f;
        SaberMarks straight(texture(), texture(), 8);
        SaberMarks bent(texture(), texture(), 8);
        const SurfaceContact a{ osg::Vec3f(0, 0, 0), up };
        const SurfaceContact b{ osg::Vec3f(10, 0, 0), up };
        straight.burn(a, b, floor);
        straight.burn(b, { osg::Vec3f(20, 0, 0), up }, floor);
        EXPECT_NEAR(area(straight), (20.f + width) * width, 1e-2f);
        // Mitred, a bend's outer side gains what its inner side loses.
        bent.burn(a, b, floor);
        bent.burn(b, { osg::Vec3f(17, 7, 0), up }, floor);
        EXPECT_NEAR(area(bent), (10.f + std::sqrt(98.f) + width) * width, 1e-2f);
    }

    TEST(JediwindSaberMarksTest, foldsTakeNothingOutOfTheLine)
    {
        // The contacts go in and out of a cloth's folds, the normals with them; the cloth is flat here.
        std::vector<WorldTriangle> cloth;
        addFloor(cloth, -100, 100, 0);
        osg::Vec3f tilted(0.5f, 0.1f, 1.f);
        tilted.normalize();
        SaberMarks marks(texture(), texture(), 16);
        SurfaceContact last{ osg::Vec3f(0, 0, 0), up };
        for (int i = 1; i <= 6; ++i)
        {
            const bool in = i % 2 == 1;
            const SurfaceContact next{ osg::Vec3f(i * 5.f, 0, in ? -5.f : 0.f), in ? tilted : up };
            marks.burn(last, next, cloth);
            last = next;
        }
        // Nowhere along the stroke is its middle unmarked.
        for (float x = 0.f; x <= 30.f; x += 0.25f)
        {
            bool covered = false;
            for (std::size_t i = 0; i < marks.getCount(); ++i)
            {
                const std::vector<osg::Vec3f>& v = marks.getVertices(i);
                for (std::size_t k = 0; k + 2 < v.size(); k += 3)
                {
                    const osg::Vec3f p(x, 0.01f, v[k].z());
                    const float a = ((v[k + 1] - v[k]) ^ (p - v[k])).z();
                    const float b = ((v[k + 2] - v[k + 1]) ^ (p - v[k + 1])).z();
                    const float c = ((v[k] - v[k + 2]) ^ (p - v[k + 2])).z();
                    covered = covered || (a >= -0.05f && b >= -0.05f && c >= -0.05f)
                        || (a <= 0.05f && b <= 0.05f && c <= 0.05f);
                }
            }
            EXPECT_TRUE(covered) << "at " << x;
        }
    }

    TEST(JediwindSaberMarksTest, glowDiesAwayThenTheBurnFadesAndGoes)
    {
        std::vector<WorldTriangle> floor;
        addFloor(floor, -100, 100, 0);
        SaberMarks marks(texture(), texture(), 8);
        marks.burn({ osg::Vec3f(0, 0, 0), up }, { osg::Vec3f(5, 0, 0), up }, floor);
        ASSERT_EQ(marks.getCount(), 1u);
        marks.update(0.5f);
        EXPECT_FLOAT_EQ(marks.getGlow(0), 1.f);
        marks.update(0.5f);
        EXPECT_NEAR(marks.getGlow(0), 0.5f, 1e-5f);
        marks.update(0.5f);
        EXPECT_NEAR(marks.getGlow(0), 0.f, 1e-5f);
        EXPECT_FLOAT_EQ(marks.getOpacity(0), 1.f);
        marks.update(8.f);
        EXPECT_NEAR(marks.getOpacity(0), 0.5f, 1e-4f);
        marks.update(0.6f);
        EXPECT_EQ(marks.getCount(), 0u);
    }

    TEST(JediwindSaberMarksTest, oldestMarkGivesWayAtCapacity)
    {
        std::vector<WorldTriangle> floor;
        addFloor(floor, -100, 100, 0);
        SaberMarks marks(texture(), texture(), 3);
        for (int i = 0; i < 5; ++i)
            marks.burn({ osg::Vec3f(i * 5.f, 0, 0), up }, { osg::Vec3f(i * 5.f + 5.f, 0, 0), up }, floor);
        EXPECT_EQ(marks.getCount(), 3u);
    }

    TEST(JediwindSaberMarksTest, marksAreDrawnBeforeTheBladesGlow)
    {
        SaberMarks marks(texture(), texture(), 3);
        // Solid surfaces' layers come first, below the transparent bin the glow is in.
        for (unsigned i = 0; i < 2; ++i)
            EXPECT_LT(marks.getNode()->getChild(i)->getStateSet()->getBinNumber(), 9);
        EXPECT_LT(marks.getNode()->getChild(0)->getStateSet()->getBinNumber(),
            marks.getNode()->getChild(1)->getStateSet()->getBinNumber());
    }

    TEST(JediwindSaberMarksTest, marksOnSeeThroughThingsHaveLayersOfTheirOwn)
    {
        std::vector<WorldTriangle> cloths;
        addFloor(cloths, -100, 10, 0);
        addFloor(cloths, 10, 100, 0);
        for (WorldTriangle& triangle : cloths)
            triangle.mBlended = true;
        cloths[2].mSortCentre = cloths[3].mSortCentre = osg::Vec3f(55, 0, 0);
        SaberMarks marks(texture(), texture(), 8);
        const unsigned before = marks.getNode()->getNumChildren();
        marks.burn({ osg::Vec3f(0, 0, 0), up }, { osg::Vec3f(20, 0, 0), up }, cloths);
        EXPECT_EQ(marks.getCount(), 2u);
        marks.update(0.1f);
        EXPECT_EQ(marks.getNode()->getNumChildren(), before + 4); // a burn and a glow for each
        marks.update(10.f);
        EXPECT_EQ(marks.getNode()->getNumChildren(), before);
    }

    TEST(JediwindSaberMarksTest, markGoesWithTheDoorItIsOn)
    {
        std::vector<WorldTriangle> door;
        addFloor(door, -100, 100, 0);
        for (WorldTriangle& triangle : door)
            triangle.mMoving = true;
        osg::ref_ptr<osg::MatrixTransform> mover = new osg::MatrixTransform;
        SaberMarks marks(texture(), texture(), 3);
        marks.burn({ osg::Vec3f(0, 0, 0), up }, { osg::Vec3f(5, 0, 0), up }, door, mover);
        ASSERT_EQ(marks.getCount(), 1u);
        const osg::Vec3f before = marks.getVertices(0).front();
        mover->setMatrix(osg::Matrix::translate(0, 0, 40));
        marks.update(0.1f);
        EXPECT_NEAR(marks.getVertices(0).front().z(), before.z() + 40.f, 1e-3f);
        mover = nullptr;
        marks.update(0.1f);
        EXPECT_TRUE(marks.getVertices(0).empty());
    }

    namespace
    {
        // A wall across y, its front towards -y, from x = -200 to `right`.
        void addWall(std::vector<WorldTriangle>& triangles, float y, float right)
        {
            WorldTriangle t;
            t.mNormal = osg::Vec3f(0, -1, 0);
            const osg::Vec3f a(-200, y, -200), b(right, y, -200), c(right, y, 200), d(-200, y, 200);
            t.mCorners[0] = a;
            t.mCorners[1] = b;
            t.mCorners[2] = c;
            triangles.push_back(t);
            t.mCorners[1] = c;
            t.mCorners[2] = d;
            triangles.push_back(t);
        }

        // Where a blade that met the collision shape at y = 98 is found on what is drawn.
        std::optional<SurfaceContact> findDrawn(
            const std::vector<WorldTriangle>& triangles, const osg::Vec3f& base, const osg::Vec3f& tip)
        {
            SurfaceContact contact;
            contact.mPoint = base + (tip - base) * ((98.f - base.y()) / (tip.y() - base.y()));
            contact.mNormal = osg::Vec3f(0, -1, 0);
            for (const SurfaceReach& reach : reachForSurface(base, tip, contact))
                if (const auto drawn = traceWorldSurface(triangles, reach.mStart, reach.mEnd))
                    return drawn;
            return std::nullopt;
        }
    }

    TEST(JediwindWorldSurfaceTest, findsTheDrawnSurfaceHoweverTheBladeMetTheShape)
    {
        // Balmora's Guild of Mages: cloth 6 units before the shape, the wall 20 behind it.
        std::vector<WorldTriangle> triangles;
        addWall(triangles, 92, 0);
        addWall(triangles, 118, 200);
        const auto expect = [&](const osg::Vec3f& base, const osg::Vec3f& tip, float y) {
            const auto drawn = findDrawn(triangles, base, tip);
            ASSERT_TRUE(drawn.has_value()) << base.x() << " " << base.y();
            EXPECT_NEAR(drawn->mPoint.y(), y, 0.01f) << base.x() << " " << base.y();
        };
        expect(osg::Vec3f(-100, 60, 0), osg::Vec3f(-100, 130, 0), 92); // square on
        expect(osg::Vec3f(-100, 95, 0), osg::Vec3f(-100, 165, 0), 92); // the base through the cloth
        expect(osg::Vec3f(-100, 95, 0), osg::Vec3f(-160, 125, 0), 92);
        expect(osg::Vec3f(-100, 78, 0), osg::Vec3f(-168, 99, 0), 92); // aslant
        expect(osg::Vec3f(100, 95, 0), osg::Vec3f(100, 165, 0), 118); // beside the cloth
        expect(osg::Vec3f(50, 80, 0), osg::Vec3f(110, 116, 0), 118); // the tip short of the wall
        expect(osg::Vec3f(50, 78, 0), osg::Vec3f(118, 99, 0), 118);
    }

    TEST(JediwindWorldSurfaceTest, collectsWhatIsDrawnInTheBoxInTheWorldsFrame)
    {
        const auto quad = [] {
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
            for (const osg::Vec3f& v :
                { osg::Vec3f(-5, -5, 0), osg::Vec3f(5, -5, 0), osg::Vec3f(5, 5, 0), osg::Vec3f(-5, 5, 0) })
                vertices->push_back(v);
            geometry->setVertexArray(vertices);
            geometry->addPrimitiveSet(new osg::DrawArrays(GL_QUADS, 0, 4));
            return geometry;
        };
        osg::ref_ptr<osg::Group> root = new osg::Group;
        osg::ref_ptr<osg::MatrixTransform> placed = new osg::MatrixTransform(osg::Matrix::translate(100, 0, 7));
        placed->addChild(quad());
        root->addChild(placed);
        osg::ref_ptr<osg::MatrixTransform> mirrored = new osg::MatrixTransform(
            osg::Matrix::scale(-1, 1, 1) * osg::Matrix::translate(100, 0, 5));
        mirrored->addChild(quad());
        root->addChild(mirrored);
        osg::ref_ptr<osg::MatrixTransform> far = new osg::MatrixTransform(osg::Matrix::translate(500, 0, 7));
        far->addChild(quad());
        root->addChild(far);
        osg::ref_ptr<osg::Geometry> beam = quad();
        beam->getOrCreateStateSet()->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
        placed->addChild(beam);

        osg::ref_ptr<SurfaceCollector> collector
            = new SurfaceCollector(osg::BoundingBox(98, -2, 0, 102, 2, 10), mirrored.get());
        osgUtil::IntersectionVisitor visitor(collector);
        root->accept(visitor);
        ASSERT_EQ(collector->mTriangles.size(), 4u);
        int moving = 0;
        for (const WorldTriangle& triangle : collector->mTriangles)
        {
            EXPECT_NEAR(triangle.mNormal.z(), 1.f, 1e-5f);
            EXPECT_NEAR(triangle.mCorners[0].z(), triangle.mMoving ? 5.f : 7.f, 1e-5f);
            moving += triangle.mMoving ? 1 : 0;
        }
        EXPECT_EQ(moving, 2);

        const std::optional<SurfaceContact> hit
            = traceWorldSurface(collector->mTriangles, osg::Vec3f(100, 0, 20), osg::Vec3f(100, 0, 0));
        ASSERT_TRUE(hit.has_value());
        EXPECT_NEAR(hit->mPoint.z(), 7.f, 1e-4f);
        // From below there is only their backs.
        EXPECT_FALSE(traceWorldSurface(collector->mTriangles, osg::Vec3f(100, 0, 0), osg::Vec3f(100, 0, 20)));
    }
}
