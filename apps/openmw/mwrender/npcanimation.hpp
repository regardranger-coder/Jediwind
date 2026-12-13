#ifndef GAME_RENDER_NPCANIMATION_H
#define GAME_RENDER_NPCANIMATION_H

#include "actoranimation.hpp"
#include "animation.hpp"
#include "jediwindsaber.hpp"

#include <components/jediwind/weapons/gun.hpp>

#include <optional>
#include <vector>
#include "weaponanimation.hpp"

#include <components/vfs/pathutil.hpp>

#include "../mwworld/inventorystore.hpp"

#include <array>

namespace ESM
{
    struct NPC;
    struct BodyPart;
}

namespace MWSound
{
    class Sound;
}

namespace MWRender
{

    class RotateController;
    class HeadAnimationTime;

    class NpcAnimation : public ActorAnimation, public WeaponAnimation, public MWWorld::InventoryStoreListener
    {
    public:
        void equipmentChanged() override;

    public:
        typedef std::map<ESM::PartReferenceType, std::string> PartBoneMap;

        enum ViewMode
        {
            VM_Normal,
            VM_FirstPerson,
            VM_HeadOnly
        };

    private:
        static const PartBoneMap sPartList;

        // Bounded Parts
        PartHolderPtr mObjectParts[ESM::PRT_Count];
        std::array<MWSound::Sound*, ESM::PRT_Count> mSounds;

        const ESM::NPC* mNpc;
        VFS::Path::Normalized mHeadModel;
        VFS::Path::Normalized mHairModel;
        ViewMode mViewMode;
        bool mShowWeapons;
        bool mShowCarriedLeft;

        enum NpcType
        {
            Type_Normal,
            Type_Werewolf,
            Type_Vampire
        };
        NpcType mNpcType;

        int mPartslots[ESM::PRT_Count]; // Each part slot is taken by clothing, armor, or is empty
        int mPartPriorities[ESM::PRT_Count];

        osg::Vec3f mFirstPersonOffset;
        // Field of view to use when rendering first person meshes
        float mFirstPersonFieldOfView;

        std::shared_ptr<HeadAnimationTime> mHeadAnimationTime;
        std::shared_ptr<WeaponAnimationTime> mWeaponAnimationTime;

        bool mSoundsDisabled;

        bool mAccurateAiming;
        float mAimingFactor;

