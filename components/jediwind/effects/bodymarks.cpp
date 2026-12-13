#include "bodymarks.hpp"

#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/FrameStamp>
#include <osg/Geometry>
#include <osg/Group>
#include <osg/Image>
#include <osg/Material>
#include <osg/Math>
#include <osg/NodeCallback>
#include <osg/NodeVisitor>
#include <osg/Transform>
#include <osg/observer_ptr>

#include <algorithm>
#include <array>
#include <cmath>

namespace Jediwind::Effects
{
    namespace
    {
        /// How many differently torn wounds there are of each kind.
        constexpr unsigned sVariants = 4;
        /// After the transparent things (bin 10), so the glow is never darkened by its own burn.
        constexpr int sGlowBin = 11;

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

        float smooth(float low, float high, float value)
        {
            const float t = std::clamp((value - low) / (high - low), 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        }

        float lattice(int x, int y, unsigned seed)
        {
            unsigned h = static_cast<unsigned>(x) * 374761393u + static_cast<unsigned>(y) * 668265263u + seed * 974711u;
            h = (h ^ (h >> 13)) * 1274126177u;
            h ^= h >> 16;
            return static_cast<float>(h & 0xffffu) / 65535.f;
        }

        /// Smooth noise, 0 to 1, a bump about one unit across.
        float noise(float x, float y, unsigned seed)
        {
            const float fx = std::floor(x);
            const float fy = std::floor(y);
            const int ix = static_cast<int>(fx);
            const int iy = static_cast<int>(fy);
            const float tx = smooth(0.f, 1.f, x - fx);
            const float ty = smooth(0.f, 1.f, y - fy);
            const float low = lattice(ix, iy, seed) * (1.f - tx) + lattice(ix + 1, iy, seed) * tx;
            const float high = lattice(ix, iy + 1, seed) * (1.f - tx) + lattice(ix + 1, iy + 1, seed) * tx;
            return low * (1.f - ty) + high * ty;
        }

        float roughNoise(float x, float y, unsigned seed)
        {
            return (noise(x, y, seed) * 4.f + noise(x * 2.1f, y * 2.1f, seed + 1) * 2.f
                       + noise(x * 4.3f, y * 4.3f, seed + 2))
                / 7.f;
        }

        struct WoundImages
        {
            osg::ref_ptr<osg::Texture2D> mBurn;
            osg::ref_ptr<osg::Texture2D> mGlow;
        };

        osg::ref_ptr<osg::Texture2D> texture(osg::ref_ptr<osg::Image> image)
        {
            osg::ref_ptr<osg::Texture2D> result = new osg::Texture2D(image);
            result->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
            result->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
            result->setFilter(osg::Texture::MIN_FILTER, osg::Texture::LINEAR_MIPMAP_LINEAR);
            result->setFilter(osg::Texture::MAG_FILTER, osg::Texture::LINEAR);
            return result;
        }

        const WoundImages& woundImages(CutSurface surface, unsigned variant)
        {
            static std::array<std::array<WoundImages, sVariants>, sCutSurfaces> all;
            WoundImages& images = all[static_cast<std::size_t>(surface)][variant % sVariants];
            if (images.mBurn != nullptr)
                return images;
            constexpr int width = 256;
            constexpr int height = 128;
            osg::ref_ptr<osg::Image> burn = new osg::Image;
            osg::ref_ptr<osg::Image> glow = new osg::Image;
            burn->allocateImage(width, height, 1, GL_RGBA, GL_UNSIGNED_BYTE);
            glow->allocateImage(width, height, 1, GL_RGBA, GL_UNSIGNED_BYTE);
            const auto byte = [](float value) {
                return static_cast<unsigned char>(std::lround(255.f * std::clamp(value, 0.f, 1.f)));
            };
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                {
                    const WoundTexel texel = woundTexel(surface, variant % sVariants, ((x + 0.5f) / width) * 2.f - 1.f,
                        ((y + 0.5f) / height) * 2.f - 1.f);
                    unsigned char* pixel = burn->data(x, y);
                    for (int c = 0; c < 4; ++c)
                        pixel[c] = byte(texel.mBurn[c]);
                    pixel = glow->data(x, y);
                    // The edges are cooler than the middle: green and blue fall off sooner than
                    // red, so a white-hot cut has a yellow, then orange, then red rim.
                    pixel[0] = byte(std::pow(texel.mHeat, 0.9f));
                    pixel[1] = byte(std::pow(texel.mHeat, 2.2f));
                    pixel[2] = byte(std::pow(texel.mHeat, 4.f));
                    pixel[3] = 255;
                }
            images.mBurn = texture(burn);
            images.mGlow = texture(glow);
            return images;
        }

        osg::ref_ptr<osg::Geometry> layer(osg::Vec3Array* vertices, osg::Vec3Array* normals, osg::Vec2Array* texCoords,
            osg::ref_ptr<osg::Texture2D> image)
        {
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setDataVariance(osg::Object::DYNAMIC);
            geometry->setUseDisplayList(false);
            geometry->setUseVertexBufferObjects(true);
            osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array(1);
            (*colors)[0] = osg::Vec4f(1, 1, 1, 1);
            geometry->setVertexArray(vertices);
            geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
            geometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
            geometry->setColorArray(colors, osg::Array::BIND_OVERALL);
            geometry->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices->size())));
            geometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, image);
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
            MarkClock(osg::Geometry* burn, osg::Geometry* glow, float phase, const BodyMarkTiming& timing)
                : mBurn(burn)
                , mGlow(glow)
                , mPhase(phase)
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
                setColor(*mBurn, osg::Vec4f(1, 1, 1, opacity));
                // It sizzles: an uneven flicker, with short flares while it is still hot.
                const float heat = bodyMarkGlow(age, mTiming);
                const float flicker
                    = 0.93f + 0.04f * std::sin(age * 27.f + mPhase) + 0.03f * std::sin(age * 61.f + mPhase * 3.f);
                const float flare
                    = std::pow(std::max(0.f, std::sin(age * 5.3f + mPhase) * std::sin(age * 8.9f + mPhase * 2.f)), 6.f);
                const osg::Vec3f light = heatColour(std::min(1.f, heat * flicker + 0.09f * flare * std::sqrt(heat)));
                setColor(*mGlow, osg::Vec4f(light, 1.f));
                mGlow->setNodeMask(light.x() > 0.004f ? ~0u : 0u);
                traverse(node, nv);
            }

        private:
            osg::ref_ptr<osg::Geometry> mBurn;
            osg::ref_ptr<osg::Geometry> mGlow;
            float mPhase;
            BodyMarkTiming mTiming;
            double mStart = -1.0;
        };
    }

    namespace
    {
        /// Puts a patch's vertices where its bones have them, once a frame (see bendBodyMark).
        class MarkSkin : public osg::NodeCallback
        {
        public:
            MarkSkin(const MarkPatch& patch, const std::vector<osg::MatrixTransform*>& carriers,
                const osg::MatrixTransform& bone)
                : mShares(patch.mShares)
                , mBone(&bone)
            {
                for (std::vector<MarkShare>& shares : mShares)
                    for (MarkShare& share : shares)
                    {
                        osg::MatrixTransform* carrier = carriers[share.mCarrier];
                        const auto found = std::find(mCarriers.begin(), mCarriers.end(), carrier);
                        share.mCarrier = static_cast<std::size_t>(found - mCarriers.begin());
                        if (found == mCarriers.end())
                            mCarriers.emplace_back(carrier);
                    }
            }

            void operator()(osg::Node* node, osg::NodeVisitor* nv) override
            {
                if (nv->getTraversalNumber() != mFrame && node->getNumParents() == 1 && node->getParent(0) == mBone)
                {
                    mFrame = nv->getTraversalNumber();
                    bend(*node->asGroup());
                }
                traverse(node, nv);
            }

        private:
            static osg::Matrixf toTop(const osg::Node& bone)
            {
                const osg::NodePathList paths = bone.getParentalNodePaths();
                return paths.empty() ? osg::Matrixf() : osg::Matrixf(osg::computeLocalToWorld(paths.front()));
            }

            void bend(osg::Group& mark)
            {
                const osg::Matrixf back = osg::Matrixf::inverse(toTop(*mBone));
                std::vector<osg::Matrixf> bones(mCarriers.size());
                for (std::size_t i = 0; i < mCarriers.size(); ++i)
                {
                    osg::ref_ptr<osg::MatrixTransform> carrier;
                    if (!mCarriers[i].lock(carrier))
                        return;
                    bones[i] = toTop(*carrier) * back;
                }
                // Its layers share their vertices.
                auto* vertices = static_cast<osg::Vec3Array*>(
                    mark.getChild(0)->asDrawable()->asGeometry()->getVertexArray());
                for (std::size_t i = 0; i < mShares.size() && i < vertices->size(); ++i)
                {
                    osg::Vec4f at;
                    for (const MarkShare& share : mShares[i])
                        at += share.mPoint * bones[share.mCarrier];
                    (*vertices)[i].set(at.x(), at.y(), at.z());
                }
                vertices->dirty();
            }

            std::vector<std::vector<MarkShare>> mShares; ///< their carriers index mCarriers
            std::vector<osg::observer_ptr<osg::MatrixTransform>> mCarriers;
            const osg::MatrixTransform* mBone; ///< only compared, or used while it is the mark's parent
            unsigned mFrame = ~0u;
        };
    }

    void bendBodyMark(osg::Node& mark, const MarkPatch& patch, const std::vector<osg::MatrixTransform*>& carriers,
        const osg::MatrixTransform& bone)
    {
        if (patch.mShares.empty())
            return;
        osg::Group& group = *mark.asGroup();
        for (unsigned i = 0; i < group.getNumChildren(); ++i)
        {
            // Room to bend: the bounds are not found anew as it does.
            osg::Geometry& layer = *group.getChild(i)->asDrawable()->asGeometry();
            osg::BoundingBox box = layer.getBoundingBox();
            constexpr float room = 10.f;
            box.expandBy(box._min - osg::Vec3f(room, room, room));
            box.expandBy(box._max + osg::Vec3f(room, room, room));
            layer.setInitialBound(box);
        }
        mark.addCullCallback(new MarkSkin(patch, carriers, bone));
    }

    BodyMarkTiming bodyMarkTiming(CutSurface surface)
    {
        BodyMarkTiming timing;
        timing.mGlow = surface == CutSurface::Armor ? 9.f : (surface == CutSurface::Cloth ? 5.f : 6.f);
        return timing;
    }

    osg::Vec3f heatColour(float heat)
    {
        const float h = std::clamp(heat, 0.f, 1.f);
        // Red comes first, then green (orange, yellow), then blue (white).
        return osg::Vec3f(1.9f * smooth(0.f, 0.55f, h), 1.7f * smooth(0.12f, 0.9f, h) * h, 1.5f * smooth(0.5f, 1.f, h) * h);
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

    WoundTexel woundTexel(CutSurface surface, unsigned variant, float u, float v)
    {
        const unsigned seed = variant * 101u + static_cast<unsigned>(surface) * 17u + 7u;
        // The slash wavers a little, tapers to its ends and is torn along its edges.
        const float centre = 0.16f * (noise(u * 1.8f + 5.f, 0.5f, seed) - 0.5f);
        const float taper = std::sqrt(std::max(0.f, 1.f - std::pow(std::abs(u) / 0.94f, 2.6f)));
        WoundTexel texel;
        if (taper <= 0.f)
            return texel;
        const float torn = (roughNoise(u * 9.f, v * 5.f, seed + 11) - 0.5f) * 0.34f;
        const float d = std::abs(v - centre) / taper + torn * 0.5f;
        const float grain = roughNoise(u * 22.f, v * 11.f, seed + 23);

        // From the middle out: the cut itself, its lip, the burned ground around it, soot.
        constexpr float cut = 0.11f;
        constexpr float lip = 0.2f;
        constexpr float burned = 0.48f;
        osg::Vec3f cutColour(0.2f, 0.025f, 0.015f);
        osg::Vec3f lipColour(0.3f, 0.09f, 0.055f);
        osg::Vec3f burnedColour(0.035f, 0.026f, 0.022f);
        if (surface == CutSurface::Cloth)
        {
            cutColour = osg::Vec3f(0.05f, 0.025f, 0.02f);
            lipColour = osg::Vec3f(0.27f, 0.25f, 0.23f);
            burnedColour = osg::Vec3f(0.03f, 0.028f, 0.027f);
        }
        else if (surface == CutSurface::Armor)
        {
            cutColour = osg::Vec3f(0.02f, 0.018f, 0.018f);
            lipColour = osg::Vec3f(0.4f, 0.37f, 0.34f);
            burnedColour = osg::Vec3f(0.06f, 0.055f, 0.06f);
        }
        const float toLip = smooth(cut * 0.7f, cut * 1.3f, d);
        const float toBurned = smooth(lip * 0.8f, lip * 1.25f, d);
        osg::Vec3f colour = cutColour * (1.f - toLip) + lipColour * toLip;
        colour = colour * (1.f - toBurned) + burnedColour * toBurned;
        colour *= 0.6f + 0.8f * grain;
        const float soot = 0.75f * (1.f - smooth(burned, 1.f, d)) * (0.55f + 0.9f * grain)
            * (1.f - smooth(0.8f, 1.f, std::abs(v)));
        const float solid = 1.f - smooth(burned * 0.75f, burned * 1.15f, d);
        texel.mBurn = osg::Vec4f(colour, std::clamp(std::max(soot, solid * 0.97f), 0.f, 1.f));

        // Hottest in the cut; the burned ground glows only where it has cracked.
        const float core = 1.f - smooth(cut * 0.25f, lip * 1.35f, d);
        const float ridge = 1.f - std::abs(roughNoise(u * 13.f, v * 8.f, seed + 37) * 2.f - 1.f);
        const float cracks = smooth(0.86f, 0.98f, ridge) * (1.f - smooth(lip, burned * 1.1f, d));
        const float bloom = 0.22f * (1.f - smooth(0.f, burned, d));
        texel.mHeat = std::clamp(core * (0.7f + 0.45f * grain) + cracks * 0.6f + bloom, 0.f, 1.f);
        return texel;
    }

    osg::ref_ptr<osg::Node> makeBodyMark(const MarkPatch& patch, const osg::Matrixf& worldToBone, CutSurface surface,
        unsigned seed, const BodyMarkTiming& timing)
    {
        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        vertices->reserve(patch.mVertices.size());
        normals->reserve(patch.mNormals.size());
        for (const osg::Vec3f& vertex : patch.mVertices)
            vertices->push_back(vertex * worldToBone);
        for (const osg::Vec3f& normal : patch.mNormals)
        {
            osg::Vec3f turned = osg::Matrixf::transform3x3(normal, worldToBone);
            turned.normalize();
            normals->push_back(turned);
        }
        osg::ref_ptr<osg::Vec2Array> texCoords
            = new osg::Vec2Array(patch.mTexCoords.begin(), patch.mTexCoords.end());

        // A cheap hash spreads the looks and the flicker phases.
        const unsigned hashed = seed * 1664525u + 1013904223u;
        const WoundImages& images = woundImages(surface, hashed >> 5);

        osg::ref_ptr<osg::Group> node = new osg::Group;
        osg::StateSet* state = node->getOrCreateStateSet();
        // AutoDepth follows the renderer's reversed-Z setting.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);

        const osg::ref_ptr<osg::Geometry> burn = layer(vertices, normals, texCoords, images.mBurn);
        osg::StateSet* burnState = burn->getOrCreateStateSet();
        burnState->setAttributeAndModes(material(osg::Material::AMBIENT_AND_DIFFUSE));
        burnState->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
        burnState->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
        node->addChild(burn);

        const osg::ref_ptr<osg::Geometry> glow = layer(vertices, normals, texCoords, images.mGlow);
        osg::StateSet* glowState = glow->getOrCreateStateSet();
        glowState->setAttributeAndModes(material(osg::Material::EMISSION));
        glowState->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE));
        glowState->setRenderBinDetails(sGlowBin, "DepthSortedBin");
        node->addChild(glow);

        const float phase = static_cast<float>(hashed >> 8) / static_cast<float>(1u << 24) * 2.f * osg::PIf;
        node->addUpdateCallback(new MarkClock(burn.get(), glow.get(), phase, timing));
        return node;
    }
}
