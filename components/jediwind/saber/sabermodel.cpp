#include "sabermodel.hpp"

#include <components/jediwind/effects/forceshell.hpp>
#include <components/jediwind/effects/lightningbolt.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/Depth>
#include <osg/Geometry>
#include <osg/Image>
#include <osg/NodeCallback>
#include <osg/Switch>
#include <osg/Transform>
#include <osg/Texture2D>
#include <osg/Material>
#include <osg/NodeVisitor>

#include <algorithm>
#include <cstdlib>
#include <array>
#include <cctype>
#include <cmath>
#include <iterator>
#include <random>
#include <stdexcept>
#include <tuple>
#include <string>

namespace Jediwind::Saber
{
    namespace
    {
        constexpr int sSegments = 12;
        constexpr float sGlowHalfWidth = 3.f; // JA units on each side of the axis
        constexpr float sGlowBeyondTip = 2.f;
        constexpr float sCrescentBend = 0.07f; // a crescent blade's point stands this part of its length aside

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

        /// Three quads crossed at 60 degrees along +Z, `halfWidth` wide on each
        /// side of the axis: soft from every side but straight along the blade.
        /// U runs across a quad, V from the base (0) to the far end (1).
        osg::ref_ptr<osg::Geometry> makeGlowQuads(float halfWidth, float length, float planeHalfWidth = 0.f)
        {
            osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec2Array> texCoords = new osg::Vec2Array;
            for (int k = 0; k < 3; ++k)
            {
                const float a = osg::PIf * static_cast<float>(k) / 3.f;
                // The first quad lies in a flat blade's plane (local XZ) and may be wider.
                const float reach = k == 0 && planeHalfWidth > 0.f ? planeHalfWidth : halfWidth;
                const osg::Vec3f side(std::cos(a) * reach, std::sin(a) * reach, 0.f);
                const osg::Vec3f normal(-std::sin(a), std::cos(a), 0.f);
                const osg::Vec3f top(0, 0, length);
                for (const auto& [position, uv] : { std::pair{ -side, osg::Vec2f(0, 0) }, std::pair{ side, osg::Vec2f(1, 0) },
                         std::pair{ side + top, osg::Vec2f(1, 1) }, std::pair{ -side + top, osg::Vec2f(0, 1) } })
                {
                    vertices->push_back(position);
                    normals->push_back(normal);
                    texCoords->push_back(uv);
                }
            }
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setVertexArray(vertices);
            geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
            geometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
            geometry->addPrimitiveSet(new osg::DrawArrays(GL_QUADS, 0, static_cast<GLsizei>(vertices->size())));
            return geometry;
        }

        /// White with a soft alpha falloff: Gaussian across U, fading in over the
        /// first 3% of V (the emitter) and out over the last 12% (past the tip).
        osg::ref_ptr<osg::Texture2D> glowTexture()
        {
            static const osg::ref_ptr<osg::Texture2D> texture = [] {
                constexpr int width = 32;
                constexpr int height = 64;
                osg::ref_ptr<osg::Image> image = new osg::Image;
                image->allocateImage(width, height, 1, GL_RGBA, GL_UNSIGNED_BYTE);
                for (int y = 0; y < height; ++y)
                {
                    const float v = (static_cast<float>(y) + 0.5f) / height;
                    const float along = std::min({ 1.f, v / 0.03f, (1.f - v) / 0.12f });
                    for (int x = 0; x < width; ++x)
                    {
                        const float u = ((static_cast<float>(x) + 0.5f) / width) * 2.f - 1.f;
                        const float across = std::exp(-u * u * 6.f);
                        unsigned char* pixel = image->data(x, y);
                        pixel[0] = pixel[1] = pixel[2] = 255;
                        pixel[3] = static_cast<unsigned char>(std::lround(255.f * across * along));
                    }
                }
                osg::ref_ptr<osg::Texture2D> result = new osg::Texture2D(image);
                result->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
                result->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
                return result;
            }();
            return texture;
        }

        /// White with a round alpha falloff from the centre: a soft outer halo
        /// around a small bright middle.
        osg::ref_ptr<osg::Texture2D> flareTexture()
        {
            static const osg::ref_ptr<osg::Texture2D> texture = [] {
                constexpr int size = 32;
                osg::ref_ptr<osg::Image> image = new osg::Image;
                image->allocateImage(size, size, 1, GL_RGBA, GL_UNSIGNED_BYTE);
                for (int y = 0; y < size; ++y)
                    for (int x = 0; x < size; ++x)
                    {
                        const float u = ((static_cast<float>(x) + 0.5f) / size) * 2.f - 1.f;
                        const float v = ((static_cast<float>(y) + 0.5f) / size) * 2.f - 1.f;
                        const float r2 = u * u + v * v;
                        const float alpha = r2 >= 1.f ? 0.f : std::min(1.f, 0.55f * std::exp(-r2 * 4.f) + 0.6f * std::exp(-r2 * 40.f));
                        unsigned char* pixel = image->data(x, y);
                        pixel[0] = pixel[1] = pixel[2] = 255;
                        pixel[3] = static_cast<unsigned char>(std::lround(255.f * alpha));
                    }
                osg::ref_ptr<osg::Texture2D> result = new osg::Texture2D(image);
                result->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
                result->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
                return result;
            }();
            return texture;
        }