        // Jediwind: a transform between the weapon bone and the weapon mesh. In
        // Jedi Academy staff sequences it slides the weapon so that the hand holds
        // its middle; otherwise it is identity.
        osg::observer_ptr<osg::MatrixTransform> mJediwindGrip;
        osg::Vec3f mJediwindGripOffset;
        float mJediwindGripBlend = 0.f;
        float mJediwindBlasterGripBlend = 0.f; ///< 1 while a blaster pose turns the weapon to point its barrel
        bool mJediwindGunGrip = false; ///< the held weapon is one of Jediwind's blasters (its own hold)
        void wrapJediwindGrip(osg::ref_ptr<osg::Node>& weapon, std::optional<Jediwind::Weapons::Gun> gun);
        std::optional<Jediwind::Weapons::Gun> mJediwindHeldGun; ///< which gun, for its hold (Weapons::gunHold)
        bool mJediwindHeldMesh = false; ///< it looks like a game mesh, made for the hand at its origin (Saber::GunMeshHold)
        // Jediwind: a gun in first person is drawn as Jedi Academy draws it: its own
        // first-person model (meshes/jediwind/blasters/<gun>.view.jwblaster) fixed to the eye,
        // lower right, with no arms. Morrowind's first-person arms and their crossbow animation
        // are then not drawn (they still animate, so the camera keeps its place).
        osg::ref_ptr<osg::Group> mJediwindViewWeapon; ///< under mObjectRoot; its cull callback places it at the eye
        std::string mJediwindViewModel; ///< what it shows: a model path, also when that could not be loaded
        std::vector<osg::observer_ptr<osg::Node>> mJediwindHiddenArms;
        float mJediwindViewRaise = 0.f; ///< 0 below the view .. 1 up
        float mJediwindViewBob = 0.f; ///< seconds spent moving
        float mJediwindViewSinceShot = 1000.f;
        float mJediwindViewKick = 1.f;
        void updateJediwindViewWeapon(float duration);
        void removeJediwindViewWeapon();
        void updateJediwindGrip(float duration);
        JediwindSaber mJediwindSaber;
        // Dual wielding: the second saber, in the left hand (MWMechanics::jediwindOffhandSaber).
        // Left hand bone -> Jediwind Offhand (to the palm) -> Jediwind Aim Left (written by the
        // scene driver) -> the saber.
        JediwindSaber mJediwindOffhand;
        osg::ref_ptr<osg::MatrixTransform> mJediwindOffhandMount;
        std::string mJediwindOffhandModel;
        void updateJediwindOffhand();
        void removeJediwindOffhand(bool putAway);
        // A thrown saber: a copy of the weapon in the world, the one in the hand hidden.
        osg::ref_ptr<osg::MatrixTransform> mJediwindThrown;
        osg::Vec3f mJediwindThrownCenter;
        void removeJediwindThrownSaber();
        // The dark side's mark on the player's body: the shader's corruption
        // amount and path (Jediwind::Effects::CorruptionLook), shared by the
        // player's skin, scale and fur parts (head, hair, bare body parts), and
        // per part its style (patchy fur, painted eyes). Null for anyone but the player.
        osg::ref_ptr<osg::Uniform> mJediwindCorruption;
        osg::ref_ptr<osg::Uniform> mJediwindCorruptionPath;
        void applyJediwindCorruption(ESM::PartReferenceType type, osg::Node* node);
        // Jediwind saber gore: the burned ends left where limbs came off, by limb bit.
        std::vector<std::pair<unsigned, osg::ref_ptr<osg::MatrixTransform>>> mJediwindStumps;
        unsigned mJediwindStumpSeed = 0;
        /// The limbs this body has lost (the actor's stats), 0 for the first-person body.
        unsigned jediwindSeveredLimbs() const;
        /// Hides the parts of lost limbs and leaves a burned end at each joint
        /// (cold: one made here, not at the cut, has cooled already).
        void applyJediwindSevered();
        /// A burned end at `limb`'s joint, under its bone; nullptr if the bones are missing.
        osg::ref_ptr<osg::MatrixTransform> makeJediwindStump(
            Jediwind::Effects::GoreLimb limb, bool hot, osg::Vec3f* joint = nullptr, osg::Vec3f* out = nullptr);
        void updateJediwindCorruption();

        void updateNpcBase();

        NpcType getNpcType() const;

        PartHolderPtr insertBoundedPart(VFS::Path::NormalizedView model, std::string_view bonename,
            std::string_view bonefilter, bool enchantedGlow, osg::Vec4f* glowColor, bool isLight,
            bool weaponGrip = false);

        void removeIndividualPart(ESM::PartReferenceType type);
        void reserveIndividualPart(ESM::PartReferenceType type, int group, int priority);

        bool addOrReplaceIndividualPart(ESM::PartReferenceType type, int group, int priority,
            VFS::Path::NormalizedView mesh, bool enchantedGlow = false, osg::Vec4f* glowColor = nullptr,
            bool isLight = false);
        void removePartGroup(int group);
        void addPartGroup(int group, int priority, const std::vector<ESM::PartReference>& parts,
            bool enchantedGlow = false, osg::Vec4f* glowColor = nullptr);

        void setRenderBin();

        osg::ref_ptr<RotateController> mFirstPersonNeckController;

        static bool isFemalePart(const ESM::BodyPart* bodypart);
        static NpcType getNpcType(const MWWorld::Ptr& ptr);

    protected:
        void addControllers() override;
        bool isArrowAttached() const override;
        std::string getSheathedShieldMesh(const MWWorld::ConstPtr& shield) const override;

