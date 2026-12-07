#include "fixtures.hpp"

#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/glmheader.hpp>

#include <gtest/gtest.h>

#include <cmath>

namespace
{
    using namespace JediwindTest;
    using Jediwind::BinaryView;
    using Jediwind::FormatError;
    using Jediwind::Ghoul2::BoneTransform;
    using Jediwind::Ghoul2::GlaFile;
    using Jediwind::Ghoul2::Matrix3x4;

    constexpr float sQuantTolerance = 2e-3f;

    std::shared_ptr<const GlaFile> parse(const std::vector<char>& bytes)
    {
        return GlaFile::parse(BinaryView(bytes.data(), bytes.size()), "test.gla");
    }

    BoneTransform rotationAbout(const osg::Vec3f& axis, double radians, const osg::Vec3f& translation = {})
    {
        BoneTransform t;
        t.mRotation.makeRotate(radians, axis);
        t.mTranslation = translation;
        return t;
    }

    /// Three bones. Like retail _humanoid.gla, a parent ("face") has a
    /// higher index than its child ("jaw").
    GlaBuilder makeSkeleton()
    {
        GlaBuilder b;
        b.mBones = { { "model_root", -1, { 0, 0, 0 } }, { "jaw", 2, { 0, -1, 60 } }, { "face", 0, { 0, 0, 59 } } };
        const BoneTransform identity;
        b.mFrames.push_back({ identity, identity, identity });
        // Stored transforms are relative to the parent's (composed down the hierarchy).
        // Frame 1: whole body rotated 90 degrees about Z and moved +10 on X (root only).
        const BoneTransform turned = rotationAbout({ 0, 0, 1 }, osg::PI_2, { 10, 0, 0 });
        b.mFrames.push_back({ turned, identity, identity });
        // Frame 2: only the face turns; the jaw (its child) stores no change of its own.
        b.mFrames.push_back({ identity, identity, rotationAbout({ 0, 0, 1 }, osg::PI_2, { 0, 0, 0 }) });
        return b;
    }

    void expectNear(const osg::Vec3f& actual, const osg::Vec3f& expected, float tolerance)
    {
        EXPECT_NEAR(actual.x(), expected.x(), tolerance);
        EXPECT_NEAR(actual.y(), expected.y(), tolerance);
        EXPECT_NEAR(actual.z(), expected.z(), tolerance);
    }

    TEST(JediwindGla, parsesSkeletonWithOutOfOrderParents)
    {
        const auto gla = parse(makeSkeleton().build());
        ASSERT_EQ(gla->getBoneCount(), 3u);
        EXPECT_EQ(gla->getFrameCount(), 3u);
        EXPECT_EQ(gla->getInternalName(), "models/test/skeleton");
        EXPECT_FLOAT_EQ(gla->getScale(), 0.64f);
        EXPECT_EQ(gla->getBones()[1].mParent, 2);
        EXPECT_EQ(gla->getBones()[2].mChildren, std::vector<int>{ 1 });
        EXPECT_EQ(gla->findBone("FACE"), 2);
        EXPECT_FALSE(gla->findBone("tail"));
        EXPECT_LT(gla->getStats().mMaxBasePoseInverseError, 1e-5);
    }

    TEST(JediwindGla, decodesQuantisedTransforms)
    {
        const auto gla = parse(makeSkeleton().build());
        const BoneTransform& t = gla->getSkinTransform(1, 0);
        const osg::Vec3f rotated = t.mRotation * osg::Vec3f(1, 0, 0);
        expectNear(rotated, { 0, 1, 0 }, sQuantTolerance);
        expectNear(t.mTranslation, { 10, 0, 0 }, 1.f / 64.f);
        EXPECT_LT(gla->getStats().mMaxQuaternionNormError, 1e-3);
    }

    TEST(JediwindGla, skinTransformTimesBasePoseGivesAnimatedJoint)
    {
        const auto gla = parse(makeSkeleton().build());
        std::vector<BoneTransform> skin(3);
        std::vector<Matrix3x4> model(3);
        gla->sampleSkin(1, 1, 0.f, skin);
        gla->toModelSpace(skin, model);
        // Bind position (0,-1,60) rotated 90 deg about Z -> (1,0,60), then +10 X.
        expectNear(model[1].translation(), { 11, 0, 60 }, 0.05f);
    }

    // Retail regression: read as absolute, retail limbs barely moved (a run cycle
    // swung the thigh 0.3 deg); a child must inherit its parent's motion.
    TEST(JediwindGla, childInheritsParentTransform)
    {
        const auto gla = parse(makeSkeleton().build());
        std::vector<BoneTransform> skin(3);
        std::vector<Matrix3x4> model(3);
        gla->sampleSkin(2, 2, 0.f, skin);
        gla->toModelSpace(skin, model);
        expectNear(model[1].translation(), { 1, 0, 60 }, 0.05f);
        expectNear(model[0].translation(), { 0, 0, 0 }, 0.05f);
    }

    TEST(JediwindGla, localSpaceIsParentRelative)
    {
        const auto gla = parse(makeSkeleton().build());
        std::vector<BoneTransform> skin(3);
        std::vector<Matrix3x4> model(3), local(3);
        for (std::size_t frame : { 0u, 1u })
        {
            gla->sampleSkin(frame, frame, 0.f, skin);
            gla->toModelSpace(skin, model);
            gla->toLocalSpace(model, local);
            // Rigid whole-body motion leaves the jaw's offset from the face unchanged.
            expectNear(local[1].translation(), { 0, -1, 1 }, 0.05f);
        }
    }

