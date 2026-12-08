#include "fixtures.hpp"

#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/jediwind/ghoul2/glmscene.hpp>
#include <components/jediwind/ghoul2/glmskin.hpp>

#include <osg/Geometry>

#include <gtest/gtest.h>

namespace
{
    using namespace JediwindTest;
    using Jediwind::BinaryView;
    using Jediwind::FormatError;
    using Jediwind::Ghoul2::GlmFile;

    struct SurfaceSpec
    {
        std::string mName;
        std::uint32_t mFlags = 0;
        std::string mShader;
        int mParent = -1;
        std::vector<int> mChildren;
        std::vector<osg::Vec3f> mPositions;
        std::vector<std::array<int, 3>> mTriangles;
    };

    /// Writes a version 6 GLM in the layout documented in formats.md: header,
    /// hierarchy offset table and entries, then one LOD with its own offset
    /// table and surfaces (header, triangles, vertices, texture coordinates,
    /// bone references).
    std::vector<char> buildGlm(const std::vector<SurfaceSpec>& surfaces, std::size_t lods = 1)
    {
        std::vector<char> out;
        put32(out, 0x4D474C32);
        put32(out, 6);
        putFixed(out, "models/test/hilt.glm", 64);
        putFixed(out, "*default", 64);
        put32(out, 0); // animIndex
        put32(out, 1); // numBones
        put32(out, static_cast<std::uint32_t>(lods));
        put32(out, 0); // ofsLODs, patched
        put32(out, static_cast<std::uint32_t>(surfaces.size()));
        put32(out, 0); // ofsSurfHierarchy, patched
        put32(out, 0); // ofsEnd, patched

        const std::size_t table = out.size();
        for (std::size_t s = 0; s < surfaces.size(); ++s)
            put32(out, 0);
        for (std::size_t s = 0; s < surfaces.size(); ++s)
        {
            patch32(out, table + 4 * s, static_cast<std::uint32_t>(out.size() - table));
            if (s == 0)
                patch32(out, 156, static_cast<std::uint32_t>(out.size()));
            const SurfaceSpec& spec = surfaces[s];
            putFixed(out, spec.mName, 64);
            put32(out, spec.mFlags);
            putFixed(out, spec.mShader, 64);
            put32(out, 0); // shader index
            put32(out, static_cast<std::uint32_t>(spec.mParent));
            put32(out, static_cast<std::uint32_t>(spec.mChildren.size()));
            for (int child : spec.mChildren)
                put32(out, static_cast<std::uint32_t>(child));
        }

        patch32(out, 148, static_cast<std::uint32_t>(out.size()));
        for (std::size_t l = 0; l < lods; ++l)
        {
            const std::size_t lod = out.size();
            put32(out, 0); // LOD end, patched
            const std::size_t offsets = out.size();
            for (std::size_t s = 0; s < surfaces.size(); ++s)
                put32(out, 0);
            for (std::size_t s = 0; s < surfaces.size(); ++s)
            {
                const SurfaceSpec& spec = surfaces[s];
                const std::size_t surface = out.size();
                patch32(out, offsets + 4 * s, static_cast<std::uint32_t>(surface - offsets));
                put32(out, 0); // ident
                put32(out, static_cast<std::uint32_t>(s));
                put32(out, static_cast<std::uint32_t>(-static_cast<int>(surface)));
                put32(out, static_cast<std::uint32_t>(spec.mPositions.size()));
                put32(out, 0); // ofsVerts, patched
                put32(out, static_cast<std::uint32_t>(spec.mTriangles.size()));
                put32(out, 40); // triangles follow the header
                put32(out, 1); // one bone reference
                put32(out, 0); // ofsBoneReferences, patched
                put32(out, 0); // ofsEnd, patched
                for (const auto& t : spec.mTriangles)
                    for (int i : t)
                        put32(out, static_cast<std::uint32_t>(i));
                patch32(out, surface + 16, static_cast<std::uint32_t>(out.size() - surface));
                for (std::size_t v = 0; v < spec.mPositions.size(); ++v)
                {
                    putF(out, 0);
                    putF(out, 0);
                    putF(out, 1); // normal
                    putF(out, spec.mPositions[v].x());
                    putF(out, spec.mPositions[v].y());
                    putF(out, spec.mPositions[v].z());
                    put32(out, 0x00300000); // packed bone slots as seen in retail hilts
                    put32(out, 0x000000ff); // full weight on slot 0
                }
                for (std::size_t v = 0; v < spec.mPositions.size(); ++v)
                {
                    putF(out, 0.25f * static_cast<float>(v));
                    putF(out, 0.5f);
                }
                patch32(out, surface + 32, static_cast<std::uint32_t>(out.size() - surface));
                put32(out, 0);
                patch32(out, surface + 36, static_cast<std::uint32_t>(out.size() - surface));
            }
            patch32(out, lod, static_cast<std::uint32_t>(out.size() - lod));
        }
        patch32(out, 160, static_cast<std::uint32_t>(out.size()));
        return out;
    }

