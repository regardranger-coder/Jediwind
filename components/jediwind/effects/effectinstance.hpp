#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_EFFECTINSTANCE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_EFFECTINSTANCE_H

#include "bodymarks.hpp"
#include "effectfile.hpp"
#include "effectshader.hpp"

#include <osg/Array>
#include <osg/Group>
#include <osg/Material>
#include <osg/Texture2D>
#include <osg/Vec3f>
#include <osg/Vec4f>

#include <functional>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace osg
{
    class Geometry;
}

namespace Jediwind::Effects
{
    /// The texture for a shader name of an effect; null draws a soft round
    /// glow generated in code instead.
    using EffectTextureLoader = std::function<osg::ref_ptr<osg::Texture2D>(std::string_view shader)>;

    /// How much of an effect's description is followed.
    enum class EffectDetail
    {
        /// Crossed sprites, additive, every particle from the node's origin: what
        /// the saber and blaster effects were tuned with.
        Plain,
        /// Sprites that face the camera (setView), with their spawn origin,
        /// rotation, acceleration, waves and alpha blending.
        Full,
        /// As Jedi Academy plays what happens in its world, a shot's impact above all:
        /// in full, with every kind of primitive that is drawn, the images and blending of
        /// its shaders, sizes as half widths, gravity along the world's z axis, and sparks
        /// that bounce off what they fall on (addBarrier).
        World,
    };

    /// The shader of a name an effect gives.
    using EffectShaderFinder = std::function<EffectShader(std::string_view name)>;

    /// One playing copy of an effect file's Particle and Tail primitives,
    /// simulated on the CPU and drawn additively around the origin of its
    /// node (place the node with a transform). Sound primitives are left to
    /// the caller (pickSound()).
    ///
    /// The effect's x axis is `axis` (unit length, world frame); its y and z
    /// axes are any two directions across it. Distances, speeds and gravity
    /// are multiplied by `unitScale`. Spawn origins are not applied: every
    /// particle starts at the node's origin (or on its spawn sphere). All this is
    /// so with EffectDetail::Plain; see there for what the others add.
    class EffectInstance
    {
    public:
        EffectInstance(const EffectFile& file, const EffectTextureLoader& loadTexture, const osg::Vec3f& axis,
            float unitScale, unsigned seed, EffectDetail detail = EffectDetail::Plain,
            const EffectShaderFinder& findShader = {});
        EffectInstance(const EffectInstance&) = delete;
        EffectInstance& operator=(const EffectInstance&) = delete;

        osg::Group* getNode() const { return mNode.get(); }

        /// The camera's right and up (world frame), for sprites drawn in full.
        void setView(const osg::Vec3f& right, const osg::Vec3f& up);

        /// Where the viewer is (in the node's frame). What flies (EffectDetail::World) fades out as it
        /// comes close, rather than fill the view.
        void setEye(const osg::Vec3f& eye) { mEye = eye; }

        /// A plane (in the node's frame) that particles with `usePhysics` bounce off, from
        /// the side its normal points to.
        void addBarrier(const osg::Vec3f& point, const osg::Vec3f& normal);

        /// Advances by `dt` seconds and rebuilds the geometry. False once
        /// every particle has died (the node is then empty).
        bool update(float dt);

        /// Particles still to come or alive.
        std::size_t getLiveParticleCount() const;

    private:
        struct Particle
        {
            float mDelay = 0.f; ///< seconds before it appears
            float mAge = 0.f; ///< seconds since it appeared
            float mLife = 0.f; ///< seconds
            osg::Vec3f mPosition;
            osg::Vec3f mVelocity;
            osg::Vec3f mGravity; ///< and the acceleration
            osg::Vec3f mEnd; ///< of a Line, from mPosition
            float mBounce = 0.f;
            float mSize2[2] = { 1.f, 1.f };
            float mTurn = 0.f; ///< radians
            float mTurnSpeed = 0.f;
            float mAlpha[2] = { 1.f, 1.f };
            float mSize[2] = { 1.f, 1.f };
            float mLength[2] = { 1.f, 1.f };
            osg::Vec3f mRgb[2];
            float mIntensity = 1.f;
        };

