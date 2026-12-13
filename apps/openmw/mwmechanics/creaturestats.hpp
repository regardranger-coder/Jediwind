#ifndef GAME_MWMECHANICS_CREATURESTATS_H
#define GAME_MWMECHANICS_CREATURESTATS_H

#include <map>
#include <set>
#include <stdexcept>
#include <string>

#include "activespells.hpp"
#include "aisequence.hpp"
#include "aisetting.hpp"
#include "drawstate.hpp"
#include "magiceffects.hpp"
#include "spells.hpp"
#include "stat.hpp"

#include <components/esm/attr.hpp>
#include <components/esm/refid.hpp>
#include <components/esm3/magiceffects.hpp>
#include <components/jediwind/effects/corruption.hpp>
#include <components/jediwind/effects/slice.hpp>

namespace Jediwind::Combat
{
    enum class ForcePower;
}

namespace ESM
{
    struct CreatureStats;
}

namespace MWMechanics
{

    /// Jediwind saber combat messages between Npc::hit and the character
    /// controllers (not saved; consumed on the next controller update).
    struct JediwindCombatState
    {
        int mSwingFrom = -1; ///< Jediwind::Combat::Quadrant where the current swing started, -1 none
        int mPreviousSwingFrom = -1; ///< where the swing before it started, if recent enough to read; -1 none
        int mEarlierSwingFrom = -1; ///< where the one before that started (a back and forth shows), -1 none
        /// Jediwind::Combat::SaberStyle chosen with the saber style key for single
        /// blades (chosenSaberStyle); 0 (None): the weapon's own style.
        int mSaberStyleChoice = 0;
        /// The record of the second lightsaber, lit in the off hand while a single-bladed saber
        /// is in the weapon hand (MWMechanics::jediwindOffhandSaber); empty: none. Not in the
        /// save: scripts/jediwind/controls.lua keeps the player's, an NPC's own script its own.
        ESM::RefId mOffhandSaber;
        bool mKataRequest = false; ///< alternate attack with attack held (Lua): start the kata
        int mSpecialRequest = 0; ///< Jediwind::Combat::SpecialMove asked for by Lua, 0 none
        /// Jediwind::Combat::Direction a Lua script asked to dodge toward, -1 none;
        /// plus sDodgeHop for a hop instead of a roll.
        int mDodgeRequest = -1;
        static constexpr int sDodgeHop = 8;
        bool mEasyAcrobatics = false; ///< acrobatic moves do not need the Acrobatics skill they otherwise do
        bool mBlasterShot = false; ///< a Lua script fired this actor's blaster: play the shot
        bool mBlasterPaused = false; ///< a Lua script animates this actor's blaster (a reload): stay native
        int mParriedFrom = -1; ///< this actor parried a swing from that quadrant (attacker's frame), -1 none
        int mDeflectPoseFrom = -1; ///< a shot is on its way in: take that guard before it lands (attacker's frame), -1 none
        float mShotGuardHold = 0.f; ///< the guard asked for (either way) is against a shot: snap to it and hold it this long, seconds
        bool mBounced = false; ///< this actor's swing was parried
        bool mKnockAway = false; ///< with mParriedFrom: the parry is a knock-away (the attacker repeated its opening)
        bool mKnockedAway = false; ///< with mBounced: the parry knocked the blade away: this actor staggers
        bool mBladeHit = false; ///< this actor's hit being applied came from blade contact (skips the reach check)
        int mBladeImpact = -1; ///< what that blade met (MWMechanics::JediwindBladeImpact), -1 nothing yet
        bool mUnblockable = false; ///< this actor's hit being applied cannot be blocked or parried (lock break)
        bool mDuelHit = false; ///< this actor's hit being applied follows Duel Mode: no armour, no difficulty
        bool mHoldsBlock = false; ///< the player holds the block key (Duel Mode)
        bool mHoldsJump = false; ///< the player holds jump (a jump itself is asked for once, on the press)
        /// Knocked down, the player's keys move nothing; these are the ones held, which choose the way up.
        float mDownRight = 0.f;
        float mDownForward = 0.f;
        bool mDownAttack = false;
        bool mHoldsAltFire = false; ///< the player holds the second trigger (a gun's other way of firing)
        float mGunCharge = 0.f; ///< 0..1 while a gun in this actor's hand is charging a shot
        float mGunScope = 0.f; ///< the field of view (degrees) of the scope this actor looks through, 0 for none
        float mGunnerSpread = 0.f; ///< an NPC gunner's shots leave its aim by up to this, degrees (0: none)
        float mGuardWear = 0.f; ///< how far blocks in a row have worn this actor's guard down (Duel Mode)
        bool mKnockedFromBehind = false; ///< the blow that is knocking this actor down came from behind
        int mHitFrom = 0; ///< Jediwind::Combat::HitSide of the last blow from an attacker (0: front)
        bool mAcrobaticFlight = false; ///< a wall move carries this actor: physics treat it as flying (no gravity)
        /// With `mAcrobaticFlight`: the speed of the flight carries on when it ends (a vault), else it drops.
        bool mFlightMomentum = false;
        // The Force pool (Jediwind::Combat::maxForce). Not in the save: the
        // player's Lua script keeps it (scripts/jediwind/force.lua); others refill.
        float mForce = -1.f; ///< current Force; below zero until first filled
        float mForceMax = 0.f; ///< most Force, refreshed every frame from Willpower and Mysticism
        /// Added to the most Force (holocrons; scripts/jediwind/holocron.lua keeps the player's in the save).
        float mForceBonus = 0.f;
        float mForceRegenDelay = 0.f; ///< seconds before Force comes back after a power
        /// The player with Starwind, whose Magicka is the Force: what Jediwind's Force adds to the most Magicka,
        /// the two being one pool (CreatureStats::uniteJediwindForce). 0: two separate pools, as in Morrowind.
        float mForceShare = 0.f;
        float mForceUnited = -1.f; ///< that pool when Magicka and Force were last made equal; below zero: never yet
        int mForceRequest = 0; ///< Jediwind::Combat::ForcePower asked for by a Lua script, 0 none
        /// With a Force jump asked for: the duel AI's vault, which is to come down this far on (0: an ordinary one).
        float mVaultDistance = 0.f;
        // A push or pull slides this actor (world units/s) for mShoveTime seconds.
        float mShoveX = 0.f;
        float mShoveY = 0.f;
        float mShoveTime = 0.f;
        // Held by a Force grip for mGripTime more seconds (the gripper keeps it topped up).
        float mGripTime = 0.f;
        int mGripLevel = 0; ///< the level of that grip
        bool mGripBroken = false; ///< the victim broke free: the gripper has to let go
        // What others see of this actor's own powers (NPCs answer them).
        int mForceInUse = 0; ///< Jediwind::Combat::ForcePower in progress, 0 none
        float mSinceHostileForce = 1000.f; ///< seconds since it last used a power on someone
        bool mResistPush = false; ///< hold against a push or pull: play Jedi Academy's resist gesture
        /// The player or one of their followers hurt this actor: its death is
        /// the player's kill (experience, scripts/jediwind/experience.lua).
        bool mHurtByPlayerSide = false;
        /// The last actor to hurt this one was the player (not a follower): if it
        /// dies of that, the player struck the killing blow (kill cams, scripts/jediwind/killcam.lua).
        bool mLastHurtByPlayer = false;
        /// The player's alignment rating (light less dark side points), sent by
        /// scripts/jediwind/alignment.lua; others have none (mAligned false).
        float mAlignment = 0.f;
        bool mAligned = false;
        /// What the player's dark side points were earned by, and the innocents
        /// killed (alignment.lua sends them): they pick the look of the dark
        /// side's mark on the body (Jediwind::Effects::corruptionLook).
        Jediwind::Effects::CorruptionDeeds mDarkDeeds;
        /// One of a side's own people (road encounters, set by their script):
        /// the other side's powers are not known (Jediwind::Combat::sideOnlyForcePowerLevel).
        bool mSideOnly = false;
        /// Powers a Force trainer taught (Jediwind::Combat::forcePowerBit each), sent
        /// by scripts/jediwind/forcetraining.lua, which keeps them in the save.
        unsigned mTaughtPowers = 0;
        /// The last cut a lit blade made on this actor (saber gore: a kill soon
        /// after takes it apart there). World position, the way out of the body,
        /// the way the blade swept, and the player's time; mLastCutTime < 0 none.
        float mLastCutAt[3] = { 0.f, 0.f, 0.f };
        float mLastCutOut[3] = { 0.f, 0.f, 1.f };
        float mLastCutSwing[3] = { 0.f, 0.f, 0.f };
        double mLastCutTime = -1.0;
        /// The last blow this actor took (mwmechanics/jediwindbodies): where, the speed it
        /// gives the body (world units a second), whether it throws the whole body, and
        /// the simulation time. Its body falls by it, should it die of it.
        float mBlowAt[3] = { 0.f, 0.f, 0.f };
        float mBlowVelocity[3] = { 0.f, 0.f, 0.f };
        bool mBlowWhole = false;
        double mBlowTime = -1.0;
        double mNextBodyCut = -1.0; ///< dead: when a blade may cut the body (again)
        /// Limbs a saber took off this actor (Jediwind::Effects::goreLimbBit each). In the save.
        unsigned mSeveredLimbs = 0;
        /// The cuts blades' swings made clean through this actor's body, oldest first
        /// (mwrender/jediwindbodycut): each fixed to the bones, so the body is cut the
        /// same whenever it is built again. In the save.
        std::vector<Jediwind::Effects::BodyCut> mBodyCuts;
        /// A blade is going through this actor: once its swing is through, the body is
        /// cut along it (MWMechanics::JediwindSaberContact). Not in the save.
        bool mSlicePending = false;
        /// Cut apart during True Balance: for this long (world seconds) the body hardly falls, so
        /// that the pieces are seen to slide off it. Not in the save.
        float mBalanceHold = 0.f;
        /// Dead: the Jedi Academy death this actor died with, and where the points of its body
        /// came to rest (world space; empty while it moves), so that it lies the same when it
        /// is seen again. In the save.
        std::string mDeathSequence;
        std::vector<osg::Vec3f> mBodyAtRest;