        /// Three quads through the origin, one in each axis plane, `radius` from the centre to each edge.
        osg::ref_ptr<osg::Geometry> makeFlareQuads(float radius)
        {
            osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec2Array> texCoords = new osg::Vec2Array;
            const osg::Vec3f axes[3][2] = { { osg::Vec3f(1, 0, 0), osg::Vec3f(0, 1, 0) },
                { osg::Vec3f(1, 0, 0), osg::Vec3f(0, 0, 1) }, { osg::Vec3f(0, 1, 0), osg::Vec3f(0, 0, 1) } };
            for (const auto& [a, b] : axes)
            {
                const osg::Vec3f normal = a ^ b;
                for (const auto& [sa, sb, uv] : { std::tuple{ -1.f, -1.f, osg::Vec2f(0, 0) },
                         std::tuple{ 1.f, -1.f, osg::Vec2f(1, 0) }, std::tuple{ 1.f, 1.f, osg::Vec2f(1, 1) },
                         std::tuple{ -1.f, 1.f, osg::Vec2f(0, 1) } })
                {
                    vertices->push_back((a * sa + b * sb) * radius);
                    normals->push_back(normal);
                    texCoords->push_back(uv);
                }
            }
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setVertexArray(vertices);
            geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
            geometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
            geometry->addPrimitiveSet(new osg::DrawArrays(GL_QUADS, 0, static_cast<GLsizei>(vertices->size())));
            return geometry;
        }

        /// Half-width of a gladius blade at `t` (0 at the emitter, 1 at the point) as a part of its
        /// widest: shoulders, a waist, a leaf-shaped belly, then a long straight taper to the point.
        /// A crescent's is slender at the emitter, fullest past the middle and long-pointed; a
        /// phase blade's is a bar with square shoulders and a chisel end.
        float flatProfile(BladeShape shape, float t)
        {
            using Keys = std::array<std::pair<float, float>, 6>;
            constexpr Keys gladius{ { { 0.f, 0.6f }, { 0.05f, 1.f }, { 0.32f, 0.78f }, { 0.62f, 1.f }, { 0.78f, 0.8f },
                { 1.f, 0.f } } };
            constexpr Keys crescent{ { { 0.f, 0.5f }, { 0.1f, 0.62f }, { 0.4f, 0.85f }, { 0.68f, 1.f }, { 0.86f, 0.7f },
                { 1.f, 0.f } } };
            constexpr Keys phase{ { { 0.f, 0.7f }, { 0.03f, 1.f }, { 0.5f, 1.f }, { 0.9f, 1.f }, { 0.95f, 0.8f },
                { 1.f, 0.4f } } };
            const Keys& keys = shape == BladeShape::Crescent ? crescent : shape == BladeShape::Phase ? phase : gladius;
            const std::size_t count = keys.size();
            for (std::size_t i = 1; i < count; ++i)
            {
                if (t > keys[i].first)
                    continue;
                float f = (t - keys[i - 1].first) / (keys[i].first - keys[i - 1].first);
                if (i + 1 < count)
                    f = f * f * (3.f - 2.f * f); // curved everywhere but the point's straight edges
                return keys[i - 1].second + (keys[i].second - keys[i - 1].second) * f;
            }
            return 0.f;
        }

        /// How far a crescent blade of that length has curved aside (along +X) at `t`; other shapes are straight.
        float flatBend(BladeShape shape, float length, float t)
        {
            return shape == BladeShape::Crescent ? sCrescentBend * length * t * t : 0.f;
        }