        struct Emitter
        {
            const Primitive* mPrimitive = nullptr;
            std::vector<Particle> mParticles;
            osg::ref_ptr<osg::Geometry> mGeometry;
            bool mCovers = false; ///< covers what is behind it instead of adding light
            // An image that plays (one particle only): the next one fades in over the last.
            osg::ref_ptr<osg::Geometry> mNextGeometry;
            std::vector<osg::ref_ptr<osg::Texture2D>> mFrames;
            float mFrameRate = 0.f;
        };

        float random() { return std::uniform_real_distribution<float>(0.f, 1.f)(mRandom); }
        osg::Vec3f randomVec() { return osg::Vec3f(random(), random(), random()); }
        osg::Vec3f randomDirection();
        void spawn(Emitter& emitter, float unitScale);
        osg::ref_ptr<osg::Geometry> makeGeometry(osg::ref_ptr<osg::Texture2D> texture, bool covers);
        /// The primitives of `file` as EffectDetail::World draws them, `delay` seconds from now.
        void playInWorld(const EffectFile& file, const EffectTextureLoader& loadTexture,
            const EffectShaderFinder& findShader, float unitScale, float delay);
        void move(Particle& particle, const Primitive& primitive, float step) const;
        void rebuild(Emitter& emitter);
        void fill(Emitter& emitter, osg::Geometry& geometry, float strength);
        void addWorldShape(const Primitive& primitive, const Particle& particle, osg::Vec3Array& vertices,
            osg::Vec2Array& texCoords, osg::Vec4Array& colors, float size, float size2, float length,
            const osg::Vec4f& color);

        EffectFile mFile; ///< owned copy; emitters point into it
        osg::Vec3f mAxes[3]; ///< effect x, y and z in the node's frame
        EffectDetail mDetail;
        osg::Vec3f mRight{ 1.f, 0.f, 0.f };
        osg::Vec3f mUp{ 0.f, 0.f, 1.f };
        std::mt19937 mRandom;
        struct Barrier
        {
            osg::Vec3f mPoint;
            osg::Vec3f mNormal;
        };
        std::vector<Barrier> mBarriers;
        std::optional<osg::Vec3f> mEye;
        bool mShown = false; ///< has been drawn as it began
        osg::ref_ptr<osg::Material> mMaterial;
        std::vector<Emitter> mEmitters;
        osg::ref_ptr<osg::Group> mNode;
    };

    /// A soft round white glow generated in code, for effects whose image is missing.
    osg::ref_ptr<osg::Texture2D> effectGlowTexture();

    /// A sound of the file's first Sound primitive picked by `u` (0..1), or
    /// empty.
    std::string pickSound(const EffectFile& file, float u);

    /// The clash effect drawn when no effect file is found: a short white
    /// flare and a burst of spark streaks, with generated textures.
    EffectFile builtinClashEffect();

    /// Jediwind's cinematic layer drawn over every saber clash (on top of the
    /// retail or built-in clash effect): a white-hot core flash, a flash in
    /// the two blades' mixed colour, an expanding shock glow, a spray of
    /// spark streaks that arc down under gravity, a delayed crackle in the
    /// blade colours and glowing embers that fall and fade. `strength` (about
    /// 1) scales the counts and sizes: two swings meeting hit harder than a
    /// swing on a held blade. Pass the effect's axis as world up.
    EffectFile cinematicClashEffect(const osg::Vec3f& colourA, const osg::Vec3f& colourB, float strength);

    /// One beat of a saber lock: a few sparks thrown off the crossed blades and
    /// arcing down, and a small hot core, in `colour`. Pass the axis as world up.
    EffectFile lockSparksEffect(const osg::Vec3f& colour);

    /// The flash of a saber burning into a body, under the light of its flare:
    /// white-hot plasma bursting out of the cut. On flesh it is an orange bloom
    /// and a few jets, on armour a harsher white one with molten streaks, on
    /// cloth a smaller, yellower one. `colour` is the blade's. Pass the effect's
    /// axis out of the body.
    EffectFile saberCutPlasmaEffect(CutSurface surface, const osg::Vec3f& colour);

    /// What the same cut throws off, falling under gravity: a shower of sparks
    /// and molten drops off armour, a few embers off flesh or cloth. Pass the
    /// axis as world up.
    EffectFile saberCutSparksEffect(CutSurface surface);

    /// Where Force lightning strikes: a blue-white flare and crackling
    /// streaks. Jediwind's own (Jedi Academy draws its bolts with an
    /// `Electricity` primitive, which Jediwind does not draw yet).
    EffectFile builtinLightningEffect();
}

#endif
