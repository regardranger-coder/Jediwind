#include "gore.hpp"

#include "bodymarks.hpp"

#include <components/esm3/loadarmo.hpp>
#include <components/misc/constants.hpp>
#include <components/sceneutil/depth.hpp>
#include <components/sceneutil/lightmanager.hpp>
#include <components/sceneutil/nodecallback.hpp>

#include <osg/BlendFunc>
#include <osg/Geometry>
#include <osg/Image>
#include <osg/Material>
#include <osg/Texture2D>
#include <osgUtil/CullVisitor>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <map>

namespace Jediwind::Effects
{
    namespace
    {
        constexpr unsigned part(ESM::PartReferenceType type)
        {
            return 1u << static_cast<unsigned>(type);
        }

        const std::array<GoreLimbInfo, static_cast<std::size_t>(GoreLimb::Count)> sLimbs = {
            GoreLimbInfo{ GoreLimb::None, "none", {}, {}, {}, 0u, 0.f },
            GoreLimbInfo{ GoreLimb::Head, "head", "Head", {}, "Neck",
                part(ESM::PRT_Head) | part(ESM::PRT_Hair) | part(ESM::PRT_Neck), 4.6f, 0.3f },
            GoreLimbInfo{ GoreLimb::RightArm, "right arm", "Right Upper Arm", "Right Forearm", "Right Clavicle",
                part(ESM::PRT_RUpperarm) | part(ESM::PRT_RForearm) | part(ESM::PRT_RWrist) | part(ESM::PRT_RHand)
                    | part(ESM::PRT_Weapon),
                3.8f },
            GoreLimbInfo{ GoreLimb::RightForearm, "right forearm", "Right Forearm", "Right Hand", "Right Upper Arm",
                part(ESM::PRT_RForearm) | part(ESM::PRT_RWrist) | part(ESM::PRT_RHand) | part(ESM::PRT_Weapon),
                3.2f },
            GoreLimbInfo{ GoreLimb::LeftArm, "left arm", "Left Upper Arm", "Left Forearm", "Left Clavicle",
                part(ESM::PRT_LUpperarm) | part(ESM::PRT_LForearm) | part(ESM::PRT_LWrist) | part(ESM::PRT_LHand)
                    | part(ESM::PRT_Shield),
                3.8f },
            GoreLimbInfo{ GoreLimb::LeftForearm, "left forearm", "Left Forearm", "Left Hand", "Left Upper Arm",
                part(ESM::PRT_LForearm) | part(ESM::PRT_LWrist) | part(ESM::PRT_LHand) | part(ESM::PRT_Shield),
                3.2f },
            GoreLimbInfo{ GoreLimb::RightLeg, "right leg", "Right Upper Leg", "Right Knee", "Groin",
                part(ESM::PRT_RLeg) | part(ESM::PRT_RKnee) | part(ESM::PRT_RAnkle) | part(ESM::PRT_RFoot), 5.4f },
            GoreLimbInfo{ GoreLimb::RightShin, "right shin", "Right Knee", "Right Foot", "Right Upper Leg",
                part(ESM::PRT_RKnee) | part(ESM::PRT_RAnkle) | part(ESM::PRT_RFoot), 4.2f },
            GoreLimbInfo{ GoreLimb::LeftLeg, "left leg", "Left Upper Leg", "Left Knee", "Groin",
                part(ESM::PRT_LLeg) | part(ESM::PRT_LKnee) | part(ESM::PRT_LAnkle) | part(ESM::PRT_LFoot), 5.4f },
            GoreLimbInfo{ GoreLimb::LeftShin, "left shin", "Left Knee", "Left Foot", "Left Upper Leg",
                part(ESM::PRT_LKnee) | part(ESM::PRT_LAnkle) | part(ESM::PRT_LFoot), 4.2f },
        };

        const osg::Vec3f sUp(0.f, 0.f, 1.f);
        /// A burned surface at its hottest: orange going on yellow.
        const osg::Vec3f sHot(1.f, 0.42f, 0.1f);

        float uniform(std::mt19937& random, float low, float high)
        {
            return std::uniform_real_distribution<float>(low, high)(random);
        }

        osg::Vec3f randomUnit(std::mt19937& random)
        {
            // Uniform on the sphere: a height and an angle round it.
            const float z = uniform(random, -1.f, 1.f);
            const float angle = uniform(random, 0.f, 2.f * osg::PIf);
            const float r = std::sqrt(std::max(0.f, 1.f - z * z));
            return osg::Vec3f(r * std::cos(angle), r * std::sin(angle), z);
        }