        /// A power's Force cost and level for this actor: the player's
        /// alignment shapes them (Jediwind::Combat::alignedForceCost,
        /// alignedForcePowerLevel); for others they are as listed.
        float forceCost(Jediwind::Combat::ForcePower power) const;
        float forceChannelCost(Jediwind::Combat::ForcePower power) const;
        int forcePowerLevel(Jediwind::Combat::ForcePower power, float mysticism) const;
    };
    struct CorprusStats
    {
        static constexpr int sWorseningPeriod = 24;

        int mWorsenings[ESM::Attribute::Length];
        MWWorld::TimeStamp mNextWorsening;
    };

    /// \brief Common creature stats
    ///
    ///
    class CreatureStats
    {
        std::map<ESM::RefId, AttributeValue> mAttributes;
        DynamicStat<float> mDynamic[3]; // health, magicka, fatigue
        DrawState mDrawState = DrawState::Nothing;
        Spells mSpells;
        ActiveSpells mActiveSpells;
        MagicEffects mMagicEffects;
        Stat<int> mAiSettings[4];
        AiSequence mAiSequence;
        bool mDead = false;
        bool mDeathAnimationFinished = false;
        bool mDied = false; // flag for OnDeath script function
        bool mMurdered = false;
        int mFriendlyHits = 0;
        bool mTalkedTo = false;
        bool mAlarmed = false;
        bool mAttacked = false;
        bool mKnockdown = false;
        bool mKnockdownOneFrame = false;
        bool mKnockdownOverOneFrame = false;
        bool mHitRecovery = false;
        bool mBlock = false;
        JediwindCombatState mJediwindCombat;
        unsigned int mMovementFlags = 0;