        /// A flat blade along +Z, wide along X and thin along Y, with its shape's profile. Its cross
        /// section is a diamond (`slab` false: the cutting edges) or a six-sided slab `inset` of the
        /// width (the heart, standing a little proud of the diamond's faces).
        osg::ref_ptr<osg::Geometry> makeFlatBlade(
            BladeShape shape, float length, float halfWidth, float halfThickness, bool slab, float inset)
        {
            constexpr int stations = 28;
            const int ring = slab ? 6 : 4;
            osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
            for (int i = 0; i <= stations; ++i)
            {
                const float t = static_cast<float>(i) / stations;
                const float w = halfWidth * flatProfile(shape, t) * inset;
                // Thinned to an edge at the point (a phase blade's chisel end only at the very last).
                const float h = halfThickness * std::min(1.f, (1.f - t) / (shape == BladeShape::Phase ? 0.05f : 0.12f));
                const float bend = flatBend(shape, length, t);
                const float z = length * t;
                if (slab)
                    for (const auto& [x, y] : { std::pair{ w, 0.f }, std::pair{ w * 0.8f, h }, std::pair{ -w * 0.8f, h },
                             std::pair{ -w, 0.f }, std::pair{ -w * 0.8f, -h }, std::pair{ w * 0.8f, -h } })
                        vertices->push_back(osg::Vec3f(x + bend, y, z));
                else
                    for (const auto& [x, y] :
                        { std::pair{ w, 0.f }, std::pair{ 0.f, h }, std::pair{ -w, 0.f }, std::pair{ 0.f, -h } })
                        vertices->push_back(osg::Vec3f(x + bend, y, z));
                for (int k = 0; k < ring; ++k)
                {
                    osg::Vec3f n = (*vertices)[vertices->size() - ring + k];
                    n.x() -= bend;
                    n.z() = 0.f;
                    if (n.normalize() < 1e-6f)
                        n = osg::Vec3f(0, 0, 1);
                    normals->push_back(n);
                }
            }
            osg::ref_ptr<osg::DrawElementsUInt> triangles = new osg::DrawElementsUInt(GL_TRIANGLES);
            const unsigned side = static_cast<unsigned>(ring);
            for (unsigned i = 0; i < static_cast<unsigned>(stations); ++i)
                for (unsigned k = 0; k < side; ++k)
                {
                    const unsigned a = i * side + k, b = i * side + (k + 1) % side;
                    for (unsigned index : { a, b, b + side, a, b + side, a + side })
                        triangles->push_back(index);
                }
            for (unsigned k = 1; k + 1 < side; ++k) // the end at the emitter
                for (unsigned index : { 0u, k + 1, k })
                    triangles->push_back(index);
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setVertexArray(vertices);
            geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
            geometry->addPrimitiveSet(triangles);
            geometry->getOrCreateStateSet()->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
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

        class CrackleClock : public osg::NodeCallback
        {
        public:
            CrackleClock() = default;

            CrackleClock(const CrackleClock& other, const osg::CopyOp& copyop)
                : osg::Object(other, copyop)
                , osg::Callback(other, copyop)
                , osg::NodeCallback(other, copyop)
            {
            }

            // Weapon instances deep-copy callbacks from the cached saber model.
            META_Object(Jediwind, CrackleClock)

            void operator()(osg::Node* node, osg::NodeVisitor* visitor) override
            {
                auto* frames = static_cast<osg::Switch*>(node);
                if (const osg::FrameStamp* stamp = visitor->getFrameStamp())
                {
                    const double tick = std::floor(std::max(0.0, stamp->getSimulationTime()) * 20.0);
                    const auto frame = static_cast<unsigned int>(std::fmod(tick, frames->getNumChildren()));
                    if (!frames->getValue(frame))
                        frames->setSingleChildOn(frame);
                }
                traverse(node, visitor);
            }
        };

        osg::ref_ptr<osg::Switch> makeCrackle(float length, const Effects::BoltColours& colours)
        {
            osg::ref_ptr<osg::Switch> frames = new osg::Switch;
            frames->setDataVariance(osg::Object::DYNAMIC);
            frames->setUpdateCallback(new CrackleClock);

            Effects::BoltShape shape;
            shape.mDepth = 3;
            shape.mJitter = 0.23f;
            shape.mWidth = 0.38f; // blade-local units
            shape.mBranches = 2;
            shape.mBranchLength = 0.32f;

            // Build a changing sequence once per saber model. Its instances share the ribbon geometry.
            std::mt19937 random(7351);
            std::uniform_real_distribution<float> sample(0.f, 1.f);
            for (int frame = 0; frame < 23; ++frame)
            {
                std::vector<Effects::BoltSegment> segments;
                for (int arc = 0; arc < 4; ++arc)
                {
                    const float angle = sample(random) * (2.f * osg::PIf);
                    const float radius = 2.4f + 2.8f * sample(random);
                    const float start = length * (0.03f + (static_cast<float>(arc) + sample(random)) * 0.21f);
                    const float end = std::min(length, start + length * (0.09f + 0.16f * sample(random)));
                    // Leap away from the blade at different points along its edge.
                    const osg::Vec3f from(0.f, 0.f, start);
                    const osg::Vec3f to(std::cos(angle) * radius, std::sin(angle) * radius, end);
                    const auto bolt = Effects::makeLightningBolt(from, to, shape, static_cast<unsigned int>(random()));
                    segments.insert(segments.end(), bolt.begin(), bolt.end());
                }

                const Effects::LightningBolt model(segments, 1.f, colours);
                frames->addChild(model.getNode(), frame == 0);
            }
            return frames;
        }

        /// Steps a ragged edge's frames, about 18 a second.
        class FrayClock : public osg::NodeCallback
        {
        public:
            FrayClock() = default;

            FrayClock(const FrayClock& other, const osg::CopyOp& copyop)
                : osg::Object(other, copyop)
                , osg::Callback(other, copyop)
                , osg::NodeCallback(other, copyop)
            {
            }

            META_Object(Jediwind, FrayClock)

            void operator()(osg::Node* node, osg::NodeVisitor* visitor) override
            {
                auto* frames = static_cast<osg::Switch*>(node);
                if (const osg::FrameStamp* stamp = visitor->getFrameStamp())
                {
                    const double tick = std::floor(std::max(0.0, stamp->getSimulationTime()) * 18.0);
                    const auto frame = static_cast<unsigned int>(std::fmod(tick, frames->getNumChildren()));
                    if (!frames->getValue(frame))
                        frames->setSingleChildOn(frame);
                }
                traverse(node, visitor);
            }
        };

        /// Unlit light added over what is behind it.
        void makeAdditive(osg::StateSet& state, const osg::Vec4f& color)
        {
            state.setAttributeAndModes(emissive(color));
            state.setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
            // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
            state.setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
            state.setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
        }

        /// An unstable beam's ragged burning edge: one frame of crossed quads per texture.
        osg::ref_ptr<osg::Switch> makeFray(
            float halfWidth, float length, const osg::Vec4f& color, const std::vector<osg::ref_ptr<osg::Texture2D>>& textures)
        {
            osg::ref_ptr<osg::Switch> frames = new osg::Switch;
            frames->setName("Jediwind Blade Fray");
            frames->setDataVariance(osg::Object::DYNAMIC);
            frames->setUpdateCallback(new FrayClock);
            for (const osg::ref_ptr<osg::Texture2D>& texture : textures)
            {
                osg::ref_ptr<osg::Geometry> quads = makeGlowQuads(halfWidth, length);
                // The images have the blade's point in their first row: V runs from the point to the emitter.
                for (osg::Vec2f& uv : *static_cast<osg::Vec2Array*>(quads->getTexCoordArray(0)))
                    uv.y() = 1.f - uv.y();
                osg::StateSet* state = quads->getOrCreateStateSet();
                makeAdditive(*state, color);
                state->setTextureAttributeAndModes(0, texture);
                state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
                frames->addChild(quads, frames->getNumChildren() == 0);
            }
            return frames;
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
        if (lower == sVoidBladeColor)
            return { 0.92f, 0.94f, 1.f, 1.f };
        // Any other colour as six hex digits, "rrggbb" (the Prismsaber's).
        if (lower.size() == 6 && std::all_of(lower.begin(), lower.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }))
        {
            const unsigned long rgb = std::stoul(lower, nullptr, 16);
            return { ((rgb >> 16) & 0xff) / 255.f, ((rgb >> 8) & 0xff) / 255.f, (rgb & 0xff) / 255.f, 1.f };
        }
        return { 0.15f, 0.4f, 1.f, 1.f };
    }

