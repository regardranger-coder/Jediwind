#ifndef GAME_MWMECHANICS_CHARACTER_HPP
#define GAME_MWMECHANICS_CHARACTER_HPP

#include <deque>
#include <optional>
#include <utility>
#include <vector>

#include <components/esm3/loadweap.hpp>
#include <components/jediwind/combat/acrobatics.hpp>
#include <components/jediwind/combat/blaster.hpp>
#include <components/jediwind/weapons/gun.hpp>
#include <components/jediwind/combat/force.hpp>
#include <components/jediwind/combat/guard.hpp>
#include <components/jediwind/combat/saberchain.hpp>
#include <components/jediwind/combat/skills.hpp>
#include <components/jediwind/combat/specialmove.hpp>
#include <components/jediwind/combat/swingmotion.hpp>

#include "../mwworld/ptr.hpp"

#include "../mwrender/animation.hpp"

namespace MWWorld
{
    class InventoryStore;
}

namespace MWRender
{
    class Animation;
}

namespace MWMechanics
{

    struct Movement;
    class CreatureStats;

    enum Priority
    {
        Priority_Default,
        Priority_WeaponLowerBody,
        Priority_SneakIdleLowerBody,
        Priority_SwimIdle,
        Priority_Jump,
        Priority_Movement,
        Priority_Hit,
        Priority_Weapon,
        Priority_Block,
        Priority_Knockdown,
        Priority_Torch,
        Priority_Storm,
        Priority_Death,
        Priority_Scripted,

        Num_Priorities
    };

    enum CharacterState
    {
        CharState_None,

        CharState_SpecialIdle,
        CharState_Idle,
        CharState_IdleSwim,
        CharState_IdleSneak,

        CharState_WalkForward,
        CharState_WalkBack,
        CharState_WalkLeft,
        CharState_WalkRight,

        CharState_SwimWalkForward,
        CharState_SwimWalkBack,
        CharState_SwimWalkLeft,
        CharState_SwimWalkRight,

        CharState_RunForward,
        CharState_RunBack,
        CharState_RunLeft,
        CharState_RunRight,

        CharState_SwimRunForward,
        CharState_SwimRunBack,
        CharState_SwimRunLeft,
        CharState_SwimRunRight,

        CharState_SneakForward,
        CharState_SneakBack,
        CharState_SneakLeft,
        CharState_SneakRight,

        CharState_TurnLeft,
        CharState_TurnRight,
        CharState_SwimTurnLeft,
        CharState_SwimTurnRight,

        CharState_Death1,
        CharState_Death2,
        CharState_Death3,
        CharState_Death4,
        CharState_Death5,
        CharState_SwimDeath,
        CharState_SwimDeathKnockDown,
        CharState_SwimDeathKnockOut,
        CharState_DeathKnockDown,
        CharState_DeathKnockOut,

        CharState_Hit,
        CharState_SwimHit,
        CharState_KnockDown,
        CharState_KnockOut,
        CharState_SwimKnockDown,
        CharState_SwimKnockOut,
        CharState_Block
    };

    enum class UpperBodyState
    {
        None,
        Equipping,
        Unequipping,
        WeaponEquipped,
        AttackWindUp,
        AttackRelease,
        AttackEnd,
        Casting
    };

    enum JumpingState
    {
        JumpState_None,
        JumpState_InAir,
        JumpState_Landing
    };

    struct WeaponInfo;

    class CharacterController : public MWRender::Animation::TextKeyListener
    {
        MWWorld::Ptr mPtr;
        MWWorld::Ptr mWeapon;
        MWRender::Animation* mAnimation;

        struct AnimationQueueEntry
        {
            std::string mGroup;
            uint32_t mLoopCount;
            float mTime;
            bool mLooping;
            bool mScripted;
            std::string mStartKey;
            std::string mStopKey;
            float mSpeed;
        };
        typedef std::deque<AnimationQueueEntry> AnimationQueue;
        AnimationQueue mAnimQueue;
        bool mLuaAnimations{ false };

        CharacterState mIdleState{ CharState_None };
        std::string mCurrentIdle;

        CharacterState mMovementState{ CharState_None };
        std::string mCurrentMovement;
        float mMovementAnimSpeed{ 0.f };
        bool mAdjustMovementAnimSpeed{ false };
        bool mMovementAnimationHasMovement{ false };

        CharacterState mDeathState{ CharState_None };
        std::string mCurrentDeath;
        bool mFloatToSurface{ true };

        CharacterState mHitState{ CharState_None };
        std::string mCurrentHit;

        UpperBodyState mUpperBodyState{ UpperBodyState::None };
        bool mResetIdleOnAttackEnd{ false };

        JumpingState mJumpState{ JumpState_None };
        std::string mCurrentJump;
        bool mInJump{ false };

        int mWeaponType{ ESM::Weapon::None };
        std::string mCurrentWeapon;

        float mAttackStrength{ -1.f };
        bool mReadyToHit{ false };
        MWWorld::Ptr mAttackVictim;
        osg::Vec3f mAttackHitPos;
        bool mAttackSuccess{ false };

        bool mSkipAnim{ false };

        // counted for skill increase
        float mSecondsOfSwimming{ 0.f };
        float mSecondsOfRunning{ 0.f };