    std::vector<SurfaceSpec> hilt()
    {
        SurfaceSpec body{ "w_saber", 0, "models/test/hilt.tga", -1, { 1 },
            { { 0, 0, -5 }, { 1, 0, -5 }, { 0, 1, 5 }, { 1, 1, 5 } }, { { { 0, 1, 2 } }, { { 1, 3, 2 } } } };
        // Tag triangle as in retail hilts: first -> third is one unit along the blade.
        SurfaceSpec blade{ "*blade1", 1, "[NoMaterial]", 0, {}, { { 0, 0, 4 }, { 2, 0, 5 }, { 0, 0, 5 } },
            { { { 0, 1, 2 } } } };
        return { body, blade };
    }

    GlmFile parse(const std::vector<char>& bytes)
    {
        return GlmFile::parse(BinaryView(bytes.data(), bytes.size()), "hilt.glm");
    }

    TEST(JediwindGlmFile, decodesHierarchyAndGeometry)
    {
        const GlmFile glm = parse(buildGlm(hilt(), 2));
        ASSERT_EQ(glm.getSurfaceInfo().size(), 2u);
        ASSERT_EQ(glm.getLods().size(), 2u);
        const auto& body = glm.getSurfaceInfo()[0];
        EXPECT_EQ(body.mName, "w_saber");
        EXPECT_EQ(body.mShader, "models/test/hilt.tga");
        EXPECT_EQ(body.mParent, -1);
        EXPECT_EQ(body.mChildren, std::vector<int>{ 1 });
        EXPECT_FALSE(body.isTag());
        EXPECT_TRUE(glm.getSurfaceInfo()[1].isTag());
        EXPECT_EQ(glm.getSurfaceInfo()[1].mParent, 0);

        const auto& geometry = glm.getLods()[1].mSurfaces[0];
        ASSERT_EQ(geometry.mVertices.size(), 4u);
        ASSERT_EQ(geometry.mTriangles.size(), 2u);
        EXPECT_EQ(geometry.mTriangles[1], (std::array<int, 3>{ 1, 3, 2 }));
        EXPECT_EQ(geometry.mVertices[3].mPosition, osg::Vec3f(1, 1, 5));
        EXPECT_EQ(geometry.mVertices[3].mNormal, osg::Vec3f(0, 0, 1));
        EXPECT_EQ(geometry.mVertices[3].mTexCoord, osg::Vec2f(0.75f, 0.5f));
        EXPECT_EQ(geometry.mVertices[3].mWeights[0], 255);
        EXPECT_EQ(geometry.mBoneReferences, std::vector<int>{ 0 });
        EXPECT_EQ(glm.findSurface("*BLADE1"), 1);
        EXPECT_EQ(glm.findSurface("*blade2"), -1);
    }

