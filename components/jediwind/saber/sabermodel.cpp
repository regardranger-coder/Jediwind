#include "sabermodel.hpp"

#include <components/misc/strings/lower.hpp>
#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/Depth>
#include <osg/Geometry>
#include <osg/Material>
#include <osg/NodeVisitor>

#include <cmath>
#include <string>

namespace Jediwind::Saber
{
    namespace
    {
        constexpr int sSegments = 12;

        /// Open tube along +Z with a pointed cap at the far end.
        osg::ref_ptr<osg::Geometry> makeTube(float radius, float length, float tipLength)
        {
            osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
            for (int i = 0; i <= sSegments; ++i)
            {
                const float a = 2.f * osg::PIf * static_cast<float>(i) / sSegments;
                const osg::Vec3f n(std::cos(a), std::sin(a), 0.f);
                vertices->push_back(n * radius);
                vertices->push_back(n * radius + osg::Vec3f(0, 0, length));
                normals->push_back(n);
                normals->push_back(n);
            }
            const unsigned tip = static_cast<unsigned>(vertices->size());
            vertices->push_back(osg::Vec3f(0, 0, length + tipLength));
            normals->push_back(osg::Vec3f(0, 0, 1));

            osg::ref_ptr<osg::DrawElementsUInt> triangles = new osg::DrawElementsUInt(GL_TRIANGLES);
            for (unsigned i = 0; i < sSegments; ++i)
            {
                const unsigned b0 = 2 * i, t0 = 2 * i + 1, b1 = 2 * i + 2, t1 = 2 * i + 3;
                for (unsigned index : { b0, b1, t1, b0, t1, t0, t0, t1, tip })
                    triangles->push_back(index);
            }
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setVertexArray(vertices);
            geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
            geometry->addPrimitiveSet(triangles);
            return geometry;
        }

        osg::ref_ptr<osg::Material> emissive(const osg::Vec4f& color)
        {
            osg::ref_ptr<osg::Material> material = new osg::Material;
            material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, color.a()));
            material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, color.a()));
            material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, color.a()));
            material->setEmission(osg::Material::FRONT_AND_BACK, color);
            return material;
        }

        class BladeFinder : public osg::NodeVisitor
        {
        public:
            BladeFinder()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
                setNodeMaskOverride(~0u);
            }

            void apply(osg::MatrixTransform& node) override
            {
                if (node.getName() == sBladeNodeName)
                    mBlades.push_back(&node);
                traverse(node);
            }

            std::vector<osg::MatrixTransform*> mBlades;
        };
    }

    osg::Vec4f bladeColor(std::string_view name)
    {
        const std::string lower = Misc::StringUtils::lowerCase(name);
        if (lower == "red")
            return { 1.f, 0.15f, 0.1f, 1.f };
        if (lower == "orange")
            return { 1.f, 0.5f, 0.05f, 1.f };
        if (lower == "yellow")
            return { 1.f, 0.95f, 0.15f, 1.f };
        if (lower == "green")
            return { 0.2f, 1.f, 0.2f, 1.f };
        if (lower == "purple")
            return { 0.7f, 0.2f, 1.f, 1.f };
        return { 0.15f, 0.4f, 1.f, 1.f };
    }

    osg::ref_ptr<osg::Node> buildBlade(float length, const osg::Vec4f& color)
    {
        osg::ref_ptr<osg::Group> blade = new osg::Group;

        osg::ref_ptr<osg::Geometry> core = makeTube(0.45f, length, 0.6f);
        core->setName("Jediwind Blade Core");
        core->getOrCreateStateSet()->setAttributeAndModes(emissive(osg::Vec4f(1.f, 1.f, 1.f, 1.f)));
        blade->addChild(core);

        osg::ref_ptr<osg::Geometry> glow = makeTube(1.3f, length, 1.2f);
        glow->setName("Jediwind Blade Glow");
        osg::StateSet* glowState = glow->getOrCreateStateSet();
        glowState->setAttributeAndModes(emissive(osg::Vec4f(color.r(), color.g(), color.b(), 0.55f)));
        glowState->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
        // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
        glowState->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        glowState->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
        blade->addChild(glow);
        return blade;
    }

    osg::Matrixf bladeFrame(const Ghoul2::GlmTag& tag)
    {
        osg::Matrixf frame = osg::Matrixf::rotate(osg::Vec3f(0, 0, 1), tag.mAxis);
        frame.postMultTranslate(tag.mOrigin);
        return frame;
    }

    osg::ref_ptr<osg::Group> buildSaberModel(const SaberDefinition& definition, const Ghoul2::GlmFile& hilt,
        const Ghoul2::GlmTextureLoader& loadTexture, std::string_view colorOverride)
    {
        osg::ref_ptr<osg::MatrixTransform> root = new osg::MatrixTransform;
        root->setName(std::string(sSaberNodeName));
        // Hilt +Z (blade direction) -> Morrowind weapon +Y, then JA units -> MW units.
        root->setMatrix(osg::Matrixf::rotate(-osg::PI_2f, osg::Vec3f(1, 0, 0))
            * osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * sJediAcademyToMorrowind));
        root->addChild(Ghoul2::buildRigidGlm(hilt, 0, loadTexture));

        // SABER_SITH_SWORD hilts are solid swords: Jedi Academy draws no blade for them.
        const bool drawsBlades = definition.type() != "SABER_SITH_SWORD";
        for (int i = 0; drawsBlades && i < definition.bladeCount(); ++i)
        {
            if (definition.bladeLength(i) <= 0.f)
                continue; // placeholder definitions such as "empty"
            const int tag = hilt.findSurface("*blade" + std::to_string(i + 1));
            if (tag < 0)
                break;
            const std::string colorName = colorOverride.empty() ? definition.bladeColor(i) : std::string(colorOverride);

            osg::ref_ptr<osg::MatrixTransform> extent = new osg::MatrixTransform;
            extent->setName(std::string(sBladeExtentNodeName));
            extent->setDataVariance(osg::Object::DYNAMIC); // keep it out of the scene optimizer
            extent->addChild(buildBlade(definition.bladeLength(i), bladeColor(colorName)));

            osg::ref_ptr<osg::MatrixTransform> blade = new osg::MatrixTransform;
            blade->setName(std::string(sBladeNodeName));
            blade->setDataVariance(osg::Object::DYNAMIC);
            blade->setMatrix(bladeFrame(hilt.getTag(tag)));
            blade->setNodeMask(0);
            blade->addChild(extent);
            root->addChild(blade);
        }
        osg::ref_ptr<osg::Group> group = new osg::Group;
        group->addChild(root);
        return group;
    }

    std::vector<osg::MatrixTransform*> findBlades(osg::Node& root)
    {
        BladeFinder finder;
        root.accept(finder);
        return finder.mBlades;
    }
}