        MWWorld::ConstPtr mHeadTrackTarget;

        float mTurnAnimationThreshold{
            0.f
        }; // how long to continue playing turning animation after actor stopped turning

        std::string mAttackType; // slash, chop or thrust

        bool mCanCast{ false };

        bool mCastingScriptedSpell{ false };

        bool mIsMovingBackward{ false };
        osg::Vec2f mSmoothedSpeed;

        std::string_view getMovementBasedAttackType() const;

        void clearStateAnimation(std::string& anim) const;
        void resetCurrentJumpState();
        void resetCurrentMovementState();
        void resetCurrentIdleState();
        void resetCurrentHitState();
        void resetCurrentWeaponState();
        void resetCurrentDeathState();

        void refreshCurrentAnims(CharacterState idle, CharacterState movement, JumpingState jump, bool force = false);
        void refreshHitRecoilAnims();
        void refreshJumpAnims(JumpingState jump, bool force = false);
        void refreshMovementAnims(CharacterState movement, bool force = false);
        void refreshIdleAnims(CharacterState idle, bool force = false);

        bool updateWeaponState(float duration);
        void updateIdleStormState(bool inwater) const;

        std::string chooseRandomAttackAnimation() const;
        static bool isRandomAttackAnimation(std::string_view group);

        bool isMovementAnimationControlled() const;

        void updateAnimQueue();
        void playAnimQueue(bool useLoopStart = false);

        void updateHeadTracking(float duration);

