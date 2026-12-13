#ifndef GAME_MWMECHANICS_AICOMBAT_H
#define GAME_MWMECHANICS_AICOMBAT_H

#include "aitemporarybase.hpp"
#include "aitimer.hpp"
#include "movement.hpp"
#include "typedaipackage.hpp"

#include "../mwworld/cellstore.hpp" // for Doors

#include <components/esm3/loadpgrd.hpp>
#include <components/jediwind/combat/duel.hpp>

namespace ESM
{
    namespace AiSequence
    {
        struct AiCombat;
    }
}

namespace MWMechanics
{
    class Action;

    /// \brief This class holds the variables AiCombat needs which are deleted if the package becomes inactive.
    struct AiCombatStorage : AiTemporaryBase
    {
        float mAttackCooldown;
        AiReactionTimer mReaction;
        float mTimerCombatMove;
        bool mReadyToAttack;
        bool mAttack;
        float mAttackRange;
        bool mCombatMove;
        bool mRotateMove;
        osg::Vec3f mLastTargetPos;
        const MWWorld::CellStore* mCell;
        std::unique_ptr<Action> mCurrentAction;
        float mActionCooldown;
        float mStrength;
        bool mForceNoShortcut;
        ESM::Position mShortcutFailPos;
        MWMechanics::Movement mMovement;

        enum FleeState
        {
            FleeState_None,
            FleeState_Idle,
            FleeState_RunBlindly,
            FleeState_RunToDestination
        };
        FleeState mFleeState;
        bool mLOS;
        float mUpdateLOSTimer;
        float mFleeBlindRunTimer;
        ESM::Pathgrid::Point mFleeDest;

        bool mUseCustomDestination;
        osg::Vec3f mCustomDestination;

        // Jediwind duel AI (components/jediwind/combat/duel.hpp)
        float mJediwindDuelTime = 0.f; ///< time left on the current duel move
        Jediwind::Combat::DuelStep mJediwindDuelStep = Jediwind::Combat::DuelStep::Hold;
        int mJediwindCircleSide = 0;
        bool mJediwindThreatSeen = false; ///< the swing or throw under way has had its answer
        bool mJediwindHurtSeen = false; ///< the last hit taken has had its answer
        bool mJediwindWasSwinging = false;
        float mJediwindSinceSwing = 1000.f; ///< seconds since this actor's own swing ended
        float mJediwindVaultTime = 0.f; ///< time left on a vault at most: no steps of its own till it lands
        bool mJediwindVaultFlying = false; ///< the vault's jump has begun
        unsigned mJediwindComboSwings = 0; ///< swings this attack runs to, 0: one, as Morrowind's does
        unsigned mJediwindComboStart = 0; ///< the controller's swing count when it began
        float mJediwindComboTime = 0.f; ///< seconds it has run
        bool mJediwindRollAsked = false; ///< a roll was asked for this decision: no attack starts with it
        int mJediwindAggression = 0; ///< Jedi Academy's aggression of a saber fighter, 3..10 (0: not set yet)
        float mJediwindAggressionTimer = 0.f; ///< seconds to its next rise
        float mJediwindStrafeWait = 0.f; ///< seconds until it may strafe again
        bool mJediwindSwingEnded = false; ///< its own swing has just ended (not yet weighed)
        // Jedi Academy's gunner (components/jediwind/combat/gunner.hpp)
        bool mGunnerSaw = false; ///< it had its enemy in sight at the last decision
        int mGunnerAim = 0; ///< the running aim
        float mGunnerAimTimer = 0.f; ///< seconds to its next step
        float mGunnerFireDelay = 0.f; ///< seconds before it may shoot
        int mGunnerBurstLeft = 0; ///< shots left in the burst under way
        float mGunnerUnseen = 0.f; ///< seconds without sight of the enemy
        float mGunnerBlindWait = 5.f; ///< how long it waits so before going after it
        float mGunnerCrowdedTimer = 0.f; ///< seconds until it thinks again about an enemy on top of it
        float mGunnerBackAway = 0.f; ///< seconds left backing away
        float mGunnerBlastHeld = 0.f; ///< seconds its enemy has been within its gun's own blast
        float mGunnerCrouch = 0.f; ///< seconds left on one knee
        float mGunnerStandUp = 0.f; ///< seconds it stays up after being hit
        bool mGunnerMoved = true; ///< it has moved since it last settled
        bool mGunnerHolds = false; ///< out of sight of its enemy, it stays where it is for now

        AiCombatStorage();

        void startCombatMove(bool isDistantCombat, float distToTarget, float rangeAttack, const MWWorld::Ptr& actor,
            const MWWorld::Ptr& target);
        void updateCombatMove(float duration);
        void stopCombatMove();
        void startAttackIfReady(const MWWorld::Ptr& actor, CharacterController& characterController,
            const ESM::Weapon* weapon, bool distantCombat, bool canShout);
        void updateAttack(const MWWorld::Ptr& actor, CharacterController& characterController, float duration);
        void stopAttack();

        void startFleeing();
        void stopFleeing();
        bool isFleeing() const;
    };

    /// \brief Causes the actor to fight another actor
    class AiCombat final : public TypedAiPackage<AiCombat>
    {
    public:
        /// Constructor
        /** \param actor Actor to fight **/
        explicit AiCombat(const MWWorld::Ptr& actor);

        explicit AiCombat(const ESM::AiSequence::AiCombat* combat);

        void init();

        bool execute(const MWWorld::Ptr& actor, CharacterController& characterController, AiState& state,
            float duration) override;

        static constexpr AiPackageTypeId getTypeId() { return AiPackageTypeId::Combat; }

        static constexpr Options makeDefaultOptions()
        {
            AiPackage::Options options;
            options.mPriority = 1;
            options.mCanCancel = false;
            options.mShouldCancelPreviousAi = false;
            return options;
        }

        void writeState(ESM::AiSequence::AiSequence& sequence) const override;

    private:
        /// Returns true if combat should end
        bool attack(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, AiCombatStorage& storage,
            CharacterController& characterController);

        void updateLOS(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, float duration, AiCombatStorage& storage);

        void updateFleeing(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, float duration,
            MWWorld::MovementDirectionFlags supportedMovementDirections, AiCombatStorage& storage);

        /// Transfer desired movement (from AiCombatStorage) to Actor
        void updateActorsMovement(const MWWorld::Ptr& actor, float duration, AiCombatStorage& storage);
        void rotateActorOnAxis(const MWWorld::Ptr& actor, int axis, MWMechanics::Movement& actorMovementSettings,
            AiCombatStorage& storage);
    };

}

#endif
