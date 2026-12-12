#include <components/jediwind/effects/sabermarks.hpp>
#include <components/jediwind/effects/sabertrail.hpp>

#include <gtest/gtest.h>

#include <cmath>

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

    TEST(JediwindSaberMarksTest, markLiesOnTheSurfaceAlongTheBlade)
    {
        SaberMarks marks(texture(), texture(), 8);
        marks.add(osg::Vec3f(10, 20, 30), osg::Vec3f(0, 0, 1), osg::Vec3f(1, 0, -1), 10.f);
        ASSERT_EQ(marks.getCount(), 1u);
        const auto* burn = static_cast<const osg::Geometry*>(marks.getNode()->getChild(0));
        const auto* vertices = static_cast<const osg::Vec3Array*>(burn->getVertexArray());
        ASSERT_EQ(vertices->size(), 6u);
        for (const osg::Vec3f& v : *vertices)
        {
            EXPECT_NEAR(v.z(), 30.3f, 1e-4f); // lifted just off the floor
            EXPECT_NEAR(std::abs(v.x() - 10.f), 5.f, 1e-4f); // U along the blade laid flat (x)
            EXPECT_NEAR(std::abs(v.y() - 20.f), 5.f, 1e-4f);
        }
    }

    TEST(JediwindSaberMarksTest, glowCoolsThenTheScorchFadesAndGoes)
    {
        SaberMarks::Timing timing;
        timing.mGlow = 2.f;
        timing.mLife = 10.f;
        timing.mFade = 2.f;
        SaberMarks marks(texture(), texture(), 8, timing);
        marks.add(osg::Vec3f(), osg::Vec3f(1, 0, 0), osg::Vec3f(0, 0, 1), 10.f);
        EXPECT_FLOAT_EQ(marks.getGlow(0), 1.f);
        EXPECT_FLOAT_EQ(marks.getOpacity(0), 1.f);
        marks.update(1.f);
        EXPECT_NEAR(marks.getGlow(0), 0.25f, 1e-5f);
        marks.update(2.f);
        EXPECT_FLOAT_EQ(marks.getGlow(0), 0.f);
        EXPECT_FLOAT_EQ(marks.getOpacity(0), 1.f);
        marks.update(6.f);
        EXPECT_NEAR(marks.getOpacity(0), 0.5f, 1e-5f);
        marks.update(1.5f);
        EXPECT_EQ(marks.getCount(), 0u);
    }

    TEST(JediwindSaberMarksTest, oldestMarkGivesWayAtCapacity)
    {
        SaberMarks marks(texture(), texture(), 3);
        for (int i = 0; i < 5; ++i)
            marks.add(osg::Vec3f(static_cast<float>(i), 0, 0), osg::Vec3f(0, 0, 1), osg::Vec3f(1, 0, 0), 10.f);
        EXPECT_EQ(marks.getCount(), 3u);
    }
}