        // Jediwind: Jedi Academy saber animation driven by weapon/attack state.
        void updateJediwindCombat(float duration);
        void updateJediwindMovement(float speed, float duration);
        /// Seconds a stand or turn has waited to replace the current movement loop.
        float mJediwindMovementSettle{ 0.f };
        /// The player's own stop shows at once (a key let go is meant); AI fighters
        /// flick between stepping and standing, so theirs waits a little.
        static constexpr float sMovementSettleTime = 0.12f;
        static constexpr float sPlayerMovementSettleTime = 0.04f;
        /// A walk loop that would have to play faster than this gives way to the run loop.
        static constexpr float sMaxWalkLoopRate = 2.f;
        /// This frame's travel in the actor's frame (x right, y forward), units per second.
        osg::Vec2f mJediwindTravel;
        /// The movement loop's own direction in use (Jediwind::Combat::locomotionHeading keeps
        /// it a little past its sector).
        Jediwind::Combat::Direction mJediwindGaitDirection{ Jediwind::Combat::Direction::Up };
        float mJediwindMovementRate{ 1.f }; ///< diagnostics: the loop's playback rate
        float mJediwindLegsYaw{ 0.f }; ///< diagnostics: the legs' turn asked for
        std::optional<Jediwind::Combat::JumpSequences> mMovementJump;
        void updateJediwindCombatSteps(float duration);
        /// A swing is aimed up and down with the view.
        void updateJediwindViewPitch();
        /// Swings land by blade contact: the saber animation drives this actor with a saber style.
        bool jediwindBladeHitsApply() const;
        std::string mJediwindSequence; ///< sequence this controller asked for ("" = none)
        std::optional<Jediwind::Combat::SaberChain> mJediwindChain; ///< combo state for the current style
        /// `swing`: the step is the swing itself, which plays at its variation's speed.
        void playJediwindStep(const Jediwind::Combat::ChainStep& step, bool swing = false);
        /// What the swing wound up now does differently from its sequence (third person;
        /// Jediwind::Combat::rollSwingVariation), from its lead-in to its end.
        Jediwind::Combat::SwingVariation mJediwindSwingVariation;
        /// This fighter's saber motion is bent procedurally: not the player's in first person.
        bool jediwindSwingMotionApplies() const;
        float jediwindFatigueLeft() const; ///< 0..1
        bool mJediwindUnsupported{ false }; ///< actor has no retargetable skeleton
        float mJediwindFlinchTime{ 0.f }; ///< seconds the current flinch has lasted
        float mJediwindPoise{ 0.f }; ///< seconds in which hits do not stagger this saber fighter again
        unsigned mJediwindSwingCount{ 0 }; ///< swings released so far
        /// The saber move under way has ended (or an attack begins): plays what Jedi Academy has
        /// next (Jediwind::Combat::SaberChain::next), and has Morrowind's attack go with it.
        void advanceJediwindChain(bool attack);
        /// The books of a swing that begins now.
        void beginJediwindSwing();
        /// The keys the next swing is picked by: the player's, or a draw for an NPC.
        osg::Vec2f jediwindSwingInput() const;
        void rollJediwindSwingVariation();
        /// Whether Morrowind may start an attack with this melee weapon now, `held` saying whether
        /// one is asked for: from the stance when it is, in a chain when its next swing begins.
        bool wantsJediwindAttack(bool held) const;
        /// A swing of the chain has begun, or is on its way, without its Morrowind attack yet.
        bool mJediwindSwingOwed{ false };
        float mJediwindRest{ 0.f }; ///< seconds left in the stance after a chain that ran out
        osg::Vec2f mJediwindMoveInput; ///< this frame's movement input (x right, y forward)
        float mJediwindInactiveTime{ 0.f }; ///< seconds the saber state has been inactive while still playing
        float mJediwindParryTime{ 0.f }; ///< seconds the guard pose has been held after a parry
        float mJediwindGuardHold{ 0.f }; ///< a guard against a shot is held this long (0: a parry's own time)
        float mJediwindPoseWait{ 0.f }; ///< seconds until a new guard may be taken against a shot on its way in
        /// The blaster grip being animated (ranged weapons as blasters); None when not.
        Jediwind::Combat::BlasterGrip mJediwindBlaster{ Jediwind::Combat::BlasterGrip::None };
        float mJediwindBlasterAimTime{ 0.f }; ///< seconds the blaster stays aimed
        bool mJediwindBlasterFiring{ false }; ///< the shot sequence is playing
        bool mJediwindBlasterReleased{ false }; ///< this attack's release has played its shot
        /// Ranged weapons as blasters: Jedi Academy's pistol or rifle pose and shot on
        /// the upper body. Returns false (and lets go of the pose) when not a blaster.
        bool updateJediwindBlaster(float duration, bool owned);
        /// The player's gun (one of Jediwind's: components/jediwind/weapons/gun.hpp) is fired Jedi
        /// Academy's way: at once when the trigger is pulled, again while it is held, the second
        /// trigger for its other way of firing. Returns true while such a gun is in hand: Morrowind's
        /// own attack, with its drawing back and letting go, is then not to start.
        bool updateJediwindGun(float duration);
        Jediwind::Weapons::Trigger mJediwindTrigger;
        std::optional<Jediwind::Weapons::Gun> mJediwindGun; ///< the gun in the player's hand
        void stopJediwindBlaster(bool owned);
        bool mJediwindClashed{ false }; ///< the current swing has met a blade or been parried
        std::optional<Jediwind::Combat::BladeSegment> mJediwindPreviousBlade;
        std::optional<Jediwind::Combat::BladeSegment> mJediwindPreviousOffhandBlade;
        /// The released swing lands by blade contact (MWMechanics::Actors), not
        /// at Morrowind's hit key; cleared when it hits, clashes or ends.
        bool mJediwindBladeSwing{ false };
        std::vector<ESM::RefNum> mJediwindSwingHits; ///< True Balance: who this swing has gone through already
        std::optional<Jediwind::Combat::BodyCapsule> mJediwindFlesh; ///< the body its blade is going through
        float mJediwindFleshTime = 0.f; ///< for how long
        bool mJediwindFleshHolds = false; ///< the swing is held back now (else: a special move between two passages)
        bool mJediwindFleshBitten = false; ///< the blade has been turned in this passage
        bool mJediwindFleshLeft = false; ///< the blade has been out since it was last held back
        void jediwindBite(const Jediwind::Combat::BladeSegment& blade, const osg::Vec3f& contact, const osg::Vec3f& speed);
        std::string mJediwindBreakSequence; ///< the stagger or lock break that mJediwindBreaking waits for
        float mJediwindBreakTime{ 0.f }; ///< seconds it has been playing
        std::string mJediwindLockSequence; ///< the pose of the saber lock this actor is in
        /// Drops the Morrowind attack under way, wherever it has got to (a saber lock took over).
        bool mJediwindCancelNativeAttack{ false };
        float mJediwindLockSlide{ 0.f }; ///< speed toward (or, negative, away from) the other fighter in a lock
        bool mJediwindLocked{ false }; ///< in a saber lock (MWMechanics::Actors drives the pose)
        bool mJediwindBreaking{ false }; ///< a lock break is playing
        bool mJediwindAttackHeld{ false }; ///< last frame's attack flag, for counting presses
        float mJediwindLeadInTime{ 0.f }; ///< seconds Morrowind's wind-up has waited for its swing
        float mJediwindAirTime{ 0.f }; ///< seconds since leaving the ground
        /// The Jedi Academy swing ended: end Morrowind's attack too (no follow-through), so a
        /// held attack chains straight into the next swing.
        bool mJediwindEndNativeAttack{ false };
        float mJediwindSinceRelease{ 100.f }; ///< seconds since the last swing was released
        bool mJediwindSneakBefore{ false }; ///< last frame's sneak stance (a crouch press while moving rolls)
        Jediwind::Combat::Direction mJediwindAiRoll{ Jediwind::Combat::Direction::Up }; ///< a roll the AI asked for
        float mJediwindAiRollWait{ 0.f }; ///< how long that request has waited (it lapses: the moment has passed)
        bool mJediwindAltAttack{ false }; ///< the special move being chosen was asked for by the alternate attack