        osg::ref_ptr<osg::Material> material(osg::Material::ColorMode mode, float specular)
        {
            osg::ref_ptr<osg::Material> result = new osg::Material;
            result->setColorMode(mode);
            result->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(1, 1, 1, 1));
            result->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(1, 1, 1, 1));
            result->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(specular, specular, specular, 1));
            result->setShininess(osg::Material::FRONT_AND_BACK, 12.f);
            result->setEmission(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
            if (mode == osg::Material::EMISSION)
            {
                result->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
                result->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
            }
            return result;
        }

        /// Hot things drawn over what is under them: added light, not written to depth.
        void makeHot(osg::StateSet& state)
        {
            state.setAttributeAndModes(material(osg::Material::EMISSION, 0.f));
            state.setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE));
            state.setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
            state.setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
            state.setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
        }

        osg::ref_ptr<osg::Geometry> dynamicGeometry()
        {
            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setDataVariance(osg::Object::DYNAMIC);
            geometry->setUseDisplayList(false);
            geometry->setUseVertexBufferObjects(true);
            return geometry;
        }

        void setOverallColor(osg::Geometry& geometry, const osg::Vec4f& color)
        {
            auto* colors = static_cast<osg::Vec4Array*>(geometry.getColorArray());
            (*colors)[0] = color;
            colors->dirty();
        }

        osg::ref_ptr<osg::Texture2D> makeTexture(osg::ref_ptr<osg::Image> image)
        {
            osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(image);
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
            return texture;
        }

        /// A soft, lumpy puff: white, its shape in alpha.
        osg::ref_ptr<osg::Texture2D> smokeTexture()
        {
            static const osg::ref_ptr<osg::Texture2D> texture = [] {
                constexpr int size = 64;
                std::mt19937 random(1234u);
                // A few soft blobs round the middle make the lumps.
                std::vector<std::pair<osg::Vec2f, float>> blobs;
                for (int i = 0; i < 9; ++i)
                    blobs.emplace_back(
                        osg::Vec2f(uniform(random, -0.35f, 0.35f), uniform(random, -0.35f, 0.35f)),
                        uniform(random, 0.25f, 0.45f));
                osg::ref_ptr<osg::Image> image = new osg::Image;
                image->allocateImage(size, size, 1, GL_RGBA, GL_UNSIGNED_BYTE);
                for (int y = 0; y < size; ++y)
                    for (int x = 0; x < size; ++x)
                    {
                        const osg::Vec2f p(((x + 0.5f) / size) * 2.f - 1.f, ((y + 0.5f) / size) * 2.f - 1.f);
                        float density = 0.f;
                        for (const auto& [centre, radius] : blobs)
                        {
                            const float d2 = (p - centre).length2() / (radius * radius);
                            density += std::exp(-d2 * 2.f);
                        }
                        // Nothing reaches the square's edge.
                        const float edge = std::clamp(1.f - p.length(), 0.f, 1.f);
                        const float alpha = std::clamp(density * 0.45f, 0.f, 1.f) * std::min(1.f, edge * 3.f);
                        unsigned char* pixel = image->data(x, y);
                        pixel[0] = pixel[1] = pixel[2] = 255;
                        pixel[3] = static_cast<unsigned char>(std::lround(255.f * alpha));
                    }
                return makeTexture(image);
            }();
            return texture;
        }

        /// A round glow, brightest in the middle.
        osg::ref_ptr<osg::Texture2D> emberTexture()
        {
            static const osg::ref_ptr<osg::Texture2D> texture = [] {
                constexpr int size = 32;
                osg::ref_ptr<osg::Image> image = new osg::Image;
                image->allocateImage(size, size, 1, GL_RGBA, GL_UNSIGNED_BYTE);
                for (int y = 0; y < size; ++y)
                    for (int x = 0; x < size; ++x)
                    {
                        const float u = ((x + 0.5f) / size) * 2.f - 1.f;
                        const float v = ((y + 0.5f) / size) * 2.f - 1.f;
                        const float r2 = u * u + v * v;
                        const float value
                            = r2 >= 1.f ? 0.f : std::min(1.f, 0.5f * std::exp(-r2 * 5.f) + 0.8f * std::exp(-r2 * 30.f));
                        unsigned char* pixel = image->data(x, y);
                        pixel[0] = pixel[1] = pixel[2] = static_cast<unsigned char>(std::lround(255.f * value));
                        pixel[3] = 255;
                    }
                return makeTexture(image);
            }();
            return texture;
        }

        /// Three crossed squares round `centre`, `half` from it to each edge, turned `turn` about Z.
        void crossedSprite(const osg::Vec3f& centre, float half, float turn, const osg::Vec4f& color,
            osg::Vec3Array& vertices, osg::Vec2Array& texCoords, osg::Vec4Array& colors)
        {
            const float c = std::cos(turn);
            const float s = std::sin(turn);
            const osg::Vec3f x(c, s, 0.f);
            const osg::Vec3f y(-s, c, 0.f);
            const osg::Vec3f planes[3][2] = { { x, sUp }, { y, sUp }, { x, y } };
            const osg::Vec2f uvs[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
            for (const auto& [a, b] : planes)
            {
                const osg::Vec3f corners[4] = { centre - a * half - b * half, centre + a * half - b * half,
                    centre + a * half + b * half, centre - a * half + b * half };
                for (const int index : { 0, 1, 2, 0, 2, 3 })
                {
                    vertices.push_back(corners[index]);
                    texCoords.push_back(uvs[index]);
                    colors.push_back(color);
                }
            }
        }

        /// One square facing the camera, whose right and up are given. Crossed squares show as
        /// little crosses when small and seen edge-on.
        void facingSprite(const osg::Vec3f& centre, float half, float turn, const osg::Vec3f& right,
            const osg::Vec3f& up, const osg::Vec4f& color, osg::Vec3Array& vertices, osg::Vec2Array& texCoords,
            osg::Vec4Array& colors)
        {
            const osg::Vec3f a = (right * std::cos(turn) + up * std::sin(turn)) * half;
            const osg::Vec3f b = (up * std::cos(turn) - right * std::sin(turn)) * half;
            const osg::Vec3f corners[4] = { centre - a - b, centre + a - b, centre + a + b, centre - a + b };
            const osg::Vec2f uvs[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
            for (const int index : { 0, 1, 2, 0, 2, 3 })
            {
                vertices.push_back(corners[index]);
                texCoords.push_back(uvs[index]);
                colors.push_back(color);
            }
        }

        osg::ref_ptr<osg::Geometry> spriteGeometry()
        {
            osg::ref_ptr<osg::Geometry> geometry = dynamicGeometry();
            geometry->setVertexArray(new osg::Vec3Array);
            geometry->setTexCoordArray(0, new osg::Vec2Array, osg::Array::BIND_PER_VERTEX);
            geometry->setColorArray(new osg::Vec4Array, osg::Array::BIND_PER_VERTEX);
            osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
            normals->push_back(sUp);
            geometry->setNormalArray(normals, osg::Array::BIND_OVERALL);
            geometry->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, 0));
            geometry->setCullingActive(false); // it moves every frame; its bound is not worth keeping
            return geometry;
        }

        /// Ages a burned end and cools its glow (its own clock, from its first update).
        class CapClock : public osg::NodeCallback
        {
        public:
            CapClock(osg::Geometry* glow, osg::ref_ptr<osg::Vec4Array> pattern, float cool)
                : mGlow(glow)
                , mPattern(std::move(pattern))
                , mCool(cool)
            {
            }

            void operator()(osg::Node* node, osg::NodeVisitor* nv) override
            {
                if (mGlow != nullptr && !mDone)
                {
                    const osg::FrameStamp* stamp = nv->getFrameStamp();
                    const double now = stamp != nullptr ? stamp->getSimulationTime() : 0.0;
                    if (mStart < 0.0)
                        mStart = now;
                    const float age = static_cast<float>(now - mStart);
                    const float glow = goreGlow(age, mCool) * (0.85f + 0.15f * std::sin(age * 27.f));
                    auto* colors = static_cast<osg::Vec4Array*>(mGlow->getColorArray());
                    for (std::size_t i = 0; i < colors->size() && i < mPattern->size(); ++i)
                        (*colors)[i] = (*mPattern)[i] * glow;
                    colors->dirty();
                    if (glow <= 0.f)
                    {
                        mGlow->setNodeMask(0);
                        mDone = true;
                    }
                }
                traverse(node, nv);
            }

        private:
            osg::ref_ptr<osg::Geometry> mGlow;
            osg::ref_ptr<osg::Vec4Array> mPattern;
            float mCool;
            double mStart = -1.0;
            bool mDone = false;
        };
    }

    const GoreLimbInfo& goreLimbInfo(GoreLimb limb)
    {
        const auto index = static_cast<std::size_t>(limb);
        return index < sLimbs.size() ? sLimbs[index] : sLimbs[0];
    }

    unsigned goreSeveredParts(unsigned limbs)
    {
        unsigned parts = 0;
        for (const GoreLimbInfo& info : sLimbs)
            if (info.mLimb != GoreLimb::None && (limbs & goreLimbBit(info.mLimb)) != 0)
                parts |= info.mParts;
        return parts;
    }

    GoreLimb nearestGoreLimb(const osg::Vec3f& contact, const std::vector<GoreLimbSegment>& limbs, float reach)
    {
        GoreLimb best = GoreLimb::None;
        float bestDistance = reach * reach;
        for (const GoreLimbSegment& limb : limbs)
        {
            if (limb.mLimb == GoreLimb::None)
                continue;
            const osg::Vec3f ab = limb.mTo - limb.mFrom;
            const float lengthSquared = ab.length2();
            const float t
                = lengthSquared > 0.f ? std::clamp(((contact - limb.mFrom) * ab) / lengthSquared, 0.f, 1.f) : 0.f;
            const float distance = (limb.mFrom + ab * t - contact).length2();
            if (distance <= bestDistance)
            {
                bestDistance = distance;
                best = limb.mLimb;
            }
        }
        return best;
    }

    void stepGoreBody(GoreBody& body, float dt, const GorePhysics& physics, const GoreSweep& sweep)
    {
        if (dt <= 0.f)
            return;
        if (body.mResting)
        {
            // A stopped limb turns over onto its side instead of standing on its end.
            if (body.mLongAxis.length2() > 0.f)
            {
                osg::Vec3f axis = body.mRotation * body.mLongAxis;
                axis.normalize();
                if (std::abs(axis.z()) > 0.02f)
                {
                    osg::Vec3f flat(axis.x(), axis.y(), 0.f);
                    if (flat.normalize() < 1e-3f)
                        flat = osg::Vec3f(1.f, 0.f, 0.f);
                    const float angle = std::acos(std::clamp(axis * flat, -1.f, 1.f));
                    osg::Vec3f turnAxis = axis ^ flat;
                    if (turnAxis.normalize() > 1e-6f)
                    {
                        const float step = std::min(angle, physics.mLieDownRate * dt);
                        body.mRotation = body.mRotation * osg::Quat(step, turnAxis);
                    }
                }
            }
            return;
        }

        body.mVelocity.z() -= physics.mGravity * dt;
        body.mVelocity *= std::max(0.f, 1.f - physics.mDrag * dt);
        const osg::Vec3f from = body.mPosition;
        const osg::Vec3f to = from + body.mVelocity * dt;
        osg::Vec3f hit;
        osg::Vec3f normal;
        osg::Vec3f path = to - from;
        const float length = path.normalize();
        // The sweep reaches the piece's surface ahead of its centre; where it
        // finds nothing, a short look down keeps the piece's underside out of a
        // floor it skims.
        bool touched = false;
        if (sweep)
        {
            touched = length > 0.f && sweep(from, to + path * body.mRadius, hit, normal);
            if (!touched)
                touched = sweep(to, to - sUp * body.mRadius, hit, normal);
        }
        if (touched && normal.normalize() > 0.f)
        {
            // Straight out of the surface, if it is in it: to where it was met would be downhill.
            body.mPosition = to + normal * std::max(0.f, (hit - to) * normal + body.mRadius);
            const float into = body.mVelocity * normal;
            if (into < 0.f)
            {
                const osg::Vec3f across = body.mVelocity - normal * into;
                body.mVelocity = across * (1.f - physics.mFriction) - normal * (into * physics.mBounce);
            }
            body.mSpin *= 0.6f;
            if (normal.z() > 0.6f && body.mVelocity.length() < physics.mRestSpeed)
            {
                body.mResting = true;
                body.mVelocity = osg::Vec3f();
                body.mSpin = osg::Vec3f();
                return;
            }
        }
        else
            body.mPosition = to;

        const float spin = body.mSpin.length();
        if (spin > 0.f)
            body.mRotation = body.mRotation * osg::Quat(spin * dt, body.mSpin / spin);
    }

    float goreGlow(float age, float cool)
    {
        if (cool <= 0.f)
            return 0.f;
        const float left = std::clamp(1.f - std::max(age, 0.f) / cool, 0.f, 1.f);
        return left * left;
    }

    std::vector<GoreLaunch> goreBurst(
        const osg::Vec3f& out, const osg::Vec3f& swing, int count, float sizeScale, unsigned seed)
    {
        std::mt19937 random(seed);
        osg::Vec3f outward = out;
        if (outward.normalize() == 0.f)
            outward = sUp;
        osg::Vec3f sweep = swing;
        sweep.normalize();
        std::vector<GoreLaunch> result;
        for (int i = 0; i < count; ++i)
        {
            GoreLaunch launch;
            launch.mVelocity = outward * uniform(random, 60.f, 170.f) + sweep * uniform(random, 0.f, 130.f)
                + sUp * uniform(random, 90.f, 230.f) + randomUnit(random) * uniform(random, 0.f, 60.f);
            launch.mSpin = randomUnit(random) * uniform(random, 4.f, 16.f);
            launch.mSize = uniform(random, 2.4f, 5.6f) * std::max(sizeScale, 0.1f);
            launch.mFlesh = uniform(random, 0.f, 1.f) < 0.45f;
            result.push_back(launch);
        }
        return result;
    }

    GoreChunkMesh makeGoreChunkMesh(float size, bool flesh, unsigned seed)
    {
        std::mt19937 random(seed);
        // An icosahedron split once, its corners pushed in and out and the whole
        // squashed: a lumpy, faceted piece.
        const float t = (1.f + std::sqrt(5.f)) * 0.5f;
        std::vector<osg::Vec3f> points = { { -1, t, 0 }, { 1, t, 0 }, { -1, -t, 0 }, { 1, -t, 0 }, { 0, -1, t },
            { 0, 1, t }, { 0, -1, -t }, { 0, 1, -t }, { t, 0, -1 }, { t, 0, 1 }, { -t, 0, -1 }, { -t, 0, 1 } };
        std::vector<std::array<unsigned, 3>> faces = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 },
            { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 },
            { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 },
            { 8, 6, 7 }, { 9, 8, 1 } };
        for (osg::Vec3f& point : points)
            point.normalize();
        std::map<std::pair<unsigned, unsigned>, unsigned> middles;
        const auto middle = [&](unsigned a, unsigned b) {
            const std::pair<unsigned, unsigned> key = std::minmax(a, b);
            auto found = middles.find(key);
            if (found != middles.end())
                return found->second;
            osg::Vec3f point = (points[a] + points[b]) * 0.5f;
            point.normalize();
            points.push_back(point);
            const auto index = static_cast<unsigned>(points.size() - 1);
            middles.emplace(key, index);
            return index;
        };
        std::vector<std::array<unsigned, 3>> split;
        for (const auto& [a, b, c] : faces)
        {
            const unsigned ab = middle(a, b);
            const unsigned bc = middle(b, c);
            const unsigned ca = middle(c, a);
            split.push_back({ a, ab, ca });
            split.push_back({ b, bc, ab });
            split.push_back({ c, ca, bc });
            split.push_back({ ab, bc, ca });
        }
        const osg::Vec3f squash(uniform(random, 0.7f, 1.25f), uniform(random, 0.7f, 1.25f), uniform(random, 0.5f, 1.f));
        const float half = size * 0.5f;
        for (osg::Vec3f& point : points)
        {
            point *= uniform(random, 0.72f, 1.12f);
            point = osg::Vec3f(point.x() * squash.x(), point.y() * squash.y(), point.z() * squash.z()) * half;
        }

        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array;
        osg::ref_ptr<osg::Vec3Array> glowVertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec3Array> glowNormals = new osg::Vec3Array;
        const float glowShare = flesh ? 0.22f : 0.32f;
        for (const auto& face : split)
        {
            const osg::Vec3f& a = points[face[0]];
            const osg::Vec3f& b = points[face[1]];
            const osg::Vec3f& c = points[face[2]];
            osg::Vec3f normal = (b - a) ^ (c - a);
            if (normal.normalize() == 0.f)
                normal = sUp;
            // Black char, flecks of grey ash, and on raw pieces dark red meat.
            osg::Vec4f color;
            const float pick = uniform(random, 0.f, 1.f);
            if (flesh && pick < 0.38f)
                color = osg::Vec4f(osg::Vec3f(0.34f, 0.08f, 0.05f) * uniform(random, 0.65f, 1.15f), 1.f);
            else if (pick > 0.9f)
                color = osg::Vec4f(osg::Vec3f(0.24f, 0.22f, 0.2f) * uniform(random, 0.8f, 1.2f), 1.f);
            else
                color = osg::Vec4f(osg::Vec3f(0.07f, 0.05f, 0.04f) * uniform(random, 0.6f, 1.5f), 1.f);
            for (const osg::Vec3f* corner : { &a, &b, &c })
            {
                vertices->push_back(*corner);
                normals->push_back(normal);
                colors->push_back(color);
            }
            if (uniform(random, 0.f, 1.f) < glowShare)
                for (const osg::Vec3f* corner : { &a, &b, &c })
                {
                    // Just proud of the char, so it is not hidden in it.
                    glowVertices->push_back(*corner * 1.03f + normal * 0.02f);
                    glowNormals->push_back(normal);
                }
        }

        GoreChunkMesh mesh;
        mesh.mChar = new osg::Geometry;
        mesh.mChar->setUseVertexBufferObjects(true);
        mesh.mChar->setVertexArray(vertices);
        mesh.mChar->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
        mesh.mChar->setColorArray(colors, osg::Array::BIND_PER_VERTEX);
        mesh.mChar->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices->size())));
        mesh.mChar->getOrCreateStateSet()->setAttributeAndModes(
            material(osg::Material::AMBIENT_AND_DIFFUSE, flesh ? 0.12f : 0.05f));
        mesh.mChar->setName("Jediwind Gore Chunk");

        if (glowVertices->empty())
        {
            glowVertices->push_back(osg::Vec3f());
            glowVertices->push_back(osg::Vec3f());
            glowVertices->push_back(osg::Vec3f());
            glowNormals->resize(3, sUp);
        }
        mesh.mGlow = dynamicGeometry();
        mesh.mGlow->setVertexArray(glowVertices);
        mesh.mGlow->setNormalArray(glowNormals, osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec4Array> glowColor = new osg::Vec4Array(1);
        (*glowColor)[0] = osg::Vec4f(sHot, 1.f);
        mesh.mGlow->setColorArray(glowColor, osg::Array::BIND_OVERALL);
        mesh.mGlow->addPrimitiveSet(
            new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(glowVertices->size())));
        makeHot(*mesh.mGlow->getOrCreateStateSet());
        mesh.mGlow->setName("Jediwind Gore Chunk Glow");
        return mesh;
    }

    osg::ref_ptr<osg::Group> makeGoreCap(float radius, float cool, bool startCold, unsigned seed)
    {
        std::mt19937 random(seed);
        constexpr int rim = 16;
        // A ragged disc, domed a little: burned meat, black at the edge.
        std::vector<osg::Vec3f> ring;
        for (int i = 0; i < rim; ++i)
        {
            const float angle = 2.f * osg::PIf * static_cast<float>(i) / rim;
            const float r = radius * uniform(random, 0.86f, 1.08f);
            ring.emplace_back(r * std::cos(angle), r * std::sin(angle), 0.f);
        }
        const osg::Vec3f top(0.f, 0.f, radius * 0.14f);

        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array;
        osg::ref_ptr<osg::Vec3Array> glowVertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec3Array> glowNormals = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec4Array> pattern = new osg::Vec4Array;
        for (int i = 0; i < rim; ++i)
        {
            const osg::Vec3f& a = ring[i];
            const osg::Vec3f& b = ring[(i + 1) % rim];
            // Each wedge split at half radius: a dark red middle and a black edge.
            const osg::Vec3f am = top + (a - top) * 0.5f;
            const osg::Vec3f bm = top + (b - top) * 0.5f;
            const osg::Vec4f meat(osg::Vec3f(0.2f, 0.05f, 0.035f) * uniform(random, 0.6f, 1.3f), 1.f);
            const osg::Vec4f charred(osg::Vec3f(0.05f, 0.04f, 0.035f) * uniform(random, 0.7f, 1.4f), 1.f);
            const auto triangle = [&](const osg::Vec3f& p, const osg::Vec3f& q, const osg::Vec3f& r,
                                      const osg::Vec4f& color) {
                osg::Vec3f normal = (q - p) ^ (r - p);
                if (normal.normalize() == 0.f)
                    normal = sUp;
                for (const osg::Vec3f* corner : { &p, &q, &r })
                {
                    vertices->push_back(*corner);
                    normals->push_back(normal);
                    colors->push_back(color);
                }
            };
            triangle(top, am, bm, meat);
            triangle(am, a, b, charred);
            triangle(am, b, bm, charred);

            // The glow: the rim hottest, the middle a duller red, some wedges brighter than others.
            const float heat = uniform(random, 0.55f, 1.f);
            const osg::Vec3f lift(0.f, 0.f, 0.05f);
            for (const auto& [corner, strength] : { std::pair{ top, 0.25f }, std::pair{ a * 0.97f, heat },
                     std::pair{ b * 0.97f, heat } })
            {
                glowVertices->push_back(corner + lift);
                glowNormals->push_back(sUp);
                pattern->push_back(osg::Vec4f(sHot * strength, 1.f));
            }
        }

        osg::ref_ptr<osg::Group> cap = new osg::Group;
        cap->setName("Jediwind Gore Cap");
        osg::ref_ptr<osg::Geometry> disc = new osg::Geometry;
        disc->setUseVertexBufferObjects(true);
        disc->setVertexArray(vertices);
        disc->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
        disc->setColorArray(colors, osg::Array::BIND_PER_VERTEX);
        disc->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices->size())));
        osg::StateSet* discState = disc->getOrCreateStateSet();
        discState->setAttributeAndModes(material(osg::Material::AMBIENT_AND_DIFFUSE, 0.15f));
        discState->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        cap->addChild(disc);

        osg::ref_ptr<osg::Geometry> glow = dynamicGeometry();
        glow->setVertexArray(glowVertices);
        glow->setNormalArray(glowNormals, osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec4Array> glowColors = new osg::Vec4Array(*pattern);
        glow->setColorArray(glowColors, osg::Array::BIND_PER_VERTEX);
        glow->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(glowVertices->size())));
        makeHot(*glow->getOrCreateStateSet());
        if (startCold)
            glow->setNodeMask(0);
        cap->addChild(glow);
        cap->addUpdateCallback(new CapClock(startCold ? nullptr : glow.get(), pattern, cool));
        return cap;
    }

    osg::ref_ptr<osg::Group> makeGoreCutFace(const std::vector<osg::Vec3f>& points,
        const std::vector<unsigned>& triangles, const osg::Vec3f& normal, float cool, bool startCold, unsigned seed)
    {
        std::mt19937 random(seed);
        osg::Vec3f facing = normal;
        if (facing.normalize() == 0.f)
            facing = sUp;

        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec4Array> colors = new osg::Vec4Array;
        osg::ref_ptr<osg::Vec3Array> glowVertices = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec3Array> glowNormals = new osg::Vec3Array;
        osg::ref_ptr<osg::Vec4Array> pattern = new osg::Vec4Array;
        const osg::Vec3f lift = facing * 0.06f;
        for (std::size_t i = 0; i + 2 < triangles.size(); i += 3)
        {
            if (std::max({ triangles[i], triangles[i + 1], triangles[i + 2] }) >= points.size())
                continue;
            const osg::Vec3f corners[3] = { points[triangles[i]], points[triangles[i + 1]], points[triangles[i + 2]] };
            // Each triangle split about its middle: the rim is black char, the inside dark burned meat.
            const osg::Vec3f middle = (corners[0] + corners[1] + corners[2]) / 3.f;
            const float heat = uniform(random, 0.55f, 1.f);
            for (int c = 0; c < 3; ++c)
            {
                const osg::Vec3f& a = corners[c];
                const osg::Vec3f& b = corners[(c + 1) % 3];
                const float pick = uniform(random, 0.f, 1.f);
                const osg::Vec4f charred(osg::Vec3f(0.05f, 0.04f, 0.035f) * uniform(random, 0.7f, 1.4f), 1.f);
                const osg::Vec4f inside = pick > 0.88f
                    ? osg::Vec4f(osg::Vec3f(0.22f, 0.2f, 0.18f) * uniform(random, 0.8f, 1.2f), 1.f)
                    : osg::Vec4f(osg::Vec3f(0.2f, 0.05f, 0.035f) * uniform(random, 0.6f, 1.3f), 1.f);
                for (const auto& [corner, color] : { std::pair{ a, charred }, std::pair{ b, charred },
                         std::pair{ middle, inside } })
                {
                    vertices->push_back(corner);
                    normals->push_back(facing);
                    colors->push_back(color);
                }
                // The glow: hottest along the rim, a duller red inside.
                for (const auto& [corner, strength] : { std::pair{ a, heat }, std::pair{ b, heat },
                         std::pair{ middle, 0.3f } })
                {
                    glowVertices->push_back(corner + lift);
                    glowNormals->push_back(facing);
                    pattern->push_back(osg::Vec4f(sHot * strength, 1.f));
                }
            }
        }
        if (vertices->empty())
            return nullptr;

        osg::ref_ptr<osg::Group> cap = new osg::Group;
        cap->setName("Jediwind Gore Cap");
        osg::ref_ptr<osg::Geometry> flesh = new osg::Geometry;
        flesh->setUseVertexBufferObjects(true);
        flesh->setVertexArray(vertices);
        flesh->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
        flesh->setColorArray(colors, osg::Array::BIND_PER_VERTEX);
        flesh->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices->size())));
        osg::StateSet* fleshState = flesh->getOrCreateStateSet();
        fleshState->setAttributeAndModes(material(osg::Material::AMBIENT_AND_DIFFUSE, 0.15f));
        fleshState->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        cap->addChild(flesh);

        osg::ref_ptr<osg::Geometry> glow = dynamicGeometry();
        glow->setVertexArray(glowVertices);
        glow->setNormalArray(glowNormals, osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec4Array> glowColors = new osg::Vec4Array(*pattern);
        glow->setColorArray(glowColors, osg::Array::BIND_PER_VERTEX);
        glow->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(glowVertices->size())));
        makeHot(*glow->getOrCreateStateSet());
        glow->getOrCreateStateSet()->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        if (startCold)
            glow->setNodeMask(0);
        cap->addChild(glow);
        cap->addUpdateCallback(new CapClock(startCold ? nullptr : glow.get(), pattern, cool));
        return cap;
    }

    osg::Matrixf goreCapFrame(const osg::Vec3f& joint, const osg::Vec3f& normal)
    {
        osg::Vec3f n = normal;
        if (n.normalize() == 0.f)
            n = sUp;
        const osg::Vec3f along = std::abs(n.z()) < 0.9f ? sUp : osg::Vec3f(1.f, 0.f, 0.f);
        return bodyMarkFrame(joint, n, along, 0.f);
    }

    class GoreParticles::View : public SceneUtil::NodeCallback<GoreParticles::View, osg::Node*, osgUtil::CullVisitor*>
    {
    public:
        void operator()(osg::Node* node, osgUtil::CullVisitor* cv)
        {
            // The reflection's, the shadows' and the map's cameras draw the same squares.
            const osg::Camera* camera = cv->getCurrentCamera();
            if (camera != nullptr && camera->getName() == Constants::SceneCamera)
            {
                const osg::Matrixd& view = camera->getViewMatrix();
                mRight = osg::Vec3f(view(0, 0), view(1, 0), view(2, 0));
                mUp = osg::Vec3f(view(0, 1), view(1, 1), view(2, 1));
                mKnown = true;
            }
            traverse(node, cv);
        }

        osg::Vec3f mRight;
        osg::Vec3f mUp;
        bool mKnown = false;
    };

    GoreParticles::~GoreParticles() = default;

    GoreParticles::GoreParticles()
        : mView(new View)
        , mNode(new osg::Group)
        , mSmokeGeometry(spriteGeometry())
        , mEmberGeometry(spriteGeometry())
    {
        mNode->setName("Jediwind Gore Particles");

        osg::StateSet* smoke = mSmokeGeometry->getOrCreateStateSet();
        smoke->setAttributeAndModes(material(osg::Material::AMBIENT_AND_DIFFUSE, 0.f));
        smoke->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
        smoke->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        smoke->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        smoke->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
        smoke->setTextureAttributeAndModes(0, smokeTexture());
        mSmokeGeometry->setName("Jediwind Gore Smoke");

        osg::StateSet* embers = mEmberGeometry->getOrCreateStateSet();
        makeHot(*embers);
        embers->setTextureAttributeAndModes(0, emberTexture());
        mEmberGeometry->setName("Jediwind Gore Embers");

        mNode->addChild(mSmokeGeometry);
        mNode->addChild(mEmberGeometry);
        mNode->addCullCallback(mView);
    }

    void GoreParticles::puff(const osg::Vec3f& where, const osg::Vec3f& velocity, float size, float life, float darkness)
    {
        if (mSmoke.size() >= sMaxSmoke)
            mSmoke.erase(mSmoke.begin());
        Particle particle;
        particle.mPosition = where;
        particle.mVelocity = velocity;
        particle.mLife = std::max(life, 0.05f);
        particle.mSize = size;
        particle.mShade = std::clamp(darkness, 0.f, 1.f);
        particle.mTurn = static_cast<float>(mSmoke.size() * 37 % 360) * osg::PIf / 180.f;
        mSmoke.push_back(particle);
    }

    void GoreParticles::ember(const osg::Vec3f& where, const osg::Vec3f& velocity, float life)
    {
        if (mEmbers.size() >= sMaxEmbers)
            mEmbers.erase(mEmbers.begin());
        Particle particle;
        particle.mPosition = where;
        particle.mVelocity = velocity;
        particle.mLife = std::max(life, 0.05f);
        particle.mSize = 0.55f;
        particle.mTurn = static_cast<float>(mEmbers.size() * 53 % 360) * osg::PIf / 180.f;
        mEmbers.push_back(particle);
    }

    void GoreParticles::update(float dt)
    {
        for (Particle& smoke : mSmoke)
        {
            smoke.mAge += dt;
            // It rises on its own heat and slows in the air.
            smoke.mVelocity *= std::max(0.f, 1.f - 1.2f * dt);
            smoke.mVelocity.z() += 22.f * dt;
            smoke.mPosition += smoke.mVelocity * dt;
        }
        std::erase_if(mSmoke, [](const Particle& p) { return p.mAge >= p.mLife; });
        for (Particle& ember : mEmbers)
        {
            ember.mAge += dt;
            ember.mVelocity *= std::max(0.f, 1.f - 0.8f * dt);
            ember.mVelocity.z() -= 240.f * dt;
            ember.mPosition += ember.mVelocity * dt;
        }
        std::erase_if(mEmbers, [](const Particle& p) { return p.mAge >= p.mLife; });
        rebuild();
    }

    void GoreParticles::clear()
    {
        mSmoke.clear();
        mEmbers.clear();
        rebuild();
    }

    void GoreParticles::rebuild()
    {
        const View& view = *mView;
        const auto fill = [&view](osg::Geometry& geometry, const std::vector<Particle>& particles, bool smoke) {
            auto* vertices = static_cast<osg::Vec3Array*>(geometry.getVertexArray());
            auto* texCoords = static_cast<osg::Vec2Array*>(geometry.getTexCoordArray(0));
            auto* colors = static_cast<osg::Vec4Array*>(geometry.getColorArray());
            vertices->clear();
            texCoords->clear();
            colors->clear();
            // Facing the camera as last drawn; crossed until it is known.
            const auto sprite = [&](const osg::Vec3f& centre, float half, float turn, const osg::Vec4f& color) {
                if (view.mKnown)
                    facingSprite(centre, half, turn, view.mRight, view.mUp, color, *vertices, *texCoords, *colors);
                else
                    crossedSprite(centre, half, turn, color, *vertices, *texCoords, *colors);
            };
            for (const Particle& p : particles)
            {
                const float t = std::clamp(p.mAge / p.mLife, 0.f, 1.f);
                if (smoke)
                {
                    // Grey to near black, in quickly, thinning out as it spreads.
                    const float shade = 0.42f - 0.3f * p.mShade;
                    const float alpha = 0.6f * std::min(1.f, p.mAge / 0.15f) * std::pow(1.f - t, 1.5f);
                    sprite(p.mPosition, p.mSize * (1.f + 1.8f * t), p.mTurn + t,
                        osg::Vec4f(shade, shade * 0.97f, shade * 0.94f, alpha));
                }
                else
                {
                    // White-yellow, then orange, then a dull red going out.
                    const float heat = 1.f - t;
                    const osg::Vec3f color(1.f, 0.35f + 0.5f * heat * heat, 0.08f + 0.3f * heat * heat * heat);
                    sprite(p.mPosition, p.mSize * (0.6f + 0.4f * heat), p.mTurn, osg::Vec4f(color * heat, 1.f));
                }
            }
            vertices->dirty();
            texCoords->dirty();
            colors->dirty();
            static_cast<osg::DrawArrays*>(geometry.getPrimitiveSet(0))->setCount(static_cast<GLsizei>(vertices->size()));
            geometry.dirtyBound();
        };
        fill(*mSmokeGeometry, mSmoke, true);
        fill(*mEmberGeometry, mEmbers, false);
    }

    osg::Vec3f slideDirection(const osg::Vec3f& out, const osg::Vec3f& swing)
    {
        osg::Vec3f normal = out;
        if (normal.normalize() <= 0.f)
            normal = sUp;
        const auto along = [&](const osg::Vec3f& way) { return way - normal * (way * normal); };
        osg::Vec3f level = along(swing);
        level.normalize();
        // (Downhill is as long as the cut is steep: 0 for a level one.)
        osg::Vec3f direction = along(-sUp) + level * 0.35f;
        if (direction.normalize() < 1e-4f)
        {
            direction = along(osg::Vec3f(1.f, 0.f, 0.f));
            if (direction.normalize() < 1e-4f)
                direction = osg::Vec3f(0.f, 1.f, 0.f);
        }
        direction += normal * 0.12f;
        direction.normalize();
        return direction;
    }

    float slideSpeed(float age)
    {
        return 12.f + 34.f * std::max(age, 0.f);
    }

    GoreSystem::GoreSystem(osg::Group* parent, std::function<void(osg::Node&)> prepare)
        : mParent(parent)
        , mRoot(new osg::Group)
        , mPrepare(std::move(prepare))
    {
        mRoot->setName("Jediwind Gore");
        if (mPrepare)
            mPrepare(*mParticles.getNode());
        mRoot->addChild(mParticles.getNode());
        if (mParent != nullptr)
            mParent->addChild(mRoot);
    }

    GoreSystem::~GoreSystem()
    {
        if (mParent != nullptr)
            mParent->removeChild(mRoot);
    }

    float GoreSystem::random(float low, float high)
    {
        return uniform(mRandom, low, high);
    }

    void GoreSystem::add(Debris debris)
    {
        // Past the limit the oldest piece of the same kind goes.
        const bool limb = debris.mLimb;
        std::size_t count = 0;
        for (const Debris& other : mDebris)
            count += other.mLimb == limb ? 1 : 0;
        if (count >= (limb ? sMaxLimbs : sMaxChunks))
        {
            const auto oldest = std::find_if(
                mDebris.begin(), mDebris.end(), [limb](const Debris& other) { return other.mLimb == limb; });
            if (oldest != mDebris.end())
            {
                mRoot->removeChild(oldest->mNode);
                mDebris.erase(oldest);
            }
        }
        debris.mNode->addCullCallback(new SceneUtil::LightListCallback);
        if (debris.mLimp == nullptr)
            debris.mNode->setMatrix(
                osg::Matrix::rotate(debris.mBody.mRotation) * osg::Matrix::translate(debris.mBody.mPosition));
        mRoot->addChild(debris.mNode);
        mDebris.push_back(std::move(debris));
    }

    void GoreSystem::addChunks(
        const osg::Vec3f& where, const osg::Vec3f& out, const osg::Vec3f& swing, int count, float sizeScale)
    {
        const std::vector<GoreLaunch> launches = goreBurst(out, swing, count, sizeScale, ++mSeed * 7919u);
        for (const GoreLaunch& launch : launches)
        {
            const GoreChunkMesh mesh = makeGoreChunkMesh(launch.mSize, launch.mFlesh, ++mSeed * 104729u);
            Debris debris;
            debris.mNode = new osg::MatrixTransform;
            debris.mNode->setName("Jediwind Gore Debris");
            debris.mNode->addChild(mesh.mChar);
            debris.mNode->addChild(mesh.mGlow);
            if (mPrepare)
                mPrepare(*debris.mNode);
            debris.mGlow = mesh.mGlow;
            osg::Vec3f start = launch.mVelocity;
            start.normalize();
            debris.mBody.mPosition = where + start * 1.5f;
            debris.mBody.mVelocity = launch.mVelocity;
            debris.mBody.mSpin = launch.mSpin;
            debris.mBody.mRotation = osg::Quat(random(0.f, 2.f * osg::PIf), randomUnit(mRandom));
            debris.mBody.mRadius = launch.mSize * 0.4f;
            debris.mLife = sChunkLife * random(0.8f, 1.2f);
            debris.mCool = random(2.5f, 4.5f);
            debris.mSmokeTime = random(1.8f, 3.2f);
            debris.mSink = 0.f;
            add(std::move(debris));
        }
    }

    void GoreSystem::setHeld(bool held)
    {
        if (held == mHeld)
            return;
        mHeld = held;
        for (const Sizzle& sizzle : std::exchange(mWaiting, {}))
            addSizzle(sizzle.mWhere, sizzle.mOut, sizzle.mStrength);
    }

    void GoreSystem::addSizzle(const osg::Vec3f& where, const osg::Vec3f& out, float strength)
    {
        if (mHeld)
        {
            constexpr std::size_t most = 80;
            if (mWaiting.size() < most)
                mWaiting.push_back({ where, out, strength });
            return;
        }
        osg::Vec3f outward = out;
        if (outward.normalize() == 0.f)
            outward = sUp;
        const int puffs = std::max(1, static_cast<int>(std::lround(3.f * strength)));
        for (int i = 0; i < puffs; ++i)
            mParticles.puff(where + randomUnit(mRandom) * 1.5f,
                outward * random(8.f, 20.f) + sUp * random(10.f, 25.f), random(2.4f, 4.f) * std::sqrt(strength),
                random(1.f, 2.f), random(0.1f, 0.45f));
        const int embers = static_cast<int>(std::lround(random(3.f, 7.f) * strength));
        for (int i = 0; i < embers; ++i)
            mParticles.ember(where,
                outward * random(30.f, 90.f) + sUp * random(30.f, 100.f) + randomUnit(mRandom) * random(0.f, 40.f),
                random(0.35f, 0.9f));
    }

    void GoreSystem::addLimb(osg::ref_ptr<osg::Node> piece, const osg::Vec3f& joint, const osg::Vec3f& normal,
        const osg::Vec3f& along, float capRadius, const osg::Vec3f& velocity, const osg::Vec3f& spin)
    {
        if (piece == nullptr)
            return;
        const osg::BoundingSphere bound = piece->getBound();
        const osg::Vec3f centre = bound.valid() ? osg::Vec3f(bound.center()) : joint;

        osg::ref_ptr<osg::MatrixTransform> inner = new osg::MatrixTransform(osg::Matrix::translate(-centre));
        inner->addChild(piece);
        osg::ref_ptr<osg::MatrixTransform> capPlace = new osg::MatrixTransform(goreCapFrame(joint, normal));
        capPlace->addChild(makeGoreCap(capRadius, 6.f, false, ++mSeed * 15485863u));
        if (mPrepare)
            mPrepare(*capPlace);
        inner->addChild(capPlace);

        Debris debris;
        debris.mLimb = true;
        debris.mNode = new osg::MatrixTransform;
        debris.mNode->setName("Jediwind Gore Limb");
        debris.mNode->addChild(inner);
        if (mPrepare)
        {
            // Only the mask: the piece itself has been through the shader pass already.
            const osg::Node::NodeMask mask = capPlace->getNodeMask();
            debris.mNode->setNodeMask(mask);
        }
        debris.mBody.mPosition = centre;
        debris.mBody.mVelocity = velocity;
        debris.mBody.mSpin = spin;
        debris.mBody.mRadius = capRadius * 0.85f;
        osg::Vec3f axis = along;
        if (axis.normalize() > 0.f)
            debris.mBody.mLongAxis = axis;
        debris.mSmokeAt = joint - centre;
        debris.mLife = sLimbLife;
        debris.mCool = 6.f;
        debris.mSmokeTime = 7.f;
        debris.mSink = 0.f;
        add(std::move(debris));
    }

    void GoreSystem::addPiece(osg::ref_ptr<osg::Node> piece, const osg::Vec3f& cut, const osg::Vec3f& along,
        float radius, const osg::Vec3f& velocity, const osg::Vec3f& spin, const std::optional<GoreSlide>& slide)
    {
        if (piece == nullptr)
            return;
        const osg::BoundingSphere bound = piece->getBound();
        const osg::Vec3f centre = bound.valid() ? osg::Vec3f(bound.center()) : cut;

        osg::ref_ptr<osg::MatrixTransform> inner = new osg::MatrixTransform(osg::Matrix::translate(-centre));
        inner->addChild(piece);

        Debris debris;
        debris.mLimb = true;
        debris.mNode = new osg::MatrixTransform;
        debris.mNode->setName("Jediwind Gore Limb");
        debris.mNode->addChild(inner);
        if (mPrepare)
        {
            // Only the mask: the piece has been through the shader pass already.
            osg::ref_ptr<osg::Group> probe = new osg::Group;
            mPrepare(*probe);
            debris.mNode->setNodeMask(probe->getNodeMask());
        }
        debris.mBody.mPosition = centre;
        debris.mBody.mVelocity = velocity;
        debris.mBody.mSpin = spin;
        debris.mBody.mRadius = std::max(radius, 1.f);
        debris.mSlide = slide;
        debris.mSlideSpin = spin;
        osg::Vec3f axis = along;
        if (axis.normalize() > 0.f)
            debris.mBody.mLongAxis = axis;
        debris.mSmokeAt = cut - centre;
        debris.mLife = sLimbLife;
        debris.mCool = 6.f;
        debris.mSmokeTime = 7.f;
        debris.mSink = 0.f;
        add(std::move(debris));
    }

    void GoreSystem::addLimpPiece(const std::vector<osg::ref_ptr<osg::Node>>& nodes, std::vector<LimpPart> parts,
        std::vector<osg::Vec3f> points, std::vector<float> radii, const osg::Vec3f& velocity, const osg::Vec3f& spin,
        const std::optional<GoreSlide>& slide)
    {
        if (nodes.empty() || nodes.size() != parts.size() || points.empty())
            return;
        Debris debris;
        debris.mLimb = true;
        debris.mNode = new osg::MatrixTransform;
        debris.mNode->setName("Jediwind Gore Limb");
        for (const osg::ref_ptr<osg::Node>& node : nodes)
        {
            osg::ref_ptr<osg::MatrixTransform> part = new osg::MatrixTransform;
            part->setName("Severed Part");
            if (node != nullptr)
                part->addChild(node);
            debris.mNode->addChild(part);
            debris.mLimpParts.push_back(part);
        }
        if (mPrepare)
        {
            // Only the mask: the piece has been through the shader pass already.
            osg::ref_ptr<osg::Group> probe = new osg::Group;
            mPrepare(*probe);
            debris.mNode->setNodeMask(probe->getNodeMask());
        }
        debris.mLimp = std::make_shared<LimpBody>(std::move(points), std::move(radii), std::move(parts));
        debris.mLimp->give(velocity, spin);
        debris.mSlide = slide;
        debris.mSlideSpin = spin;
        debris.mBody.mPosition = debris.mLimp->getMiddle();
        debris.mBody.mVelocity = velocity;
        debris.mBody.mRadius = 4.f;
        debris.mLife = sLimbLife;
        debris.mCool = 6.f;
        debris.mSmokeTime = 7.f;
        debris.mSink = 0.f;
        add(std::move(debris));
    }

    const LimpBody* GoreSystem::getPieceLimp(const osg::Node* piece) const
    {
        for (const Debris& debris : mDebris)
            if (debris.mNode.get() == piece)
                return debris.mLimp.get();
        return nullptr;
    }

    std::vector<osg::ref_ptr<osg::MatrixTransform>> GoreSystem::getPieces(float leastAge) const
    {
        std::vector<osg::ref_ptr<osg::MatrixTransform>> pieces;
        for (const Debris& debris : mDebris)
            if (debris.mLimb && debris.mBladeAge >= leastAge)
                pieces.push_back(debris.mNode);
        return pieces;
    }

    std::optional<osg::Vec3f> GoreSystem::removePiece(const osg::Node* piece)
    {
        const auto found = std::find_if(mDebris.begin(), mDebris.end(),
            [piece](const Debris& debris) { return debris.mLimb && debris.mNode.get() == piece; });
        if (found == mDebris.end())
            return std::nullopt;
        const osg::Vec3f velocity = found->mSlide ? found->mSlide->mDirection * slideSpeed(found->mSlideAge)
            : found->mLimp != nullptr             ? found->mLimp->getVelocity()
            : found->mBody.mResting ? osg::Vec3f()
                                    : found->mBody.mVelocity;
        mRoot->removeChild(found->mNode);
        mDebris.erase(found);
        return velocity;
    }

    void GoreSystem::addSmokingCap(osg::Node* cap)
    {
        if (cap == nullptr)
            return;
        SmokingCap smoking;
        smoking.mCap = cap;
        mCaps.push_back(smoking);
    }

    void GoreSystem::addSmokingWound(osg::Node* anchor, float seconds)
    {
        if (anchor == nullptr || seconds <= 0.f)
            return;
        if (mCaps.size() >= sMaxSmoking)
            mCaps.erase(mCaps.begin());
        SmokingCap smoking;
        smoking.mCap = anchor;
        smoking.mLife = seconds;
        smoking.mWound = true;
        mCaps.push_back(smoking);
    }

    void GoreSystem::emitSmoke(Debris& debris, float dt)
    {
        if (mHeld)
            return;
        debris.mSmokeAge += dt;
        if (debris.mSmokeAge >= debris.mSmokeTime)
            return;
        debris.mSmokeWait -= dt;
        if (debris.mSmokeWait > 0.f)
            return;
        const float share = debris.mSmokeAge / debris.mSmokeTime;
        debris.mSmokeWait = (0.05f + 0.25f * share) * random(0.6f, 1.4f) * (debris.mLimb ? 0.6f : 1.f);
        const osg::Vec3f where = debris.mBody.mRotation * debris.mSmokeAt + debris.mBody.mPosition;
        // A fast piece covers many puffs' widths between two, so the way it came is filled in: a trail,
        // not a row of dots.
        const osg::Vec3f from = debris.mLastSmoke.value_or(where);
        debris.mLastSmoke = where;
        const int puffs = std::clamp(static_cast<int>((where - from).length() / 5.f), 1, 4);
        for (int i = 1; i <= puffs; ++i)
        {
            const float size = debris.mLimb ? random(2.8f, 4.4f) : random(2.2f, 3.6f);
            mParticles.puff(from + (where - from) * (static_cast<float>(i) / puffs),
                osg::Vec3f(random(-4.f, 4.f), random(-4.f, 4.f), random(8.f, 22.f)), size, random(0.9f, 1.8f),
                random(0.1f, 0.45f));
        }
        if (goreGlow(debris.mAge, debris.mCool) > 0.2f && random(0.f, 1.f) < 0.45f)
            mParticles.ember(where, randomUnit(mRandom) * random(10.f, 40.f) + sUp * random(20.f, 70.f),
                random(0.3f, 0.8f));
    }

    bool GoreSystem::slide(Debris& debris, float dt)
    {
        if (!debris.mSlide)
            return false;
        // (Placed every frame, not in the limp body's fixed steps: in True Balance those are far apart.)
        debris.mSlideAge += dt;
        const osg::Vec3f velocity = debris.mSlide->mDirection * slideSpeed(debris.mSlideAge);
        if (debris.mLimp != nullptr)
            debris.mLimp->move(velocity * dt);
        else
            debris.mBody.mPosition += velocity * dt;
        if (debris.mSlideAge < debris.mSlide->mSeconds)
            return true;
        // Off it: it falls, going as it went and toppling a little.
        constexpr float topple = 0.35f;
        if (debris.mLimp != nullptr)
            debris.mLimp->give(velocity, debris.mSlideSpin * topple);
        else
        {
            debris.mBody.mVelocity = velocity;
            debris.mBody.mSpin = debris.mSlideSpin * topple;
        }
        debris.mSlide.reset();
        return true;
    }

    void GoreSystem::update(float dt, float bladeDt)
    {
        if (dt <= 0.f)
            return;
        for (Debris& debris : mDebris)
        {
            debris.mAge += dt;
            debris.mBladeAge += bladeDt > 0.f ? bladeDt : dt;
            const bool sliding = slide(debris, dt);
            if (debris.mLimp != nullptr)
            {
                if (!sliding)
                    debris.mLimp->step(dt, mLimpPhysics, mSweep);
                for (std::size_t i = 0; i < debris.mLimpParts.size(); ++i)
                    debris.mLimpParts[i]->setMatrix(debris.mLimp->getPartMatrix(i));
                debris.mBody.mPosition = debris.mLimp->getMiddle();
                debris.mBody.mResting = debris.mLimp->isAsleep();
            }
            else if (!sliding)
                stepGoreBody(debris.mBody, dt, mPhysics, mSweep);
            emitSmoke(debris, dt);
            if (debris.mGlow != nullptr)
            {
                const float glow = goreGlow(debris.mAge, debris.mCool)
                    * (0.8f + 0.2f * std::sin(debris.mAge * 23.f + debris.mBody.mRadius * 7.f));
                setOverallColor(*debris.mGlow, osg::Vec4f(sHot * glow, 1.f));
                debris.mGlow->setNodeMask(glow > 0.f ? ~0u : 0u);
            }
            // At the end of its life it sinks out of sight.
            constexpr float sinkTime = 3.f;
            const float sinking = std::clamp((debris.mAge - (debris.mLife - sinkTime)) / sinkTime, 0.f, 1.f);
            debris.mSink = sinking * (debris.mLimb ? 14.f : 4.f);
            if (debris.mLimp != nullptr)
                debris.mNode->setMatrix(osg::Matrix::translate(-sUp * debris.mSink));
            else
                debris.mNode->setMatrix(osg::Matrix::rotate(debris.mBody.mRotation)
                    * osg::Matrix::translate(debris.mBody.mPosition - sUp * debris.mSink));
        }
        std::erase_if(mDebris, [this](const Debris& debris) {
            if (debris.mAge < debris.mLife)
                return false;
            mRoot->removeChild(debris.mNode);
            return true;
        });

        for (SmokingCap& smoking : mCaps)
        {
            if (mHeld)
                break;
            smoking.mAge += dt;
            osg::ref_ptr<osg::Node> cap;
            if (!smoking.mCap.lock(cap) || cap->getNumParents() == 0)
            {
                smoking.mAge = std::numeric_limits<float>::max();
                continue;
            }
            smoking.mWait -= dt;
            if (smoking.mWait > 0.f)
                continue;
            const float share = std::min(1.f, smoking.mAge / smoking.mLife);
            smoking.mWait = (0.06f + 0.3f * share) * random(0.6f, 1.4f);
            const osg::MatrixList matrices = cap->getWorldMatrices();
            if (matrices.empty())
                continue;
            const osg::Vec3f where = osg::Vec3f() * matrices.front();
            if (smoking.mWound)
            {
                smoking.mWait *= 0.75f;
                // A thin thread from along the slash, curling off the body and up.
                osg::Vec3f out = osg::Matrix::transform3x3(osg::Vec3f(0, 0, 1), matrices.front());
                out.normalize();
                const osg::Vec3f from = osg::Vec3f(random(-4.f, 4.f), random(-0.8f, 0.8f), 0.6f) * matrices.front();
                mParticles.puff(from, out * random(6.f, 14.f) + sUp * random(12.f, 26.f) + randomUnit(mRandom) * 3.f,
                    random(2.4f, 4.f) * (1.f - 0.35f * share), random(1.3f, 2.6f), random(0.f, 0.35f));
                if (share < 0.6f && random(0.f, 1.f) < 0.5f * (1.f - share))
                    mParticles.ember(from, out * random(20.f, 60.f) + sUp * random(10.f, 60.f) + randomUnit(mRandom) * 20.f,
                        random(0.25f, 0.6f));
                continue;
            }
            mParticles.puff(where, osg::Vec3f(random(-3.f, 3.f), random(-3.f, 3.f), random(8.f, 20.f)),
                random(2.f, 3.6f), random(1.2f, 2.4f), random(0.35f, 0.75f));
            if (share < 0.5f && random(0.f, 1.f) < 0.35f)
                mParticles.ember(where, randomUnit(mRandom) * random(10.f, 30.f) + sUp * random(20.f, 60.f),
                    random(0.3f, 0.7f));
        }
        std::erase_if(mCaps, [](const SmokingCap& smoking) { return smoking.mAge >= smoking.mLife; });

        mParticles.update(dt);
    }

    void GoreSystem::clear()
    {
        for (const Debris& debris : mDebris)
            mRoot->removeChild(debris.mNode);
        mDebris.clear();
        mCaps.clear();
        mWaiting.clear();
        mParticles.clear();
    }

    std::size_t GoreSystem::getChunkCount() const
    {
        return static_cast<std::size_t>(
            std::count_if(mDebris.begin(), mDebris.end(), [](const Debris& debris) { return !debris.mLimb; }));
    }

    std::size_t GoreSystem::getLimbCount() const
    {
        return static_cast<std::size_t>(
            std::count_if(mDebris.begin(), mDebris.end(), [](const Debris& debris) { return debris.mLimb; }));
    }
}