    TEST(JediwindGlmFile, tagGivesBladeOriginAndDirection)
    {
        const GlmFile glm = parse(buildGlm(hilt()));
        const auto tag = glm.getTag(glm.findSurface("*blade1"));
        EXPECT_EQ(tag.mOrigin, osg::Vec3f(0, 0, 4));
        EXPECT_NEAR(tag.mAxis.z(), 1.f, 1e-6f);
        EXPECT_NEAR(tag.mAxis.length(), 1.f, 1e-6f);
        EXPECT_THROW(glm.getTag(0), std::invalid_argument);
        EXPECT_THROW(glm.getTag(7), std::invalid_argument);
    }

    TEST(JediwindGlmFile, rejectsMalformedGeometry)
    {
        auto badIndex = hilt();
        badIndex[0].mTriangles[0][2] = 9;
        EXPECT_THROW(parse(buildGlm(badIndex)), FormatError);

        auto badChild = hilt();
        badChild[0].mChildren = { 5 };
        EXPECT_THROW(parse(buildGlm(badChild)), FormatError);

        auto truncated = buildGlm(hilt());
        truncated.resize(truncated.size() - 40);
        EXPECT_THROW(parse(truncated), FormatError);

        // Surfaces stored in each other's slots (offsets share the table base).
        auto swapped = buildGlm(hilt());
        const std::size_t lod = static_cast<std::size_t>(*reinterpret_cast<const std::int32_t*>(swapped.data() + 148));
        const std::int32_t first = *reinterpret_cast<const std::int32_t*>(swapped.data() + lod + 4);
        const std::int32_t second = *reinterpret_cast<const std::int32_t*>(swapped.data() + lod + 8);
        patch32(swapped, lod + 4, static_cast<std::uint32_t>(second));
        patch32(swapped, lod + 8, static_cast<std::uint32_t>(first));
        EXPECT_THROW(parse(swapped), FormatError);
    }

    // Bone influences, words taken from retail Kyle: four 5-bit slots, then
    // the two high bits of each 10-bit weight, the count - 1 in the top two
    // bits; the last weight is what the others leave (they sum to 1023).
    TEST(JediwindGlmSkin, decodesPackedInfluences)
    {
        using Jediwind::Ghoul2::decodeInfluences;
        Jediwind::Ghoul2::GlmVertex vertex;
        vertex.mPackedBones = 0x403000a6;
        vertex.mWeights = { 50, 205, 0, 0 };
        auto influences = decodeInfluences(vertex);
        ASSERT_EQ(influences.mCount, 2);
        EXPECT_EQ(influences.mSlots[0], 6);
        EXPECT_EQ(influences.mSlots[1], 5);
        EXPECT_FLOAT_EQ(influences.mWeights[0], 818.f / 1023.f);
        EXPECT_FLOAT_EQ(influences.mWeights[1], 205.f / 1023.f);

        vertex.mPackedBones = 0x80301020;
        vertex.mWeights = { 71, 92, 92, 0 };
        influences = decodeInfluences(vertex);
        ASSERT_EQ(influences.mCount, 3);
        EXPECT_EQ(influences.mSlots[0], 0);
        EXPECT_EQ(influences.mSlots[1], 1);
        EXPECT_EQ(influences.mSlots[2], 4);
        EXPECT_FLOAT_EQ(influences.mWeights[0], 839.f / 1023.f);
        EXPECT_FLOAT_EQ(influences.mWeights[1], 92.f / 1023.f);
        EXPECT_NEAR(influences.mWeights[2], 92.f / 1023.f, 1e-6f);

        // A rigid hilt vertex: one bone, full weight.
        vertex.mPackedBones = 0x00300000;
        vertex.mWeights = { 255, 0, 0, 0 };
        influences = decodeInfluences(vertex);
        ASSERT_EQ(influences.mCount, 1);
        EXPECT_EQ(influences.mSlots[0], 0);
        EXPECT_FLOAT_EQ(influences.mWeights[0], 1.f);
    }