        /// The saber style the actor fights in: the weapon's, or the one chosen
        /// with the saber style key (Jediwind::Combat::chosenSaberStyle).
        Jediwind::Combat::SaberStyle jediwindStyle() const;
        unsigned mJediwindAttackPresses{ 0 }; ///< attack presses since the lock last asked
        Jediwind::Combat::SpecialMove mJediwindSpecial{ Jediwind::Combat::SpecialMove::None }; ///< playing
        float mJediwindSpecialTime{ 0.f }; ///< seconds since the special move began
        std::string mJediwindSpecialSequence; ///< what it plays; it is over once anything else does
        bool mJediwindSpecialAttack{ false }; ///< the current Morrowind attack was spent on a special move
        std::vector<std::pair<MWWorld::Ptr, float>> mJediwindSpecialHits; ///< actors hit, and when
        Jediwind::Combat::Direction mJediwindKickDirection{ Jediwind::Combat::Direction::Up };
        bool mJediwindKickInAir{ false };
        Jediwind::Combat::KickKind mJediwindKickKind{ Jediwind::Combat::KickKind::Plain };
        bool mJediwindKickDone{ false }; ///< the kick's foot has landed (or missed), each way it goes
        std::size_t mJediwindKickStrike{ 0 }; ///< how many of its strikes (kickStrikes) have been made
        osg::Vec2f mJediwindKickStep; ///< step-in velocity until the foot lands (x right, y forward)
        /// A Jedi Academy knockdown replacing Morrowind's: fall, lie, get up.
        enum class JediwindDownPhase
        {
            None,
            Falling,
            Lying,
            GettingUp,
            Done, ///< the get-up finished: the knockdown may end
        };
        JediwindDownPhase mJediwindDownPhase{ JediwindDownPhase::None };
        float mJediwindDownTime{ 0.f };
        std::string mJediwindKnockdown; ///< the knockdown sequence playing
        unsigned mJediwindKnockdownCount{ 0 }; ///< picks the variant
        /// An NPC's combat target is within `reach` (centre to centre) and in front of it.
        bool jediwindTargetAhead(float reach) const;
        /// How close an NPC's target must be for its planned roll stab.
        static constexpr float sAiRollStabReach = 230.f;
        /// The nearest actor a kick toward `aim` can land on within `maxDistance`, and its distance.
        /// `all`, if given, gets everyone a kick that way can land on.
        std::pair<MWWorld::Ptr, float> findJediwindKickTarget(
            const osg::Vec3f& aim, float maxDistance, std::vector<MWWorld::Ptr>* all = nullptr) const;
        /// A foot in full swing hits whoever is where it is now, each once a move (mJediwindKickHits).
        void sweepJediwindFoot(bool knocksDown);
        void landJediwindKickOn(const MWWorld::Ptr& victim, bool knocksDown);
        std::vector<MWWorld::Ptr> mJediwindKickHits;
        /// The aim of the current kick in world coordinates.
        osg::Vec3f jediwindKickAim() const;
        /// A direction in the actor frame (x right, y forward; Up: zero).
        static osg::Vec2f jediwindLocalDirection(Jediwind::Combat::Direction direction);
        /// Plays the Jedi Academy knockdown while Morrowind's lasts; true while it owns the animation.
        bool updateJediwindKnockdown(float duration);
        /// Jedi Academy flinches and deaths in place of Morrowind's hit and death
        /// animation; true while one plays.
        bool updateJediwindReaction();
        enum class JediwindReaction
        {
            None,
            Pain,
            Death,
        };
        JediwindReaction mJediwindReaction{ JediwindReaction::None };
        bool mJediwindSeenAlive{ false }; ///< this controller has seen the actor alive
        Jediwind::Combat::GetUp mJediwindGetUp; ///< the way up from a knockdown, once begun
        bool startJediwindGetUp(const Jediwind::Combat::GetUp& getUp);
        bool mJediwindJumpInput{ false }; ///< this frame's jump input (before sneaking or the air cancel it)
        bool mJediwindJumpInputBefore{ false }; ///< last frame's, to see presses
        // Rolls and cartwheels (sneak + jump + direction).
        Jediwind::Combat::Direction mJediwindRoll{ Jediwind::Combat::Direction::Up };
        float mJediwindRollTime{ 0.f };
        bool mJediwindHop{ false }; ///< the dodge in mJediwindRoll is a hop, not a roll
        bool mJediwindAiHop{ false }; ///< with mJediwindAiRoll: the AI asked for a hop
        bool mJediwindAiRollStab{ false }; ///< with mJediwindAiRoll: end the roll in a stab if the target is close
        bool mJediwindRollStabPlanned{ false }; ///< the roll under way ends in a stab when the target is close
        bool mJediwindAiLeap{ false }; ///< the duel AI asked for a leap at its target (jump on the next update)
        float mJediwindAiLeapWait{ 0.f }; ///< how long that request has waited
        bool mJediwindAiLeapAttack{ false }; ///< in the air from a leap: attack (jump attack or air kick)
        bool mJediwindKnockAway{ false }; ///< the guard held is a knock-away: it plays to its end
        // Wall runs and wall flips.
        Jediwind::Combat::WallMove mJediwindWall{ Jediwind::Combat::WallMove::None };
        float mJediwindWallTime{ 0.f };
        float mJediwindWallStuck{ 0.f }; ///< seconds it has hardly got on
        osg::Vec3f mJediwindWallAt; ///< where it was last frame
        std::optional<float> mJediwindFacing; ///< the heading a move holds the actor to
        float mJediwindNoControl{ 0.f }; ///< seconds the keys do not steer (sprung off a wall)
        float mJediwindSinceSpeed{ 100.f }; ///< since Force speed was called on (the long jump follows it)
        float mJediwindGroundHeight{ 0.f }; ///< where it last stood
        float mJediwindSinceGroundJump{ 100.f }; ///< since jump was pressed on the ground and began no wall move
        bool mJediwindJumpSpent{ false }; ///< the jump press still held went into a wall move or a get-up
        bool mJediwindSafeFall{ false }; ///< in the air by acrobatics: only a drop below that counts as a fall
        /// The moves off a wall and the long jump that Jedi Academy has.
        bool startJediwindLeap(Jediwind::Combat::WallMove move, const osg::Vec3f& wallNormal);
        bool startJediwindGroundLeap();
        /// Jump pressed a little before the wall, and held: the run up or along it begins on reaching it.
        bool startJediwindLateWallRun();
        /// On the jump press or after it: up a wall ahead, or along one to the side the keys point at.
        bool startJediwindWallRun(int level, float reachAhead);
        /// One frame of such a move: whether it goes on; none: not one of them.
        std::optional<bool> updateJediwindLeap(float duration, bool interrupted, bool pressed);
        /// Starts or plays rolls; true while a roll owns the animation.
        bool updateJediwindRoll(float duration, Jediwind::Combat::SaberStyle style);
        /// Jedi Academy's saber draw (BOTH_STAND1TO2) and put-away (BOTH_STAND2TO1) over
        /// Morrowind's equip and unequip: the hilt shows and the blade ignites, or the
        /// blade retracts and the hilt goes, at their own times. True while one plays.
        bool updateJediwindDraw(float duration, bool standing);
        /// Whether a saber draw (`drawing`) or put-away can play now.
        bool jediwindDrawPlays(bool drawing) const;
        enum class JediwindDraw
        {
            None,
            Drawing,
            Sheathing,
        };
        JediwindDraw mJediwindDraw{ JediwindDraw::None };
        float mJediwindDrawTime{ 0.f };
        bool mJediwindDrawShown{ false }; ///< the hilt is shown (drawing) or still shown (sheathing)
        bool mJediwindDrawLit{ false }; ///< the blade is lit (drawing) or still lit (sheathing)
        /// Plays a wall move; true while one owns the animation.
        bool updateJediwindWallMove(float duration);
        /// Starts a wall move if the actor, in the air, presses jump next to a wall.
        bool startJediwindWallMove();
        void setJediwindFlight(bool flight);
        // Force powers (milestone 13).
        Jediwind::Combat::ForcePower mJediwindForcePower{ Jediwind::Combat::ForcePower::None }; ///< power in progress
        float mJediwindForceTime{ 0.f };
        bool mJediwindForceReleased{ false }; ///< the power has taken effect
        std::string mJediwindForceSequence; ///< the gesture being made, to see when something else cuts it off
        Jediwind::Combat::WallVelocity mJediwindForceJumpVelocity; ///< a Force jump's flight
        float mJediwindAiForceTime{ 0.f }; ///< since an NPC last considered a power
        bool mJediwindAiForceAnswered{ false }; ///< it has considered the power its target is using now
        float mJediwindGripBreakTime{ 0.f }; ///< since a gripped NPC was taken or last tried to break free
        bool mJediwindGripHinted{ false }; ///< the player was told how to break free
        Jediwind::Combat::ForcePower considerJediwindForce(float duration, Jediwind::Combat::SaberStyle style);
        bool jediwindNpcUsesForce(Jediwind::Combat::SaberStyle style) const;
        bool tryJediwindGripBreak();
        /// Whether this actor's body is taken up by something else, so that no gesture can start.
        bool isJediwindBusyForForce(bool saber, Jediwind::Combat::ForcePower power) const;
        int mJediwindForceLevel{ 0 }; ///< level of the power in progress
        bool mJediwindForceNoSaber{ false }; ///< the gesture is made with nothing drawn (stopped at its end)
        // A held power (grip, lightning, drain).
        enum class JediwindChannelPhase
        {
            Start,
            Hold,
            Release,
        };
        JediwindChannelPhase mJediwindChannelPhase{ JediwindChannelPhase::Start };
        float mJediwindChannelTime{ 0.f }; ///< held so far
        float mJediwindChannelTick{ 0.f }; ///< since the last stagger, sound and effect on the victims
        bool mJediwindChannelLetGo{ false }; ///< the key was pressed again
        MWWorld::Ptr mJediwindForceTarget; ///< a grip's or drain's victim
        float mJediwindBodyDistance{ 0.f }; ///< how far off a grip holds a dead body (0: not yet)
        float mJediwindBodyWait{ 0.f }; ///< since the gripped victim died, until its body is loose
        bool holdJediwindBody(const MWWorld::Ptr& body, float reach, float duration);
        // A thrown saber.
        struct JediwindThrownSaber
        {
            bool mActive = false;
            bool mReturning = false;
            osg::Vec3f mPosition;
            osg::Vec3f mDirection;
            float mTravelled = 0.f;
            float mRange = 0.f;
            float mTime = 0.f;
            float mSpin = 0.f;
            float mDamage = 0.f;
            std::vector<MWWorld::Ptr> mHit; ///< hit on this way out or back
        };
        JediwindThrownSaber mJediwindThrow;
        bool mJediwindGripped{ false }; ///< held by someone's grip
        bool mJediwindResisting{ false }; ///< playing the resist gesture
        /// Refills the Force pool, starts asked-for or AI powers and plays the
        /// one in progress; true while a power owns the animation.
        bool updateJediwindForce(float duration, Jediwind::Combat::SaberStyle style, bool standing);
        /// Starts a power if the actor can and has the Force for it.
        bool startJediwindForcePower(Jediwind::Combat::ForcePower power, Jediwind::Combat::SaberStyle style, bool standing);
        /// The gesture reaches the point where the power acts.
        void releaseJediwindForcePower(Jediwind::Combat::ForcePower power);
        /// A held power, each frame: Force, damage, effects; false once over.
        bool updateJediwindChannel(float duration, bool interrupted);
        /// Force lightning: bolts from the casting hand(s) to `targets`, or into the air ahead.
        void spawnJediwindLightningBolts(
            const std::vector<osg::Vec3f>& targets, int level, float reach, float coneCos);
        /// Force drain: red bolts from the victim to the casting hand.
        void spawnJediwindDrainBolts(const osg::Vec3f& victim, int level);
        /// What Jedi Academy shows of the Force powers at work on this actor (shells, rage,
        /// a tricked mind, speed's afterimages, a heal's mist, the hand of a push).
        void updateJediwindForceLooks(float duration);
        /// The world position of the casting hand.
        osg::Vec3f jediwindForceHand(bool right = false) const;
        float mJediwindHealMist{ 0.f }; ///< seconds a heal goes on giving off mist
        float mJediwindPushBlur{ 0.f }; ///< seconds the pushing hand goes on blurring the air
        float mJediwindLooksTime{ 0.f }; ///< clock of the repeated effects
        float mJediwindAfterimageTime{ 0.f }; ///< since the last afterimage
        osg::Vec3f mJediwindAfterimageAt; ///< where it was left
        /// The thrown saber, each frame; false once it is back.
        bool updateJediwindSaberThrow(float duration, bool interrupted);
        void endJediwindSaberThrow();
        /// Ends a gesture: back to the saber stance, or to Morrowind's own animation.
        void finishJediwindForceGesture(bool interrupted);
        /// Being gripped, or resisting a push; true while it owns the animation.
        bool updateJediwindForceVictim(float duration);
        void playJediwindForceSound(std::string_view path);
        void playJediwindForceSoundOn(const MWWorld::Ptr& actor, std::string_view path);
        /// A saber wielder's jump (Jediwind acrobatics): take-off or flip, air hold, landing.
        enum class JediwindJumpPhase
        {
            None,
            TakeOff,
            InAir,
            Landing,
        };
        JediwindJumpPhase mJediwindJumpPhase{ JediwindJumpPhase::None };
        Jediwind::Combat::JumpSequences mJediwindJump;
        bool mJediwindJumpFlips{ false }; ///< its take-off turns the whole body over
        /// Starts a special move (in the air: a jump attack or an air kick) for
        /// the attack that is winding up, if one applies.
        /// `forced`: a move asked for by name in place of the one
        /// the situation would choose; it starts only if it has a sequence and can be paid for.
        bool startJediwindSpecial(
            bool inAir = false, Jediwind::Combat::SpecialMove forced = Jediwind::Combat::SpecialMove::None);
        /// A move asked for by name, waiting for the swing in flight to end, and how long it has waited.
        Jediwind::Combat::SpecialMove mJediwindComboMove{ Jediwind::Combat::SpecialMove::None };
        float mJediwindComboAge{ 0.f };
        bool mJediwindPullTook{ false }; ///< the Force pull whose gesture plays has hold of someone
        bool mJediwindRollAttackBefore{ false }; ///< last frame's attack flag during a roll (a press becomes a roll stab)
        /// The Acrobatics skill the acrobatic moves go by (100 with easy acrobatics).
        float jediwindAcrobatics() const;
        /// Force jump's level as the moves off walls, the long jump and the get-ups count it: the
        /// player's are all open in Duel Mode and with easy acrobatics, whatever their Mysticism.
        int jediwindJumpLevel() const;
        /// The player with nothing drawn, who can still take to the walls.
        bool jediwindHandsFree() const;
        /// The kick's foot lands: the actor in reach in the kick's direction takes it.
        void landJediwindKick();
        /// The player's Jedi Academy move trains its Morrowind skill.
        void trainJediwindMove(Jediwind::Combat::TrainedMove move);
        /// Playback speed of the saber's swings for the held weapon, its skill and fatigue.
        float getJediwindSwingSpeed() const;
        /// Jumps, flips and landings for a saber wielder; true while they own the animation.
        bool updateJediwindJump(Jediwind::Combat::SaberStyle style, bool standing);
        /// A parry in the air or on landing: the jump gives its arms to the guard (a flip under way does not).
        /// `swinging`: it is a swing that asks, not a guard.
        bool jediwindJumpGivesWay(bool swinging);
        /// A blade swing ended without touching anyone: Morrowind's miss.
        void endJediwindBladeSwing();

