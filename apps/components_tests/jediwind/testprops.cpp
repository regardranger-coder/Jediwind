// Props made in code (holocrons, saber crystals, lenses): components/jediwind/props/propmodel.

#include <components/jediwind/props/propmodel.hpp>
#include <components/jediwind/saber/saberloader.hpp>

#include <osg/ComputeBoundsVisitor>
#include <osg/Geometry>
#include <osg/Group>
#include <osg/Material>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Props;

    TEST(JediwindProps, modelPaths)
    {
        const auto cube = parsePropModelPath("meshes/jediwind/props/holocron_cube.jwprop");
        ASSERT_TRUE(cube);
        EXPECT_EQ(cube->mKind, PropKind::HolocronCube);
        EXPECT_EQ(cube->mColor, defaultPropColor(PropKind::HolocronCube));

        const auto crystal = parsePropModelPath("meshes/jediwind/props/Crystal.FF8000.jwprop");
        ASSERT_TRUE(crystal);
        EXPECT_EQ(crystal->mKind, PropKind::Crystal);
        EXPECT_NEAR(crystal->mColor.r(), 1.f, 1e-4f);
        EXPECT_NEAR(crystal->mColor.g(), 128 / 255.f, 1e-4f);
        EXPECT_NEAR(crystal->mColor.b(), 0.f, 1e-4f);

        EXPECT_TRUE(parsePropModelPath("meshes/jediwind/props/lens.jwprop"));
        EXPECT_TRUE(parsePropModelPath("meshes/jediwind/props/holocron_pyramid.ff2010.jwprop"));
        EXPECT_FALSE(parsePropModelPath("meshes/jediwind/props/teapot.jwprop")); // no such kind
        EXPECT_FALSE(parsePropModelPath("meshes/jediwind/props/crystal.red.jwprop")); // not six hex digits
        EXPECT_FALSE(parsePropModelPath("meshes/jediwind/props/a/crystal.jwprop"));
        EXPECT_FALSE(parsePropModelPath("meshes/jediwind/sabers/crystal.jwprop"));
        EXPECT_FALSE(parsePropModelPath("meshes/jediwind/props/crystal.nif"));
        EXPECT_TRUE(isPropModel("meshes\\jediwind\\props\\crystal.jwprop"));
        EXPECT_FALSE(isPropModel("meshes/m/misc_com_bottle_01.nif"));
        EXPECT_THROW(loadPropModel("meshes/m/misc_com_bottle_01.nif"), std::runtime_error);
    }

    TEST(JediwindProps, kindNames)
    {
        for (PropKind kind : { PropKind::HolocronCube, PropKind::HolocronPyramid, PropKind::Crystal, PropKind::Lens })
        {
            const auto back = propKindFromName(propKindName(kind));
            ASSERT_TRUE(back);
            EXPECT_EQ(*back, kind);
        }
        EXPECT_FALSE(propKindFromName(""));
    }

    TEST(JediwindProps, everyKindIsASmallThingOnTheGround)
    {
        for (PropKind kind : { PropKind::HolocronCube, PropKind::HolocronPyramid, PropKind::Crystal, PropKind::Lens })
        {
            PropModelName name;
            name.mKind = kind;
            name.mColor = osg::Vec4f(0.2f, 0.6f, 1.f, 1.f);
            const osg::ref_ptr<osg::Node> model = buildPropModel(name);
            ASSERT_TRUE(model);
            osg::ComputeBoundsVisitor bounds;
            model->accept(bounds);
            const osg::BoundingBox box = bounds.getBoundingBox();
            ASSERT_TRUE(box.valid()) << propKindName(kind);
            // It rests on the ground at the origin (the frame's bars are half a unit thick) and fits in a hand.
            EXPECT_NEAR(box.zMin(), 0.f, 0.6f) << propKindName(kind);
            EXPECT_GT(box.zMax(), 1.f) << propKindName(kind);
            EXPECT_LT(box.radius(), 12.f) << propKindName(kind);
            EXPECT_LT(std::abs(box.center().x()), 0.5f) << propKindName(kind);

            // The body glows in the prop's colour.
            const osg::Group* group = model->asGroup();
            ASSERT_NE(group, nullptr);
            ASSERT_GE(group->getNumChildren(), 1u);
            const osg::Node* body = group->getChild(0);
            EXPECT_EQ(body->getName(), "Jediwind Prop Body");
            const auto* material = dynamic_cast<const osg::Material*>(
                body->getStateSet()->getAttribute(osg::StateAttribute::MATERIAL));
            ASSERT_NE(material, nullptr);
            const osg::Vec4f glow = material->getEmission(osg::Material::FRONT);
            EXPECT_GT(glow.b(), glow.r());
            EXPECT_GT(glow.b(), 0.5f);

            // Every triangle has its three vertices and a normal for each.
            const osg::Geometry* geometry = body->asGeometry();
            ASSERT_NE(geometry, nullptr);
            EXPECT_GT(geometry->getVertexArray()->getNumElements(), 0u);
            EXPECT_EQ(geometry->getVertexArray()->getNumElements() % 3, 0u);
            EXPECT_EQ(geometry->getNormalArray()->getNumElements(), geometry->getVertexArray()->getNumElements());
        }
    }

    TEST(JediwindProps, bladeFormsInSaberModelPaths)
    {
        using namespace Jediwind::Saber;
        const auto rapier = parseSaberModelPath("meshes/jediwind/sabers/single_1.blue.rapier.jwsaber");
        ASSERT_TRUE(rapier);
        EXPECT_EQ(rapier->mSaber, "single_1");
        EXPECT_EQ(rapier->mColor, "blue");
        EXPECT_EQ(rapier->mForm, BladeForm::Rapier);
        EXPECT_FALSE(rapier->mUnstable);

        // A form, then unstable arcs.
        const auto both = parseSaberModelPath("meshes/jediwind/sabers/dual_1.ffffff.Broad.unstable-40e0d0.jwsaber");
        ASSERT_TRUE(both);
        EXPECT_EQ(both->mSaber, "dual_1");
        EXPECT_EQ(both->mColor, "ffffff");
        EXPECT_EQ(both->mForm, BladeForm::Broad);
        EXPECT_TRUE(both->mUnstable);
        EXPECT_EQ(both->mArcColor, "40e0d0");

        // A form with no colour before it: the definition's own colour.
        const auto bare = parseSaberModelPath("meshes/jediwind/sabers/single_3.shoto.jwsaber");
        ASSERT_TRUE(bare);
        EXPECT_EQ(bare->mSaber, "single_3");
        EXPECT_EQ(bare->mColor, "");
        EXPECT_EQ(bare->mForm, BladeForm::Shoto);

        const auto plain = parseSaberModelPath("meshes/jediwind/sabers/single_1.green.jwsaber");
        ASSERT_TRUE(plain);
        EXPECT_EQ(plain->mForm, BladeForm::Standard);

        EXPECT_FALSE(bladeFormFromName("standard"));
        EXPECT_FALSE(bladeFormFromName("green"));
    }

    TEST(JediwindProps, bladeFormsShapeTheBlade)
    {
        using namespace Jediwind::Saber;
        const auto lengthOf = [](BladeForm form) {
            BladeLook look = bladeLook("blue");
            look.mForm = form;
            const osg::ref_ptr<osg::Node> blade = buildBlade(40.f, look);
            return findBladeLength(*blade);
        };
        const float standard = lengthOf(BladeForm::Standard);
        EXPECT_GT(standard, 40.f); // the core and its point
        EXPECT_GT(lengthOf(BladeForm::Rapier), standard * 1.15f);
        EXPECT_GT(lengthOf(BladeForm::Broad), standard);
        EXPECT_LT(lengthOf(BladeForm::Shoto), standard * 0.7f);
        EXPECT_LT(bladeFormWidth(BladeForm::Rapier), 1.f);
        EXPECT_GT(bladeFormWidth(BladeForm::Broad), 1.5f);
        EXPECT_FLOAT_EQ(bladeFormLength(BladeForm::Standard), 1.f);
        EXPECT_FLOAT_EQ(bladeFormWidth(BladeForm::Standard), 1.f);
    }
}
