#include "sabertrail.hpp"

#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/Material>

#include <algorithm>

namespace Jediwind::Effects
{
    namespace
    {
        /// A blade that moves further than this between two samples was
        /// moved (a teleport, a cell change), not swung: the trail restarts.
        constexpr float sMaxStep = 300.f;
        /// The core is white, a little weaker than the glow so the blade's
        /// colour still shows through the middle of the sweep.
        constexpr float sCoreBrightness = 0.6f;
    }

    SaberTrail::SaberTrail(osg::ref_ptr<osg::Texture2D> glow, osg::ref_ptr<osg::Texture2D> core, float life)
        : mNode(new osg::Group)
        , mLife(std::max(life, 0.01f))
    {
        osg::StateSet* state = mNode->getOrCreateStateSet();
        osg::ref_ptr<osg::Material> material = new osg::Material;
        material->setColorMode(osg::Material::EMISSION);
        material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        state->setAttributeAndModes(material);
        // Jedi Academy draws its trails with blendFunc GL_ONE GL_ONE.
        state->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE));
        // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        state->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

        mGlow = makeRibbon(std::move(glow));
        mCore = makeRibbon(std::move(core));
    }

    osg::ref_ptr<osg::Geometry> SaberTrail::makeRibbon(osg::ref_ptr<osg::Texture2D> texture)
    {
        osg::ref_ptr<osg::Geometry> ribbon = new osg::Geometry;
        ribbon->setDataVariance(osg::Object::DYNAMIC);
        ribbon->setUseDisplayList(false);
        ribbon->setUseVertexBufferObjects(true);
        ribbon->setVertexArray(new osg::Vec3Array);
        ribbon->setTexCoordArray(0, new osg::Vec2Array, osg::Array::BIND_PER_VERTEX);
        ribbon->setColorArray(new osg::Vec4Array, osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        normals->push_back(osg::Vec3f(0, 0, 1));
        ribbon->setNormalArray(normals, osg::Array::BIND_OVERALL);
        ribbon->addPrimitiveSet(new osg::DrawElementsUShort(GL_TRIANGLES));
        if (texture != nullptr)
        {
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
            ribbon->getOrCreateStateSet()->setTextureAttributeAndModes(0, texture);
            mNode->addChild(ribbon);
        }
        return ribbon;
    }

    void SaberTrail::addSample(const osg::Vec3f& base, const osg::Vec3f& tip, const osg::Vec4f& color, float time)
    {
        if (!mSamples.empty())
        {
            const Sample& last = mSamples.back();
            if ((last.mBase - base).length2() > sMaxStep * sMaxStep || (last.mTip - tip).length2() > sMaxStep * sMaxStep)
                mSamples.clear();
            else if (time <= last.mTime)
                mSamples.pop_back(); // same frame sampled twice: keep the later one
        }
        mSamples.push_back({ base, tip, time });
        mColor = color;
    }

    bool SaberTrail::update(float time)
    {
        // Keep one sample past the trail's life so the ribbon reaches U = 1.
        while (mSamples.size() > 1 && time - mSamples[1].mTime >= mLife)
            mSamples.pop_front();
        if (!mSamples.empty() && time - mSamples.back().mTime >= mLife)
            mSamples.clear();
        rebuild(*mGlow, mColor, time);
        rebuild(*mCore, osg::Vec4f(sCoreBrightness, sCoreBrightness, sCoreBrightness, 1.f), time);
        return !mSamples.empty();
    }

    std::size_t SaberTrail::getTriangleCount() const
    {
        return static_cast<const osg::DrawElementsUShort*>(mGlow->getPrimitiveSet(0))->size() / 3;
    }

    void SaberTrail::rebuild(osg::Geometry& ribbon, const osg::Vec4f& color, float time)
    {
        auto* vertices = static_cast<osg::Vec3Array*>(ribbon.getVertexArray());
        auto* texCoords = static_cast<osg::Vec2Array*>(ribbon.getTexCoordArray(0));
        auto* colors = static_cast<osg::Vec4Array*>(ribbon.getColorArray());
        auto* triangles = static_cast<osg::DrawElementsUShort*>(ribbon.getPrimitiveSet(0));
        vertices->clear();
        texCoords->clear();
        colors->clear();
        triangles->clear();
        const osg::Vec4f premultiplied(color.r() * color.a(), color.g() * color.a(), color.b() * color.a(), 1.f);
        for (const Sample& sample : mSamples)
        {
            const float u = std::clamp((time - sample.mTime) / mLife, 0.f, 1.f);
            vertices->push_back(sample.mBase);
            vertices->push_back(sample.mTip);
            texCoords->push_back(osg::Vec2f(u, 0.f));
            texCoords->push_back(osg::Vec2f(u, 1.f));
            colors->push_back(premultiplied);
            colors->push_back(premultiplied);
        }
        for (unsigned short i = 0; i + 1 < mSamples.size(); ++i)
        {
            const unsigned short b0 = 2 * i, t0 = 2 * i + 1, b1 = 2 * i + 2, t1 = 2 * i + 3;
            for (unsigned short index : { b0, b1, t1, b0, t1, t0 })
                triangles->push_back(index);
        }
        vertices->dirty();
        texCoords->dirty();
        colors->dirty();
        triangles->dirty();
        ribbon.dirtyBound();
    }
}
