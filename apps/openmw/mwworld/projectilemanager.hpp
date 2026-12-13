#ifndef OPENMW_MWWORLD_PROJECTILEMANAGER_H
#define OPENMW_MWWORLD_PROJECTILEMANAGER_H

#include <optional>
#include <string>

#include <osg/PositionAttitudeTransform>
#include <osg/ref_ptr>

#include <components/esm3/effectlist.hpp>
#include <components/jediwind/weapons/gun.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/soundmanager.hpp"

#include "ptr.hpp"

namespace MWPhysics
{
    class PhysicsSystem;
}

namespace Loading
{
    class Listener;
}

namespace osg
{
    class Group;
    class Quat;
}

namespace Resource
{
    class ResourceSystem;
}

namespace MWRender
{
    class EffectAnimationTime;
    class RenderingManager;
}

namespace MWWorld
{

    class ProjectileManager
    {
    public:
        ProjectileManager(osg::Group* parent, Resource::ResourceSystem* resourceSystem,
            MWRender::RenderingManager* rendering, MWPhysics::PhysicsSystem* physics);

        /// If caster is an actor, the actor's facing orientation is used. Otherwise fallbackDirection is used.
        void launchMagicBolt(const ESM::RefId& spellId, const MWWorld::Ptr& caster, const osg::Vec3f& fallbackDirection,
            ESM::RefNum item);

        void launchProjectile(const MWWorld::Ptr& actor, const MWWorld::ConstPtr& projectile, const osg::Vec3f& pos,
            const osg::Quat& orient, const MWWorld::Ptr& bow, float speed, float attackStrength,
            const Jediwind::Weapons::Shot* jediwindShot = nullptr);

        /// Jediwind: a blaster's bolt ends at `where` on `target` (empty: the world): the effect, the
        /// damage, and the burst around it.
        void jediwindShotLands(const Ptr& caster, const Ptr& target, const Ptr& bow, const Ptr& projectile,
            const osg::Vec3f& where, const osg::Vec3f& velocity, float attackStrength, bool certain,
            const Jediwind::Weapons::Shot& shot);

        void updateCasters();

        void update(float dt);

        void processHits();

        /// Removes all current projectiles. Should be called when switching to a new worldspace.
        void clear();

        void write(ESM::ESMWriter& writer, Loading::Listener& progress) const;
        bool readRecord(ESM::ESMReader& reader, uint32_t type);
        size_t countSavedGameRecords() const;
        void saveLoaded(const ESM::ESMReader& reader);

    private:
        osg::ref_ptr<osg::Group> mParent;
        Resource::ResourceSystem* mResourceSystem;
        MWRender::RenderingManager* mRendering;
        MWPhysics::PhysicsSystem* mPhysics;
        float mCleanupTimer;

        struct State
        {
            osg::ref_ptr<osg::PositionAttitudeTransform> mNode;
            std::shared_ptr<MWRender::EffectAnimationTime> mEffectAnimationTime;

            ESM::RefNum mCaster;
            MWWorld::Ptr mCasterHandle;

            MWWorld::Ptr getCaster();

            // MW-ids of a magic projectile
            std::vector<ESM::RefId> mIdMagic;

            // MW-id of an arrow projectile
            ESM::RefId mIdArrow;

            int mProjectileId;
            bool mToDelete;
        };

        struct MagicBoltState : public State
        {
            ESM::RefId mSpellId;

            // Name of item to display as effect source in magic menu (in case we casted an enchantment)
            std::string mSourceName;

            ESM::EffectList mEffects;

            float mSpeed;
            // Refnum of the casting item
            ESM::RefNum mItem;

            std::vector<MWBase::Sound*> mSounds;
            std::set<ESM::RefId> mSoundIds;
        };

        struct ProjectileState : public State
        {
            // RefID of the bow or crossbow the actor was using when this projectile was fired (may be empty)
            ESM::RefId mBowId;

            osg::Vec3f mVelocity;
            float mAttackStrength;

            /// Jediwind: fired by a blaster: a bolt of light that flies straight.
            bool mJediwindBolt = false;
            /// Jediwind: what a blaster's bolt carries: its look, its fall, its damage and its burst
            /// (components/jediwind/weapons/gun.hpp). Not kept in a save: a loaded bolt is the gun's plain one.
            std::optional<Jediwind::Weapons::Shot> mJediwindShot;
            /// Jediwind: turned back by a lightsaber: mCaster is now whoever turned it,
            /// and mBowId still the blaster it came from.
            bool mJediwindDeflected = false;
            /// Jediwind: who a shot that seeks its mark (a locked rocket) turns toward. Not kept in a save.
            ESM::RefNum mJediwindMark;
        };

        /// Jediwind: whether the weapon record `bowId` is a blaster, and the model its bolts fly as.
        bool isJediwindBlaster(const ESM::RefId& bowId) const;
        /// Jediwind: what this launcher fires is a blaster bolt that a lightsaber can turn back: one of
        /// Jediwind's blasters, or any bow or crossbow record while "ranged weapons as blasters" is on.
        bool firesJediwindBolts(const ESM::RefId& bowId, const ESM::RefId& projectileId) const;
        /// Jediwind: the plain shot of the gun that the weapon record `bowId` is, if it is one.
        std::optional<Jediwind::Weapons::Shot> jediwindPlainShot(const ESM::RefId& bowId) const;

        std::vector<MagicBoltState> mMagicBolts;
        std::vector<ProjectileState> mProjectiles;

        void cleanupProjectile(ProjectileState& state);
        void cleanupMagicBolt(MagicBoltState& state);
        void periodicCleanup(float dt);

        void moveProjectiles(float dt);
        void moveMagicBolts(float dt);

        void createModel(State& state, VFS::Path::NormalizedView model, const osg::Vec3f& pos, const osg::Quat& orient,
            bool rotate, bool createLight, osg::Vec4 lightDiffuseColor, const std::string& texture = "");
        void update(State& state, float duration);

        void operator=(const ProjectileManager&);
        ProjectileManager(const ProjectileManager&);
    };

}

#endif
