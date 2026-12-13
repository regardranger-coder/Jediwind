#include "effectinstance.hpp"

#include <components/sceneutil/depth.hpp>
#include <components/sceneutil/extradata.hpp>

#include <osg/BlendFunc>
#include <osg/Geometry>
#include <osg/Material>
#include <osg/Math>

#include <algorithm>
#include <cmath>

namespace Jediwind::Effects
{
    namespace
    {
        /// White, alpha and brightness falling off from the centre.
        osg::ref_ptr<osg::Texture2D> glowTexture()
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
                        const float glow = std::exp(-(u * u + v * v) * 4.f) * std::max(0.f, 1.f - (u * u + v * v));
                        const auto value = static_cast<unsigned char>(std::lround(255.f * glow));
                        unsigned char* pixel = image->data(x, y);
                        pixel[0] = pixel[1] = pixel[2] = pixel[3] = value;
                    }
                osg::ref_ptr<osg::Texture2D> result = new osg::Texture2D(image);
                result->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
                result->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
                return result;
            }();
            return texture;
        }

        /// Two unit vectors across `axis`, completing a right-handed frame.
        void across(const osg::Vec3f& axis, osg::Vec3f& first, osg::Vec3f& second)
        {
            const osg::Vec3f helper = std::abs(axis.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0);
            first = helper ^ axis;
            first.normalize();
            second = axis ^ first;
        }

        float lerp(const float (&values)[2], float factor)
        {
            return values[0] + (values[1] - values[0]) * factor;
        }

        void addQuad(osg::Vec3Array& vertices, osg::Vec2Array& texCoords, osg::Vec4Array& colors,
            const osg::Vec3f& centre, const osg::Vec3f& halfU, const osg::Vec3f& halfV, const osg::Vec4f& color)
        {
            const osg::Vec3f corners[4]
                = { centre - halfU - halfV, centre + halfU - halfV, centre + halfU + halfV, centre - halfU + halfV };
            const osg::Vec2f uvs[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
            for (const int index : { 0, 1, 2, 0, 2, 3 })
            {
                vertices.push_back(corners[index]);
                texCoords.push_back(uvs[index]);
                colors.push_back(color);
            }
        }

        /// Fades what is nearer to the eye than an arm's length or so; it is gone right before it.
        float clearOfEye(float distance)
        {
            constexpr float gone = 25.f;
            constexpr float whole = 130.f;
            const float t = std::clamp((distance - gone) / (whole - gone), 0.f, 1.f);
            return t * t;
        }

        bool hasAlpha(const osg::Texture2D& texture)
        {
            const osg::Image* image = texture.getImage();
            if (image == nullptr)
                return true;
            switch (osg::Image::computePixelFormat(image->getPixelFormat()))
            {
                case GL_RGB:
                case GL_LUMINANCE:
                    return false;
                default:
                    return true;
            }
        }
    }

    osg::ref_ptr<osg::Texture2D> effectGlowTexture()
    {
        return glowTexture();
    }

    EffectInstance::EffectInstance(const EffectFile& file, const EffectTextureLoader& loadTexture,
        const osg::Vec3f& axis, float unitScale, unsigned seed, EffectDetail detail,
        const EffectShaderFinder& findShader)
        : mFile(file)
        , mDetail(detail)
        , mRandom(seed)
        , mNode(new osg::Group)
    {
        mAxes[0] = axis;
        mAxes[0].normalize();
        across(mAxes[0], mAxes[1], mAxes[2]);

        osg::StateSet* state = mNode->getOrCreateStateSet();
        osg::ref_ptr<osg::Material> material = new osg::Material;
        material->setColorMode(osg::Material::EMISSION);
        material->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        material->setSpecular(osg::Material::FRONT_AND_BACK, osg::Vec4f(0, 0, 0, 1));
        state->setAttributeAndModes(material);
        mMaterial = material;
        // Jedi Academy draws these with blendFunc GL_ONE GL_ONE; colours are premultiplied by alpha.
        state->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE));
        // AutoDepth follows the renderer's reversed-Z setting; a plain osg::Depth would fail every test there.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false));
        state->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
        state->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);

        if (mDetail == EffectDetail::World)
        {
            playInWorld(mFile, loadTexture, findShader, unitScale, 0.f);
            for (Emitter& emitter : mEmitters)
                rebuild(emitter);
            return;
        }

        for (const Primitive& primitive : mFile.mPrimitives)
        {
            if (primitive.mType != PrimitiveType::Particle && primitive.mType != PrimitiveType::Tail)
                continue;
            Emitter emitter;
            emitter.mPrimitive = &primitive;
            spawn(emitter, unitScale);

            osg::ref_ptr<osg::Texture2D> texture;
            if (!primitive.mShaders.empty())
            {
                const std::size_t pick = std::min(primitive.mShaders.size() - 1,
                    static_cast<std::size_t>(random() * static_cast<float>(primitive.mShaders.size())));
                texture = loadTexture(primitive.mShaders[pick]);
            }

            emitter.mCovers = mDetail == EffectDetail::Full && primitive.mUseAlpha;
            emitter.mGeometry = makeGeometry(texture != nullptr ? texture : glowTexture(), emitter.mCovers);
            mNode->addChild(emitter.mGeometry);
            mEmitters.push_back(std::move(emitter));
        }

        for (Emitter& emitter : mEmitters)
            rebuild(emitter);
    }

    osg::ref_ptr<osg::Geometry> EffectInstance::makeGeometry(osg::ref_ptr<osg::Texture2D> texture, bool covers)
    {
        osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
        geometry->setDataVariance(osg::Object::DYNAMIC);
        geometry->setUseDisplayList(false);
        geometry->setUseVertexBufferObjects(true);
        geometry->setVertexArray(new osg::Vec3Array);
        geometry->setTexCoordArray(0, new osg::Vec2Array, osg::Array::BIND_PER_VERTEX);
        geometry->setColorArray(new osg::Vec4Array, osg::Array::BIND_PER_VERTEX);
        osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
        normals->push_back(osg::Vec3f(0, 0, 1));
        geometry->setNormalArray(normals, osg::Array::BIND_OVERALL);
        geometry->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, 0));
        osg::StateSet* state = geometry->getOrCreateStateSet();
        state->setTextureAttributeAndModes(0, texture);
        if (covers)
        {
            osg::ref_ptr<osg::Material> lit = new osg::Material(*mMaterial);
            lit->setColorMode(osg::Material::AMBIENT_AND_DIFFUSE);
            state->setAttributeAndModes(lit);
            state->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
        }
        else if (mDetail == EffectDetail::World && !hasAlpha(*texture))
            // The same light, but this blend is the one the shaders keep free of fog.
            state->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE));
        return geometry;
    }

    void EffectInstance::playInWorld(const EffectFile& file, const EffectTextureLoader& loadTexture,
        const EffectShaderFinder& findShader, float unitScale, float delay)
    {
        const auto pickOne = [this](std::size_t size) {
            return std::min(size - 1, static_cast<std::size_t>(random() * static_cast<float>(size)));
        };
        for (const Primitive& primitive : file.mPrimitives)
        {
            switch (primitive.mType)
            {
                case PrimitiveType::Particle:
                case PrimitiveType::Tail:
                case PrimitiveType::OrientedParticle:
                case PrimitiveType::Line:
                case PrimitiveType::Electricity:
                case PrimitiveType::Cylinder:
                    break;
                case PrimitiveType::FxRunner:
                {
                    if (primitive.mEffects.empty())
                        continue;
                    const int count = static_cast<int>(std::lround(primitive.mCount.pick(random())));
                    for (int i = 0; i < count; ++i)
                        playInWorld(*primitive.mEffects[pickOne(primitive.mEffects.size())], loadTexture, findShader,
                            unitScale, delay + primitive.mDelay.pick(random()) / 1000.f);
                    continue;
                }
                default:
                    continue;
            }

            Emitter all;
            all.mPrimitive = &primitive;
            spawn(all, unitScale);

            // Each particle has an image of its own; those with the same one are drawn together.
            std::vector<std::vector<Particle>> byShader(std::max<std::size_t>(primitive.mShaders.size(), 1));
            for (Particle& particle : all.mParticles)
            {
                particle.mDelay += delay;
                byShader[pickOne(byShader.size())].push_back(particle);
            }
            for (std::size_t i = 0; i < byShader.size(); ++i)
            {
                if (byShader[i].empty())
                    continue;
                EffectShader shader;
                if (i < primitive.mShaders.size())
                {
                    shader.mImages = { primitive.mShaders[i] };
                    if (findShader)
                        shader = findShader(primitive.mShaders[i]);
                }
                std::vector<osg::ref_ptr<osg::Texture2D>> images;
                for (const std::string& image : shader.mImages)
                    if (osg::ref_ptr<osg::Texture2D> texture = loadTexture(image))
                        images.push_back(std::move(texture));
                const bool covers = primitive.mUseAlpha || shader.mBlend == ShaderBlend::Cover;
                if (images.empty())
                {
                    // A glow can stand in for a light whose image is missing, but not for smoke.
                    if (covers)
                        continue;
                    images.push_back(glowTexture());
                }

                const auto add = [&](std::vector<Particle> particles) {
                    Emitter emitter;
                    emitter.mPrimitive = &primitive;
                    emitter.mParticles = std::move(particles);
                    emitter.mCovers = covers;
                    emitter.mGeometry = makeGeometry(images.front(), covers);
                    mNode->addChild(emitter.mGeometry);
                    if (images.size() > 1)
                    {
                        emitter.mFrames = images;
                        emitter.mFrameRate = shader.mFrameRate;
                        emitter.mNextGeometry = makeGeometry(images[1], covers);
                        mNode->addChild(emitter.mNextGeometry);
                    }
                    const VecRange& drift = primitive.mVelocity;
                    if (primitive.mType == PrimitiveType::Particle && (drift.mMin.length2() > 0.f || drift.mMax.length2() > 0.f))
                    {
                        // Puffs that drift fade where they go into a surface instead of being cut off. (Not the
                        // flash at the hit: it lies on the surface, and would be gone.)
                        SceneUtil::SoftEffectConfig soft;
                        soft.mSize = 12.f;
                        SceneUtil::setupSoftEffect(*emitter.mGeometry, soft);
                        if (emitter.mNextGeometry != nullptr)
                            SceneUtil::setupSoftEffect(*emitter.mNextGeometry, soft);
                    }
                    mEmitters.push_back(std::move(emitter));
                };
                if (images.size() > 1)
                    for (const Particle& particle : byShader[i])
                        add({ particle });
                else
                    add(std::move(byShader[i]));
            }
        }
    }

    void EffectInstance::addBarrier(const osg::Vec3f& point, const osg::Vec3f& normal)
    {
        mBarriers.push_back({ point, normal });
    }

    void EffectInstance::setView(const osg::Vec3f& right, const osg::Vec3f& up)
    {
        mRight = right;
        mUp = up;
    }

    osg::Vec3f EffectInstance::randomDirection()
    {
        const float z = random() * 2.f - 1.f;
        const float angle = random() * 2.f * osg::PIf;
        const float r = std::sqrt(std::max(0.f, 1.f - z * z));
        return osg::Vec3f(r * std::cos(angle), r * std::sin(angle), z);
    }

    void EffectInstance::spawn(Emitter& emitter, float unitScale)
    {
        const Primitive& primitive = *emitter.mPrimitive;
        const int count = std::max(0, static_cast<int>(std::lround(primitive.mCount.pick(random()))));
        emitter.mParticles.reserve(count);
        for (int i = 0; i < count; ++i)
        {
            Particle particle;
            const bool even = mDetail == EffectDetail::World && primitive.mEvenDistribution && count > 1;
            particle.mDelay
                = primitive.mDelay.pick(even ? static_cast<float>(i) / static_cast<float>(count - 1) : random())
                / 1000.f;
            particle.mLife = std::max(0.001f, primitive.mLife.pick(random()) / 1000.f);

            // Velocity components are along the effect's axes, or along the
            // direction out of the spawn sphere and two across it.
            osg::Vec3f axes[3] = { mAxes[0], mAxes[1], mAxes[2] };
            if (primitive.mOrgOnSphere)
            {
                const osg::Vec3f out = randomDirection();
                particle.mPosition = out * (primitive.mRadius.pick(random()) * unitScale);
                if (primitive.mAxisFromSphere)
                {
                    axes[0] = out;
                    across(out, axes[1], axes[2]);
                }
            }
            const osg::Vec3f velocity = primitive.mVelocity.pick(randomVec()) * unitScale;
            particle.mVelocity = axes[0] * velocity.x() + axes[1] * velocity.y() + axes[2] * velocity.z();
            const osg::Vec3f gravityAxis = mDetail == EffectDetail::World ? osg::Vec3f(0, 0, 1) : mAxes[0];
            particle.mGravity = gravityAxis * (primitive.mGravity.pick(random()) * unitScale);

            if (mDetail != EffectDetail::Plain)
            {
                const osg::Vec3f origin = primitive.mOrigin.pick(randomVec()) * unitScale;
                particle.mPosition += mAxes[0] * origin.x() + mAxes[1] * origin.y() + mAxes[2] * origin.z();
                const osg::Vec3f push = primitive.mAcceleration.pick(randomVec()) * unitScale;
                particle.mGravity += axes[0] * push.x() + axes[1] * push.y() + axes[2] * push.z();
                particle.mTurn = osg::DegreesToRadians(primitive.mRotation.pick(random()));
                particle.mTurnSpeed = osg::DegreesToRadians(primitive.mRotationDelta.pick(random()));
            }
            if (mDetail == EffectDetail::World)
            {
                const osg::Vec3f end = primitive.mOrigin2.pick(randomVec()) * unitScale;
                particle.mEnd
                    = mAxes[0] * end.x() + mAxes[1] * end.y() + mAxes[2] * end.z() - particle.mPosition;
                particle.mBounce = std::clamp(primitive.mBounce.pick(random()), 0.f, 1.f);
                particle.mSize2[0] = primitive.mSize2.mStart.pick(random()) * unitScale;
                particle.mSize2[1] = primitive.mSize2.mEnd.pick(random()) * unitScale;
            }

            particle.mAlpha[0] = primitive.mAlpha.mStart.pick(random());
            particle.mAlpha[1] = primitive.mAlpha.mEnd.pick(random());
            particle.mSize[0] = primitive.mSize.mStart.pick(random()) * unitScale;
            particle.mSize[1] = primitive.mSize.mEnd.pick(random()) * unitScale;
            particle.mLength[0] = primitive.mLength.mStart.pick(random()) * unitScale;
            particle.mLength[1] = primitive.mLength.mEnd.pick(random()) * unitScale;
            for (int end = 0; end < 2; ++end)
            {
                const VecRange& range = end == 0 ? primitive.mRgb.mStart : primitive.mRgb.mEnd;
                if (primitive.mRgbComponentInterpolation)
                    particle.mRgb[end] = range.pick(randomVec());
                else
                {
                    const float u = random();
                    particle.mRgb[end] = range.pick(osg::Vec3f(u, u, u));
                }
            }
            particle.mIntensity = primitive.mIntensity.pick(random());
            emitter.mParticles.push_back(particle);
        }
    }

    void EffectInstance::move(Particle& particle, const Primitive& primitive, float step) const
    {
        particle.mVelocity += particle.mGravity * step;
        particle.mPosition += particle.mVelocity * step;
        if (!primitive.mUsePhysics)
            return;
        for (const Barrier& barrier : mBarriers)
        {
            const float depth = (barrier.mPoint - particle.mPosition) * barrier.mNormal;
            const float into = -(particle.mVelocity * barrier.mNormal);
            // Far behind it, the particle is somewhere else: past the edge of what it would hit.
            constexpr float deepest = 30.f;
            if (depth <= 0.f || into <= 0.f || depth > std::max(deepest, into * step * 2.f))
                continue;
            particle.mPosition += barrier.mNormal * depth;
            particle.mVelocity = (particle.mVelocity + barrier.mNormal * (2.f * into)) * particle.mBounce;
        }
    }

    bool EffectInstance::update(float dt)
    {
        // A flash may last no longer than a frame: whatever the frame rate, it is drawn once.
        if (mDetail == EffectDetail::World && !mShown)
        {
            mShown = true;
            dt = 0.f;
        }
        for (Emitter& emitter : mEmitters)
        {
            for (Particle& particle : emitter.mParticles)
            {
                float step = dt;
                if (particle.mDelay > 0.f)
                {
                    const float wait = std::min(particle.mDelay, step);
                    particle.mDelay -= wait;
                    step -= wait;
                }
                particle.mAge += step;
                move(particle, *emitter.mPrimitive, step);
            }
            emitter.mParticles.erase(std::remove_if(emitter.mParticles.begin(), emitter.mParticles.end(),
                                         [](const Particle& particle) { return particle.mAge >= particle.mLife; }),
                emitter.mParticles.end());
            rebuild(emitter);
        }
        return getLiveParticleCount() > 0;
    }

    std::size_t EffectInstance::getLiveParticleCount() const
    {
        std::size_t count = 0;
        for (const Emitter& emitter : mEmitters)
            count += emitter.mParticles.size();
        return count;
    }

    void EffectInstance::rebuild(Emitter& emitter)
    {
        if (emitter.mNextGeometry == nullptr)
        {
            fill(emitter, *emitter.mGeometry, 1.f);
            return;
        }
        const float age = emitter.mParticles.empty() ? 0.f : emitter.mParticles.front().mAge;
        const float at = std::min(age * emitter.mFrameRate, static_cast<float>(emitter.mFrames.size()));
        const std::size_t frame = static_cast<std::size_t>(at);
        const float next = at - static_cast<float>(frame);
        const auto show = [&](osg::Geometry& geometry, std::size_t index, float strength) {
            const bool shown = index < emitter.mFrames.size();
            if (shown)
                geometry.getOrCreateStateSet()->setTextureAttributeAndModes(0, emitter.mFrames[index]);
            fill(emitter, geometry, shown ? strength : 0.f);
        };
        show(*emitter.mGeometry, frame, 1.f - next);
        show(*emitter.mNextGeometry, frame + 1, next);
    }

    void EffectInstance::addWorldShape(const Primitive& primitive, const Particle& particle, osg::Vec3Array& vertices,
        osg::Vec2Array& texCoords, osg::Vec4Array& colors, float size, float size2, float length,
        const osg::Vec4f& color)
    {
        const osg::Vec3f back = mRight ^ mUp; // towards the viewer
        // A flat strip that turns its face to the viewer about its own length.
        const auto strip = [&](const osg::Vec3f& from, const osg::Vec3f& to) {
            const osg::Vec3f along = to - from;
            osg::Vec3f side = along ^ back;
            if (side.normalize() < 1e-4f)
                side = mRight;
            addQuad(vertices, texCoords, colors, (from + to) * 0.5f, side * size, along * 0.5f, color);
        };
        const float turn = particle.mTurn + particle.mTurnSpeed * particle.mAge;
        const auto sprite = [&](const osg::Vec3f& right, const osg::Vec3f& up) {
            addQuad(vertices, texCoords, colors, particle.mPosition,
                (right * std::cos(turn) + up * std::sin(turn)) * size,
                (up * std::cos(turn) - right * std::sin(turn)) * size, color);
        };
        switch (primitive.mType)
        {
            case PrimitiveType::Particle:
                sprite(mRight, mUp);
                break;
            case PrimitiveType::OrientedParticle:
                sprite(mAxes[1], mAxes[2]);
                break;
            case PrimitiveType::Tail:
            {
                osg::Vec3f direction = particle.mVelocity;
                if (direction.normalize() <= 0.f)
                    direction = mAxes[0];
                strip(particle.mPosition - direction * length, particle.mPosition);
                break;
            }
            case PrimitiveType::Line:
                strip(particle.mPosition, particle.mPosition + particle.mEnd);
                break;
            case PrimitiveType::Electricity:
            {
                constexpr int pieces = 8;
                osg::Vec3f first;
                osg::Vec3f second;
                osg::Vec3f along = particle.mEnd;
                const float whole = along.normalize();
                if (whole <= 0.f)
                    break;
                across(along, first, second);
                osg::Vec3f from = particle.mPosition;
                for (int i = 1; i <= pieces; ++i)
                {
                    osg::Vec3f to = particle.mPosition + particle.mEnd * (static_cast<float>(i) / pieces);
                    if (i < pieces)
                        to += (first * (random() - 0.5f) + second * (random() - 0.5f)) * (whole * 0.25f);
                    strip(from, to);
                    from = to;
                }
                break;
            }
            case PrimitiveType::Cylinder:
            {
                constexpr int sides = 24;
                const osg::Vec3f reach = mAxes[0] * length;
                const auto corner = [&](int i, bool far) {
                    const float angle = 2.f * osg::PIf * static_cast<float>(i) / sides;
                    const osg::Vec3f out = mAxes[1] * std::cos(angle) + mAxes[2] * std::sin(angle);
                    return particle.mPosition + (far ? reach + out * size2 : out * size);
                };
                // The image goes round twice, there and back, so that it has no seam.
                const auto u = [](int i) { return std::abs(1.f - 4.f * static_cast<float>(i) / sides
                    + (2 * i > sides ? 2.f : 0.f)); };
                for (int i = 0; i < sides; ++i)
                {
                    const osg::Vec3f points[4] = { corner(i, false), corner(i + 1, false), corner(i + 1, true),
                        corner(i, true) };
                    const osg::Vec2f uvs[4] = { { u(i), 0 }, { u(i + 1), 0 }, { u(i + 1), 1 }, { u(i), 1 } };
                    for (const int index : { 0, 1, 2, 0, 2, 3 })
                    {
                        vertices.push_back(points[index]);
                        texCoords.push_back(uvs[index]);
                        colors.push_back(color);
                    }
                }
                break;
            }
            default:
                break;
        }
    }

    void EffectInstance::fill(Emitter& emitter, osg::Geometry& geometry, float strength)
    {
        const Primitive& primitive = *emitter.mPrimitive;
        auto* vertices = static_cast<osg::Vec3Array*>(geometry.getVertexArray());
        auto* texCoords = static_cast<osg::Vec2Array*>(geometry.getTexCoordArray(0));
        auto* colors = static_cast<osg::Vec4Array*>(geometry.getColorArray());
        vertices->clear();
        texCoords->clear();
        colors->clear();

        for (const Particle& particle : emitter.mParticles)
        {
            if (particle.mDelay > 0.f)
                continue;
            const float age = particle.mAge / particle.mLife;
            const auto factor = [age, this](const auto& curve) {
                if (mDetail != EffectDetail::Plain && curve.mWave)
                    return waveFactor(curve.mParm, age);
                return interpolationFactor(curve.mInterpolation, curve.mParm, age);
            };
            const float alpha = std::clamp(lerp(particle.mAlpha, factor(primitive.mAlpha)), 0.f, 1.f) * strength;
            const float size = std::max(0.f, lerp(particle.mSize, factor(primitive.mSize)));
            const float rgbFactor = factor(primitive.mRgb);
            const osg::Vec3f rgb = particle.mRgb[0] + (particle.mRgb[1] - particle.mRgb[0]) * rgbFactor;
            const float brightness = alpha * particle.mIntensity;
            const osg::Vec4f color = emitter.mCovers
                ? osg::Vec4f(rgb * particle.mIntensity, alpha)
                : osg::Vec4f(rgb.x() * brightness, rgb.y() * brightness, rgb.z() * brightness, 1.f);
            if (mDetail == EffectDetail::World)
            {
                const float size2 = std::max(0.f, lerp(particle.mSize2, factor(primitive.mSize2)));
                const float length = std::max(0.f, lerp(particle.mLength, factor(primitive.mLength)));
                if (brightness <= 0.f || (size <= 0.f && size2 <= 0.f))
                    continue;
                const std::size_t first = vertices->size();
                addWorldShape(primitive, particle, *vertices, *texCoords, *colors, size, size2, length, color);
                // (A flash that stays where it is may be as near as it likes: a muzzle's is.)
                const bool flies = primitive.mType == PrimitiveType::Line || particle.mVelocity.length2() > 0.f;
                if (mEye && flies)
                    for (std::size_t i = first; i < vertices->size(); ++i)
                    {
                        const float left = clearOfEye(((*vertices)[i] - *mEye).length());
                        osg::Vec4f& at = (*colors)[i];
                        if (emitter.mCovers)
                            at.a() *= left;
                        else
                            at = osg::Vec4f(at.x() * left, at.y() * left, at.z() * left, at.w());
                    }
                continue;
            }
            if (brightness <= 0.f || size <= 0.f)
                continue;

            const float half = size * 0.5f;
            if (primitive.mType == PrimitiveType::Particle && mDetail == EffectDetail::Full)
            {
                const float turn = particle.mTurn + particle.mTurnSpeed * particle.mAge;
                const osg::Vec3f u = (mRight * std::cos(turn) + mUp * std::sin(turn)) * half;
                const osg::Vec3f v = (mUp * std::cos(turn) - mRight * std::sin(turn)) * half;
                addQuad(*vertices, *texCoords, *colors, particle.mPosition, u, v, color);
                continue;
            }
            if (primitive.mType == PrimitiveType::Particle)
            {
                // Three crossed sprites read as a round flare from any side.
                addQuad(*vertices, *texCoords, *colors, particle.mPosition, mAxes[1] * half, mAxes[2] * half, color);
                addQuad(*vertices, *texCoords, *colors, particle.mPosition, mAxes[0] * half, mAxes[1] * half, color);
                addQuad(*vertices, *texCoords, *colors, particle.mPosition, mAxes[0] * half, mAxes[2] * half, color);
                continue;
            }

            // Tail: the head at the particle, stretched back along its velocity.
            osg::Vec3f direction = particle.mVelocity;
            if (direction.normalize() <= 0.f)
                direction = mAxes[0];
            const float length = std::max(size, lerp(particle.mLength, factor(primitive.mLength)));
            osg::Vec3f first;
            osg::Vec3f second;
            across(direction, first, second);
            const osg::Vec3f centre = particle.mPosition - direction * (length * 0.5f);
            addQuad(*vertices, *texCoords, *colors, centre, first * half, direction * (length * 0.5f), color);
            addQuad(*vertices, *texCoords, *colors, centre, second * half, direction * (length * 0.5f), color);
        }

        static_cast<osg::DrawArrays*>(geometry.getPrimitiveSet(0))->setCount(
            static_cast<GLsizei>(vertices->size()));
        vertices->dirty();
        texCoords->dirty();
        colors->dirty();
        geometry.dirtyBound();
    }

    std::string pickSound(const EffectFile& file, float u)
    {
        for (const Primitive& primitive : file.mPrimitives)
        {
            if (primitive.mType != PrimitiveType::Sound || primitive.mSounds.empty())
                continue;
            const std::size_t pick = std::min(primitive.mSounds.size() - 1,
                static_cast<std::size_t>(std::clamp(u, 0.f, 1.f) * static_cast<float>(primitive.mSounds.size())));
            return primitive.mSounds[pick];
        }
        return {};
    }

    EffectFile builtinClashEffect()
    {
        EffectFile file;

        Primitive flare;
        flare.mType = PrimitiveType::Particle;
        flare.mTypeName = "Particle";
        flare.mLife = { 140.f, 160.f };
        flare.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::Linear };
        flare.mSize = { { 22.f, 28.f }, { 4.f, 4.f }, Interpolation::Linear };
        flare.mRgb.mStart = flare.mRgb.mEnd = { osg::Vec3f(1.f, 0.95f, 0.8f), osg::Vec3f(1.f, 0.95f, 0.8f) };
        file.mPrimitives.push_back(flare);

        Primitive sparks;
        sparks.mType = PrimitiveType::Tail;
        sparks.mTypeName = "Tail";
        sparks.mOrgOnSphere = true;
        sparks.mAxisFromSphere = true;
        sparks.mCount = { 14.f, 20.f };
        sparks.mLife = { 200.f, 400.f };
        sparks.mRadius = { 2.f, 2.f };
        sparks.mVelocity = { osg::Vec3f(150.f, 0.f, 0.f), osg::Vec3f(250.f, 0.f, 0.f) };
        sparks.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::NonLinear, 50.f };
        sparks.mSize = { { 0.6f, 0.9f }, { 0.6f, 0.9f } };
        sparks.mLength = { { 4.f, 4.f }, { 14.f, 24.f }, Interpolation::Linear };
        sparks.mRgb.mStart = sparks.mRgb.mEnd = { osg::Vec3f(1.f, 0.85f, 0.55f), osg::Vec3f(1.f, 0.85f, 0.55f) };
        file.mPrimitives.push_back(sparks);
        return file;
    }

    EffectFile cinematicClashEffect(const osg::Vec3f& colourA, const osg::Vec3f& colourB, float strength)
    {
        EffectFile file;
        const float s = std::clamp(strength, 0.5f, 2.f);
        const osg::Vec3f white(1.f, 0.98f, 0.92f);
        const osg::Vec3f hot(1.f, 0.85f, 0.5f);
        const osg::Vec3f ember(1.f, 0.45f, 0.12f);
        // The blades' mixed colour, lifted toward white so dark blades still flash.
        osg::Vec3f mix = (colourA + colourB) * 0.5f;
        mix = mix * 0.7f + white * 0.3f;

        Primitive core;
        core.mType = PrimitiveType::Particle;
        core.mTypeName = "Particle";
        core.mLife = { 70.f, 90.f };
        core.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::Linear };
        core.mSize = { { 30.f * s, 38.f * s }, { 8.f, 10.f }, Interpolation::Linear };
        core.mRgb.mStart = core.mRgb.mEnd = { white, white };
        file.mPrimitives.push_back(core);

        Primitive flash;
        flash.mType = PrimitiveType::Particle;
        flash.mTypeName = "Particle";
        flash.mLife = { 150.f, 190.f };
        flash.mAlpha = { { 0.8f, 0.9f }, { 0.f, 0.f }, Interpolation::Linear };
        flash.mSize = { { 55.f * s, 70.f * s }, { 25.f, 30.f }, Interpolation::Linear };
        flash.mRgb.mStart = flash.mRgb.mEnd = { mix, mix };
        file.mPrimitives.push_back(flash);

        Primitive shock;
        shock.mType = PrimitiveType::Particle;
        shock.mTypeName = "Particle";
        shock.mLife = { 240.f, 300.f };
        shock.mAlpha = { { 0.35f, 0.45f }, { 0.f, 0.f }, Interpolation::Linear };
        shock.mSize = { { 12.f, 16.f }, { 100.f * s, 120.f * s }, Interpolation::Linear };
        shock.mRgb = { { mix, mix }, { hot, hot }, Interpolation::Linear };
        file.mPrimitives.push_back(shock);

        Primitive sparks;
        sparks.mType = PrimitiveType::Tail;
        sparks.mTypeName = "Tail";
        sparks.mOrgOnSphere = true;
        sparks.mAxisFromSphere = true;
        sparks.mCount = { 26.f * s, 38.f * s };
        sparks.mLife = { 280.f, 650.f };
        sparks.mRadius = { 1.f, 3.f };
        sparks.mGravity = { -520.f, -680.f };
        sparks.mVelocity = { osg::Vec3f(220.f, 0.f, 0.f), osg::Vec3f(420.f, 0.f, 0.f) };
        sparks.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::NonLinear, 60.f };
        sparks.mSize = { { 0.7f, 1.1f }, { 0.4f, 0.6f } };
        sparks.mLength = { { 6.f, 8.f }, { 18.f, 32.f }, Interpolation::Linear };
        sparks.mRgb = { { white, white }, { hot, hot }, Interpolation::Linear };
        file.mPrimitives.push_back(sparks);

        Primitive crackle;
        crackle.mType = PrimitiveType::Tail;
        crackle.mTypeName = "Tail";
        crackle.mOrgOnSphere = true;
        crackle.mAxisFromSphere = true;
        crackle.mCount = { 6.f * s, 10.f * s };
        crackle.mDelay = { 20.f, 90.f };
        crackle.mLife = { 60.f, 120.f };
        crackle.mRadius = { 2.f, 6.f };
        crackle.mVelocity = { osg::Vec3f(140.f, 0.f, 0.f), osg::Vec3f(260.f, 0.f, 0.f) };
        crackle.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::Linear };
        crackle.mSize = { { 1.2f, 1.8f }, { 0.6f, 0.8f } };
        crackle.mLength = { { 10.f, 16.f }, { 4.f, 6.f }, Interpolation::Linear };
        crackle.mRgb = { { colourA, colourB }, { white, white }, Interpolation::Linear };
        file.mPrimitives.push_back(crackle);

        Primitive embers;
        embers.mType = PrimitiveType::Particle;
        embers.mTypeName = "Particle";
        embers.mOrgOnSphere = true;
        embers.mAxisFromSphere = true;
        embers.mCount = { 8.f * s, 14.f * s };
        embers.mLife = { 700.f, 1300.f };
        embers.mRadius = { 2.f, 5.f };
        embers.mGravity = { -180.f, -260.f };
        embers.mVelocity = { osg::Vec3f(50.f, 0.f, 0.f), osg::Vec3f(130.f, 0.f, 0.f) };
        embers.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::Linear };
        embers.mSize = { { 1.6f, 2.4f }, { 0.4f, 0.6f }, Interpolation::Linear };
        embers.mRgb = { { hot, hot }, { ember, ember }, Interpolation::Linear };
        file.mPrimitives.push_back(embers);
        return file;
    }

    EffectFile lockSparksEffect(const osg::Vec3f& colour)
    {
        EffectFile file;
        const osg::Vec3f white(1.f, 0.98f, 0.92f);
        const osg::Vec3f hot(1.f, 0.8f, 0.45f);

        Primitive core;
        core.mType = PrimitiveType::Particle;
        core.mTypeName = "Particle";
        core.mLife = { 140.f, 200.f };
        core.mAlpha = { { 0.6f, 0.8f }, { 0.f, 0.f }, Interpolation::Linear };
        core.mSize = { { 14.f, 20.f }, { 8.f, 10.f }, Interpolation::Linear };
        core.mRgb = { { white, white }, { colour, colour }, Interpolation::Linear };
        file.mPrimitives.push_back(core);

        Primitive sparks;
        sparks.mType = PrimitiveType::Tail;
        sparks.mTypeName = "Tail";
        sparks.mOrgOnSphere = true;
        sparks.mAxisFromSphere = true;
        sparks.mCount = { 4.f, 8.f };
        sparks.mLife = { 220.f, 480.f };
        sparks.mRadius = { 1.f, 2.f };
        sparks.mGravity = { -520.f, -680.f };
        sparks.mVelocity = { osg::Vec3f(130.f, 0.f, 0.f), osg::Vec3f(300.f, 0.f, 0.f) };
        sparks.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::NonLinear, 60.f };
        sparks.mSize = { { 0.6f, 1.f }, { 0.4f, 0.5f } };
        sparks.mLength = { { 5.f, 7.f }, { 14.f, 24.f }, Interpolation::Linear };
        sparks.mRgb = { { white, white }, { hot, hot }, Interpolation::Linear };
        file.mPrimitives.push_back(sparks);
        return file;
    }

    EffectFile saberCutPlasmaEffect(CutSurface surface, const osg::Vec3f& colour)
    {
        EffectFile file;
        const bool armor = surface == CutSurface::Armor;
        const bool flesh = surface == CutSurface::Flesh;
        const float s = armor ? 1.2f : (flesh ? 1.f : 0.8f);
        const osg::Vec3f white(1.f, 0.98f, 0.94f);
        const osg::Vec3f hot = armor ? osg::Vec3f(1.f, 0.9f, 0.72f) : osg::Vec3f(1.f, 0.72f, 0.36f);
        const osg::Vec3f cooling = armor ? osg::Vec3f(1.f, 0.5f, 0.15f) : osg::Vec3f(1.f, 0.3f, 0.06f);
        // Plasma takes a little of the blade's colour at its edges.
        const osg::Vec3f rim = hot * 0.65f + colour * 0.35f;

        Primitive core;
        core.mType = PrimitiveType::Particle;
        core.mTypeName = "Particle";
        core.mLife = { 80.f, 110.f };
        core.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::NonLinear, 35.f };
        core.mSize = { { 9.f * s, 12.f * s }, { 4.f, 5.f }, Interpolation::Linear };
        core.mRgb.mStart = core.mRgb.mEnd = { white, white };
        file.mPrimitives.push_back(core);

        Primitive bloom;
        bloom.mType = PrimitiveType::Particle;
        bloom.mTypeName = "Particle";
        bloom.mLife = { 170.f, 230.f };
        bloom.mAlpha = { { 0.85f, 0.95f }, { 0.f, 0.f }, Interpolation::Linear };
        bloom.mSize = { { 15.f * s, 19.f * s }, { 7.f, 9.f }, Interpolation::Linear };
        bloom.mRgb = { { rim, rim }, { cooling, cooling }, Interpolation::Linear };
        file.mPrimitives.push_back(bloom);

        // The blade is still passing through: it boils along the cut for a moment.
        Primitive boil;
        boil.mType = PrimitiveType::Particle;
        boil.mTypeName = "Particle";
        boil.mOrgOnSphere = true;
        boil.mCount = armor ? Range{ 6.f, 9.f } : Range{ 5.f, 8.f };
        boil.mDelay = { 20.f, 170.f };
        boil.mLife = { 70.f, 150.f };
        boil.mRadius = { 1.f, 3.2f };
        boil.mVelocity = { osg::Vec3f(6.f, -8.f, -8.f), osg::Vec3f(24.f, 8.f, 8.f) };
        boil.mAlpha = { { 0.9f, 1.f }, { 0.f, 0.f }, Interpolation::Linear };
        boil.mSize = { { 2.2f * s, 4.6f * s }, { 1.f, 1.4f }, Interpolation::Linear };
        boil.mRgb = { { white, hot }, { cooling, cooling }, Interpolation::Linear };
        file.mPrimitives.push_back(boil);

        // Jets bursting straight out of the cut.
        Primitive jets;
        jets.mType = PrimitiveType::Tail;
        jets.mTypeName = "Tail";
        jets.mCount = armor ? Range{ 14.f, 20.f } : Range{ 8.f, 12.f };
        jets.mDelay = { 0.f, 60.f };
        jets.mLife = armor ? Range{ 120.f, 260.f } : Range{ 90.f, 190.f };
        jets.mVelocity = armor ? VecRange{ osg::Vec3f(70.f, -130.f, -130.f), osg::Vec3f(240.f, 130.f, 130.f) }
                               : VecRange{ osg::Vec3f(50.f, -70.f, -70.f), osg::Vec3f(150.f, 70.f, 70.f) };
        jets.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::Linear };
        jets.mSize = { { 0.7f * s, 1.2f * s }, { 0.3f, 0.5f }, Interpolation::Linear };
        jets.mLength = { { 5.f, 9.f }, { 2.f, 4.f }, Interpolation::Linear };
        jets.mRgb = { { white, hot }, { cooling, cooling }, Interpolation::Linear };
        file.mPrimitives.push_back(jets);
        return file;
    }

    EffectFile saberCutSparksEffect(CutSurface surface)
    {
        EffectFile file;
        const bool armor = surface == CutSurface::Armor;
        const osg::Vec3f white(1.f, 0.97f, 0.88f);
        const osg::Vec3f hot(1.f, 0.78f, 0.4f);
        const osg::Vec3f ember(1.f, 0.36f, 0.08f);

        if (armor)
        {
            Primitive sparks;
            sparks.mType = PrimitiveType::Tail;
            sparks.mTypeName = "Tail";
            sparks.mOrgOnSphere = true;
            sparks.mAxisFromSphere = true;
            sparks.mCount = { 20.f, 30.f };
            sparks.mLife = { 260.f, 620.f };
            sparks.mRadius = { 1.f, 2.5f };
            sparks.mGravity = { -380.f, -520.f };
            sparks.mVelocity = { osg::Vec3f(90.f, 0.f, 0.f), osg::Vec3f(260.f, 0.f, 0.f) };
            sparks.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::NonLinear, 55.f };
            sparks.mSize = { { 0.5f, 0.85f }, { 0.3f, 0.4f } };
            sparks.mLength = { { 4.f, 6.f }, { 9.f, 16.f }, Interpolation::Linear };
            sparks.mRgb = { { white, white }, { hot, ember }, Interpolation::Linear };
            file.mPrimitives.push_back(sparks);
        }

        // Molten drops off armour, glowing scraps off the rest.
        Primitive drops;
        drops.mType = PrimitiveType::Particle;
        drops.mTypeName = "Particle";
        drops.mOrgOnSphere = true;
        drops.mAxisFromSphere = true;
        drops.mCount = armor ? Range{ 9.f, 14.f } : Range{ 6.f, 10.f };
        drops.mDelay = { 0.f, 120.f };
        drops.mLife = { 500.f, 1000.f };
        drops.mRadius = { 1.f, 2.5f };
        drops.mGravity = armor ? Range{ -260.f, -340.f } : Range{ -70.f, -140.f };
        drops.mVelocity = { osg::Vec3f(20.f, 0.f, 0.f), osg::Vec3f(armor ? 90.f : 60.f, 0.f, 0.f) };
        drops.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::NonLinear, 40.f };
        drops.mSize = { { 0.8f, armor ? 1.5f : 1.1f }, { 0.3f, 0.4f }, Interpolation::Linear };
        drops.mRgb = { { hot, hot }, { ember, ember }, Interpolation::Linear };
        file.mPrimitives.push_back(drops);
        return file;
    }

    EffectFile builtinLightningEffect()
    {
        EffectFile file;
        const osg::Vec3f blue(0.55f, 0.7f, 1.f);
        const osg::Vec3f white(0.9f, 0.95f, 1.f);

        Primitive flare;
        flare.mType = PrimitiveType::Particle;
        flare.mTypeName = "Particle";
        flare.mLife = { 120.f, 180.f };
        flare.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::Linear };
        flare.mSize = { { 40.f, 55.f }, { 20.f, 26.f }, Interpolation::Linear };
        flare.mRgb.mStart = flare.mRgb.mEnd = { white, blue };
        file.mPrimitives.push_back(flare);

        Primitive crackle;
        crackle.mType = PrimitiveType::Tail;
        crackle.mTypeName = "Tail";
        crackle.mOrgOnSphere = true;
        crackle.mAxisFromSphere = true;
        crackle.mCount = { 14.f, 20.f };
        crackle.mLife = { 120.f, 220.f };
        crackle.mRadius = { 10.f, 22.f };
        crackle.mVelocity = { osg::Vec3f(90.f, 0.f, 0.f), osg::Vec3f(180.f, 0.f, 0.f) };
        crackle.mAlpha = { { 1.f, 1.f }, { 0.f, 0.f }, Interpolation::Linear };
        crackle.mSize = { { 1.5f, 2.5f }, { 0.8f, 1.2f } };
        crackle.mLength = { { 18.f, 30.f }, { 8.f, 12.f }, Interpolation::Linear };
        crackle.mRgb.mStart = crackle.mRgb.mEnd = { blue, white };
        file.mPrimitives.push_back(crackle);
        return file;
    }
}