    public:
        /**
         * @param ptr
         * @param disableListener  Don't listen for equipment changes and magic effects. InventoryStore only supports
         *                         one listener at a time, so you shouldn't do this if creating several NpcAnimations
         *                         for the same Ptr, eg preview dolls for the player.
         *                         Those need to be manually rendered anyway.
         * @param disableSounds    Same as \a disableListener but for playing items sounds
         * @param viewMode
         */
        NpcAnimation(const MWWorld::Ptr& ptr, osg::ref_ptr<osg::Group> parentNode,
            Resource::ResourceSystem* resourceSystem, bool disableSounds = false, ViewMode viewMode = VM_Normal,
            float firstPersonFieldOfView = 55.f);
        virtual ~NpcAnimation();

        void enableHeadAnimation(bool enable) override;

        /// 1: the first person meshes follow the camera's rotation completely
        /// 0: the first person meshes follow the camera with a reduced factor, so you can look down at your own hands
        void setAccurateAiming(bool enabled) override;

        void setWeaponGroup(const std::string& group, bool relativeDuration) override;

        osg::Vec3f runAnimation(float timepassed) override;

        /// A relative factor (0-1) that decides if and how much the skeleton should be pitched
        /// to indicate the facing orientation of the character.
        void setPitchFactor(float factor) override { mPitchFactor = factor; }

        bool getWeaponsShown() const override { return mShowWeapons; }
        std::optional<Jediwind::Combat::BladeSegment> getJediwindBlade() const override;
        std::optional<Jediwind::Combat::HeldBlade> getJediwindHeldBlade() const override;
        std::vector<Jediwind::Saber::LitBlade> getJediwindLitBlades() const override;
        std::optional<Jediwind::Combat::BladeSegment> getJediwindOffhandBlade() const override;
        void setJediwindSaberLit(bool lit) override
        {
            mJediwindSaber.setLit(lit);
            mJediwindOffhand.setLit(lit);
        }
        bool hasJediwindSaber() const override { return mShowWeapons && mJediwindSaber.isActive(); }
        bool isJediwindFirstPerson() const override { return mViewMode == VM_FirstPerson; }
        std::optional<osg::Vec3f> getJediwindMuzzle() override;
        void jediwindGunKick(float kick) override;
        void setJediwindThrownSaber(const osg::Vec3f* position, float spin) override;
        Jediwind::Effects::CutSurface getJediwindCutSurface(const osg::NodePath& path) const override;
        Jediwind::Effects::GoreLimb pickJediwindGoreLimb(const osg::Vec3f& contact) const override;
        std::optional<JediwindSeveredLimb> severJediwindLimb(Jediwind::Effects::GoreLimb limb) override;
        void showWeapons(bool showWeapon) override;

        bool updateCarriedLeftVisible(const int weaptype) const override;
        bool getCarriedLeftShown() const override { return mShowCarriedLeft; }
        void showCarriedLeft(bool show) override;

        void attachArrow() override;
        void detachArrow() override;
        void releaseArrow(float attackStrength) override;

        osg::Group* getArrowBone() override;
        osg::Node* getWeaponNode() override;
        Resource::ResourceSystem* getResourceSystem() override;

        // WeaponAnimation
        void showWeapon(bool show) override { showWeapons(show); }

        void setViewMode(ViewMode viewMode);

        void updateParts();

        /// Rebuilds the NPC, updating their root model, animation sources, and equipment.
        void rebuild();

        /// Get the inventory slot that the given node path leads into, or -1 if not found.
        int getSlot(const osg::NodePath& path) const;

        void setVampire(bool vampire) override;

        /// Set a translation offset (in object root space) to apply to meshes when in first person mode.
        void setFirstPersonOffset(const osg::Vec3f& offset);

        void updatePtr(const MWWorld::Ptr& updated) override;

        /// Get a list of body parts that may be used by an NPC of given race and gender.
        /// @note This is a fixed size list, one list item for each ESM::PartReferenceType, may contain nullptr body
        /// parts.
        static const std::vector<const ESM::BodyPart*>& getBodyParts(
            const ESM::RefId& raceId, bool female, bool firstperson, bool werewolf);
    };

}

#endif
