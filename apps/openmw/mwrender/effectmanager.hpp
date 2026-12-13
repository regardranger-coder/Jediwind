#ifndef OPENMW_MWRENDER_EFFECTMANAGER_H
#define OPENMW_MWRENDER_EFFECTMANAGER_H

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <osg/Vec3f>
#include <osg/ref_ptr>

#include <components/jediwind/effects/effectloader.hpp>
#include <components/vfs/pathutil.hpp>

namespace osg
{
    class Group;
    class Texture2D;
    class Vec4f;
    class Callback;
    class PositionAttitudeTransform;
}

namespace Resource
{
    class ResourceSystem;
}

namespace Jediwind::Effects
{
    struct EffectFile;
    class ClashFlare;
    class EffectInstance;
    struct BoltShape;
    class LightningBolt;
    struct BoltColours;
    class Afterimage;
    class GoreSystem;
    enum class FlareKind;
    class SaberTrail;
    class SaberMarks;
    class ScorchMarks;
    struct SurfaceContact;
    struct WorldTriangle;
}

namespace Jediwind::Saber
{
    struct LitBlade;
}

namespace MWRender
{
    class EffectAnimationTime;

    // Note: effects attached to another object should be managed by MWRender::Animation::addEffect.
    // This class manages "free" effects, i.e. attached to a dedicated scene node in the world.
    class EffectManager
    {
    public:
        EffectManager(osg::ref_ptr<osg::Group> parent, Resource::ResourceSystem* resourceSystem);
        EffectManager(const EffectManager&) = delete;
        ~EffectManager();

        /// Add an effect. When it's finished playing, it will be removed automatically.
        void addEffect(VFS::Path::NormalizedView model, std::string_view textureOverride,
            const osg::Vec3f& worldPosition, float scale, bool isMagicVFX = true, bool useAmbientLight = true,
            std::string_view effectId = {}, bool loop = false);

        /// Jediwind: plays a Jedi Academy effect's Particle and Tail primitives at a world position
        /// (effect axis world up, textures from the Jedi Academy archives). Removed when its last
        /// particle dies.
        void addJediwindEffect(const Jediwind::Effects::EffectFile& effect, const osg::Vec3f& worldPosition);
        /// The same, its axis along `axis` (world frame) in place of up.
        void addJediwindEffect(
            const Jediwind::Effects::EffectFile& effect, const osg::Vec3f& worldPosition, const osg::Vec3f& axis);

        /// Jediwind: plays a Force power's effect in full (EffectDetail::Full): sprites that
        /// face the camera, with their spawn places, turning and covering.
        void addJediwindForceEffect(
            const Jediwind::Effects::EffectFile& effect, const osg::Vec3f& worldPosition, const osg::Vec3f& axis);

        /// Jediwind: plays what a shot does in the world (EffectDetail::World). Its sparks bounce off
        /// `barriers`. With `surface` it is on that, and its Decals are left on `triangles` (those
        /// round it), going with `mover` where they are WorldTriangle::mMoving. `scale`: its size.
        void addJediwindShotEffect(const Jediwind::Effects::EffectFile& effect, const osg::Vec3f& worldPosition,
            const osg::Vec3f& axis, const std::vector<Jediwind::Effects::SurfaceContact>& barriers,
            const Jediwind::Effects::SurfaceContact* surface,
            const std::vector<Jediwind::Effects::WorldTriangle>& triangles, osg::Node* mover, float scale = 1.f);

        /// Jediwind: the camera's right and up (world frame), which those sprites face, and its place.
        void setJediwindView(const osg::Vec3f& right, const osg::Vec3f& up, const osg::Vec3f& eye);

        /// Jediwind: a still copy of a body (world frame) that fades out over `life` seconds.
        void addJediwindAfterimage(osg::ref_ptr<osg::Group> body, float life);

        /// Jediwind: where blade `index` of `owner` is this frame; its trail follows it and fades
        /// out once it stops being sampled.
        void sampleJediwindSaberTrail(const void* owner, std::size_t index, const Jediwind::Saber::LitBlade& blade);