    TEST(JediwindGla, interpolatesAlongShortestArc)
    {
        const auto gla = parse(makeSkeleton().build());
        std::vector<BoneTransform> skin(3);
        gla->sampleSkin(0, 1, 0.5f, skin);
        const osg::Vec3f half = skin[0].mRotation * osg::Vec3f(1, 0, 0);
        const float s = std::sqrt(0.5f);
        expectNear(half, { s, s, 0 }, sQuantTolerance);
        expectNear(skin[0].mTranslation, { 5, 0, 0 }, 1.f / 64.f);
    }

    TEST(JediwindGla, interpolationHandlesNegatedQuaternions)
    {
        BoneTransform a = rotationAbout({ 0, 0, 1 }, 0.1);
        BoneTransform b = rotationAbout({ 0, 0, 1 }, 0.3);
        b.mRotation = osg::Quat(-b.mRotation.x(), -b.mRotation.y(), -b.mRotation.z(), -b.mRotation.w());
        const BoneTransform mid = BoneTransform::interpolate(a, b, 0.5f);
        double angle;
        osg::Vec3d axis;
        mid.mRotation.getRotate(angle, axis);
        EXPECT_NEAR(std::abs(angle), 0.2, 1e-4);
    }

    TEST(JediwindGla, matrixRoundTripsThroughOsg)
    {
        const Matrix3x4 m = rotationAbout({ 1, 2, 3 }, 0.7, { 4, 5, 6 }).toMatrix();
        const osg::Vec3f p(1, -2, 3);
        expectNear(p * m.toOsg(), m.transformPoint(p), 1e-4f);
        const Matrix3x4 back = Matrix3x4::fromOsg(m.toOsg());
        for (std::size_t i = 0; i < 12; ++i)
            EXPECT_NEAR(back.mValues[i], m.mValues[i], 1e-6f);
        expectNear((m * m.inverse()).transformPoint(p), p, 1e-4f);
    }

    TEST(JediwindGla, rejectsMalformedFiles)
    {
        const std::vector<char> good = makeSkeleton().build();

        auto badIdent = good;
        badIdent[0] = 'X';
        EXPECT_THROW(parse(badIdent), FormatError);

        auto badVersion = good;
        patch32(badVersion, 4, 5);
        EXPECT_THROW(parse(badVersion), FormatError);

        auto truncated = good;
        truncated.resize(good.size() / 2);
        EXPECT_THROW(parse(truncated), FormatError);

        auto hugeBones = good;
        patch32(hugeBones, 84, 0x7FFFFFFF);
        EXPECT_THROW(parse(hugeBones), FormatError);

        auto negativeFrames = good;
        patch32(negativeFrames, 76, 0xFFFFFFFFu);
        EXPECT_THROW(parse(negativeFrames), FormatError);

        // Point the first frame index at a pool entry that does not exist.
        auto badIndex = good;
        const std::size_t ofsFrames = BinaryView(good.data(), good.size()).u32(80);
        badIndex[ofsFrames] = static_cast<char>(0xFF);
        badIndex[ofsFrames + 1] = static_cast<char>(0xFF);
        badIndex[ofsFrames + 2] = static_cast<char>(0x7F);
        EXPECT_THROW(parse(badIndex), FormatError);
    }

    TEST(JediwindGla, rejectsHierarchyCycles)
    {
        GlaBuilder b = makeSkeleton();
        b.mBones[0].mParent = 2; // root -> face -> root
        EXPECT_THROW(parse(b.build()), FormatError);
    }

    TEST(JediwindGlm, resolvesSharedSkeletonFromHeaderNotFromLocation)
    {
        using Jediwind::Ghoul2::resolveGlaReference;
        EXPECT_EQ(resolveGlaReference("models/players/_humanoid/_humanoid", "jediacademy/"),
            "jediacademy/models/players/_humanoid/_humanoid.gla");
        EXPECT_EQ(resolveGlaReference("Models\\Players\\ATST\\atst.gla", "jediacademy"),
            "jediacademy/models/players/atst/atst.gla");
        EXPECT_FALSE(resolveGlaReference("*default", "jediacademy/"));
        EXPECT_FALSE(resolveGlaReference("", "jediacademy/"));
    }

    TEST(JediwindGlm, parsesHeaderFields)
    {
        std::vector<char> glm;
        put32(glm, 0x4D474C32);
        put32(glm, 6);
        putFixed(glm, "models/weapons2/saber_1/saber_1", 64);
        putFixed(glm, "*default", 64);
        put32(glm, 0); // animIndex
        put32(glm, 1); // numBones
        put32(glm, 1); // numLODs
        put32(glm, 164); // ofsLODs
        put32(glm, 2); // numSurfaces
        put32(glm, 164); // ofsSurfHierarchy
        put32(glm, 164); // ofsEnd
        const auto header = Jediwind::Ghoul2::GlmHeader::parse(BinaryView(glm.data(), glm.size()), "saber_1.glm");
        EXPECT_EQ(header.mAnimName, "*default");
        EXPECT_EQ(header.mBoneCount, 1);
        EXPECT_EQ(header.mSurfaceCount, 2);

        patch32(glm, 160, 4096);
        EXPECT_THROW(Jediwind::Ghoul2::GlmHeader::parse(BinaryView(glm.data(), glm.size()), "x"), FormatError);
    }
}
