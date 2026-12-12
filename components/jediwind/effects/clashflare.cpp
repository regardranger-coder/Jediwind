#include "clashflare.hpp"

#include "effectinstance.hpp"

#include <components/sceneutil/depth.hpp>
#include <components/sceneutil/nodecallback.hpp>

#include <osg/BlendFunc>
#include <osg/Material>
#include <osgUtil/CullVisitor>

#include <algorithm>
#include <cmath>

namespace Jediwind::Effects
{
    namespace
    {
        /// The near-white heart's size and the coloured halo's brightness.
        constexpr float sHeartSize = 0.5f;
        constexpr float sHaloBrightness = 0.65f;

        /// Turns the flare to the camera and sizes it by distance.
        class FlareCallback : public SceneUtil::NodeCallback<FlareCallback, osg::Node*, osgUtil::CullVisitor*>
        {
        public:
            explicit FlareCallback(float size)
                : mSize(size)
            {
            }

            void operator()(osg::Node* node, osgUtil::CullVisitor* cv)
            {
                const osg::Vec3d eye = cv->getModelViewMatrix()->getTrans();
                const float radius = flareRadius(static_cast<float>(eye.length())) * mSize;
                osg::ref_ptr<osg::RefMatrix> facing
                    = new osg::RefMatrix(osg::Matrix::scale(radius, radius, radius) * osg::Matrix::translate(eye));
                cv->pushModelViewMatrix(facing, osg::Transform::RELATIVE_RF);
                traverse(node, cv);
                cv->popModelViewMatrix();
            }

        private:
            float mSize;
        };
    }

    float flareRadius(float distance)
    {
        return 36.f + 0.3f * std::max(distance, 0.f);
    }

    float flareDistanceFade(float distance)
    {
        constexpr float full = 1200.f;
        constexpr float gone = 3000.f;
        return std::clamp((gone - distance) / (gone - full), 0.f, 1.f);
    }

    float flareEnvelope(FlareKind kind, float progress)
    {
        const float t = std::clamp(progress, 0.f, 1.f);
        if (kind == FlareKind::Glow)
            return 1.f - std::abs(2.f * t - 1.f);
        return (1.f - t) * (1.f - t * t);
    }

    ClashFlare::ClashFlare(osg::ref_ptr<osg::Texture2D> texture, const osg::Vec3f& colour, float strength, float life,
        FlareKind kind)
        : mNode(new osg::Group)
        , mGeometry(new osg::Geometry)
        , mColour(colour)
        , mStrength(std::clamp(strength, 0.f, 2.f))
        , mLife(std::max(life, 0.01f))
        , mKind(kind)
    {
        osg::StateSet* state = mNode->getOrCreateStateSet();
        osg::ref_ptr<osg::Material> material = new osg::Material;
        material->setColorMode(osg::Material::EMISSION);
        material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        state->setAttributeAndModes(material);
        state->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE));
        // Over everything: the light of a clash is not cut by the fighters' own arms and blades.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::ALWAYS, 0.0, 1.0, false));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        state->setRenderBinDetails(15, "DepthSortedBin"); // after the transparent things around it

        // Two squares in the camera's plane: the halo in the blades' colour and the heart over it.
        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec2Array> texCoords = new osg::Vec2Array;
        for (const float size : { 1.f, sHeartSize })
            for (const osg::Vec2f& corner : { osg::Vec2f(-1, -1), osg::Vec2f(1, -1), osg::Vec2f(1, 1), osg::Vec2f(-1, -1),
                     osg::Vec2f(1, 1), osg::Vec2f(-1, 1) })
            {
                vertices->push_back(osg::Vec3f(corner.x() * size, corner.y() * size, 0.f));
                texCoords->push_back(osg::Vec2f(corner.x() * 0.5f + 0.5f, corner.y() * 0.5f + 0.5f));
            }
        mGeometry->setDataVariance(osg::Object::DYNAMIC);
        mGeometry->setUseDisplayList(false);
        mGeometry->setUseVertexBufferObjects(true);
        mGeometry->setVertexArray(vertices);
        mGeometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
        mGeometry->setColorArray(new osg::Vec4Array(vertices->size()), osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        normals->push_back(osg::Vec3f(0, 0, 1));
        mGeometry->setNormalArray(normals, osg::Array::BIND_OVERALL);
        mGeometry->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices->size())));
        mGeometry->getOrCreateStateSet()->setTextureAttributeAndModes(
            0, texture != nullptr ? texture : effectGlowTexture());
        mNode->addChild(mGeometry);
        // The camera sizes it, so its bounds say nothing about what it covers.
        mNode->setCullingActive(false);
        mNode->addCullCallback(new FlareCallback(std::max(mStrength, 0.4f)));
        recolour();
    }

    void ClashFlare::recolour()
    {
        mBrightness = flareEnvelope(mKind, mAge / mLife) * std::min(mStrength, 1.f);
        auto* colours = static_cast<osg::Vec4Array*>(mGeometry->getColorArray());
        const osg::Vec3f halo = mColour * (mBrightness * sHaloBrightness);
        const osg::Vec3f heart = (mColour * 0.25f + osg::Vec3f(1.f, 0.96f, 0.86f) * 0.75f) * mBrightness;
        for (std::size_t i = 0; i < colours->size(); ++i)
            (*colours)[i] = osg::Vec4f(i < colours->size() / 2 ? halo : heart, 1.f);
        colours->dirty();
    }

    bool ClashFlare::update(float dt)
    {
        mAge += dt;
        recolour();
        return mAge < mLife;
    }
}
