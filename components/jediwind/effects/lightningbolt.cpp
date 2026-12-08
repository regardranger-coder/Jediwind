#include "lightningbolt.hpp"

#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/Geometry>
#include <osg/Group>
#include <osg/Material>
#include <osg/Texture2D>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Jediwind::Effects
{
    namespace
    {
        /// Small deterministic generator (same numbers on every platform and compiler).
        class BoltRandom
        {
        public:
            explicit BoltRandom(unsigned seed)
                : mState(static_cast<std::uint32_t>(seed) * 2654435761u + 0x9E3779B9u)
            {
                if (mState == 0)
                    mState = 1;
            }

            /// Uniform in [0, 1).
            float next()
            {
                mState ^= mState << 13;
                mState ^= mState >> 17;
                mState ^= mState << 5;
                return static_cast<float>(mState >> 8) / static_cast<float>(1u << 24);
            }

            /// Uniform in [-1, 1).
            float signedNext() { return next() * 2.f - 1.f; }

        private:
            std::uint32_t mState;
        };

        /// Two unit vectors across `axis` (unit), completing a right-handed frame.
        void across(const osg::Vec3f& axis, osg::Vec3f& first, osg::Vec3f& second)
        {
            const osg::Vec3f helper = std::abs(axis.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0);
            first = helper ^ axis;
            first.normalize();
            second = axis ^ first;
        }

        /// Midpoint displacement: a jagged path from `from` to `to`, 2^depth segments.
        std::vector<osg::Vec3f> jaggedPath(
            const osg::Vec3f& from, const osg::Vec3f& to, int depth, float jitter, BoltRandom& random)
        {
            std::vector<osg::Vec3f> points{ from, to };
            osg::Vec3f axis = to - from;
            const float length = axis.normalize();
            if (length <= 0.f)
                return points;
            osg::Vec3f side1, side2;
            across(axis, side1, side2);
            float amplitude = jitter * length;
            for (int level = 0; level < depth; ++level)
            {
                std::vector<osg::Vec3f> finer;
                finer.reserve(points.size() * 2 - 1);
                for (std::size_t i = 0; i + 1 < points.size(); ++i)
                {
                    const osg::Vec3f mid = (points[i] + points[i + 1]) * 0.5f + side1 * (random.signedNext() * amplitude)
                        + side2 * (random.signedNext() * amplitude);
                    finer.push_back(points[i]);
                    finer.push_back(mid);
                }
                finer.push_back(points.back());
                points = std::move(finer);
                amplitude *= 0.5f;
            }
            return points;
        }

        /// White along its length, falling off across it (v): a soft beam.
        osg::ref_ptr<osg::Texture2D> beamTexture()
        {
            static const osg::ref_ptr<osg::Texture2D> texture = [] {
                constexpr int width = 4;
                constexpr int height = 32;
                osg::ref_ptr<osg::Image> image = new osg::Image;
                image->allocateImage(width, height, 1, GL_RGBA, GL_UNSIGNED_BYTE);
                for (int y = 0; y < height; ++y)
                {
                    const float v = ((static_cast<float>(y) + 0.5f) / height) * 2.f - 1.f;
                    const float glow = std::exp(-v * v * 5.f) * std::max(0.f, 1.f - v * v);
                    const auto value = static_cast<unsigned char>(std::lround(255.f * glow));
                    for (int x = 0; x < width; ++x)
                    {
                        unsigned char* pixel = image->data(x, y);
                        pixel[0] = pixel[1] = pixel[2] = pixel[3] = value;
                    }
                }
                osg::ref_ptr<osg::Texture2D> result = new osg::Texture2D(image);
                result->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
                result->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
                return result;
            }();
            return texture;
        }

        void addRibbon(osg::Vec3Array& vertices, osg::Vec2Array& texCoords, std::vector<osg::Vec4f>& colours,
            const osg::Vec3f& from, const osg::Vec3f& to, const osg::Vec3f& side, float halfWidth,
            const osg::Vec4f& colour)
        {
            const osg::Vec3f offset = side * halfWidth;
            const osg::Vec3f corners[4] = { from - offset, to - offset, to + offset, from + offset };
            const osg::Vec2f uvs[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
            for (const int index : { 0, 1, 2, 0, 2, 3 })
            {
                vertices.push_back(corners[index]);
                texCoords.push_back(uvs[index]);
                colours.push_back(colour);
            }
        }
    }

    int mainChannelSegments(const BoltShape& shape)
    {
        return 1 << std::clamp(shape.mDepth, 0, 10);
    }

    std::vector<BoltSegment> makeLightningBolt(
        const osg::Vec3f& from, const osg::Vec3f& to, const BoltShape& shape, unsigned seed)
    {
        BoltRandom random(seed);
        const int depth = std::clamp(shape.mDepth, 0, 10);
        const std::vector<osg::Vec3f> main = jaggedPath(from, to, depth, shape.mJitter, random);
        std::vector<BoltSegment> segments;
        const std::size_t count = main.size() - 1;
        for (std::size_t i = 0; i < count; ++i)
        {
            const float along = (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
            segments.push_back({ main[i], main[i + 1], shape.mWidth * (1.f - 0.35f * along), 1.f });
        }

        osg::Vec3f axis = to - from;
        const float length = axis.normalize();
        if (length <= 0.f || count < 4)
            return segments;
        osg::Vec3f side1, side2;
        across(axis, side1, side2);
        for (int branch = 0; branch < shape.mBranches; ++branch)
        {
            // Forks leave from the middle half of the channel and lean forward.
            const std::size_t start = count / 4 + static_cast<std::size_t>(random.next() * static_cast<float>(count / 2));
            osg::Vec3f direction = axis + side1 * (random.signedNext() * 0.9f) + side2 * (random.signedNext() * 0.9f);
            direction.normalize();
            const float forkLength = length * shape.mBranchLength * (0.5f + 0.5f * random.next());
            const osg::Vec3f forkFrom = main[start];
            const std::vector<osg::Vec3f> fork
                = jaggedPath(forkFrom, forkFrom + direction * forkLength, std::max(depth - 2, 1), shape.mJitter, random);
            for (std::size_t i = 0; i + 1 < fork.size(); ++i)
                segments.push_back({ fork[i], fork[i + 1], shape.mWidth * 0.45f, 0.55f });
        }
        return segments;
    }

    LightningBolt::LightningBolt(const std::vector<BoltSegment>& segments, float life)
        : mNode(new osg::Group)
        , mGeometry(new osg::Geometry)
        , mLife(std::max(life, 0.001f))
    {
        osg::StateSet* state = mNode->getOrCreateStateSet();
        osg::ref_ptr<osg::Material> material = new osg::Material;
        material->setColorMode(osg::Material::EMISSION);
        material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        state->setAttributeAndModes(material);
        // Added light: colours are premultiplied, so the bolt only brightens what is behind it.
        state->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE));
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        state->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec2Array> texCoords = new osg::Vec2Array;
        const osg::Vec4f core(0.85f, 0.9f, 1.f, 1.f);
        const osg::Vec4f glow(0.22f, 0.28f, 0.75f, 1.f);
        for (const BoltSegment& segment : segments)
        {
            osg::Vec3f direction = segment.mTo - segment.mFrom;
            if (direction.normalize() <= 0.f)
                continue;
            osg::Vec3f side1, side2;
            across(direction, side1, side2);
            // Run each piece on a little past its ends so the joints have no gaps.
            const osg::Vec3f from = segment.mFrom - direction * (segment.mWidth * 0.5f);
            const osg::Vec3f to = segment.mTo + direction * (segment.mWidth * 0.5f);
            for (const osg::Vec3f& side : { side1, side2 })
            {
                addRibbon(*vertices, *texCoords, mBaseColours, from, to, side, segment.mWidth * 2.2f,
                    glow * segment.mBrightness);
                addRibbon(*vertices, *texCoords, mBaseColours, from, to, side, segment.mWidth * 0.5f,
                    core * segment.mBrightness);
            }
        }

        mGeometry->setDataVariance(osg::Object::DYNAMIC);
        mGeometry->setUseDisplayList(false);
        mGeometry->setUseVertexBufferObjects(true);
        mGeometry->setVertexArray(vertices);
        mGeometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec4Array> colours = new osg::Vec4Array(mBaseColours.begin(), mBaseColours.end());
        mGeometry->setColorArray(colours, osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        normals->push_back(osg::Vec3f(0, 0, 1));
        mGeometry->setNormalArray(normals, osg::Array::BIND_OVERALL);
        mGeometry->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices->size())));
        mGeometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, beamTexture());
        mNode->addChild(mGeometry);
    }

    LightningBolt::~LightningBolt() = default;

    osg::Node* LightningBolt::getNode() const
    {
        return mNode.get();
    }

    bool LightningBolt::update(float dt)
    {
        mAge += dt;
        if (mAge >= mLife)
            return false;
        // Full brightness for the first half, then a quick fade.
        const float fade = std::clamp(2.f * (1.f - mAge / mLife), 0.f, 1.f);
        auto* colours = static_cast<osg::Vec4Array*>(mGeometry->getColorArray());
        for (std::size_t i = 0; i < mBaseColours.size(); ++i)
            (*colours)[i] = mBaseColours[i] * fade;
        colours->dirty();
        return true;
    }
}