        void updateMagicEffects() const;

        void playDeath(float startpoint, CharacterState death);
        CharacterState chooseRandomDeathState() const;
        void playRandomDeath(float startpoint = 0.0f);

        /// choose a random animation group with \a prefix and numeric suffix
        /// @param num if non-nullptr, the chosen animation number will be written here
        std::string chooseRandomGroup(const std::string& prefix, int* num = nullptr) const;

        bool updateCarriedLeftVisible(int weaptype) const;

        std::string fallbackShortWeaponGroup(
            const std::string& baseGroupName, MWRender::Animation::BlendMask* blendMask = nullptr) const;

        std::string_view getWeaponAnimation(int weaponType) const;
        std::string_view getWeaponShortGroup(int weaponType) const;

        bool getAttackingOrSpell() const;
        void setAttackingOrSpell(bool attackingOrSpell) const;

        std::string_view getDesiredAttackType() const;

        void prepareHit();

        void unpersistAnimationState();

        void playBlendedAnimation(const std::string& groupname, const MWRender::AnimPriority& priority, int blendMask,
            bool autodisable, float speedmult, std::string_view start, std::string_view stop, float startpoint,
            uint32_t loops, bool loopfallback = false) const;

    public:
        CharacterController(const MWWorld::Ptr& ptr, MWRender::Animation& anim);
        virtual ~CharacterController();