    bool isVoidBladeColor(std::string_view name)
    {
        return Misc::StringUtils::ciEqual(name, sVoidBladeColor);
    }

    std::optional<BladeForm> bladeFormFromName(std::string_view name)
    {
        for (BladeForm form : { BladeForm::Rapier, BladeForm::Broad, BladeForm::Shoto, BladeForm::Heavy,
                 BladeForm::Light, BladeForm::Mixed })
            if (Misc::StringUtils::ciEqual(name, bladeFormName(form)))
                return form;
        return std::nullopt;
    }

    std::string_view bladeFormName(BladeForm form)
    {
        switch (form)
        {
            case BladeForm::Rapier:
                return "rapier";
            case BladeForm::Broad:
                return "broad";
            case BladeForm::Shoto:
                return "shoto";
            case BladeForm::Heavy:
                return "heavy";
            case BladeForm::Light:
                return "light";
            case BladeForm::Mixed:
                return "mixed";
            case BladeForm::Standard:
                break;
        }
        return "standard";
    }

    float bladeFormLength(BladeForm form)
    {
        switch (form)
        {
            case BladeForm::Rapier:
                return 1.25f;
            case BladeForm::Broad:
                return 1.1f;
            case BladeForm::Shoto:
                return 0.62f;
            case BladeForm::Heavy:
                return 1.05f;
            case BladeForm::Light:
            case BladeForm::Mixed:
                return 1.f;
            case BladeForm::Standard:
                break;
        }
        return 1.f;
    }

    float bladeFormWidth(BladeForm form)
    {
        switch (form)
        {
            case BladeForm::Rapier:
                return 0.55f;
            case BladeForm::Broad:
                return 1.6f;
            case BladeForm::Shoto:
                return 0.9f;
            case BladeForm::Heavy:
                return 1.7f;
            case BladeForm::Light:
                return 0.75f;
            case BladeForm::Mixed:
                return 0.5f; // of its filament; the sheath round it is wider
            case BladeForm::Standard:
                break;
        }
        return 1.f;
    }