        float mFallHeight = 0.f;

        ESM::RefId mLastHitObject; // The last object to hit this actor
        ESM::RefId mLastHitAttemptObject; // The last object to attempt to hit this actor

        // For merchants: the last time items were restocked and gold pool refilled.
        MWWorld::TimeStamp mLastRestock;

        // The pool of merchant gold (not in inventory)
        int mGoldPool = 0;

        // Stores an actor that attacked this actor. Only one is stored at a time, and it is not changed if a different
        // actor attacks. It is cleared when combat ends.
        ESM::RefNum mHitAttemptActor;

        // The difference between view direction and lower body direction.
        float mSideMovementAngle = 0;

        MWWorld::TimeStamp mTimeOfDeath;

    private:
        std::multimap<ESM::RefId, ESM::RefNum> mSummonedCreatures; // <Effect, Actor>

        float mAwarenessTimer = 0.f;
        int mAwarenessRoll = -1;

    protected:
        std::string mAttackType;
        int mLevel = 0;
        bool mAttackingOrSpell = false;

    private:
        // The index of the death animation that was played, or -1 if none played
        signed char mDeathAnimation = -1;

        bool mTeleported = false;

    public:
        CreatureStats();

        DrawState getDrawState() const;
        void setDrawState(DrawState state);

        void recalculateMagicka();

        /// Jediwind: with a `mForceShare`, makes Magicka and Force the same pool again: what was spent from or
        /// added to either since the last time counts for both. Does nothing without one.
        void uniteJediwindForce();

        float getFallHeight() const;
        void addToFallHeight(float height);

        /// Reset the fall height
        /// @return total fall height
        float land(bool isPlayer = false);

        const AttributeValue& getAttribute(ESM::RefId id) const;

        const DynamicStat<float>& getHealth() const;

        const DynamicStat<float>& getMagicka() const;

        const DynamicStat<float>& getFatigue() const;

        const DynamicStat<float>& getDynamic(int index) const;

        const Spells& getSpells() const;

        const ActiveSpells& getActiveSpells() const;

        const MagicEffects& getMagicEffects() const;

        bool getAttackingOrSpell() const { return mAttackingOrSpell; }
        std::string_view getAttackType() const { return mAttackType; }

        int getLevel() const;

        Spells& getSpells();

        ActiveSpells& getActiveSpells();