        CharacterController(const CharacterController&) = delete;
        CharacterController(CharacterController&&) = delete;

        void detachAnimation();

        const MWWorld::Ptr& getPtr() const { return mPtr; }

        void handleTextKey(std::string_view groupname, SceneUtil::TextKeyMap::ConstIterator key,
            const SceneUtil::TextKeyMap& map) override;

        // Be careful when to call this, see comment in Actors
        void updateContinuousVfx() const;

        void updatePtr(const MWWorld::Ptr& ptr);

        void update(float duration);

        bool onOpen() const;
        void onClose() const;

        void persistAnimationState() const;
        bool playGroup(std::string_view groupname, int mode, uint32_t count, bool scripted = false);
        bool playGroupLua(std::string_view groupname, float speed, std::string_view startKey, std::string_view stopKey,
            uint32_t loops, bool forceLoop);
        void enableLuaAnimations(bool enable);
        void skipAnim();
        bool isAnimPlaying(std::string_view groupName) const;
        bool isScriptedAnimPlaying() const;
        void clearAnimQueue(bool clearScriptedAnims = false);

        enum KillResult
        {
            Result_DeathAnimStarted,
            Result_DeathAnimPlaying,
            Result_DeathAnimJustFinished,
            Result_DeathAnimFinished
        };
        KillResult kill();