    Effects::BoltColours crackleColours(std::string_view arcColor)
    {
        if (arcColor.empty())
            return { { 1.f, 0.8f, 0.66f, 1.f }, { 0.95f, 0.16f, 0.06f, 1.f } };
        const osg::Vec4f glow = bladeColor(arcColor);
        const osg::Vec4f white(1.f, 1.f, 1.f, 1.f);
        return { glow * 0.35f + white * 0.65f, glow };
    }

    BladeLook bladeLook(std::string_view colorName, bool unstable, std::string_view arcColor)
    {
        BladeLook look;
        look.mColor = bladeColor(colorName);
        look.mVoidCore = isVoidBladeColor(colorName);
        look.mUnstable = unstable;
        look.mArc = crackleColours(arcColor);
        return look;
    }

    osg::ref_ptr<osg::Node> buildBlade(float length, const osg::Vec4f& color, bool unstable)
    {
        BladeLook look;
        look.mColor = color;
        look.mUnstable = unstable;
        return buildBlade(length, look);
    }

    osg::ref_ptr<osg::Node> buildBlade(float length, const BladeLook& look)
    {
        const osg::Vec4f& color = look.mColor;
        osg::ref_ptr<osg::Group> blade = new osg::Group;

        const bool flat = look.mShape != BladeShape::Beam;
        const bool gladius = look.mShape == BladeShape::Gladius;
        const bool phase = look.mShape == BladeShape::Phase;
        // A beam's form (its focusing lens) stretches and thickens it; the glow follows half way.
        const float width = flat ? 1.f : bladeFormWidth(look.mForm);
        if (!flat)
            length *= bladeFormLength(look.mForm);
        const bool heavy = !flat && look.mForm == BladeForm::Heavy;
        const bool light = !flat && look.mForm == BladeForm::Light;
        const bool mixed = !flat && look.mForm == BladeForm::Mixed;
        const float glowHalfWidth = sGlowHalfWidth * (mixed ? 1.05f : 0.5f + 0.5f * width);
        osg::ref_ptr<osg::Geometry> core
            = flat ? makeFlatBlade(look.mShape, length, look.mHalfWidth, phase ? 0.42f : 0.3f, phase, 1.f)
                   : makeTube(0.45f * width, length, 0.6f);
        core->setName("Jediwind Blade Core");
        osg::StateSet* coreState = core->getOrCreateStateSet();
        if (flat)
        {
            // A gladius's cutting edges burn in the blade's colour at full strength, a little whitened;
            // a crescent is paler still, moonlight.
            const float white = look.mShape == BladeShape::Crescent ? 0.55f : 0.14f;
            const float most = std::max({ color.r(), color.g(), color.b(), 0.01f });
            const osg::Vec3f hot
                = osg::Vec3f(color.r(), color.g(), color.b()) / most * (1.f - white) + osg::Vec3f(white, white, white);
            if (phase)
            {
                // Half there: the bar is light added over what is behind it, round a bright filament.
                coreState->setAttributeAndModes(emissive(osg::Vec4f(hot, 0.5f)));
                coreState->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
                coreState->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
                coreState->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
            }
            else
                coreState->setAttributeAndModes(emissive(osg::Vec4f(hot, 1.f)));
        }
        else
        {
            // White-hot; a light blade's burns in its own colour, bright enough to stand out of its glow.
            const osg::Vec4f white(1.f, 1.f, 1.f, 1.f);
            const float most = std::max({ color.r(), color.g(), color.b(), 0.01f });
            const osg::Vec3f full = osg::Vec3f(color.r(), color.g(), color.b()) / most;
            const osg::Vec4f hot = light ? osg::Vec4f(full, 1.f) * 0.5f + white * 0.5f : white;
            coreState->setAttributeAndModes(emissive(look.mVoidCore ? osg::Vec4f(0.f, 0.f, 0.f, 1.f) : hot));
        }
        // A black core goes after its additive glow (which writes no depth), so the glow cannot wash it grey.
        if (look.mVoidCore && !flat)
            coreState->setRenderBinDetails(11, "RenderBin");
        blade->addChild(core);
        if (gladius)
        {
            // The heart: black, between the edges, after the glow like a void core.
            osg::ref_ptr<osg::Geometry> heart = makeFlatBlade(look.mShape, length * 0.97f, look.mHalfWidth, 0.36f, true, 0.6f);
            heart->setName("Jediwind Blade Heart");
            heart->getOrCreateStateSet()->setAttributeAndModes(emissive(osg::Vec4f(0.f, 0.f, 0.f, 1.f)));
            heart->getOrCreateStateSet()->setRenderBinDetails(11, "RenderBin");
            blade->addChild(heart);
        }
        if (phase)
        {
            osg::ref_ptr<osg::Geometry> filament = makeTube(0.2f, length * 0.96f, 0.5f);
            filament->setName("Jediwind Blade Filament");
            filament->getOrCreateStateSet()->setAttributeAndModes(emissive(osg::Vec4f(1.f, 1.f, 1.f, 1.f)));
            blade->addChild(filament);
        }

        osg::ref_ptr<osg::Geometry> glow = makeGlowQuads(
            glowHalfWidth, length + sGlowBeyondTip,
            flat ? look.mHalfWidth + sGlowHalfWidth * 0.8f + flatBend(look.mShape, length, 1.f) : 0.f);
        glow->setName("Jediwind Blade Glow");
        osg::StateSet* glowState = glow->getOrCreateStateSet();
        glowState->setAttributeAndModes(emissive(osg::Vec4f(color.r(), color.g(), color.b(), 1.f)));
        glowState->setTextureAttributeAndModes(0, glowTexture());
        glowState->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
        // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
        glowState->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        glowState->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        glowState->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
        blade->addChild(glow);
        if (mixed)
        {
            // Coloured light you can see the filament through.
            osg::ref_ptr<osg::Geometry> sheath = makeTube(0.62f, length, 0.9f);
            sheath->setName("Jediwind Blade Sheath");
            makeAdditive(*sheath->getOrCreateStateSet(), osg::Vec4f(color.r(), color.g(), color.b(), 0.6f));
            blade->addChild(sheath);
        }
        const bool frayed = look.mUnstable && !flat && !look.mFray.empty();
        if (heavy && !frayed) // it would drown a ragged edge
        {
            // A second, tighter glow: the light stands dense round the thick core.
            osg::ref_ptr<osg::Geometry> dense = makeGlowQuads(glowHalfWidth * 0.5f, length + sGlowBeyondTip * 0.6f);
            dense->setName("Jediwind Blade Sheath");
            osg::StateSet* denseState = dense->getOrCreateStateSet();
            makeAdditive(*denseState, osg::Vec4f(color.r(), color.g(), color.b(), 1.f));
            denseState->setTextureAttributeAndModes(0, glowTexture());
            denseState->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
            blade->addChild(dense);
        }
        if (frayed)
            blade->addChild(makeFray(1.5f + 1.1f * width, length * 1.03f, osg::Vec4f(color.r(), color.g(), color.b(), 1.f),
                look.mFray));
        if (look.mUnstable)
            blade->addChild(makeCrackle(length, look.mArc));
        return blade;
    }