        MagicEffects& getMagicEffects();

        void setAttribute(ESM::RefId id, const AttributeValue& value);
        // Shortcut to set only the base
        void setAttribute(ESM::RefId id, float base);

        void setHealth(const DynamicStat<float>& value);

        void setMagicka(const DynamicStat<float>& value);

        void setFatigue(const DynamicStat<float>& value);

        void setDynamic(int index, const DynamicStat<float>& value);

        void setAttackingOrSpell(bool attackingOrSpell) { mAttackingOrSpell = attackingOrSpell; }

        void setAttackType(std::string_view attackType) { mAttackType = attackType; }

        void setLevel(int level);

        void setAiSetting(AiSetting index, Stat<int> value);
        void setAiSetting(AiSetting index, int base);
        Stat<int> getAiSetting(AiSetting index) const;

        const AiSequence& getAiSequence() const;

        AiSequence& getAiSequence();

        float getFatigueTerm() const;
        ///< Return effective fatigue

        bool isParalyzed() const;

        bool isDead() const;

        bool isDeathAnimationFinished() const;
        void setDeathAnimationFinished(bool finished);

        void notifyDied();

        bool hasDied() const;

        void clearHasDied();

        bool hasBeenMurdered() const;

        void clearHasBeenMurdered();

        void notifyMurder();

        void resurrect();

        bool hasCommonDisease() const;

        bool hasBlightDisease() const;

        int getFriendlyHits() const;
        ///< Number of friendly hits received.

        void friendlyHit();
        ///< Increase number of friendly hits by one.

        void resetFriendlyHits();

        bool hasTalkedToPlayer() const;
        ///< Has this creature talked with the player before?

        void talkedToPlayer();

        bool isAlarmed() const;
        void setAlarmed(bool alarmed);

        bool getAttacked() const;
        void setAttacked(bool attacked);

        float getEvasion() const;

        void setKnockedDown(bool value);
        /// Returns true for the entire duration of the actor being knocked down or knocked out,
        /// including transition animations (falling down & standing up)
        bool getKnockedDown() const;
        void setKnockedDownOneFrame(bool value);
        /// Returns true only for the first frame of the actor being knocked out; used for "onKnockedOut" command
        bool getKnockedDownOneFrame() const;
        void setKnockedDownOverOneFrame(bool value);
        /// Returns true for all but the first frame of being knocked out; used to know to not reset
        /// mKnockedDownOneFrame
        bool getKnockedDownOverOneFrame() const;
        void setHitRecovery(bool value);
        bool getHitRecovery() const;
        void setBlock(bool value);
        bool getBlock() const;
        JediwindCombatState& getJediwindCombat() { return mJediwindCombat; }
        const JediwindCombatState& getJediwindCombat() const { return mJediwindCombat; }

        std::multimap<ESM::RefId, ESM::RefNum>& getSummonedCreatureMap(); // <Effect, summoned creature>

        enum Flag
        {
            Flag_ForceRun = 1,
            Flag_ForceSneak = 2,
            Flag_Run = 4,
            Flag_Sneak = 8,
            Flag_ForceJump = 16,
            Flag_ForceMoveJump = 32
        };
        enum Stance
        {
            Stance_Run,
            Stance_Sneak
        };

        bool getMovementFlag(Flag flag) const;
        void setMovementFlag(Flag flag, bool state);
        /// Like getMovementFlag, but also takes into account if the flag is Forced
        bool getStance(Stance flag) const;

        void setLastHitObject(const ESM::RefId& objectid);
        void clearLastHitObject();
        const ESM::RefId& getLastHitObject() const;
        void setLastHitAttemptObject(const ESM::RefId& objectid);
        void clearLastHitAttemptObject();
        const ESM::RefId& getLastHitAttemptObject() const;
        void setHitAttemptActor(ESM::RefNum actorId);
        ESM::RefNum getHitAttemptActor() const;

        void writeState(ESM::CreatureStats& state) const;

        void readState(const ESM::CreatureStats& state);

        void setLastRestockTime(MWWorld::TimeStamp tradeTime);
        MWWorld::TimeStamp getLastRestockTime() const;

        void setGoldPool(int pool);
        int getGoldPool() const;

        signed char getDeathAnimation() const; // -1 means not decided
        void setDeathAnimation(signed char index);

        MWWorld::TimeStamp getTimeOfDeath() const;

        float getSideMovementAngle() const { return mSideMovementAngle; }
        void setSideMovementAngle(float angle) { mSideMovementAngle = angle; }

        bool wasTeleported() const { return mTeleported; }
        void setTeleported(bool v) { mTeleported = v; }

        const std::map<ESM::RefId, AttributeValue>& getAttributes() const { return mAttributes; }

        void updateAwareness(float duration);
        int getAwarenessRoll();
    };
}

#endif
