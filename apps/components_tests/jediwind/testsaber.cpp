#include "fixtures.hpp"

#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/jediwind/saber/saberdefinition.hpp>
#include <components/jediwind/saber/saberloader.hpp>
#include <components/jediwind/saber/sabermodel.hpp>
#include <components/resource/scenemanager.hpp>

#include <osg/ComputeBoundsVisitor>
#include <osg/Geometry>
#include <osg/Material>
#include <osg/MatrixTransform>
#include <osg/Switch>
#include <osgUtil/UpdateVisitor>

#include <gtest/gtest.h>

#include <stdexcept>

namespace
{
    using namespace JediwindTest;
    using namespace Jediwind::Saber;

    constexpr std::string_view sSabers = R"(// header comment
/*
  block comment with { braces } and "quotes"
*/
single_1
{
	name		@MENUS_SINGLE_HILT1
	saberType	SABER_SINGLE
	saberModel	"models/weapons2/saber_1/saber_1.glm"
	soundLoop	"sound/weapons/saber/saberhum4.wav"  // trailing comment
	saberLength	40
	saberColor	random
}

Dual_1 {
	saberType SABER_STAFF
	numBlades 2
	saberLength 32
	saberLength2 28
	saberColor Green
	saberColor2 red
}
)";

    TEST(JediwindSaberDefinition, parsesBlocksCommentsAndQuotes)
    {
        std::vector<SaberParseIssue> issues;
        const auto sabers = parseSaberDefinitions(sSabers, &issues);
        EXPECT_TRUE(issues.empty()) << issues.front().mLine << ": " << issues.front().mMessage;
        ASSERT_EQ(sabers.size(), 2u);
        EXPECT_EQ(sabers[0].mName, "single_1");
        EXPECT_EQ(sabers[0].model(), "models/weapons2/saber_1/saber_1.glm");
        EXPECT_EQ(sabers[0].type(), "SABER_SINGLE");
        EXPECT_EQ(sabers[0].soundLoop(), "sound/weapons/saber/saberhum4.wav");
        EXPECT_EQ(sabers[0].get("name"), "@MENUS_SINGLE_HILT1");
        EXPECT_EQ(sabers[0].bladeCount(), 1);
        EXPECT_FLOAT_EQ(sabers[0].bladeLength(0), 40.f);
        EXPECT_EQ(sabers[0].bladeColor(0), "random");

        EXPECT_EQ(sabers[1].mName, "dual_1");
        EXPECT_EQ(sabers[1].bladeCount(), 2);
        EXPECT_FLOAT_EQ(sabers[1].bladeLength(0), 32.f);
        EXPECT_FLOAT_EQ(sabers[1].bladeLength(1), 28.f);
        EXPECT_EQ(sabers[1].bladeColor(0), "green");
        EXPECT_EQ(sabers[1].bladeColor(1), "red");
    }

    TEST(JediwindSaberDefinition, defaultsAndBadInput)
    {
        std::vector<SaberParseIssue> issues;
        const auto sabers = parseSaberDefinitions("a\n{\n numBlades 20\n saberLength x\n}\n}\nb { c d\n", &issues);
        ASSERT_EQ(sabers.size(), 1u);
        EXPECT_EQ(sabers[0].bladeCount(), 8); // clamped
        EXPECT_FLOAT_EQ(sabers[0].bladeLength(3), 40.f); // unreadable length -> default
        EXPECT_FALSE(sabers[0].getFloat("missing"));
        EXPECT_EQ(issues.size(), 2u); // stray '}' and unclosed 'b'
        EXPECT_TRUE(parseSaberDefinitions("").empty());
    }

    TEST(JediwindSaberLoader, modelPathsAndCandidates)
    {
        const auto plain = parseSaberModelPath("meshes/jediwind/sabers/single_1.jwsaber");
        ASSERT_TRUE(plain);
        EXPECT_EQ(plain->mSaber, "single_1");
        EXPECT_EQ(plain->mColor, "");
        const auto coloured = parseSaberModelPath("meshes/jediwind/sabers/dual_2.green.jwsaber");
        ASSERT_TRUE(coloured);
        EXPECT_EQ(coloured->mSaber, "dual_2");
        EXPECT_EQ(coloured->mColor, "green");
        EXPECT_FALSE(coloured->mUnstable);
        const auto unstable = parseSaberModelPath("meshes/jediwind/sabers/single_1.red.unstable.jwsaber");
        ASSERT_TRUE(unstable);
        EXPECT_EQ(unstable->mSaber, "single_1");
        EXPECT_EQ(unstable->mColor, "red");
        EXPECT_TRUE(unstable->mUnstable);
        const auto uncoloured = parseSaberModelPath("meshes/jediwind/sabers/single_1.UNSTABLE.jwsaber");
        ASSERT_TRUE(uncoloured);
        EXPECT_EQ(uncoloured->mColor, "");
        EXPECT_TRUE(uncoloured->mUnstable);
        EXPECT_FALSE(parseSaberModelPath("meshes/jediwind/sabers/.unstable.jwsaber"));
        EXPECT_EQ(unstable->mArcColor, "");
        // An Unstable Prismsaber: blade and arcs each "rrggbb", or a void blade.
        const auto arcs = parseSaberModelPath("meshes/jediwind/sabers/single_4.ff8000.unstable-40E0D0.jwsaber");
        ASSERT_TRUE(arcs);
        EXPECT_EQ(arcs->mSaber, "single_4");
        EXPECT_EQ(arcs->mColor, "ff8000");
        EXPECT_TRUE(arcs->mUnstable);
        EXPECT_EQ(arcs->mArcColor, "40e0d0");
        const auto voidArcs = parseSaberModelPath("meshes/jediwind/sabers/single_4.void.unstable-ffffff.jwsaber");
        ASSERT_TRUE(voidArcs);
        EXPECT_EQ(voidArcs->mColor, "void");
        EXPECT_EQ(voidArcs->mArcColor, "ffffff");
        // Not an arc colour: left as part of the name, not unstable.
        const auto bad = parseSaberModelPath("meshes/jediwind/sabers/single_4.unstable-12345.jwsaber");
        ASSERT_TRUE(bad);
        EXPECT_FALSE(bad->mUnstable);
        EXPECT_EQ(bad->mColor, "unstable-12345");
        EXPECT_TRUE(isSaberModel("meshes/jediwind/sabers/single_1.red.unstable.jwsaber"));
        EXPECT_FALSE(parseSaberModelPath("meshes/w/w_longsword.nif"));
        for (const char* path : { "meshes/jediwind/sabers//b.jwsaber", "meshes/jediwind/sabers/a/.jwsaber",
                 "meshes/jediwind/sabers/a//b.jwsaber", "meshes/jediwind/sabers/a.b/c.jwsaber" })
            EXPECT_FALSE(parseSaberModelPath(path)) << path;
        EXPECT_FALSE(parseSaberModelPath("meshes/jediwind/sabers/.jwsaber"));

        // Any weapon record whose model names a saber definition is a lightsaber.
        EXPECT_TRUE(isSaberModel("meshes/jediwind/sabers/single_1.green.jwsaber"));
        EXPECT_TRUE(isSaberModel("jediwind\\sabers\\SINGLE_4.40E0D0.JWSABER"));
        EXPECT_FALSE(isSaberModel("w\\w_longsword.nif"));
        EXPECT_FALSE(isSaberModel(".jwsaber"));
        EXPECT_FALSE(isSaberModel(""));

        EXPECT_EQ(jediAcademyCandidates("sound/Weapons/saber/saberon.wav", { ".wav", ".mp3" }),
            (std::vector<std::string>{
                "jediacademy/sound/weapons/saber/saberon.wav", "jediacademy/sound/weapons/saber/saberon.mp3" }));
        EXPECT_TRUE(jediAcademyCandidates("", { ".wav" }).empty());
    }

    /// Hilt along +Z with one blade tag at z = 5, as in retail hilts.
    std::vector<char> hiltGlm()
    {
        std::vector<char> out;
        put32(out, 0x4D474C32);
        put32(out, 6);
        putFixed(out, "hilt", 64);
        putFixed(out, "*default", 64);
        put32(out, 0);
        put32(out, 1);
        put32(out, 1); // one LOD
        put32(out, 0); // ofsLODs
        put32(out, 2); // surfaces
        put32(out, 0); // first hierarchy entry
        put32(out, 0); // end
        const std::size_t table = out.size();
        put32(out, 0);
        put32(out, 0);
        const char* names[2] = { "w_hilt", "*blade1" };
        for (int s = 0; s < 2; ++s)
        {
            patch32(out, table + 4 * s, static_cast<std::uint32_t>(out.size() - table));
            if (s == 0)
                patch32(out, 156, static_cast<std::uint32_t>(out.size()));
            putFixed(out, names[s], 64);
            put32(out, s == 1 ? 1 : 0);
            putFixed(out, s == 1 ? "[NoMaterial]" : "models/hilt.tga", 64);
            put32(out, 0);
            put32(out, static_cast<std::uint32_t>(s == 1 ? 0 : -1));
            put32(out, s == 0 ? 1 : 0);
            if (s == 0)
                put32(out, 1);
        }
        patch32(out, 148, static_cast<std::uint32_t>(out.size()));
        const std::size_t lod = out.size();
        put32(out, 0);
        const std::size_t offsets = out.size();
        put32(out, 0);
        put32(out, 0);
        const std::vector<std::vector<osg::Vec3f>> positions{ { { 0, 0, -5 }, { 1, 0, -5 }, { 0, 1, 5 } },
            { { 0, 0, 5 }, { 2, 0, 6 }, { 0, 0, 6 } } };
        for (int s = 0; s < 2; ++s)
        {
            const std::size_t surface = out.size();
            patch32(out, offsets + 4 * s, static_cast<std::uint32_t>(surface - offsets));
            put32(out, 0);
            put32(out, static_cast<std::uint32_t>(s));
            put32(out, static_cast<std::uint32_t>(-static_cast<int>(surface)));
            put32(out, 3);
            put32(out, 0);
            put32(out, 1);
            put32(out, 40);
            put32(out, 1);
            put32(out, 0);
            put32(out, 0);
            for (int i : { 0, 1, 2 })
                put32(out, static_cast<std::uint32_t>(i));
            patch32(out, surface + 16, static_cast<std::uint32_t>(out.size() - surface));
            for (const osg::Vec3f& p : positions[s])
            {
                putF(out, 0);
                putF(out, 0);
                putF(out, 1);
                putF(out, p.x());
                putF(out, p.y());
                putF(out, p.z());
                put32(out, 0x00300000);
                put32(out, 0xff);
            }
            for (int i = 0; i < 3; ++i)
            {
                putF(out, 0);
                putF(out, 0);
            }
            patch32(out, surface + 32, static_cast<std::uint32_t>(out.size() - surface));
            put32(out, 0);
            patch32(out, surface + 36, static_cast<std::uint32_t>(out.size() - surface));
        }
        patch32(out, lod, static_cast<std::uint32_t>(out.size() - lod));
        patch32(out, 160, static_cast<std::uint32_t>(out.size()));
        return out;
    }

    TEST(JediwindSaberModel, hiltPointsAlongMorrowindWeaponAxisWithHiddenBlades)
    {
        const auto bytes = hiltGlm();
        const auto hilt
            = Jediwind::Ghoul2::GlmFile::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), "hilt.glm");
        const auto definitions = parseSaberDefinitions("s { numBlades 2\n saberLength 40\n saberColor red }");
        ASSERT_EQ(definitions.size(), 1u);
        const auto model = buildSaberModel(definitions[0], hilt, {}, "");

        // Only one *blade tag exists, so only one blade despite numBlades 2.
        const auto blades = findBlades(*model);
        ASSERT_EQ(blades.size(), 1u);
        EXPECT_EQ(blades[0]->getNodeMask(), 0u);

        // Hidden blades do not count towards bounds (or collision shapes).
        osg::ComputeBoundsVisitor hidden;
        model->accept(hidden);
        EXPECT_NEAR(hidden.getBoundingBox().yMax(), 5.f * sJediAcademyToMorrowind, 1e-3f);
        EXPECT_NEAR(hidden.getBoundingBox().yMin(), -5.f * sJediAcademyToMorrowind, 1e-3f);
        // Hilt +Y (0..1 here) turns into Morrowind -Z.
        EXPECT_NEAR(hidden.getBoundingBox().zMin(), -1.f * sJediAcademyToMorrowind, 1e-3f);
        EXPECT_NEAR(hidden.getBoundingBox().zMax(), 0.f, 1e-3f);

        // Lit: the blade runs from the emitter (hilt z = 5) 40 JA units along
        // Morrowind +Y; the soft glow reaches 2 units past the tip and 3 to each side.
        blades[0]->setNodeMask(~0u);
        osg::ComputeBoundsVisitor lit;
        model->accept(lit);
        EXPECT_GT(lit.getBoundingBox().yMax(), 45.f * sJediAcademyToMorrowind);
        EXPECT_LT(lit.getBoundingBox().yMax(), 48.f * sJediAcademyToMorrowind);
        EXPECT_LT(lit.getBoundingBox().xMax(), 3.5f * sJediAcademyToMorrowind); // thin
    }

    TEST(JediwindSaberModel, unstableBladeAnimatesAfterSceneClone)
    {
        const auto blade = buildBlade(40.f, bladeColor("red"), true);
        const auto instance = Resource::SceneManager::cloneNode(blade);
        ASSERT_NE(instance->asGroup(), nullptr);
        ASSERT_EQ(instance->asGroup()->getNumChildren(), 3u);
        const auto* frames = dynamic_cast<const osg::Switch*>(instance->asGroup()->getChild(2));
        ASSERT_NE(frames, nullptr);

        osg::ref_ptr<osg::FrameStamp> stamp = new osg::FrameStamp;
        osgUtil::UpdateVisitor visitor;
        visitor.setFrameStamp(stamp);
        instance->accept(visitor);
        ASSERT_TRUE(frames->getValue(0));

        stamp->setSimulationTime(0.075);
        instance->accept(visitor);
        EXPECT_FALSE(frames->getValue(0));
        EXPECT_TRUE(frames->getValue(1));
    }

    TEST(JediwindSaberModel, arcColoursAndVoidCore)
    {
        // No arc colour: the unstable saber's red-orange.
        const auto plain = crackleColours("");
        EXPECT_GT(plain.mGlow.r(), 0.9f);
        EXPECT_LT(plain.mGlow.b(), 0.1f);
        // A chosen colour glows that colour round a whiter core.
        const auto cyan = crackleColours("00ffff");
        EXPECT_EQ(cyan.mGlow, osg::Vec4f(0.f, 1.f, 1.f, 1.f));
        EXPECT_NEAR(cyan.mCore.r(), 0.65f, 1e-5f);
        EXPECT_NEAR(cyan.mCore.g(), 1.f, 1e-5f);
        EXPECT_EQ(bladeLook("void", true, "00ffff").mArc.mGlow, cyan.mGlow);

        // A void blade's core is black and drawn after the (additive) glow; a plain one's is white, in place.
        const auto findCore = [](osg::Node& blade) -> osg::Geometry* {
            auto* group = blade.asGroup();
            for (unsigned i = 0; group && i < group->getNumChildren(); ++i)
                if (group->getChild(i)->getName() == "Jediwind Blade Core")
                    return group->getChild(i)->asGeometry();
            return nullptr;
        };
        const auto voidBlade = buildBlade(40.f, bladeLook("void", true, "ffffff"));
        osg::Geometry* voidCore = findCore(*voidBlade);
        ASSERT_NE(voidCore, nullptr);
        const auto* material = dynamic_cast<const osg::Material*>(
            voidCore->getStateSet()->getAttribute(osg::StateAttribute::MATERIAL));
        ASSERT_NE(material, nullptr);
        EXPECT_EQ(material->getEmission(osg::Material::FRONT), osg::Vec4f(0.f, 0.f, 0.f, 1.f));
        EXPECT_EQ(voidCore->getStateSet()->getBinNumber(), 11);
        EXPECT_EQ(voidBlade->asGroup()->getNumChildren(), 3u); // core, glow, arcs
        EXPECT_GT(findBladeColor(*voidBlade).r(), 0.9f); // its trail is white

        const auto redBlade = buildBlade(40.f, bladeLook("red"));
        osg::Geometry* redCore = findCore(*redBlade);
        ASSERT_NE(redCore, nullptr);
        EXPECT_NE(redCore->getStateSet()->getRenderBinMode(), osg::StateSet::USE_RENDERBIN_DETAILS);
        EXPECT_EQ(redBlade->asGroup()->getNumChildren(), 2u);
    }

    TEST(JediwindSaberModel, bladeColoursAndFrame)
    {
        EXPECT_GT(bladeColor("RED").r(), 0.9f);
        EXPECT_GT(bladeColor("green").g(), 0.9f);
        EXPECT_EQ(bladeColor("random"), bladeColor("blue"));
        EXPECT_EQ(bladeColor(""), bladeColor("blue"));
        // The Prismsaber's colours: six hex digits, any case.
        EXPECT_EQ(bladeColor("ff8000"), osg::Vec4f(1.f, 128 / 255.f, 0.f, 1.f));
        EXPECT_EQ(bladeColor("00FF00"), osg::Vec4f(0.f, 1.f, 0.f, 1.f));
        EXPECT_EQ(bladeColor("12345g"), bladeColor("blue"));
        EXPECT_EQ(bladeColor("fff"), bladeColor("blue"));
        // The void blade: a white glow round a black core.
        EXPECT_TRUE(isVoidBladeColor("VOID"));
        EXPECT_FALSE(isVoidBladeColor("ffffff"));
        EXPECT_GT(bladeColor("void").r(), 0.9f);
        EXPECT_GT(bladeColor("void").b(), 0.9f);
        EXPECT_TRUE(bladeLook("void").mVoidCore);
        EXPECT_FALSE(bladeLook("red").mVoidCore);

        const osg::Matrixf frame = bladeFrame({ osg::Vec3f(1, 2, 3), osg::Vec3f(0, 0, -1) });
        const osg::Vec3f tip = osg::Vec3f(0, 0, 10) * frame;
        EXPECT_NEAR((tip - osg::Vec3f(1, 2, -7)).length(), 0.f, 1e-4f);
    }

    // A box from `low` to `high` as a drawable.
    osg::ref_ptr<osg::Geometry> boxGeometry(const osg::Vec3f& low, const osg::Vec3f& high)
    {
        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        for (int i = 0; i < 8; ++i)
            vertices->push_back(osg::Vec3f(i & 1 ? high.x() : low.x(), i & 2 ? high.y() : low.y(), i & 4 ? high.z() : low.z()));
        osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
        geometry->setVertexArray(vertices);
        geometry->addPrimitiveSet(new osg::DrawArrays(GL_POINTS, 0, 8));
        return geometry;
    }

    TEST(JediwindSaberModel, swordHiltSaberReplacesTheSteelBlade)
    {
        // The Daedric Hatesaber and Bathax's Hateblade are sword hilt sabers; Jedi Academy's are not.
        ASSERT_NE(findSwordHiltSaber("HateSaber"), nullptr);
        ASSERT_NE(findSwordHiltSaber("hateblade"), nullptr);
        EXPECT_GT(findSwordHiltSaber("hateblade")->mBladeLength, findSwordHiltSaber("hatesaber")->mBladeLength);
        EXPECT_EQ(findSwordHiltSaber("single_1"), nullptr);
        const auto name = parseSaberModelPath("meshes/jediwind/sabers/hatesaber.c00808.unstable-dc143c.jwsaber");
        ASSERT_TRUE(name.has_value());
        EXPECT_EQ(name->mSaber, "hatesaber");
        EXPECT_EQ(name->mColor, "c00808");
        EXPECT_TRUE(name->mUnstable);
        EXPECT_EQ(name->mArcColor, "dc143c");

        // A sword as Morrowind's are: grip at the origin, blade along +Y, its parts moved by a node.
        osg::ref_ptr<osg::MatrixTransform> sword = new osg::MatrixTransform;
        sword->setMatrix(osg::Matrixf::translate(0.f, 2.f, 0.f));
        sword->addChild(boxGeometry(osg::Vec3f(-1, -12, -1), osg::Vec3f(1, 4, 1))); // grip
        sword->addChild(boxGeometry(osg::Vec3f(-6, -1, -1), osg::Vec3f(6, 17, 1))); // guard, round the blade's root
        sword->addChild(boxGeometry(osg::Vec3f(-2, 13, -0.5f), osg::Vec3f(2, 63, 0.5f))); // steel
        BladeLook look = bladeLook("c00808", true, "dc143c");
        look.mShape = BladeShape::Gladius;
        look.mHalfWidth = 2.f;
        const auto model = buildSwordHiltSaberModel(sword, 30.f, look);

        // The steel is gone; the handle is all that shows (and all that collides).
        EXPECT_EQ(sword->getNumChildren(), 2u);
        const auto blades = findBlades(*model);
        ASSERT_EQ(blades.size(), 1u);
        EXPECT_EQ(blades[0]->getNodeMask(), 0u);
        osg::ComputeBoundsVisitor hidden;
        model->accept(hidden);
        EXPECT_NEAR(hidden.getBoundingBox().yMax(), 19.f, 1e-3f);
        EXPECT_NEAR(hidden.getBoundingBox().yMin(), -10.f, 1e-3f);

        // The new blade starts where the steel did (y = 15) and runs 30 JA units along +Y.
        const osg::Matrixf frame = blades[0]->getMatrix();
        EXPECT_NEAR((osg::Vec3f(0, 0, 0) * frame - osg::Vec3f(0, 15, 0)).length(), 0.f, 1e-3f);
        EXPECT_NEAR((osg::Vec3f(0, 0, 30) * frame - osg::Vec3f(0, 15.f + 30.f * sJediAcademyToMorrowind, 0)).length(), 0.f, 1e-3f);
        // Flat across the sword's X, as its steel was.
        EXPECT_NEAR((osg::Vec3f(1, 0, 0) * frame - osg::Vec3f(sJediAcademyToMorrowind, 15, 0)).length(), 0.f, 1e-3f);
        EXPECT_NEAR(findBladeLength(*blades[0]), 30.f, 1e-3f);
        EXPECT_EQ(findBladeColor(*blades[0]), bladeColor("c00808"));

        // A gladius: broad and thin, a black heart drawn after the glow, and the crackle.
        const auto blade = buildBlade(30.f, look);
        ASSERT_EQ(blade->asGroup()->getNumChildren(), 4u);
        osg::Geometry* core = blade->asGroup()->getChild(0)->asGeometry();
        osg::Geometry* heart = blade->asGroup()->getChild(1)->asGeometry();
        ASSERT_NE(core, nullptr);
        ASSERT_NE(heart, nullptr);
        EXPECT_NEAR(core->getBoundingBox().xMax(), 2.f, 0.05f);
        EXPECT_LT(core->getBoundingBox().yMax(), 0.5f);
        EXPECT_EQ(heart->getName(), "Jediwind Blade Heart");
        EXPECT_LT(heart->getBoundingBox().xMax(), core->getBoundingBox().xMax());
        EXPECT_EQ(heart->getStateSet()->getRenderBinMode(), osg::StateSet::USE_RENDERBIN_DETAILS);
        const auto* heartMaterial
            = dynamic_cast<const osg::Material*>(heart->getStateSet()->getAttribute(osg::StateAttribute::MATERIAL));
        ASSERT_NE(heartMaterial, nullptr);
        EXPECT_EQ(heartMaterial->getEmission(osg::Material::FRONT), osg::Vec4f(0, 0, 0, 1));
        EXPECT_NE(dynamic_cast<osg::Switch*>(blade->asGroup()->getChild(3)), nullptr);

        EXPECT_THROW(buildSwordHiltSaberModel(new osg::Group, 30.f, look), std::runtime_error);
    }

    TEST(JediwindSaberModel, moonsaberPhasebladeAndTheHouseSabers)
    {
        const SwordHiltSaber* moon = findSwordHiltSaber("moonsaber");
        const SwordHiltSaber* phase = findSwordHiltSaber("PhaseBlade");
        ASSERT_NE(moon, nullptr);
        ASSERT_NE(phase, nullptr);
        EXPECT_EQ(moon->mShape, BladeShape::Crescent);
        EXPECT_EQ(phase->mShape, BladeShape::Phase);
        EXPECT_EQ(findSwordHiltSaber("hatesaber")->mShape, BladeShape::Gladius);
        // The Great Houses' are beams, each of its own form, on three different swords.
        const SwordHiltSaber* hlaalu = findSwordHiltSaber("hlaalusaber");
        const SwordHiltSaber* redoran = findSwordHiltSaber("redoransaber");
        const SwordHiltSaber* telvanni = findSwordHiltSaber("telvannisaber");
        ASSERT_NE(hlaalu, nullptr);
        ASSERT_NE(redoran, nullptr);
        ASSERT_NE(telvanni, nullptr);
        for (const SwordHiltSaber* house : { hlaalu, redoran, telvanni })
            EXPECT_EQ(house->mShape, BladeShape::Beam);
        EXPECT_EQ(hlaalu->mForm, BladeForm::Rapier);
        EXPECT_EQ(redoran->mForm, BladeForm::Broad);
        EXPECT_EQ(telvanni->mForm, BladeForm::Standard);
        EXPECT_NE(hlaalu->mSwordMesh, redoran->mSwordMesh);
        EXPECT_NE(redoran->mSwordMesh, telvanni->mSwordMesh);
        const SwordHiltSaber* indoril = findSwordHiltSaber("indorilsaber");
        const SwordHiltSaber* dres = findSwordHiltSaber("dressaber");
        ASSERT_NE(indoril, nullptr);
        ASSERT_NE(dres, nullptr);
        EXPECT_EQ(indoril->mShape, BladeShape::Beam);
        EXPECT_EQ(indoril->mForm, BladeForm::Standard);
        EXPECT_EQ(dres->mShape, BladeShape::Beam);
        EXPECT_EQ(dres->mForm, BladeForm::Shoto);
        EXPECT_NE(indoril->mDefaultColor, telvanni->mDefaultColor);

        // A sword whose steel is in three pieces end to end (as the chitin and ebony shortswords'):
        // all three go; the grip, as narrow and touching the root, and the broad guard stay.
        osg::ref_ptr<osg::Group> sword = new osg::Group;
        sword->addChild(boxGeometry(osg::Vec3f(-1, -10, -1), osg::Vec3f(1, 3.2f, 1))); // grip
        sword->addChild(boxGeometry(osg::Vec3f(-5, 1.7f, -1), osg::Vec3f(5, 5.5f, 1))); // guard
        sword->addChild(boxGeometry(osg::Vec3f(-1.6f, 3, 0), osg::Vec3f(1.6f, 13.1f, 1))); // the steel's root
        sword->addChild(boxGeometry(osg::Vec3f(-1.6f, 13, 0), osg::Vec3f(1.6f, 36.6f, 1))); // the steel
        sword->addChild(boxGeometry(osg::Vec3f(-1.6f, 36.3f, 0), osg::Vec3f(1.6f, 41.6f, 0.5f))); // its point
        BladeLook beam = bladeLook("ff4a12");
        beam.mForm = BladeForm::Broad;
        const auto model = buildSwordHiltSaberModel(sword, 36.f, beam);
        EXPECT_EQ(sword->getNumChildren(), 2u);
        const auto blades = findBlades(*model);
        ASSERT_EQ(blades.size(), 1u);
        EXPECT_NEAR((osg::Vec3f(0, 0, 0) * blades[0]->getMatrix() - osg::Vec3f(0, 3, 0.5f)).length(), 0.f, 1e-3f);
        // A beam, stretched by its form (its rounded tip a little beyond).
        EXPECT_NEAR(findBladeLength(*blades[0]), 36.f * bladeFormLength(BladeForm::Broad), 0.7f);

        // A crescent: no heart, paler than its colour, its point curved aside.
        BladeLook crescent = bladeLook("bcd8ff");
        crescent.mShape = BladeShape::Crescent;
        crescent.mHalfWidth = 1.35f;
        const auto moonBlade = buildBlade(34.f, crescent);
        ASSERT_EQ(moonBlade->asGroup()->getNumChildren(), 2u);
        const osg::Geometry* moonCore = moonBlade->asGroup()->getChild(0)->asGeometry();
        ASSERT_NE(moonCore, nullptr);
        EXPECT_EQ(moonCore->getName(), "Jediwind Blade Core");
        EXPECT_GT(moonCore->getBoundingBox().xMax(), 2.f);
        EXPECT_GT(moonCore->getBoundingBox().xMin(), -1.36f);
        EXPECT_NEAR(moonCore->getBoundingBox().zMax(), 34.f, 1e-3f);

        // A phase blade: a see-through bar (blended, not opaque) round a filament; its end is a chisel's.
        BladeLook bar = bladeLook("ffb030", true, "66e0ff");
        bar.mShape = BladeShape::Phase;
        bar.mHalfWidth = 1.5f;
        const auto phaseBlade = buildBlade(30.f, bar);
        ASSERT_EQ(phaseBlade->asGroup()->getNumChildren(), 4u);
        const osg::Geometry* shell = phaseBlade->asGroup()->getChild(0)->asGeometry();
        ASSERT_NE(shell, nullptr);
        EXPECT_NE(shell->getStateSet()->getAttribute(osg::StateAttribute::BLENDFUNC), nullptr);
        EXPECT_NEAR(shell->getBoundingBox().xMax(), 1.5f, 1e-3f);
        EXPECT_EQ(phaseBlade->asGroup()->getChild(1)->getName(), "Jediwind Blade Filament");
        EXPECT_NE(dynamic_cast<osg::Switch*>(phaseBlade->asGroup()->getChild(3)), nullptr);
    }
}
