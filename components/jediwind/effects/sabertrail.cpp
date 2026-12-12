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
        /// The core is white, much weaker than the glow: a sweep is a fan of the
        /// blade's colour, whitening only where it is densest, next to the blade.
        constexpr float sCoreBrightness = 0.28f;
    }

    namespace
    {
        /// How much the glow covers what is behind it, where it is brightest.
        constexpr float sGlowCover = 0.5f;
        constexpr float sGlowBrightness = 0.75f;

        /// A copy of `texture` whose alpha is its brightness times `cover` (0: it only adds light).
        osg::ref_ptr<osg::Texture2D> withCover(const osg::ref_ptr<osg::Texture2D>& texture, float cover)
        {
            if (texture == nullptr || texture->getImage() == nullptr || texture->getImage()->isCompressed())
                return texture;
            const osg::Image& source = *texture->getImage();
            osg::ref_ptr<osg::Image> image = new osg::Image;
            image->allocateImage(source.s(), source.t(), 1, GL_RGBA, GL_UNSIGNED_BYTE);
            image->setOrigin(source.getOrigin());
            for (int t = 0; t < source.t(); ++t)
                for (int s = 0; s < source.s(); ++s)
                {
                    osg::Vec4 color = source.getColor(s, t);
                    color.a() = std::max({ color.r(), color.g(), color.b() }) * cover;
                    image->setColor(color, s, t);
                }
            osg::ref_ptr<osg::Texture2D> result = new osg::Texture2D(image);
            result->setResizeNonPowerOfTwoHint(false);
            return result;
        }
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
        // Light added (colours are premultiplied), less what the image's alpha covers (withCover).
        state->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA));
        // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        state->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

        mGlow = makeRibbon(withCover(glow, sGlowCover));
        mCore = makeRibbon(withCover(core, 0.f));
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
        rebuild(*mGlow, osg::Vec4f(osg::Vec3f(mColor.r(), mColor.g(), mColor.b()) * sGlowBrightness, mColor.a()), time);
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