    TEST(JediwindGlmSkin, parsesSkinFiles)
    {
        const auto skin = Jediwind::Ghoul2::parseSkin(
            "Torso,models/a/torso.tga\r\nhips_cap_torso_off,*off\n\n  head , models/a/head \nno comma\n");
        ASSERT_EQ(skin.size(), 3u);
        EXPECT_EQ(skin.at("torso"), "models/a/torso.tga");
        EXPECT_EQ(skin.at("hips_cap_torso_off"), "*off");
        EXPECT_EQ(skin.at("head"), "models/a/head");
    }

    TEST(JediwindGlmScene, textureCandidatesTryEachExtension)
    {
        using Jediwind::Ghoul2::textureCandidates;
        EXPECT_EQ(textureCandidates("models/Weapons2/Saber/saber_1.tga", "jediacademy"),
            (std::vector<std::string>{ "jediacademy/models/weapons2/saber/saber_1.tga",
                "jediacademy/models/weapons2/saber/saber_1.jpg", "jediacademy/models/weapons2/saber/saber_1.png" }));
        EXPECT_EQ(textureCandidates("models/a/b", "").size(), 4u);
        EXPECT_TRUE(textureCandidates("[NoMaterial]", "jediacademy").empty());
        EXPECT_TRUE(textureCandidates("", "jediacademy").empty());
    }

    TEST(JediwindGlmScene, buildsOneGeometryPerDrawableSurface)
    {
        const GlmFile glm = parse(buildGlm(hilt()));
        std::vector<std::string> requested;
        const auto root = Jediwind::Ghoul2::buildRigidGlm(glm, 0, [&](std::string_view shader) {
            requested.emplace_back(shader);
            return osg::ref_ptr<osg::Texture2D>(new osg::Texture2D);
        });
        ASSERT_EQ(root->getNumChildren(), 1u); // the tag is skipped
        EXPECT_EQ(requested, std::vector<std::string>{ "models/test/hilt.tga" });
        const auto* geometry = dynamic_cast<const osg::Geometry*>(root->getChild(0));
        ASSERT_NE(geometry, nullptr);
        EXPECT_EQ(geometry->getName(), "w_saber");
        const auto* texCoords = static_cast<const osg::Vec2Array*>(geometry->getTexCoordArray(0));
        ASSERT_EQ(texCoords->size(), 4u);
        EXPECT_EQ((*texCoords)[3], osg::Vec2f(0.75f, 0.5f)); // V = 1 - 0.5
        ASSERT_NE(geometry->getStateSet(), nullptr);
        EXPECT_NE(geometry->getStateSet()->getTextureAttribute(0, osg::StateAttribute::TEXTURE), nullptr);
    }

    TEST(JediwindGlmScene, emitsTrianglesCounterClockwiseAgainstNormals)
    {
        // The builder's normals all point +Z; a triangle wound clockwise seen
        // from +Z must come out reversed, one already counter-clockwise kept.
        auto clockwise = hilt();
        clockwise[0].mPositions = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
        clockwise[0].mTriangles = { { { 0, 2, 1 } } };
        const GlmFile cw = parse(buildGlm(clockwise));
        EXPECT_TRUE(Jediwind::Ghoul2::trianglesAreClockwise(cw, 0));
        const auto root = Jediwind::Ghoul2::buildRigidGlm(cw, 0, {});
        const auto* geometry = static_cast<const osg::Geometry*>(root->getChild(0));
        const auto* elements = static_cast<const osg::DrawElementsUInt*>(geometry->getPrimitiveSet(0));
        EXPECT_EQ(std::vector<unsigned>(elements->begin(), elements->end()), (std::vector<unsigned>{ 0, 1, 2 }));
        EXPECT_EQ(geometry->getStateSet(), nullptr);

        auto ccw = clockwise;
        ccw[0].mTriangles = { { { 0, 1, 2 } } };
        EXPECT_FALSE(Jediwind::Ghoul2::trianglesAreClockwise(parse(buildGlm(ccw)), 0));
    }
}
