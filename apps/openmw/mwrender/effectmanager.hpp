#ifndef OPENMW_MWRENDER_EFFECTMANAGER_H
#define OPENMW_MWRENDER_EFFECTMANAGER_H

#include <map>
#include <memory>
#include <utility>
#include <vector>

#include <osg/ref_ptr>

#include <components/vfs/pathutil.hpp>

namespace osg
{
    class Group;
    class Vec3f;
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
    class GoreSystem;
    enum class FlareKind;
    class SaberTrail;
    class SaberMarks;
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

        /// Jediwind: where blade `index` of `owner` is this frame; its trail follows it and fades
        /// out once it stops being sampled.
        void sampleJediwindSaberTrail(const void* owner, std::size_t index, const Jediwind::Saber::LitBlade& blade);

        /// Jediwind: a saber burn mark on a surface (see Jediwind::Effects::SaberMarks::add).
        void addJediwindSaberMark(
            const osg::Vec3f& position, const osg::Vec3f& normal, const osg::Vec3f& along, float size);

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
            const osg::Vec3f& from, const osg::Vec3f& to, const Jediwind::Effects::BoltShape& shape, float life);

        void removeEffect(std::string_view effectId);

        void update(float dt);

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
        std::unique_ptr<Jediwind::Effects::GoreSystem> mJediwindGore;
        unsigned mJediwindEffectSeed = 0;
        std::map<std::pair<const void*, std::size_t>, std::unique_ptr<Jediwind::Effects::SaberTrail>> mJediwindTrails;
        std::unique_ptr<Jediwind::Effects::SaberMarks> mJediwindMarks;
        float mJediwindTime = 0.f; ///< seconds of effect updates, the trails' clock

        osg::ref_ptr<osg::Group> mParentNode;
        Resource::ResourceSystem* mResourceSystem;
    };

}

#endif