        void resurrect();
        bool isDead() const { return mDeathState != CharState_None; }

        void forceStateUpdate();

        bool isAttackPreparing() const;
        bool isCastingSpell() const;
        bool isReadyToBlock() const;

        /// Jediwind blade clashes (MWMechanics::Actors): the held weapon as a
        /// world-space line while the saber animation drives this actor.
        std::optional<Jediwind::Combat::BladeSegment> getJediwindBlade() const;
        /// Remembers this frame's blade and returns the previous frame's.
        std::optional<Jediwind::Combat::BladeSegment> exchangeJediwindBlade(
            const std::optional<Jediwind::Combat::BladeSegment>& current);
        /// Dual wielding: the lit blade in the off hand, likewise, and its exchange.
        std::optional<Jediwind::Combat::BladeSegment> getJediwindOffhandBlade() const;
        std::optional<Jediwind::Combat::BladeSegment> exchangeJediwindOffhandBlade(
            const std::optional<Jediwind::Combat::BladeSegment>& current);
        /// In a swing that has not clashed or been parried yet.
        bool isJediwindSwinging() const;
        /// Our swing met another blade: bounce, and the swing's hit is cancelled.
        void jediwindClash();
        /// Something the blade met at `contact` (world) changes its speed there by `knock` (units per
        /// second): the arm gives and springs back ("blade contact" setting; third person only).
        void jediwindKnockBlade(const osg::Vec3f& contact, const osg::Vec3f& knock, const char* what);
        /// The blade, moving at `speed` at `contact`, goes into `body`: it bites and turns a little
        /// (Jediwind::Combat::fleshKnock), and the swing is slower until it is out again.
        void jediwindEnterFlesh(const Jediwind::Combat::BodyCapsule& body,
            const Jediwind::Combat::BladeSegment& blade, const osg::Vec3f& contact, const osg::Vec3f& speed);
        /// The body its blade is going through, if any.
        const std::optional<Jediwind::Combat::BodyCapsule>& getJediwindFlesh() const { return mJediwindFlesh; }
        /// Every frame while there is one, with where a blade touches it now, if one does, and how
        /// fast that blade moves there: lets the swing go once it is through. A special move may
        /// come back into the same body: the blade then bites again (without another hit).
        void updateJediwindFlesh(const Jediwind::Combat::BladeSegment& blade,
            const std::optional<osg::Vec3f>& contact, const osg::Vec3f& speed, float duration);
        /// What the blade weighs against another (Jediwind::Combat::bladeMass).
        float getJediwindBladeMass() const;
        /// Our swing's blade entered `victim`'s body at `contact`: the hit lands
        /// there (no hit-chance roll; the victim's block and parry still apply).
        /// False if this swing cannot hit (none pending, already hit or clashed).
        bool jediwindBladeHit(const MWWorld::Ptr& victim, const osg::Vec3f& contact);
        /// A blade swing that can still hit someone.
        bool isJediwindBladeSwinging() const { return mJediwindBladeSwing && mReadyToHit && isJediwindSwinging(); }

