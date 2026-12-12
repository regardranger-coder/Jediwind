#include <components/jediwind/effects/effectfile.hpp>
#include <components/jediwind/effects/effectinstance.hpp>
#include <components/jediwind/effects/afterimage.hpp>
#include <components/jediwind/effects/forceeffects.hpp>
#include <components/jediwind/effects/forceshell.hpp>

#include <osg/Geometry>
#include <osg/MatrixTransform>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Effects;

    // Written for these tests in the layout of Jedi Academy effect files.
    constexpr std::string_view sSample = "repeatDelay\t250\r\n"
                                         "\r\n"
                                         "Tail\r\n"
                                         "{\r\n"
                                         "\tspawnFlags\torgOnSphere axisFromSphere\r\n"
                                         "\tcount\t\t3 5\r\n"
                                         "\tlife\t\t100 300\r\n"
                                         "\tradius\t\t4\r\n"
                                         "\tvelocity\t10 0 0 20 0 0\r\n"
                                         "\talpha\r\n"
                                         "\t{\r\n"
                                         "\t\tend\t0\r\n"
                                         "\t\tparm\t40\r\n"
                                         "\t\tflags\tnonlinear\r\n"
                                         "\t}\r\n"
                                         "\tlength\r\n"
                                         "\t{\r\n"
                                         "\t\tstart\t2\r\n"
                                         "\t\tend\t6 9\r\n"
                                         "\t}\r\n"
                                         "\tshaders\r\n"
                                         "\t[\r\n"
                                         "\t\tgfx/test/streak\r\n"
                                         "\t]\r\n"
                                         "}\r\n"
                                         "\r\n"
                                         "Particle\r\n"
                                         "{\r\n"
                                         "\tname\t\tBig Flash\r\n"
                                         "\tspawnFlags\trgbComponentInterpolation\r\n"
                                         "\tgravity\t\t-100 -200\r\n"
                                         "\trgb\r\n"
                                         "\t{\r\n"
                                         "\t\tstart\t0.5 0.25 0 1 1 1\r\n"
                                         "\t}\r\n"
                                         "}\r\n"
                                         "\r\n"
                                         "Sound\r\n"
                                         "{\r\n"
                                         "\tsounds\r\n"
                                         "\t[\r\n"
                                         "\t\tsound/test/a.wav\r\n"
                                         "\t\tsound/test/b.wav\r\n"
                                         "\t]\r\n"
                                         "}\r\n";

    TEST(JediwindEffectFile, readsPrimitivesRangesCurvesAndLists)
    {
        std::vector<EffectParseIssue> issues;
        const EffectFile file = parseEffectFile(sSample, &issues);
        EXPECT_TRUE(issues.empty()) << issues.front().mMessage;
        EXPECT_EQ(file.mRepeatDelay, 250.f);
        ASSERT_EQ(file.mPrimitives.size(), 3u);

        const Primitive& tail = file.mPrimitives[0];
        EXPECT_EQ(tail.mType, PrimitiveType::Tail);
        EXPECT_TRUE(tail.mOrgOnSphere);
        EXPECT_TRUE(tail.mAxisFromSphere);
        EXPECT_FALSE(tail.mRgbComponentInterpolation);
        EXPECT_EQ(tail.mCount, (Range{ 3.f, 5.f }));
        EXPECT_EQ(tail.mLife, (Range{ 100.f, 300.f }));
        EXPECT_EQ(tail.mRadius, (Range{ 4.f, 4.f }));
        EXPECT_EQ(tail.mVelocity, (VecRange{ osg::Vec3f(10, 0, 0), osg::Vec3f(20, 0, 0) }));
        EXPECT_EQ(tail.mAlpha.mStart, (Range{ 1.f, 1.f })); // missing start keeps the default
        EXPECT_EQ(tail.mAlpha.mEnd, (Range{ 0.f, 0.f }));
        EXPECT_EQ(tail.mAlpha.mInterpolation, Interpolation::NonLinear);
        EXPECT_EQ(tail.mAlpha.mParm, 40.f);
        EXPECT_EQ(tail.mLength.mEnd, (Range{ 6.f, 9.f }));
        EXPECT_EQ(tail.mLength.mInterpolation, Interpolation::Linear); // an end without flags runs linearly
        EXPECT_EQ(tail.mSize.mInterpolation, Interpolation::Constant);
        EXPECT_EQ(tail.mShaders, std::vector<std::string>{ "gfx/test/streak" });

        const Primitive& particle = file.mPrimitives[1];
        EXPECT_EQ(particle.mType, PrimitiveType::Particle);
        EXPECT_EQ(particle.mName, "Big Flash");
        EXPECT_TRUE(particle.mRgbComponentInterpolation);
        EXPECT_EQ(particle.mCount, (Range{ 1.f, 1.f }));
        EXPECT_EQ(particle.mGravity, (Range{ -100.f, -200.f }));
        EXPECT_EQ(particle.mRgb.mStart, (VecRange{ osg::Vec3f(0.5f, 0.25f, 0), osg::Vec3f(1, 1, 1) }));
        EXPECT_EQ(particle.mRgb.mInterpolation, Interpolation::Constant);

        const Primitive& sound = file.mPrimitives[2];
        EXPECT_EQ(sound.mType, PrimitiveType::Sound);
        EXPECT_EQ(sound.mSounds.size(), 2u);
        EXPECT_EQ(pickSound(file, 0.f), "sound/test/a.wav");
        EXPECT_EQ(pickSound(file, 1.f), "sound/test/b.wav");
    }

    TEST(JediwindEffectFile, skipsAndReportsWhatItDoesNotDraw)
    {
        constexpr std::string_view text = "Light {\n"
                                          "  rgb\n"
                                          "  {\n"
                                          "    start 1 1 1\n"
                                          "  }\n"
                                          "}\n"
                                          "Particle {\n"
                                          "  bounce 0 360 // spin\n"
                                          "  wobble\n"
                                          "  {\n"
                                          "    start 3\n"
                                          "  }\n"
                                          "  life 20\n"
                                          "}\n";
        std::vector<EffectParseIssue> issues;
        const EffectFile file = parseEffectFile(text, &issues);
        ASSERT_EQ(file.mPrimitives.size(), 2u);
        EXPECT_EQ(file.mPrimitives[0].mType, PrimitiveType::Unsupported);
        EXPECT_EQ(file.mPrimitives[0].mTypeName, "Light");
        EXPECT_EQ(file.mPrimitives[1].mType, PrimitiveType::Particle);
        EXPECT_EQ(file.mPrimitives[1].mLife, (Range{ 20.f, 20.f })); // read after the skipped block
        EXPECT_EQ(issues.size(), 3u); // Light, bounce, wobble
        EXPECT_EQ(issues[1].mLine, 8u);
    }

    TEST(JediwindEffectFile, interpolationFactors)
    {
        EXPECT_EQ(interpolationFactor(Interpolation::Constant, 0.f, 0.7f), 0.f);
        EXPECT_FLOAT_EQ(interpolationFactor(Interpolation::Linear, 0.f, 0.25f), 0.25f);
        EXPECT_EQ(interpolationFactor(Interpolation::NonLinear, 60.f, 0.5f), 0.f);
        EXPECT_FLOAT_EQ(interpolationFactor(Interpolation::NonLinear, 60.f, 0.8f), 0.5f);
        EXPECT_FLOAT_EQ(interpolationFactor(Interpolation::Linear, 0.f, 2.f), 1.f);
    }

    TEST(JediwindEffectInstance, burstsLivesAndDies)
    {
        const EffectFile file = builtinClashEffect();
        unsigned texturesAsked = 0;
        const EffectTextureLoader loader = [&](std::string_view) -> osg::ref_ptr<osg::Texture2D> {
            ++texturesAsked;
            return nullptr;
        };
        EffectInstance effect(file, loader, osg::Vec3f(0, 0, 1), 2.15f, 7);
        EXPECT_EQ(texturesAsked, 0u); // the built-in effect names no textures
        ASSERT_EQ(effect.getNode()->getNumChildren(), 2u);
        EXPECT_GE(effect.getLiveParticleCount(), 15u); // one flare and at least fourteen sparks

        const auto vertexCount = [&](unsigned child) {
            const auto* geometry = effect.getNode()->getChild(child)->asGeometry();
            return geometry->getVertexArray()->getNumElements();
        };
        EXPECT_EQ(vertexCount(0), 18u); // flare: three crossed quads
        EXPECT_GT(vertexCount(1), 0u);

        // Sparks fly outwards from the contact point.
        EXPECT_TRUE(effect.update(0.1f));
        const osg::BoundingSphere bound = effect.getNode()->getChild(1)->asGeometry()->getBound();
        EXPECT_GT(bound.radius(), 20.f);

        // Nothing lives past the longest life (0.4 s).
        EXPECT_FALSE(effect.update(0.35f));
        EXPECT_EQ(effect.getLiveParticleCount(), 0u);
        EXPECT_EQ(vertexCount(0), 0u);
        EXPECT_EQ(vertexCount(1), 0u);
    }

    TEST(JediwindEffectInstance, delayedParticlesWaitAndGravityPullsAlongTheAxis)
    {
        EffectFile file;
        Primitive ember;
        ember.mType = PrimitiveType::Particle;
        ember.mLife = { 1000.f, 1000.f };
        ember.mDelay = { 100.f, 100.f };
        ember.mGravity = { -100.f, -100.f };
        file.mPrimitives.push_back(ember);

        EffectInstance effect(file, [](std::string_view) { return nullptr; }, osg::Vec3f(0, 0, 1), 1.f, 1);
        const auto* geometry = effect.getNode()->getChild(0)->asGeometry();
        EXPECT_EQ(geometry->getVertexArray()->getNumElements(), 0u); // not yet shown
        EXPECT_TRUE(effect.update(0.05f));
        EXPECT_EQ(geometry->getVertexArray()->getNumElements(), 0u);
        EXPECT_TRUE(effect.update(0.55f)); // 0.5 s after appearing
        const osg::BoundingSphere bound = geometry->getBound();
        EXPECT_GT(bound.radius(), 0.f);
        EXPECT_LT(bound.center().z(), -10.f); // fell along -x of the effect (world -Z)
        EXPECT_NEAR(bound.center().x(), 0.f, 1e-3f);
    }

    TEST(JediwindEffectInstance, cinematicClashLayer)
    {
        const EffectFile weak = cinematicClashEffect(osg::Vec3f(0, 0, 1), osg::Vec3f(1, 0, 0), 1.f);
        const EffectFile strong = cinematicClashEffect(osg::Vec3f(0, 0, 1), osg::Vec3f(1, 0, 0), 1.35f);
        ASSERT_EQ(weak.mPrimitives.size(), 6u); // core, flash, shock, sparks, crackle, embers
        EXPECT_GT(strong.mPrimitives[3].mCount.mMin, weak.mPrimitives[3].mCount.mMin);
        EXPECT_LT(weak.mPrimitives[3].mGravity.mMin, 0.f); // the sparks arc down
        EXPECT_LT(weak.mPrimitives[5].mGravity.mMin, 0.f); // the embers fall
        // The flash is the blades' mixed colour, lifted toward white.
        const osg::Vec3f flash = weak.mPrimitives[1].mRgb.mStart.mMin;
        EXPECT_GT(flash.x(), 0.3f);
        EXPECT_GT(flash.z(), 0.3f);
        EXPECT_LT(flash.y(), flash.x());

        const EffectTextureLoader loader = [](std::string_view) -> osg::ref_ptr<osg::Texture2D> { return nullptr; };
        EffectInstance effect(strong, loader, osg::Vec3f(0, 0, 1), 2.15f, 11);
        EXPECT_GE(effect.getLiveParticleCount(), 50u);
        EXPECT_TRUE(effect.update(0.5f)); // embers outlive the flash
        for (int i = 0; i < 20; ++i)
            effect.update(0.1f);
        EXPECT_FALSE(effect.update(0.1f));
    }

    TEST(JediwindEffectInstance, saberCutsFlashHotterAndThrowMoreOffArmour)
    {
        const osg::Vec3f green(0.2f, 1.f, 0.3f);
        const EffectTextureLoader loader = [](std::string_view) -> osg::ref_ptr<osg::Texture2D> { return nullptr; };
        const auto particles = [&](const EffectFile& file) {
            return EffectInstance(file, loader, osg::Vec3f(1, 0, 0), 2.15f, 5).getLiveParticleCount();
        };
        const EffectFile flesh = saberCutPlasmaEffect(CutSurface::Flesh, green);
        const EffectFile armor = saberCutPlasmaEffect(CutSurface::Armor, green);
        ASSERT_EQ(flesh.mPrimitives.size(), 4u); // core, bloom, boil, jets
        // Flesh blooms orange, armour nearer white.
        EXPECT_LT(flesh.mPrimitives[1].mRgb.mStart.mMin.z(), armor.mPrimitives[1].mRgb.mStart.mMin.z());
        EXPECT_GT(flesh.mPrimitives[1].mRgb.mStart.mMin.x(), 0.6f);
        EXPECT_GT(particles(armor), particles(flesh));
        EXPECT_GT(particles(saberCutSparksEffect(CutSurface::Armor)), 2 * particles(saberCutSparksEffect(CutSurface::Flesh)));

        // The plasma is a flash: gone within half a second.
        EffectInstance effect(armor, loader, osg::Vec3f(1, 0, 0), 2.15f, 5);
        EXPECT_TRUE(effect.update(0.1f));
        for (int i = 0; i < 4; ++i)
            effect.update(0.1f);
        EXPECT_FALSE(effect.update(0.1f));
    }

    TEST(JediwindForceEffects, readsWhatForceEffectsAddAndDrawsItOnlyInFull)
    {
        const EffectFile file = parseEffectFile("Particle\n{\nflags useAlpha\nlife 1000\norigin 10 0 0\n"
                                                "rotation 90\nrotationDelta -30 30\nacceleration 1 2 3\n"
                                                "alpha\n{\nstart 0\nend 1\nparm 1\nflags linear wave\n}\n"
                                                "size\n{\nstart 4\n}\n}\n");
        ASSERT_EQ(file.mPrimitives.size(), 1u);
        const Primitive& puff = file.mPrimitives[0];
        EXPECT_TRUE(puff.mUseAlpha);
        EXPECT_TRUE(puff.mAlpha.mWave);
        EXPECT_EQ(puff.mRotation, (Range{ 90.f, 90.f }));
        EXPECT_EQ(puff.mRotationDelta, (Range{ -30.f, 30.f }));
        EXPECT_EQ(puff.mAcceleration.mMin, osg::Vec3f(1, 2, 3));

        const auto loader = [](std::string_view) { return osg::ref_ptr<osg::Texture2D>(); };
        const auto halfway = [&](EffectDetail detail) {
            EffectInstance effect(file, loader, osg::Vec3f(0, 0, 1), 1.f, 3, detail);
            effect.setView(osg::Vec3f(0, 1, 0), osg::Vec3f(0, 0, 1));
            effect.update(0.5f);
            return osg::ref_ptr<osg::Geometry>(effect.getNode()->getChild(0)->asGeometry());
        };
        // In full: one sprite across the view, at its origin; plain: three, about the node.
        const auto full = halfway(EffectDetail::Full);
        EXPECT_EQ(full->getVertexArray()->getNumElements(), 6u);
        EXPECT_NEAR(full->getBoundingBox().center().z(), 10.3f, 0.2f); // the origin, and half a second's push
        EXPECT_NEAR(full->getBoundingBox().xMax(), full->getBoundingBox().xMin(), 0.01f);
        const auto plain = halfway(EffectDetail::Plain);
        EXPECT_EQ(plain->getVertexArray()->getNumElements(), 18u);
        EXPECT_NEAR(plain->getBoundingBox().center().z(), 0.f, 0.01f);
    }

    TEST(JediwindForceEffects, wavesSwellAndFade)
    {
        EXPECT_NEAR(waveFactor(1.f, 0.f), 0.f, 1e-5f);
        EXPECT_NEAR(waveFactor(1.f, 0.5f), 1.f, 1e-5f);
        EXPECT_NEAR(waveFactor(1.f, 1.f), 0.f, 1e-5f);
        EXPECT_NEAR(waveFactor(2.f, 0.5f), 0.f, 1e-5f);
        EXPECT_NEAR(waveFactor(0.f, 0.5f), 1.f, 1e-5f);
    }

    TEST(JediwindForceEffects, healMistIsSoftAndBlue)
    {
        const EffectFile mist = forceHealMistEffect();
        ASSERT_FALSE(mist.mPrimitives.empty());
        for (const Primitive& puff : mist.mPrimitives)
        {
            for (const VecRange* colour : { &puff.mRgb.mStart, &puff.mRgb.mEnd })
                for (const osg::Vec3f& rgb : { colour->mMin, colour->mMax })
                {
                    EXPECT_GT(rgb.z(), rgb.y());
                    EXPECT_GT(rgb.y(), rgb.x());
                }
            EXPECT_LE(puff.mAlpha.mEnd.mMax, 0.45f); // faint: many overlap
            EXPECT_TRUE(puff.mAlpha.mWave); // comes and goes without a pop
        }
    }

    TEST(JediwindForceEffects, shadersGiveTheirImages)
    {
        EffectFile file;
        file.mPrimitives.resize(1);
        file.mPrimitives[0].mShaders = { "gfx/effects/puffdark", "gfx/effects/forcepush", "gfx/effects/snowpuff2" };
        resolveForceShaders(file);
        EXPECT_EQ(file.mPrimitives[0].mShaders,
            (std::vector<std::string>{ "gfx/effects/darkpuff", "gfx/effects/snowpuff2", "gfx/effects/snowpuff2" }));
    }

    TEST(JediwindForceShell, coloursAndFades)
    {
        const osg::Vec3f protect = forceShellColour(ForceShellKind::Protect);
        EXPECT_GT(protect.y(), protect.x() + protect.z());
        const osg::Vec3f absorb = forceShellColour(ForceShellKind::Absorb);
        EXPECT_GT(absorb.z(), absorb.x() + absorb.y());
        const osg::Vec3f rage = forceShellColour(ForceShellKind::Rage);
        EXPECT_GT(rage.x(), rage.y() + rage.z());
        EXPECT_GT(advanceForceShell(0.f, true, 0.1f), 0.f);
        EXPECT_EQ(advanceForceShell(0.9f, true, 1.f), 1.f);
        EXPECT_GT(advanceForceShell(1.f, false, 0.1f), 0.f);
        EXPECT_EQ(advanceForceShell(1.f, false, 1.f), 0.f);

        osg::ref_ptr<ForceShell> shell = new ForceShell(new osg::Program, nullptr, nullptr, 0, {});
        EXPECT_FALSE(shell->update(0.1f));
        shell->set(ForceShellKind::Rage, true);
        EXPECT_TRUE(shell->update(0.3f));
        shell->set(ForceShellKind::Rage, false);
        EXPECT_TRUE(shell->update(0.3f)); // still fading
        EXPECT_FALSE(shell->update(0.3f));
    }

    TEST(JediwindAfterimage, copiesTheBodyWhereItIsAndFades)
    {
        osg::ref_ptr<osg::Geometry> skin = new osg::Geometry;
        skin->setVertexArray(new osg::Vec3Array(3));
        osg::ref_ptr<osg::MatrixTransform> body = new osg::MatrixTransform(osg::Matrix::translate(5, 0, 0));
        body->addChild(skin);
        osg::ref_ptr<osg::Group> blade = new osg::Group;
        blade->setName("Jediwind Blade");
        blade->addChild(new osg::Geometry(*skin));
        body->addChild(blade);
        osg::ref_ptr<osg::Geometry> effect = new osg::Geometry(*skin);
        effect->setNodeMask(2);
        body->addChild(effect);

        const osg::ref_ptr<osg::Group> copy = copyPosedBody(*body, osg::Matrixf::translate(0, 7, 0), 2);
        ASSERT_EQ(copy->getNumChildren(), 1u); // neither the blade nor the effect
        const osg::MatrixTransform* place = copy->getChild(0)->asTransform()->asMatrixTransform();
        EXPECT_EQ(place->getMatrix().getTrans(), osg::Vec3d(5, 7, 0));

        Afterimage image(copy, 0.4f);
        EXPECT_TRUE(image.update(0.2f));
        EXPECT_LT(afterimageAlpha(0.5f), afterimageAlpha(0.f));
        EXPECT_EQ(afterimageAlpha(1.f), 0.f);
        EXPECT_FALSE(image.update(0.3f));
    }
}
