#include "sabermarks.hpp"

#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/Material>
#include <osg/Math>

#include <algorithm>
#include <cmath>

namespace Jediwind::Effects
{
    namespace
    {
        /// Marks lie this far off the surface so they do not fight it for depth.
        constexpr float sLift = 0.3f;
        /// A fresh mark's glow: the glow image is already orange; this warms
        /// and brightens it a little (additive).
        const osg::Vec3f sHot(2.f, 1.7f, 1.4f);

        osg::ref_ptr<osg::Material> material(osg::Material::ColorMode mode)
        {
            osg::ref_ptr<osg::Material> result = new osg::Material;
            result->setColorMode(mode);
            result->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(1, 1, 1, 1));
            result->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(1, 1, 1, 1));
            result->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
            result->setEmission(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
            if (mode == osg::Material::EMISSION)
            {
                result->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
                result->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
            }
            return result;
        }
    }

    SaberMarks::SaberMarks(
        osg::ref_ptr<osg::Texture2D> burn, osg::ref_ptr<osg::Texture2D> glow, std::size_t capacity, const Timing& timing)
        : mNode(new osg::Group)
        , mCapacity(std::max<std::size_t>(capacity, 1))
        , mTiming(timing)
    {
        osg::StateSet* state = mNode->getOrCreateStateSet();
        // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        state->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

        // The scorch is lit like the surface under it; Jedi Academy blends it
        // with GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA.
        mBurn = makeLayer(std::move(burn));
        osg::StateSet* burnState = mBurn->getOrCreateStateSet();
        burnState->setAttributeAndModes(material(osg::Material::AMBIENT_AND_DIFFUSE));
        burnState->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));

        // The glow gives off its own light: GL_ONE GL_ONE.
        mGlow = makeLayer(std::move(glow));
        osg::StateSet* glowState = mGlow->getOrCreateStateSet();
        glowState->setAttributeAndModes(material(osg::Material::EMISSION));
        glowState->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE));
    }

    osg::ref_ptr<osg::Geometry> SaberMarks::makeLayer(osg::ref_ptr<osg::Texture2D> texture)
    {
        osg::ref_ptr<osg::Geometry> layer = new osg::Geometry;
        layer->setDataVariance(osg::Object::DYNAMIC);
        layer->setUseDisplayList(false);
        layer->setUseVertexBufferObjects(true);
        layer->setVertexArray(new osg::Vec3Array);
        layer->setNormalArray(new osg::Vec3Array, osg::Array::BIND_PER_VERTEX);
        layer->setTexCoordArray(0, new osg::Vec2Array, osg::Array::BIND_PER_VERTEX);
        layer->setColorArray(new osg::Vec4Array, osg::Array::BIND_PER_VERTEX);
        layer->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, 0));
        if (texture != nullptr)
        {
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
            layer->getOrCreateStateSet()->setTextureAttributeAndModes(0, texture);
            mNode->addChild(layer);
        }
        return layer;
    }

    void SaberMarks::add(const osg::Vec3f& position, const osg::Vec3f& normal, const osg::Vec3f& along, float size)
    {
        osg::Vec3f n = normal;
        if (n.normalize() == 0.f)
            n = osg::Vec3f(0, 0, 1);
        // U (the streak in Jedi Academy's mark images) along `along` laid
        // flat on the surface; any direction if it points straight into it.
        osg::Vec3f u = along - n * (along * n);
        if (u.normalize() < 1e-3f)
        {
            u = std::abs(n.z()) < 0.9f ? osg::Vec3f(0, 0, 1) ^ n : osg::Vec3f(1, 0, 0) ^ n;
            u.normalize();
        }
        const osg::Vec3f v = n ^ u;
        const osg::Vec3f centre = position + n * sLift;
        const float half = size * 0.5f;

        Mark mark;
        mark.mCorner[0] = centre - u * half - v * half;
        mark.mCorner[1] = centre + u * half - v * half;
        mark.mCorner[2] = centre + u * half + v * half;
        mark.mCorner[3] = centre - u * half + v * half;
        mark.mNormal = n;
        // A cheap hash spreads the flicker phases.
        mSeed = mSeed * 1664525u + 1013904223u;
        mark.mFlicker = static_cast<float>(mSeed >> 8) / static_cast<float>(1u << 24) * 2.f * osg::PIf;
        if (mMarks.size() >= mCapacity)
            mMarks.pop_front();
        mMarks.push_back(mark);
        rebuild();
    }

    float SaberMarks::getGlow(std::size_t index) const
    {
        const Mark& mark = mMarks.at(index);
        if (mTiming.mGlow <= 0.f)
            return 0.f;
        const float left = std::max(0.f, 1.f - mark.mAge / mTiming.mGlow);
        return left * left;
    }

    float SaberMarks::getOpacity(std::size_t index) const
    {
        const Mark& mark = mMarks.at(index);
        if (mTiming.mFade <= 0.f)
            return mark.mAge < mTiming.mLife ? 1.f : 0.f;
        return std::clamp((mTiming.mLife - mark.mAge) / mTiming.mFade, 0.f, 1.f);
    }

    void SaberMarks::update(float dt)
    {
        if (mMarks.empty())
            return;
        for (Mark& mark : mMarks)
            mark.mAge += dt;
        while (!mMarks.empty() && mMarks.front().mAge >= mTiming.mLife)
            mMarks.pop_front();
        rebuild();
    }

    void SaberMarks::rebuild()
    {
        static const osg::Vec2f corners[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        static const int order[6] = { 0, 1, 2, 0, 2, 3 };
        for (osg::Geometry* layer : { mBurn.get(), mGlow.get() })
        {
            const bool glow = layer == mGlow.get();
            auto* vertices = static_cast<osg::Vec3Array*>(layer->getVertexArray());
            auto* normals = static_cast<osg::Vec3Array*>(layer->getNormalArray());
            auto* texCoords = static_cast<osg::Vec2Array*>(layer->getTexCoordArray(0));
            auto* colors = static_cast<osg::Vec4Array*>(layer->getColorArray());
            vertices->clear();
            normals->clear();
            texCoords->clear();
            colors->clear();
            for (std::size_t i = 0; i < mMarks.size(); ++i)
            {
                const Mark& mark = mMarks[i];
                osg::Vec4f color;
                if (glow)
                {
                    // Jedi Academy flickers the glow with noise; a quick wobble reads the same.
                    const float flicker = 0.75f + 0.25f * std::sin(mark.mAge * 31.f + mark.mFlicker);
                    const float strength = getGlow(i) * flicker;
                    if (strength <= 0.f)
                        continue;
                    color = osg::Vec4f(sHot * strength, 1.f);
                }
                else
                    color = osg::Vec4f(1.f, 1.f, 1.f, getOpacity(i));
                for (int k : order)
                {
                    vertices->push_back(mark.mCorner[k]);
                    normals->push_back(mark.mNormal);
                    texCoords->push_back(corners[k]);
                    colors->push_back(color);
                }
            }
            static_cast<osg::DrawArrays*>(layer->getPrimitiveSet(0))->setCount(static_cast<GLsizei>(vertices->size()));
            vertices->dirty();
            normals->dirty();
            texCoords->dirty();
            colors->dirty();
            layer->dirtyBound();
        }
    }
}
