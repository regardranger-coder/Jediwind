#include "bodymarks.hpp"

#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/FrameStamp>
#include <osg/Geometry>
#include <osg/Group>
#include <osg/Material>
#include <osg/Math>
#include <osg/NodeCallback>
#include <osg/NodeVisitor>

#include <algorithm>
#include <cmath>
#include <limits>

namespace Jediwind::Effects
{
    namespace
    {
        /// A fresh mark's glow, as on walls (the glow image is already orange).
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

        osg::ref_ptr<osg::Geometry> quad(osg::ref_ptr<osg::Texture2D> texture, float size)
        {
            const float half = size * 0.5f;
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setDataVariance(osg::Object::DYNAMIC);
            geometry->setUseDisplayList(false);
            geometry->setUseVertexBufferObjects(true);
            osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
            vertices->push_back({ -half, -half, 0 });
            vertices->push_back({ half, -half, 0 });
            vertices->push_back({ half, half, 0 });
            vertices->push_back({ -half, half, 0 });
            osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array(1);
            (*normals)[0] = osg::Vec3f(0, 0, 1);
            osg::ref_ptr<osg::Vec2Array> texCoords = new osg::Vec2Array;
            texCoords->push_back({ 0, 0 });
            texCoords->push_back({ 1, 0 });
            texCoords->push_back({ 1, 1 });
            texCoords->push_back({ 0, 1 });
            osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array(1);
            (*colors)[0] = osg::Vec4f(1, 1, 1, 1);
            geometry->setVertexArray(vertices);
            geometry->setNormalArray(normals, osg::Array::BIND_OVERALL);
            geometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
            geometry->setColorArray(colors, osg::Array::BIND_OVERALL);
            geometry->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLE_FAN, 0, 4));
            if (texture != nullptr)
            {
                texture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
                texture->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
                geometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, texture);
            }
            return geometry;
        }

        void setColor(osg::Geometry& geometry, const osg::Vec4f& color)
        {
            auto* colors = static_cast<osg::Vec4Array*>(geometry.getColorArray());
            (*colors)[0] = color;
            colors->dirty();
        }

        /// Ages one mark and sets its layers' colours.
        class MarkClock : public osg::NodeCallback
        {
        public:
            MarkClock(osg::Geometry* burn, osg::Geometry* glow, float flicker, const BodyMarkTiming& timing)
                : mBurn(burn)
                , mGlow(glow)
                , mFlicker(flicker)
                , mTiming(timing)
            {
            }

            void operator()(osg::Node* node, osg::NodeVisitor* nv) override
            {
                const osg::FrameStamp* stamp = nv->getFrameStamp();
                const double now = stamp != nullptr ? stamp->getSimulationTime() : 0.0;
                if (mStart < 0.0)
                    mStart = now;
                const float age = static_cast<float>(now - mStart);
                const float opacity = bodyMarkOpacity(age, mTiming);
                if (opacity <= 0.f)
                {
                    node->setNodeMask(0); // done: the owner drops it
                    return;
                }
                if (mBurn != nullptr)
                    setColor(*mBurn, osg::Vec4f(1, 1, 1, opacity));
                if (mGlow != nullptr)
                {
                    // A quick wobble, as on walls, for Jedi Academy's noisy flicker.
                    const float flicker = 0.75f + 0.25f * std::sin(age * 31.f + mFlicker);
                    const float strength = bodyMarkGlow(age, mTiming) * flicker;
                    setColor(*mGlow, osg::Vec4f(sHot * strength, 1.f));
                    mGlow->setNodeMask(strength > 0.f ? ~0u : 0u);
                }
                traverse(node, nv);
            }

        private:
            osg::ref_ptr<osg::Geometry> mBurn;
            osg::ref_ptr<osg::Geometry> mGlow;
            float mFlicker;
            BodyMarkTiming mTiming;
            double mStart = -1.0;
        };
    }

    float bodyMarkGlow(float age, const BodyMarkTiming& timing)
    {
        if (timing.mGlow <= 0.f)
            return 0.f;
        const float left = std::max(0.f, 1.f - std::max(age, 0.f) / timing.mGlow);
        return left * left;
    }

    float bodyMarkOpacity(float age, const BodyMarkTiming& timing)
    {
        if (timing.mFade <= 0.f)
            return age < timing.mLife ? 1.f : 0.f;
        return std::clamp((timing.mLife - age) / timing.mFade, 0.f, 1.f);
    }

    SurfaceProbe bodySurfaceProbe(
        const osg::Vec3f& contact, const osg::Vec3f& bodyBase, const osg::Vec3f& fallbackOut, float reach)
    {
        const osg::Vec3f axis(bodyBase.x(), bodyBase.y(), contact.z());
        osg::Vec3f out(contact.x() - axis.x(), contact.y() - axis.y(), 0.f);
        if (out.normalize() < 1e-3f)
        {
            out = osg::Vec3f(fallbackOut.x(), fallbackOut.y(), 0.f);
            if (out.normalize() < 1e-3f)
                out = osg::Vec3f(1, 0, 0);
        }
        return { axis + out * reach, axis };
    }

    osg::Matrixf bodyMarkFrame(const osg::Vec3f& position, const osg::Vec3f& normal, const osg::Vec3f& along, float lift)
    {
        osg::Vec3f n = normal;
        if (n.normalize() == 0.f)
            n = osg::Vec3f(0, 0, 1);
        osg::Vec3f u = along - n * (along * n);
        if (u.normalize() < 1e-3f)
        {
            u = std::abs(n.z()) < 0.9f ? osg::Vec3f(0, 0, 1) ^ n : osg::Vec3f(1, 0, 0) ^ n;
            u.normalize();
        }
        const osg::Vec3f v = n ^ u;
        const osg::Vec3f t = position + n * lift;
        return osg::Matrixf(u.x(), u.y(), u.z(), 0.f, //
            v.x(), v.y(), v.z(), 0.f, //
            n.x(), n.y(), n.z(), 0.f, //
            t.x(), t.y(), t.z(), 1.f);
    }

    std::size_t nearestBoneSegment(const osg::Vec3f& point, const std::vector<BoneSegment>& segments)
    {
        std::size_t best = segments.size();
        float bestDistance = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i < segments.size(); ++i)
        {
            const osg::Vec3f& a = segments[i].first;
            const osg::Vec3f ab = segments[i].second - a;
            const float lengthSquared = ab.length2();
            const float t = lengthSquared > 0.f ? std::clamp(((point - a) * ab) / lengthSquared, 0.f, 1.f) : 0.f;
            const float distance = (a + ab * t - point).length2();
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = i;
            }
        }
        return best;
    }

    osg::ref_ptr<osg::Node> makeBodyMark(osg::ref_ptr<osg::Texture2D> burn, osg::ref_ptr<osg::Texture2D> glow,
        float size, unsigned seed, const BodyMarkTiming& timing)
    {
        osg::ref_ptr<osg::Group> node = new osg::Group;
        osg::StateSet* state = node->getOrCreateStateSet();
        // AutoDepth follows the renderer's reversed-Z setting.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        state->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

        osg::ref_ptr<osg::Geometry> burnLayer;
        if (burn != nullptr)
        {
            burnLayer = quad(std::move(burn), size);
            osg::StateSet* burnState = burnLayer->getOrCreateStateSet();
            burnState->setAttributeAndModes(material(osg::Material::AMBIENT_AND_DIFFUSE));
            burnState->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
            node->addChild(burnLayer);
        }
        osg::ref_ptr<osg::Geometry> glowLayer;
        if (glow != nullptr)
        {
            glowLayer = quad(std::move(glow), size);
            osg::StateSet* glowState = glowLayer->getOrCreateStateSet();
            glowState->setAttributeAndModes(material(osg::Material::EMISSION));
            glowState->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE));
            node->addChild(glowLayer);
        }
        // A cheap hash spreads the flicker phases.
        const unsigned hashed = seed * 1664525u + 1013904223u;
        const float flicker = static_cast<float>(hashed >> 8) / static_cast<float>(1u << 24) * 2.f * osg::PIf;
        node->addUpdateCallback(new MarkClock(burnLayer.get(), glowLayer.get(), flicker, timing));
        return node;
    }
}