    osg::ref_ptr<osg::Node> buildFlare(float radius, const osg::Vec4f& color)
    {
        osg::ref_ptr<osg::Group> flare = new osg::Group;
        // The coloured halo, and a smaller white-hot middle over it.
        for (const auto& [scale, tint] :
            { std::pair{ 1.f, osg::Vec4f(color.r(), color.g(), color.b(), 1.f) },
                std::pair{ 0.35f, osg::Vec4f(1.f, 1.f, 1.f, 1.f) } })
        {
            osg::ref_ptr<osg::Geometry> quads = makeFlareQuads(radius * scale);
            quads->setName("Jediwind Blade Flare Glow");
            osg::StateSet* state = quads->getOrCreateStateSet();
            state->setAttributeAndModes(emissive(tint));
            state->setTextureAttributeAndModes(0, flareTexture());
            state->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
            state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
            state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
            state->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
            flare->addChild(quads);
        }
        return flare;
    }

    osg::MatrixTransform* findBladeChild(osg::MatrixTransform& blade, std::string_view name)
    {
        for (unsigned int i = 0; i < blade.getNumChildren(); ++i)
            if (blade.getChild(i)->getName() == name)
                return dynamic_cast<osg::MatrixTransform*>(blade.getChild(i));
        return nullptr;
    }

    osg::Matrixf bladeFrame(const Ghoul2::GlmTag& tag)
    {
        osg::Matrixf frame = osg::Matrixf::rotate(osg::Vec3f(0, 0, 1), tag.mAxis);
        frame.postMultTranslate(tag.mOrigin);
        return frame;
    }

    namespace
    {
        /// A hidden blade in `frame` (local +Z along the blade from the emitter) with its
        /// extent node, emitter flare and tip spark.
        osg::ref_ptr<osg::MatrixTransform> makeBladeNode(float length, const BladeLook& look, const osg::Matrixf& frame)
        {
            osg::ref_ptr<osg::MatrixTransform> extent = new osg::MatrixTransform;
            extent->setName(std::string(sBladeExtentNodeName));
            extent->setDataVariance(osg::Object::DYNAMIC); // keep it out of the scene optimizer
            extent->addChild(buildBlade(length, look));

            osg::ref_ptr<osg::MatrixTransform> blade = new osg::MatrixTransform;
            blade->setName(std::string(sBladeNodeName));
            blade->setDataVariance(osg::Object::DYNAMIC);
            blade->setMatrix(frame);
            blade->setNodeMask(0);
            blade->addCullCallback(new Effects::NotInForceShell);
            blade->addChild(extent);
            // Ignition and retraction: a flare at the emitter and a spark at the moving tip.
            for (const auto& [name, radius] :
                { std::pair{ sBladeFlareNodeName, sGlowHalfWidth * 3.f }, std::pair{ sBladeSparkNodeName, sGlowHalfWidth * 1.6f } })
            {
                osg::ref_ptr<osg::MatrixTransform> effect = new osg::MatrixTransform;
                effect->setName(std::string(name));
                effect->setDataVariance(osg::Object::DYNAMIC);
                effect->setNodeMask(0);
                effect->addChild(buildFlare(radius, look.mVoidCore ? osg::Vec4f(1, 1, 1, 1) : look.mColor));
                blade->addChild(effect);
            }
            return blade;
        }