        /// Jediwind: the burn marks sabers leave on the world.
        Jediwind::Effects::SaberMarks& getJediwindMarks();

        /// Jediwind: saber gore's chunks, limbs, smoke and embers (Jediwind::Effects::GoreSystem).
        Jediwind::Effects::GoreSystem& getJediwindGore();

        /// Jediwind: a brief point light at a world position (a saber clash's flash): `colour` at full
        /// strength at once, fading out over `life` seconds, lighting `radius` units around.
        void addJediwindFlash(const osg::Vec3f& worldPosition, const osg::Vec4f& colour, float radius, float life);

        /// Jediwind: the flare of a saber clash at a world position (Jediwind::Effects::ClashFlare).
        void addJediwindFlare(const osg::Vec3f& worldPosition, const osg::Vec3f& colour, float strength, float life,
            Jediwind::Effects::FlareKind kind);

        /// Jediwind: a lightning bolt between two world positions, removed once it has faded (`life` seconds).
        void addJediwindLightning(
            const osg::Vec3f& from, const osg::Vec3f& to, const Jediwind::Effects::BoltShape& shape, float life,
            const Jediwind::Effects::BoltColours& colours);

        void removeEffect(std::string_view effectId);

        /// `playerDt`: the same time as the player lives it (Jediwind's True Balance), for flashes and saber trails.
        /// `heldSmoke`: no gore smokes yet.
        void update(float dt, float playerDt, bool heldSmoke);

        /// Remove all effects
        void clear();

    private:
        struct Effect
        {
            std::string mEffectId;
            float mMaxControllerLength;
            bool mLoop;
            std::shared_ptr<EffectAnimationTime> mAnimTime;
            osg::ref_ptr<osg::PositionAttitudeTransform> mTransform;
        };

        std::vector<Effect> mEffects;

        struct JediwindEffect
        {
            osg::ref_ptr<osg::PositionAttitudeTransform> mTransform;
            std::unique_ptr<Jediwind::Effects::EffectInstance> mInstance;
        };
        std::vector<JediwindEffect> mJediwindEffects;
        struct JediwindFlash
        {
            osg::ref_ptr<osg::PositionAttitudeTransform> mTransform;
            osg::ref_ptr<osg::Callback> mCallback; ///< a JediwindFlashCallback
            float mAge = 0.f;
            float mLife = 0.f;
        };
        std::vector<JediwindFlash> mJediwindFlashes;
        struct JediwindFlare
        {
            osg::ref_ptr<osg::PositionAttitudeTransform> mTransform;
            std::unique_ptr<Jediwind::Effects::ClashFlare> mFlare;
        };
        std::vector<JediwindFlare> mJediwindFlares;
        std::vector<std::unique_ptr<Jediwind::Effects::LightningBolt>> mJediwindBolts;
        std::vector<std::unique_ptr<Jediwind::Effects::Afterimage>> mJediwindAfterimages;
        /// The Force effects' images, kept: the effects are short and come often.
        std::map<std::string, osg::ref_ptr<osg::Texture2D>, std::less<>> mJediwindForceTextures;
        osg::Vec3f mJediwindViewRight{ 1.f, 0.f, 0.f };
        osg::Vec3f mJediwindViewUp{ 0.f, 0.f, 1.f };
        osg::Vec3f mJediwindEye;
        std::unique_ptr<Jediwind::Effects::GoreSystem> mJediwindGore;
        unsigned mJediwindEffectSeed = 0;
        std::map<std::pair<const void*, std::size_t>, std::unique_ptr<Jediwind::Effects::SaberTrail>> mJediwindTrails;
        std::unique_ptr<Jediwind::Effects::SaberMarks> mJediwindMarks;
        std::unique_ptr<Jediwind::Effects::ScorchMarks> mJediwindScorches;
        std::optional<Jediwind::Effects::EffectShaders> mJediwindShaders; ///< read when first needed
        Jediwind::Effects::EffectTextureCache mJediwindShotTextures;
        float mJediwindTime = 0.f; ///< seconds of effect updates, the trails' clock

        osg::ref_ptr<osg::Group> mParentNode;
        Resource::ResourceSystem* mResourceSystem;
    };

}

#endif