        /// Jediwind saber locks (MWMechanics::Actors). This actor's saber style while the saber
        /// animation drives it standing, ready to fight (None otherwise).
        Jediwind::Combat::SaberStyle getJediwindLockStyle() const;
        bool isJediwindLocked() const { return mJediwindLocked; }
        /// Diagnostics (JEDIWIND_DEBUG_DUEL): what this fighter's saber states are.
        std::string describeJediwind() const;
        /// Enters the lock: the swing is over, `sequence` is held and scrubbed.
        bool startJediwindLock(const std::string& sequence); ///< false: the pose is missing, nothing changed
        /// Still in the lock's pose: nothing (a flinch, a grip) has taken over its animation.
        bool holdsJediwindLock() const;
        /// Shows the struggle: how far through the lock's pose (Jediwind::Combat::lockPoseProgress).
        void setJediwindLockProgress(float progress);
        /// The blade as the pose holds it, for the lock to bring the two together.
        std::optional<Jediwind::Combat::HeldBlade> getJediwindHeldBlade() const;
        /// In a lock: points the blade at `point` (world), by turning it at most `maxAngle` in the hand.
        void setJediwindLockMeeting(const osg::Vec3f& point, float maxAngle);
        /// Leaves the lock playing `breakSequence` (empty: straight back to the stance).
        void endJediwindLock(const std::string& breakSequence);
        /// The lock's winner cuts the loser: a full-strength hit that cannot be blocked or parried.
        void jediwindLockHit(const MWWorld::Ptr& loser, const osg::Vec3f& where);
        /// Attack presses since the last call (the lock's push input).
        /// In a saber lock: move toward the opponent at `speed` (world units/s, negative: away).
        void setJediwindLockSlide(float speed) { mJediwindLockSlide = speed; }
        /// Just out of a flinch (the duel AI gets clear).
        bool isJediwindHurt() const { return mJediwindPoise > Jediwind::Combat::sPoiseTime - 0.3f; }
        /// Saber swings released so far (the duel AI counts a combo with it).
        unsigned getJediwindSwingCount() const { return mJediwindSwingCount; }
        unsigned takeJediwindAttackPresses() { return std::exchange(mJediwindAttackPresses, 0u); }

        /// Jediwind special moves (MWMechanics::Actors): a special move whose blade can hit.
        bool isJediwindSpecialActive() const { return mJediwindSpecial != Jediwind::Combat::SpecialMove::None; }
        /// Rolling (or cartwheeling) along the ground: blades test this actor as a low body.
        /// Rolling or cartwheeling (tucked low, under a chest-high swing); a hop is not.
        bool isJediwindRolling() const { return mJediwindRoll != Jediwind::Combat::Direction::Up && !mJediwindHop; }

        /// Jediwind duel AI (AiCombat): the saber style this actor fights with, None
        /// when it fights without Jediwind's saber animation.
        Jediwind::Combat::SaberStyle getJediwindDuelStyle() const;
        /// Jediwind duel AI: roll this way (relative to the actor's facing) on the next
        /// update, if a roll could start then; the same checks as the player's crouch roll.
        /// `hop`: a hop instead (BOTH_HOP_*); `stab`: a roll that ends in the roll stab
        /// when its target is close by then.
        void requestJediwindRoll(Jediwind::Combat::Direction direction, bool hop = false, bool stab = false)
        {
            mJediwindAiRoll = direction;
            mJediwindAiRollWait = 0.f;
            mJediwindAiHop = hop;
            mJediwindAiRollStab = stab;
        }
        /// Jediwind duel AI: jump forward at the target on the next update and attack
        /// in the air (the player's jump attack, a flip for an acrobat, or an air kick).
        void requestJediwindLeap()
        {
            mJediwindAiLeap = true;
            mJediwindAiLeapWait = 0.f;
        }
        /// Jediwind duel AI: the saber this actor threw, while it flies out (not back).
        bool getJediwindThrownSaber(osg::Vec3f& position, osg::Vec3f& direction) const;
        /// The special move's blade entered `victim` at `contact`: a hit unless that actor was hit too recently.
        bool jediwindSpecialHit(const MWWorld::Ptr& victim, const osg::Vec3f& contact);
        bool isKnockedDown() const;
        bool isKnockedOut() const;
        bool isRecovery() const;
        bool isSneaking() const;
        bool isRunning() const;
        bool isTurning() const;
        bool isAttackingOrSpell() const;

        void setVisibility(float visibility) const;
        void castSpell(const ESM::RefId& spellId, bool scriptedSpell = false);
        void setAIAttackType(std::string_view attackType);
        static std::string_view getRandomAttackType();

        bool readyToPrepareAttack() const;
        bool readyToStartAttack() const;
        /// Jediwind: nothing this actor is doing stands in the way of a Force jump, saber in hand.
        bool isJediwindReadyToJump() const
        {
            return readyToStartAttack() && !isJediwindBusyForForce(true, Jediwind::Combat::ForcePower::Jump);
        }

        float calculateWindUp() const;

        float getAttackStrength() const;

        /// @see Animation::setActive
        void setActive(int active) const;

        /// Make this character turn its head towards \a target. To turn off head tracking, pass an empty Ptr.
        void setHeadTrackTarget(const MWWorld::ConstPtr& target);

        void playSwishSound() const;

        float getAnimationMovementDirection() const;

        MWWorld::MovementDirectionFlags getSupportedMovementDirections() const;
    };
}

#endif /* GAME_MWMECHANICS_CHARACTER_HPP */