        /// Every drawable under a node with its bounds in that node's frame.
        class DrawableBounds : public osg::NodeVisitor
        {
        public:
            DrawableBounds()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            void apply(osg::Drawable& drawable) override
            {
                const osg::BoundingBox& own = drawable.getBoundingBox();
                if (!own.valid())
                    return;
                const osg::Matrix toRoot = osg::computeLocalToWorld(getNodePath());
                osg::BoundingBox box;
                for (unsigned int corner = 0; corner < 8; ++corner)
                    box.expandBy(own.corner(corner) * toRoot);
                mFound.emplace_back(&drawable, box);
            }

            std::vector<std::pair<osg::Drawable*, osg::BoundingBox>> mFound;
        };

        void takeOff(osg::Drawable* drawable)
        {
            osg::ref_ptr<osg::Drawable> removed = drawable;
            while (removed->getNumParents() > 0)
                removed->getParent(0)->removeChild(removed);
        }
    }

    osg::ref_ptr<osg::Group> buildSwordHiltSaberModel(
        osg::ref_ptr<osg::Node> sword, float bladeLength, const BladeLook& look)
    {
        if (sword == nullptr)
            throw std::runtime_error("sword hilt saber: no sword mesh");
        DrawableBounds bounds;
        sword->accept(bounds);
        if (bounds.mFound.empty())
            throw std::runtime_error("sword hilt saber: the sword mesh has no drawables");
        // The steel blade reaches furthest from the grip; the new blade begins where it did. Some
        // swords' steel is in pieces end to end (a point, a blade, its root): a piece that ends
        // where the last one taken began, is no broader and lies beyond the grip is steel too.
        auto steel = std::max_element(bounds.mFound.begin(), bounds.mFound.end(),
            [](const auto& a, const auto& b) { return a.second.yMax() < b.second.yMax(); });
        osg::Vec3f emitter(0.f, steel->second.yMax() * 0.25f, 0.f);
        if (bounds.mFound.size() > 1)
        {
            osg::BoundingBox last = steel->second;
            takeOff(steel->first);
            bounds.mFound.erase(steel);
            for (bool found = true; found && bounds.mFound.size() > 1;)
            {
                found = false;
                for (auto it = bounds.mFound.begin(); it != bounds.mFound.end(); ++it)
                {
                    const osg::BoundingBox& box = it->second;
                    if (std::abs(box.yMax() - last.yMin()) > 0.6f || box.yMin() <= 0.f
                        || box.xMax() - box.xMin() > (last.xMax() - last.xMin()) * 1.3f)
                        continue;
                    last = box;
                    takeOff(it->first);
                    bounds.mFound.erase(it);
                    found = true;
                    break;
                }
            }
            emitter = osg::Vec3f(last.center().x(), last.yMin(), last.center().z());
        }

        osg::ref_ptr<osg::MatrixTransform> root = new osg::MatrixTransform;
        root->setName(std::string(sSaberNodeName));
        root->addChild(sword);
        // The mesh is in Morrowind's weapon frame already; the blade is built in Jedi Academy
        // units along +Z, flat across X, as a Morrowind sword's is.
        root->addChild(makeBladeNode(bladeLength, look,
            osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * sJediAcademyToMorrowind)
                * osg::Matrixf::rotate(-osg::PI_2f, osg::Vec3f(1, 0, 0)) * osg::Matrixf::translate(emitter)));
        osg::ref_ptr<osg::Group> group = new osg::Group;
        group->addChild(root);
        return group;
    }

    osg::ref_ptr<osg::Group> buildMeshHiltSaberModel(osg::ref_ptr<osg::Node> mesh, const BladeLook& look)
    {
        // Morrowind units. No hilt reaches this far from the grip along the blade; every blade does.
        constexpr float bladeReach = 40.f;
        // A glow sprite is flat and broader than any hilt is thick.
        constexpr float spriteDepth = 0.05f;
        constexpr float spriteWidth = 10.f;
        // The blade starts a little inside the hilt, so that no gap shows.
        constexpr float sunk = 0.6f;

        if (mesh == nullptr)
            throw std::runtime_error("mesh hilt saber: no mesh");
        DrawableBounds bounds;
        mesh->accept(bounds);

        osg::BoundingBox front; // the blade along +Y, all its layers
        osg::BoundingBox hilt;
        std::vector<std::pair<osg::Drawable*, osg::BoundingBox>> rest;
        for (const auto& found : bounds.mFound)
        {
            const osg::BoundingBox& box = found.second;
            if (box.yMax() > bladeReach)
            {
                front.expandBy(box);
                takeOff(found.first);
            }
            else if (box.zMax() - box.zMin() < spriteDepth && box.xMax() - box.xMin() > spriteWidth)
                takeOff(found.first);
            else
                rest.push_back(found);
        }
        if (!front.valid())
            throw std::runtime_error("mesh hilt saber: the mesh has no blade");
        // Two blades drawn in one piece reach as far back as forward.
        const bool twoBlades = front.yMin() < -bladeReach;
        for (const auto& [drawable, box] : rest)
        {
            // The second blade's own layers; its hilt reaches past the grip, a blade does not.
            if (twoBlades && box.yMin() < -bladeReach && box.yMax() < 0.f)
                takeOff(drawable);
            else
                hilt.expandBy(box);
        }
        if (!hilt.valid())
            throw std::runtime_error("mesh hilt saber: the mesh has no hilt");

        osg::ref_ptr<osg::MatrixTransform> root = new osg::MatrixTransform;
        root->setName(std::string(sSaberNodeName));
        root->addChild(mesh);
        const auto addBlade = [&](float from, float to) {
            const osg::Vec3f emitter(front.center().x(), from, front.center().z());
            root->addChild(makeBladeNode(std::abs(to - from) / sJediAcademyToMorrowind, look,
                osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * sJediAcademyToMorrowind)
                    * osg::Matrixf::rotate(to > from ? -osg::PI_2f : osg::PI_2f, osg::Vec3f(1, 0, 0))
                    * osg::Matrixf::translate(emitter)));
        };
        addBlade(twoBlades ? hilt.yMax() - sunk : front.yMin(), front.yMax());
        if (twoBlades)
            addBlade(hilt.yMin() + sunk, front.yMin());
        osg::ref_ptr<osg::Group> group = new osg::Group;
        group->addChild(root);
        return group;
    }

    osg::ref_ptr<osg::Group> buildSaberModel(const SaberDefinition& definition, const Ghoul2::GlmFile& hilt,
        const Ghoul2::GlmTextureLoader& loadTexture, std::string_view colorOverride, bool unstable,
        std::string_view arcColor, BladeForm form, const std::vector<osg::ref_ptr<osg::Texture2D>>& fray)
    {
        osg::ref_ptr<osg::MatrixTransform> root = new osg::MatrixTransform;
        root->setName(std::string(sSaberNodeName));
        // Hilt +Z (blade direction) -> Morrowind weapon +Y, then JA units -> MW units.
        root->setMatrix(osg::Matrixf::rotate(-osg::PI_2f, osg::Vec3f(1, 0, 0))
            * osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * sJediAcademyToMorrowind));
        root->addChild(Ghoul2::buildRigidGlm(hilt, 0, loadTexture, true));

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

            BladeLook look = bladeLook(colorName, unstable, arcColor);
            look.mForm = form;
            look.mFray = fray;
            root->addChild(makeBladeNode(definition.bladeLength(i), look, bladeFrame(hilt.getTag(tag))));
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

    namespace
    {
        class NamedGeometryFinder : public osg::NodeVisitor
        {
        public:
            explicit NamedGeometryFinder(std::string_view name)
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
                , mName(name)
            {
                setNodeMaskOverride(~0u);
            }

            void apply(osg::Drawable& drawable) override
            {
                if (mFound == nullptr && drawable.getName() == mName)
                    mFound = drawable.asGeometry();
            }

            std::string_view mName;
            osg::Geometry* mFound = nullptr;
        };
    }

    osg::Vec4f findBladeColor(osg::Node& blade)
    {
        NamedGeometryFinder finder("Jediwind Blade Glow");
        blade.accept(finder);
        if (finder.mFound == nullptr || finder.mFound->getStateSet() == nullptr)
            return osg::Vec4f(1, 1, 1, 1);
        const auto* material = dynamic_cast<const osg::Material*>(
            finder.mFound->getStateSet()->getAttribute(osg::StateAttribute::MATERIAL));
        return material != nullptr ? material->getEmission(osg::Material::FRONT) : osg::Vec4f(1, 1, 1, 1);
    }

    float findBladeLength(osg::Node& blade)
    {
        NamedGeometryFinder finder("Jediwind Blade Core");
        blade.accept(finder);
        if (finder.mFound == nullptr)
            return 0.f;
        const osg::BoundingBox& box = finder.mFound->getBoundingBox();
        return box.valid() ? box.zMax() : 0.f;
    }
}
