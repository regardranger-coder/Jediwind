#include "aicombat.hpp"

#include <utility>

#include <components/detournavigator/navigatorutils.hpp>
#include <components/debug/debuglog.hpp>
#include <components/esm3/aisequence.hpp>
#include <components/jediwind/combat/duelmode.hpp>
#include <components/jediwind/combat/acrobatics.hpp>
#include <components/jediwind/combat/duel.hpp>
#include <components/jediwind/combat/gunner.hpp>
#include <components/jediwind/combat/jediai.hpp>
#include <components/jediwind/saber/blastermodel.hpp>
#include <components/settings/values.hpp>
#include <components/misc/coordinateconverter.hpp>
#include <components/misc/mathutil.hpp>
#include <components/misc/pathgridutils.hpp>
#include <components/misc/rng.hpp>
#include <components/sceneutil/positionattitudetransform.hpp>

#include "../mwphysics/raycasting.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"

#include "../mwbase/dialoguemanager.hpp"
#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "actorutil.hpp"
#include "aicombataction.hpp"
#include "character.hpp"
#include "combat.hpp"
#include "creaturestats.hpp"
#include "jediwindsaberfx.hpp"
#include "movement.hpp"
#include "pathgrid.hpp"
#include "steering.hpp"
#include "weapontype.hpp"

namespace
{

    // chooses an attack depending on probability to avoid uniformity
    std::string_view chooseBestAttack(const ESM::Weapon* weapon);

    osg::Vec3f AimDirToMovingTarget(const MWWorld::Ptr& actor, const MWWorld::Ptr& target,
        const osg::Vec3f& vLastTargetPos, float duration, int weapType, float strength);

    bool hitAttemptMatchesTarget(const MWWorld::Ptr& actor, const MWWorld::Ptr& target)
    {
        ESM::RefNum hitNum = actor.getClass().getCreatureStats(actor).getHitAttemptActor();
        return hitNum.isSet() && target.getCellRef().getRefNum() == hitNum;
    }

    /// Jediwind: in mid-jump or falling (not levitating, flying or swimming).
    bool isJediwindAirborne(const MWWorld::Ptr& actor)
    {
        if (actor.getClass().getCreatureStats(actor).getJediwindCombat().mAcrobaticFlight)
            return true;
        const MWBase::World* world = MWBase::Environment::get().getWorld();
        return !world->isOnGround(actor) && !world->isFlying(actor) && !world->isSwimming(actor);
    }
}

namespace MWMechanics
{
    AiCombat::AiCombat(const MWWorld::Ptr& actor)
    {
        mTargetActor = actor.getCellRef().getRefNum();
    }

    AiCombat::AiCombat(const ESM::AiSequence::AiCombat* combat)
    {
        mTargetActor = combat->mTargetActor;
    }

    void AiCombat::init() {}

    /*
     * Current AiCombat movement states (as of 0.29.0), ignoring the details of the
     * attack states such as CombatMove, Strike and ReadyToAttack:
     *
     *    +----(within strike range)----->attack--(beyond strike range)-->follow
     *    |                                 | ^                            | |
     *    |                                 | |                            | |
     *  pursue<---(beyond follow range)-----+ +----(within strike range)---+ |
     *    ^                                                                  |
     *    |                                                                  |
     *    +-------------------------(beyond follow range)--------------------+
     *
     *
     * Below diagram is high level only, the code detail is a little different
     * (but including those detail will just complicate the diagram w/o adding much)
     *
     *    +----------(same)-------------->attack---------(same)---------->follow
     *    |                                 |^^                            |||
     *    |                                 |||                            |||
     *    |       +--(same)-----------------+|+----------(same)------------+||
     *    |       |                          |                              ||
     *    |       |                          | (in range)                   ||
     *    |   <---+         (too far)        |                              ||
     *  pursue<-------------------------[door open]<-----+                  ||
     *    ^^^                                            |                  ||
     *    |||                                            |                  ||
     *    ||+----------evade-----+                       |                  ||
     *    ||                     |    [closed door]      |                  ||
     *    |+----> maybe stuck, check --------------> back up, check door    ||
     *    |         ^   |   ^                          |   ^                ||
     *    |         |   |   |                          |   |                ||
     *    |         |   +---+                          +---+                ||
     *    |         +-------------------------------------------------------+|
     *    |                                                                  |
     *    +---------------------------(same)---------------------------------+
     *
     * FIXME:
     *
     * The new scheme is way too complicated, should really be implemented as a
     * proper state machine.
     *
     * TODO:
     *
     * Use the observer pattern to coordinate attacks, provide intelligence on
     * whether the target was hit, etc.
     */

    namespace
    {
        /// How far a melee weapon held by `target` reaches; 0 for a ranged weapon.
        float jediwindTargetMeleeReach(const MWWorld::Ptr& target)
        {
            MWWorld::Ptr targetWeapon;
            if (target.getClass().hasInventoryStore(target))
            {
                int weaponType = ESM::Weapon::None;
                MWWorld::ContainerStoreIterator weaponSlot = MWMechanics::getActiveWeapon(target, &weaponType);
                if (weaponType > ESM::Weapon::None)
                    targetWeapon = *weaponSlot;
            }
            bool ranged = false;
            const float reach = ActionWeapon(targetWeapon).getCombatRange(ranged);
            return ranged ? 0.f : reach;
        }

        /// Whether the actor can move `distance` units this way (right, forward
        /// relative to its facing): nothing in the way at knee to chest height,
        /// ground under it half way and at the end, and no water there.
        bool jediwindWayClear(const MWWorld::Ptr& actor, float right, float forward, float distance)
        {
            const MWBase::World* world = MWBase::Environment::get().getWorld();
            const float yaw = actor.getRefData().getPosition().rot[2];
            osg::Vec3f direction = osg::Vec3f(std::sin(yaw), std::cos(yaw), 0.f) * forward
                + osg::Vec3f(std::cos(yaw), -std::sin(yaw), 0.f) * right;
            if (direction.normalize() == 0.f)
                return false;
            const int mask
                = MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap | MWPhysics::CollisionType_Door;
            const osg::Vec3f halfExtents = world->getHalfExtents(actor);
            const osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
            const MWPhysics::RayCastingInterface* rayCasting = world->getRayCasting();
            const float reach = halfExtents.y() + distance;
            for (const float height : { 0.75f * halfExtents.z(), 1.5f * halfExtents.z() })
            {
                const osg::Vec3f source = pos + osg::Vec3f(0.f, 0.f, height);
                if (rayCasting->castRay(source, source + direction * reach, mask).mHit)
                    return false;
            }
            for (const float along : { 0.5f * reach, reach })
            {
                const osg::Vec3f source = pos + osg::Vec3f(0.f, 0.f, 0.75f * halfExtents.z()) + direction * along;
                const MWPhysics::RayCastingResult ground
                    = rayCasting->castRay(source, source - osg::Vec3f(0.f, 0.f, 0.75f * halfExtents.z() + 96.f), mask);
                if (!ground.mHit || world->isUnderwater(actor.getCell(), ground.mHitPos + osg::Vec3f(0.f, 0.f, 10.f)))
                    return false;
            }
            return true;
        }

        /// A uniform draw; JEDIWIND_AI_DUEL_ROLL / JEDIWIND_AI_DUEL_ROLL2 (0..1) replace it for testing.
        float jediwindDuelRoll(const char* variable)
        {
            if (const char* value = std::getenv(variable))
                return static_cast<float>(std::atof(value));
            return Misc::Rng::rollProbability(MWBase::Environment::get().getWorld()->getPrng());
        }

        const char* jediwindDuelStepName(Jediwind::Combat::DuelStep step)
        {
            switch (step)
            {
                case Jediwind::Combat::DuelStep::Circle:
                    return "circles";
                case Jediwind::Combat::DuelStep::StepBack:
                    return "steps back";
                case Jediwind::Combat::DuelStep::BackOff:
                    return "backs off";
                case Jediwind::Combat::DuelStep::Dodge:
                    return "rolls";
                case Jediwind::Combat::DuelStep::Leap:
                    return "leaps";
                case Jediwind::Combat::DuelStep::Press:
                    return "presses in";
                case Jediwind::Combat::DuelStep::GiveGround:
                    return "gives ground";
                case Jediwind::Combat::DuelStep::StandOff:
                    return "stands off";
                case Jediwind::Combat::DuelStep::Vault:
                    return "vaults";
                case Jediwind::Combat::DuelStep::Hold:
                    break;
            }
            return "holds";
        }

        /// Jediwind duel AI: chooses the next duel move for an NPC with a saber
        /// and starts it. False: the actor does not duel this way (setting off,
        /// no saber), and Morrowind's combat moves apply.
        bool startJediwindDuelMove(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, AiCombatStorage& storage,
            CharacterController& controller, float distToTarget, float reach, const ESM::Weapon* weapon)
        {
            using namespace Jediwind::Combat;
            if (!Settings::jediwind().mJediAcademyDuelAi || controller.getJediwindDuelStyle() == SaberStyle::None)
                return false;
            if (controller.isJediwindRolling())
                return true;

            // A swing or a throw at the actor is answered once, at once; otherwise
            // the move under way runs to its end.
            const MWBase::MechanicsManager* mechanics = MWBase::Environment::get().getMechanicsManager();
            const bool targetSwinging = mechanics->isJediwindSwinging(target);
            const bool incoming = mechanics->isJediwindSaberIncoming(actor);
            const bool threat = targetSwinging || incoming;
            const bool newThreat = threat && !storage.mJediwindThreatSeen;
            storage.mJediwindThreatSeen = threat;
            if (controller.isJediwindLocked())
            {
                // Held blade to blade: no footwork until the lock breaks.
                storage.mJediwindDuelTime = 0.f;
                storage.mJediwindDuelStep = DuelStep::Hold;
                storage.mMovement.mPosition[0] = 0.f;
                storage.mMovement.mPosition[1] = 0.f;
                return true;
            }
            if (storage.mJediwindVaultTime > 0.f)
                return true; // in the air: what comes next waits for the landing
            if (storage.mJediwindDuelTime > 0.f && !newThreat && storage.mJediwindDuelStep != DuelStep::StandOff)
                return true;
            // Each hit taken gets one answer too.
            const bool newlyHurt = controller.isJediwindHurt() && !std::exchange(storage.mJediwindHurtSeen, true);
            if (!controller.isJediwindHurt())
                storage.mJediwindHurtSeen = false;

            const MWWorld::Class& cls = actor.getClass();
            const DynamicStat<float>& fatigue = cls.getCreatureStats(actor).getFatigue();
            const ESM::WeaponType* weaponType = weapon != nullptr ? getWeaponType(weapon->mData.mType) : nullptr;
            DuelInput input;
            input.mDistance = distToTarget;
            input.mReach = reach;
            input.mTargetReach = jediwindTargetMeleeReach(target);
            input.mTargetSwinging = newThreat && targetSwinging;
            input.mSaberIncoming = newThreat && incoming;
            input.mAttacking = storage.mAttack || controller.isJediwindSwinging();
            {
                const JediwindCombatState& combat = cls.getCreatureStats(actor).getJediwindCombat();
                const float mysticism = cls.getSkill(actor, ESM::Skill::Mysticism);
                input.mCanVault = combat.forcePowerLevel(ForcePower::Jump, mysticism) > 0
                    && combat.mForce >= combat.forceCost(ForcePower::Jump);
            }
            input.mHurt = newlyHurt;
            input.mJustAttacked = storage.mJediwindSinceSwing < sJustAttackedTime;
            input.mSkill = cls.getSkill(actor, weaponType != nullptr ? weaponType->mSkill : ESM::Skill::HandToHand);
            input.mAcrobatics = jediwindDuelAgility(actor, cls.getSkill(actor, ESM::Skill::Acrobatics));
            input.mAgility = jediwindDuelAgility(
                actor, cls.getCreatureStats(actor).getAttribute(ESM::Attribute::Agility).getModified());
            input.mFatigueFraction
                = fatigue.getModified() > 0.f && !jediwindDuelApplies(actor) ? fatigue.getCurrent() / fatigue.getModified() : 1.f;
            input.mCircleSide = storage.mJediwindCircleSide;
            input.mRoll = jediwindDuelRoll("JEDIWIND_AI_DUEL_ROLL");
            input.mRoll2 = jediwindDuelRoll("JEDIWIND_AI_DUEL_ROLL2");
            input.mRoll3 = jediwindDuelRoll("JEDIWIND_AI_DUEL_ROLL3");
            input.mRoll4 = jediwindDuelRoll("JEDIWIND_AI_DUEL_ROLL4");
            DuelMove move;
            if (hasJediwindLitBlade(actor))
            {
                // A lightsaber in hand: Jedi Academy's saber fighter, by rank and aggression.
                const CreatureStats& targetStats = target.getClass().getCreatureStats(target);
                const bool targetSaber = hasJediwindLitBlade(target);
                int targetType = ESM::Weapon::None;
                if (target.getClass().hasInventoryStore(target))
                    MWMechanics::getActiveWeapon(target, &targetType);
                const bool targetGun = targetType > ESM::Weapon::None
                    && getWeaponType(targetType)->mWeaponClass != ESM::WeaponType::Melee;
                const float past = distToTarget - reach;
                int& aggression = storage.mJediwindAggression;
                auto& prng = MWBase::Environment::get().getWorld()->getPrng();
                if (aggression == 0)
                {
                    const DynamicStat<float>& health = cls.getCreatureStats(actor).getHealth();
                    aggression = jediStartAggression(targetSaber, targetGun, distToTarget,
                        health.getModified() > 0.f ? health.getCurrent() / health.getModified() : 1.f);
                    storage.mJediwindAggressionTimer = jediAggressionInterval(Misc::Rng::rollProbability(prng));
                    Log(Debug::Verbose) << "Jediwind: " << actor.getCellRef().getRefId().toDebugString()
                                        << " begins the fight at aggression " << aggression << ", rank "
                                        << jediRank(input.mSkill);
                }
                const int before = aggression;
                storage.mJediwindAggressionTimer -= AI_REACTION_TIME;
                if (storage.mJediwindAggressionTimer <= 0.f)
                {
                    storage.mJediwindAggressionTimer = jediAggressionInterval(Misc::Rng::rollProbability(prng));
                    aggression = jediAggressionTick(aggression, targetSaber, true,
                        targetStats.getAttackingOrSpell(), distToTarget);
                }
                if (std::exchange(storage.mJediwindSwingEnded, false))
                    aggression = jediAggressionEvent(aggression, JediEvent::SwingEnded, Misc::Rng::rollProbability(prng));
                if (newlyHurt)
                    aggression = jediAggressionEvent(aggression,
                        targetSaber ? JediEvent::HurtBySaber : JediEvent::HurtOtherwise, Misc::Rng::rollProbability(prng));
                if (const char* fixed = std::getenv("JEDIWIND_AI_AGGRESSION"))
                    aggression = std::atoi(fixed);
                if (aggression != before)
                    Log(Debug::Verbose) << "Jediwind: " << actor.getCellRef().getRefId().toDebugString()
                                        << " aggression " << before << " -> " << aggression;
                storage.mJediwindStrafeWait = std::max(0.f, storage.mJediwindStrafeWait - AI_REACTION_TIME);

                JediInput jedi;
                jedi.mPast = past;
                jedi.mAggression = aggression;
                jedi.mRank = jediRank(input.mSkill);
                jedi.mTargetSwinging = input.mTargetSwinging;
                jedi.mTargetAirborne = isJediwindAirborne(target);
                jedi.mSaberIncoming = input.mSaberIncoming;
                jedi.mSwinging = input.mAttacking;
                {
                    const osg::Vec3f to = target.getRefData().getPosition().asVec3() - actor.getRefData().getPosition().asVec3();
                    const float yaw = actor.getRefData().getPosition().rot[2];
                    jedi.mFacing = to.x() * std::sin(yaw) + to.y() * std::cos(yaw) > 0.f;
                }
                jedi.mStrafeDue = storage.mJediwindStrafeWait <= 0.f;
                jedi.mCanVault = input.mCanVault && input.mFatigueFraction > sLeapFatigueFraction;
                jedi.mAcrobatics = input.mAcrobatics;
                jedi.mRoll = input.mRoll;
                jedi.mRoll2 = input.mRoll2;
                jedi.mRoll3 = input.mRoll3;
                jedi.mRoll4 = input.mRoll4;
                const JediMove chosen = chooseJediMove(jedi);
                move = chosen;
                if (chosen.mStrafeWait >= 0.f)
                    storage.mJediwindStrafeWait = chosen.mStrafeWait;
                if (chosen.mPush)
                {
                    JediwindCombatState& combat = cls.getCreatureStats(actor).getJediwindCombat();
                    const float mysticism = cls.getSkill(actor, ESM::Skill::Mysticism);
                    if (combat.forcePowerLevel(ForcePower::Push, mysticism) > 0
                        && combat.mForce >= combat.forceCost(ForcePower::Push))
                    {
                        combat.mForceRequest = static_cast<int>(ForcePower::Push);
                        Log(Debug::Verbose) << "Jediwind: " << actor.getCellRef().getRefId().toDebugString()
                                            << " answers the swing with a Force push";
                    }
                }
            }
            else
                move = chooseDuelMove(input);

            // The way must be clear: at a run of about this many units a second.
            constexpr float sAssumedRunSpeed = 300.f;
            const auto clear = [&](float right, float forward, float speed, float time) {
                return jediwindWayClear(actor, right, forward, speed * time * sAssumedRunSpeed + 20.f);
            };
            DuelMove hold;
            hold.mDuration = sHoldTime;
            if (move.mStep == DuelStep::Dodge && controller.isJediwindSpecialActive())
                move = hold; // a special move plays out first
            if (move.mStep == DuelStep::Dodge
                && (storage.mAttack || controller.isJediwindSwinging() || !controller.readyToStartAttack()))
            {
                // Mid-swing (or still bringing the saber back) it cannot roll: it steps back instead.
                move.mStep = DuelStep::StepBack;
                move.mForward = -sStepSpeed;
                move.mDuration = sStepBackTime;
            }
            if (move.mStep == DuelStep::Dodge)
            {
                const float right = move.mRoll == Direction::Left ? -1.f : move.mRoll == Direction::Right ? 1.f : 0.f;
                const float forward = move.mRoll == Direction::Back ? -1.f : 0.f;
                const float cost = jediwindAcrobaticCost(actor, move.mHop ? sHopFatigue : sRollFatigue);
                const float travel = move.mHop ? sHopSpeed * sHopMoveTime : sRollSpeed * sRollMoveTime;
                if (fatigue.getCurrent() >= cost && jediwindWayClear(actor, right, forward, travel + 20.f))
                {
                    controller.requestJediwindRoll(move.mRoll, move.mHop, move.mRollStab);
                    storage.mJediwindRollAsked = true;
                    storage.mMovement.mPosition[0] = 0.f;
                    storage.mMovement.mPosition[1] = 0.f;
                    storage.mJediwindDuelTime = 0.f;
                    storage.mJediwindDuelStep = DuelStep::Hold;
                    Log(Debug::Verbose) << "Jediwind: " << actor.getCellRef().getRefId().toDebugString()
                                        << (move.mHop ? " tries to hop " : " tries to roll ")
                                        << (forward < 0.f ? "back" : right < 0.f ? "left" : "right")
                                        << (move.mRollStab ? " and stab" : "")
                                        << (input.mSaberIncoming ? " from a thrown saber"
                                                : input.mTargetSwinging ? " from a swing"
                                                                        : " aside");
                    return true;
                }
                move = hold;
            }
            if (move.mStep == DuelStep::Leap)
            {
                if (controller.isJediwindSwinging() || controller.isJediwindSpecialActive()
                    || !controller.readyToStartAttack() || !clear(0.f, 1.f, 1.f, 0.5f))
                    move = hold;
                else
                    controller.requestJediwindLeap();
            }
            if (move.mStep == DuelStep::Vault)
            {
                // It comes down just behind the target, however near that is now.
                osg::Vec3f toTarget
                    = target.getRefData().getPosition().asVec3() - actor.getRefData().getPosition().asVec3();
                toTarget.z() = 0.f;
                const float distance = toTarget.length() + sVaultPast;
                if (controller.isJediwindSwinging() || !controller.isJediwindReadyToJump()
                    || !jediwindWayClear(actor, 0.f, 1.f, distance + 40.f))
                    move = hold;
                else
                {
                    JediwindCombatState& combat = cls.getCreatureStats(actor).getJediwindCombat();
                    combat.mForceRequest = static_cast<int>(ForcePower::Jump);
                    combat.mVaultDistance = distance;
                    storage.mJediwindVaultTime = move.mDuration;
                    storage.mJediwindVaultFlying = false;
                    storage.mJediwindRollAsked = true; // no attack starts with it
                }
            }
            if (move.mStep == DuelStep::Circle
                && !clear(move.mRight > 0.f ? 1.f : -1.f, 0.f, std::abs(move.mRight), move.mDuration))
            {
                move.mRight = -move.mRight;
                if (!clear(move.mRight > 0.f ? 1.f : -1.f, 0.f, std::abs(move.mRight), move.mDuration))
                    move = hold;
            }
            if (movesAway(move.mStep) && move.mStep != DuelStep::Vault && !clear(0.f, -1.f, -move.mForward, move.mDuration))
                move = hold;

            storage.mMovement.mPosition[0] = move.mRight;
            storage.mMovement.mPosition[1] = move.mForward;
            storage.mJediwindDuelTime = move.mDuration;
            storage.mJediwindDuelStep = move.mStep;
            if (move.mStep == DuelStep::Circle)
                storage.mJediwindCircleSide = move.mRight > 0.f ? 1 : -1;
            if (move.mStep != DuelStep::Hold)
                Log(Debug::Verbose) << "Jediwind: " << actor.getCellRef().getRefId().toDebugString() << " "
                                    << jediwindDuelStepName(move.mStep) << " for " << move.mDuration << " s at "
                                    << distToTarget << " units";
            return true;
        }
    }

    bool AiCombat::execute(
        const MWWorld::Ptr& actor, CharacterController& characterController, AiState& state, float duration)
    {
        // Get or create temporary storage
        AiCombatStorage& storage = state.get<AiCombatStorage>();

        // No combat for dead creatures
        if (actor.getClass().getCreatureStats(actor).isDead())
            return true;

        const MWWorld::Ptr target = getTarget(); // The target to follow

        // Stop if the target doesn't exist
        if (target.isEmpty() || !target.getCellRef().getCount() || !target.getRefData().isEnabled()
            || target.getClass().getCreatureStats(target).isDead() || !target.getRefData().getBaseNode())
            return true;

        if (actor == target) // This should never happen.
            return true;

        // No actions for totally static creatures
        if (!actor.getClass().isMobile(actor))
        {
            storage.mFleeState = AiCombatStorage::FleeState_Idle;
            return false;
        }

        // Jediwind duel AI: when this actor's own swing ended, and the duel move's time.
        {
            const bool swinging = characterController.isJediwindSwinging();
            storage.mJediwindSinceSwing
                = storage.mJediwindWasSwinging && !swinging ? 0.f : storage.mJediwindSinceSwing + duration;
            if (storage.mJediwindWasSwinging && !swinging)
                storage.mJediwindSwingEnded = true;
            storage.mJediwindWasSwinging = swinging;
            if (storage.mJediwindVaultTime > 0.f)
            {
                // A vault lasts until the landing; one whose jump was refused is given up at once.
                using namespace Jediwind::Combat;
                storage.mJediwindVaultTime = std::max(0.f, storage.mJediwindVaultTime - duration);
                JediwindCombatState& combat = actor.getClass().getCreatureStats(actor).getJediwindCombat();
                const bool rising = static_cast<ForcePower>(combat.mForceInUse) == ForcePower::Jump;
                storage.mJediwindVaultFlying = storage.mJediwindVaultFlying || rising;
                const bool refused
                    = !storage.mJediwindVaultFlying && sVaultTime - storage.mJediwindVaultTime > sVaultRefusedTime;
                const bool landed = storage.mJediwindVaultFlying && !rising
                    && MWBase::Environment::get().getWorld()->isOnGround(actor);
                const osg::Vec3f toTarget
                    = target.getRefData().getPosition().asVec3() - actor.getRefData().getPosition().asVec3();
                if (refused || landed)
                {
                    Log(Debug::Verbose) << "Jediwind: " << actor.getCellRef().getRefId().toDebugString()
                                        << (landed ? " lands its vault " : " gives up its vault ")
                                        << osg::Vec2f(toTarget.x(), toTarget.y()).length() << " units from its target";
                    combat.mVaultDistance = 0.f;
                    storage.mJediwindVaultTime = 0.f;
                    storage.mJediwindDuelTime = 0.f;
                    storage.mJediwindDuelStep = DuelStep::Hold;
                    storage.mMovement.mPosition[0] = 0.f;
                    storage.mMovement.mPosition[1] = 0.f;
                }
                else if (storage.mJediwindVaultFlying && !rising)
                    storage.mMovement.mRotation[2] = getZAngleToDir(toTarget); // it turns to the target in the air
            }
            if (storage.mJediwindDuelTime > 0.f)
            {
                storage.mJediwindDuelTime -= duration;
                if (storage.mJediwindDuelTime <= 0.f)
                {
                    storage.mJediwindDuelTime = 0.f;
                    storage.mJediwindDuelStep = Jediwind::Combat::DuelStep::Hold;
                    storage.mMovement.mPosition[0] = 0.f;
                    storage.mMovement.mPosition[1] = 0.f;
                }
            }
        }

        if (!storage.isFleeing())
        {
            if (storage.mCurrentAction.get()) // need to wait to init action with its attack range
            {
                // Update every frame. UpdateLOS uses a timer, so the LOS check does not happen every frame.
                updateLOS(actor, target, duration, storage);
                if ((storage.mJediwindDuelTime > 0.f && Jediwind::Combat::movesAway(storage.mJediwindDuelStep))
                    || storage.mGunnerHolds)
                {
                    // Jediwind: stepping or backing away; the pursuit waits until the move ends.
                    updateActorsMovement(actor, duration, storage);
                }
                else
                {
                    const float targetReachedTolerance
                        = storage.mLOS && !storage.mUseCustomDestination ? storage.mAttackRange : 0.0f;
                    const osg::Vec3f destination = storage.mUseCustomDestination
                        ? storage.mCustomDestination
                        : target.getRefData().getPosition().asVec3();
                    const bool isTargetReached = pathTo(actor, destination, duration,
                        characterController.getSupportedMovementDirections(), targetReachedTolerance);
                    if (isTargetReached)
                        storage.mReadyToAttack = true;
                }
            }

            storage.updateCombatMove(duration);
            storage.mRotateMove = false;
            if (storage.mReadyToAttack)
                updateActorsMovement(actor, duration, storage);
            if (storage.mRotateMove)
                return false;
            storage.updateAttack(actor, characterController, duration);
        }
        else
        {
            updateFleeing(actor, target, duration, characterController.getSupportedMovementDirections(), storage);
        }
        storage.mActionCooldown -= duration;

        if (storage.mReaction.update(duration) == Misc::TimerStatus::Waiting)
            return false;

        return attack(actor, target, storage, characterController);
    }

    bool AiCombat::attack(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, AiCombatStorage& storage,
        CharacterController& characterController)
    {
        const MWWorld::CellStore*& currentCell = storage.mCell;
        bool cellChange = currentCell && (actor.getCell() != currentCell);
        if (!currentCell || cellChange)
        {
            currentCell = actor.getCell();
        }

        const MWWorld::Class& actorClass = actor.getClass();
        MWMechanics::CreatureStats& stats = actorClass.getCreatureStats(actor);
        if (stats.isParalyzed() || stats.getKnockedDown())
            return false;

        // Jediwind: whether the target can be reached is not judged while either is in mid-jump. Straight above
        // it, or with no path (none starts or ends in the air), the actor would drop the fight or flee.
        const bool jediwindMidJump = isJediwindAirborne(actor) || isJediwindAirborne(target);

        bool forceFlee = false;
        if (!jediwindMidJump && !canFight(actor, target))
        {
            storage.stopAttack();
            stats.setAttackingOrSpell(false);
            storage.mActionCooldown = 0.f;
            // Continue combat if target is player or player follower/escorter and an attack has been attempted
            const auto& playerFollowersAndEscorters
                = MWBase::Environment::get().getMechanicsManager()->getActorsSidingWith(MWMechanics::getPlayer());
            bool targetSidesWithPlayer
                = (std::find(playerFollowersAndEscorters.begin(), playerFollowersAndEscorters.end(), target)
                    != playerFollowersAndEscorters.end());
            if ((target == MWMechanics::getPlayer() || targetSidesWithPlayer)
                && (hitAttemptMatchesTarget(actor, target) || hitAttemptMatchesTarget(target, actor)))
                forceFlee = true;
            else // Otherwise end combat
                return true;
        }

        stats.setMovementFlag(CreatureStats::Flag_Run, true);
        float& actionCooldown = storage.mActionCooldown;
        std::unique_ptr<Action>& currentAction = storage.mCurrentAction;

        if (!forceFlee)
        {
            if (actionCooldown > 0)
                return false;

            if (characterController.readyToPrepareAttack())
            {
                currentAction = prepareNextAction(actor, target);
                actionCooldown = currentAction->getActionCooldown();
            }
        }
        else
        {
            currentAction = std::make_unique<ActionFlee>();
            actionCooldown = currentAction->getActionCooldown();
        }

        if (!currentAction)
            return false;

        if (storage.isFleeing() != currentAction->isFleeing())
        {
            if (currentAction->isFleeing())
            {
                storage.startFleeing();
                MWBase::Environment::get().getDialogueManager()->say(actor, ESM::RefId::stringRefId("flee"));
                return false;
            }
            else
                storage.stopFleeing();
        }

        bool isRangedCombat = false;
        float& rangeAttack = storage.mAttackRange;

        rangeAttack = currentAction->getCombatRange(isRangedCombat);

        // Get weapon characteristics
        const ESM::Weapon* weapon = currentAction->getWeapon();

        ESM::Position pos = actor.getRefData().getPosition();
        const osg::Vec3f vActorPos(pos.asVec3());
        const osg::Vec3f vTargetPos(target.getRefData().getPosition().asVec3());

        float distToTarget = getDistanceToBounds(actor, target);

        storage.mReadyToAttack = (currentAction->isAttackingOrSpell() && distToTarget <= rangeAttack && storage.mLOS);

        // Jedi Academy's gunner (an NPC with one of Jediwind's guns): components/jediwind/combat/gunner.hpp.
        std::optional<Jediwind::Weapons::Gun> gunnerGun;
        if (isRangedCombat && weapon != nullptr && Settings::jediwind().mJediAcademyDuelAi && actor.getClass().isNpc())
            gunnerGun = Jediwind::Saber::blasterGun(weapon->mModel);
        if (!gunnerGun)
            actor.getClass().getCreatureStats(actor).getJediwindCombat().mGunnerSpread = 0.f;
        if (gunnerGun)
        {
            // It aims at where its enemy is, not where it will be: a moving target is missed.
            const osg::Vec3f vAimDir = MWBase::Environment::get().getWorld()->aimToTarget(actor, target, true);
            storage.mMovement.mRotation[0] = getXAngleToDir(vAimDir);
            storage.mMovement.mRotation[2] = getZAngleToDir(vAimDir);
        }
        else if (isRangedCombat)
        {
            // rotate actor taking into account target movement direction and projectile speed
            osg::Vec3f vAimDir = AimDirToMovingTarget(actor, target, storage.mLastTargetPos, AI_REACTION_TIME,
                (weapon ? weapon->mData.mType : 0), storage.mStrength);

            storage.mMovement.mRotation[0] = getXAngleToDir(vAimDir);
            storage.mMovement.mRotation[2] = getZAngleToDir(vAimDir);
        }
        else
        {
            osg::Vec3f vAimDir = MWBase::Environment::get().getWorld()->aimToTarget(actor, target, false);
            storage.mMovement.mRotation[0] = getXAngleToDir(vAimDir);
            storage.mMovement.mRotation[2] = getZAngleToDir(
                (vTargetPos - vActorPos)); // using vAimDir results in spastic movements since the head is animated
        }

        storage.mLastTargetPos = vTargetPos;

        if (gunnerGun)
        {
            using namespace Jediwind::Combat;
            auto& prng = MWBase::Environment::get().getWorld()->getPrng();
            const auto roll = [&] { return Misc::Rng::rollProbability(prng); };
            const MWWorld::Class& cls = actor.getClass();
            CreatureStats& stats = cls.getCreatureStats(actor);
            const float marksman = cls.getSkill(actor, ESM::Skill::Marksman);
            const std::string name = actor.getCellRef().getRefId().toDebugString();
            const bool sees = storage.mLOS;
            if (sees && !storage.mGunnerSaw)
            {
                storage.mGunnerAim = gunnerStartAim(marksman, roll());
                storage.mGunnerAimTimer = gunnerAimInterval(roll());
                storage.mGunnerFireDelay = gunnerFirstShotDelay(roll());
                storage.mGunnerBlindWait = gunnerBlindWait(roll());
                storage.mGunnerBurstLeft = 0;
                Log(Debug::Verbose) << "Jediwind: gunner " << name << " sights its enemy: aim " << storage.mGunnerAim
                                    << " of " << gunnerAimStat(marksman) << ", first shot in "
                                    << storage.mGunnerFireDelay << " s";
            }
            storage.mGunnerSaw = sees;
            storage.mGunnerUnseen = sees ? 0.f : storage.mGunnerUnseen + AI_REACTION_TIME;
            storage.mGunnerFireDelay = std::max(0.f, storage.mGunnerFireDelay - AI_REACTION_TIME);
            storage.mGunnerCrowdedTimer = std::max(0.f, storage.mGunnerCrowdedTimer - AI_REACTION_TIME);
            storage.mGunnerStandUp = std::max(0.f, storage.mGunnerStandUp - AI_REACTION_TIME);
            storage.mGunnerAimTimer -= AI_REACTION_TIME;
            if (storage.mGunnerAimTimer <= 0.f)
            {
                storage.mGunnerAimTimer = gunnerAimInterval(roll());
                storage.mGunnerAim = gunnerAimStep(storage.mGunnerAim, marksman, sees, sees);
            }
            stats.getJediwindCombat().mGunnerSpread = gunnerSpread(*gunnerGun, storage.mGunnerAim);

            const bool backing = storage.mGunnerBackAway > 0.f;
            GunnerInput input;
            input.mDistance = distToTarget;
            input.mSees = sees;
            input.mUnseen = storage.mGunnerUnseen;
            input.mBlastReach = gunnerBlastReach(*gunnerGun);
            input.mBlindWait = storage.mGunnerBlindWait;
            // Inside its own blast it does not shoot (gunnerHoldsFire) but keeps backing off.
            const bool inBlast = sees && distToTarget < input.mBlastReach;
            storage.mGunnerBlastHeld = inBlast ? storage.mGunnerBlastHeld + AI_REACTION_TIME : 0.f;
            input.mCrowdedDue = (inBlast || storage.mGunnerCrowdedTimer <= 0.f) && !backing;
            input.mSettled = sees && !backing && storage.mGunnerMoved && storage.mGunnerStandUp <= 0.f;
            input.mCrouching = storage.mGunnerCrouch > 0.f;
            input.mHurt = characterController.isJediwindHurt() || stats.getHitRecovery();
            input.mRoll = roll();
            const GunnerStep step = chooseGunnerStep(input);
            if (input.mSettled)
                storage.mGunnerMoved = false;
            switch (step)
            {
                case GunnerStep::Stand:
                    if (input.mCrouching)
                    {
                        storage.mGunnerCrouch = 0.f;
                        storage.mGunnerStandUp = sGunnerStandAfterHit;
                        Log(Debug::Verbose) << "Jediwind: gunner " << name << " is hit and stands up";
                    }
                    break;
                case GunnerStep::Crouch:
                    if (!input.mCrouching)
                    {
                        storage.mGunnerCrouch = gunnerCrouchTime(roll());
                        Log(Debug::Verbose) << "Jediwind: gunner " << name << " goes down on one knee for "
                                            << storage.mGunnerCrouch << " s";
                    }
                    break;
                case GunnerStep::BackAway:
                    storage.mGunnerCrowdedTimer = gunnerCrowdedWait(roll());
                    if (jediwindWayClear(actor, 0.f, -1.f, 150.f))
                    {
                        storage.mGunnerBackAway = gunnerBackAwayTime(roll());
                        storage.mGunnerCrouch = 0.f;
                        storage.mGunnerMoved = true;
                        Log(Debug::Verbose) << "Jediwind: gunner " << name << " backs away for "
                                            << storage.mGunnerBackAway << " s, its enemy " << distToTarget
                                            << " units off";
                    }
                    break;
                case GunnerStep::Seek:
                    if (!storage.mGunnerMoved)
                        Log(Debug::Verbose) << "Jediwind: gunner " << name << " has not seen its enemy for "
                                            << storage.mGunnerUnseen << " s and goes after it";
                    storage.mGunnerCrouch = 0.f;
                    storage.mGunnerMoved = true;
                    break;
            }
            storage.mGunnerCrouch = std::max(0.f, storage.mGunnerCrouch - AI_REACTION_TIME);
            storage.mGunnerBackAway = std::max(0.f, storage.mGunnerBackAway - AI_REACTION_TIME);
            // Out of sight it stays where it is until its wait is over.
            storage.mGunnerHolds = !sees && step != GunnerStep::Seek;
            stats.setMovementFlag(CreatureStats::Flag_Sneak, storage.mGunnerCrouch > 0.f);
            storage.mMovement.mPosition[0] = 0.f;
            storage.mMovement.mPosition[1] = storage.mGunnerBackAway > 0.f ? -1.f : 0.f;
        }
        else
        {
            if (storage.mGunnerCrouch > 0.f)
            {
                storage.mGunnerCrouch = 0.f;
                actor.getClass().getCreatureStats(actor).setMovementFlag(CreatureStats::Flag_Sneak, false);
            }
            storage.mGunnerHolds = false;
        }

        // Jediwind: an NPC with a saber circles, steps back and rolls in place of Morrowind's side-steps.
        const bool jediwindDuel = !isRangedCombat && storage.mLOS && currentAction->isAttackingOrSpell()
            && startJediwindDuelMove(actor, target, storage, characterController, distToTarget, rangeAttack, weapon);

        if (storage.mReadyToAttack)
        {
            if (!jediwindDuel && !gunnerGun)
                storage.startCombatMove(isRangedCombat, distToTarget, rangeAttack, actor, target);
            // start new attack
            bool canShout = true;
            ESM::RefId spellId = storage.mCurrentAction->getSpell();
            if (!spellId.empty())
            {
                const ESM::Spell* spell = MWBase::Environment::get().getESMStore()->get<ESM::Spell>().find(spellId);
                if (spell->mEffects.mList.empty() || spell->mEffects.mList[0].mData.mRange != ESM::RT_Target)
                    canShout = false;
            }
            // Jediwind: a roll asked for just now goes first; the attack can wait for the next decision.
            if (!std::exchange(storage.mJediwindRollAsked, false) && !(gunnerGun
                    && (storage.mGunnerFireDelay > 0.f
                        || Jediwind::Combat::gunnerHoldsFire(*gunnerGun, distToTarget, storage.mGunnerBlastHeld))))
            {
                const bool attacking = storage.mAttack;
                storage.startAttackIfReady(actor, characterController, weapon, isRangedCombat, canShout);
                if (gunnerGun && !attacking && storage.mAttack)
                {
                    // Each gun has its own pace: single shots, or bursts with a pause between.
                    using namespace Jediwind::Combat;
                    auto& prng = MWBase::Environment::get().getWorld()->getPrng();
                    const GunnerCadence cadence = gunnerCadence(*gunnerGun);
                    if (storage.mGunnerBurstLeft <= 0)
                        storage.mGunnerBurstLeft = gunnerBurst(cadence, Misc::Rng::rollProbability(prng));
                    --storage.mGunnerBurstLeft;
                    storage.mAttackCooldown
                        = gunnerNextShot(cadence, storage.mGunnerBurstLeft, Misc::Rng::rollProbability(prng));
                    storage.mGunnerBlastHeld = 0.f;
                    storage.mStrength = 0.f; // a trigger is pulled, not a string drawn
                }
            }
        }

        // If actor uses custom destination it has to try to rebuild path because environment can change
        // (door is opened between actor and target) or target position has changed and current custom destination
        // is not good enough to attack target.
        if (storage.mCurrentAction->isAttackingOrSpell() && !jediwindMidJump
            && ((!storage.mReadyToAttack && !mPathFinder.isPathConstructed())
                || (storage.mUseCustomDestination && (storage.mCustomDestination - vTargetPos).length() > rangeAttack)))
        {
            const MWBase::World* world = MWBase::Environment::get().getWorld();
            // Try to build path to the target.
            const auto agentBounds = world->getPathfindingAgentBounds(actor);
            const DetourNavigator::Flags navigatorFlags = getNavigatorFlags(actor);
            const DetourNavigator::AreaCosts areaCosts = getAreaCosts(actor, navigatorFlags);
            const ESM::Pathgrid* pathgrid = world->getStore().get<ESM::Pathgrid>().search(*actor.getCell()->getCell());
            const auto& pathGridGraph = getPathGridGraph(pathgrid);
            mPathFinder.buildPath(actor, vActorPos, vTargetPos, pathGridGraph, agentBounds, navigatorFlags, areaCosts,
                storage.mAttackRange, PathType::Full);

            if (!mPathFinder.isPathConstructed())
            {
                // If there is no path, try to find a point on a line from the actor position to target projected
                // on navmesh to attack the target from there.
                const auto navigator = world->getNavigator();
                const auto hit
                    = DetourNavigator::raycast(*navigator, agentBounds, vActorPos, vTargetPos, navigatorFlags);

                if (hit.has_value() && (*hit - vTargetPos).length() <= rangeAttack)
                {
                    // If the point is close enough, try to find a path to that point.
                    mPathFinder.buildPath(actor, vActorPos, *hit, pathGridGraph, agentBounds, navigatorFlags, areaCosts,
                        storage.mAttackRange, PathType::Full);
                    if (mPathFinder.isPathConstructed())
                    {
                        // If path to that point is found use it as custom destination.
                        storage.mCustomDestination = *hit;
                        storage.mUseCustomDestination = true;
                    }
                }

                if (!mPathFinder.isPathConstructed())
                {
                    storage.mUseCustomDestination = false;
                    storage.stopAttack();
                    stats.setAttackingOrSpell(false);
                    currentAction = std::make_unique<ActionFlee>();
                    actionCooldown = currentAction->getActionCooldown();
                    storage.startFleeing();
                    MWBase::Environment::get().getDialogueManager()->say(actor, ESM::RefId::stringRefId("flee"));
                }
            }
            else
            {
                storage.mUseCustomDestination = false;
            }
        }

        return false;
    }

    void MWMechanics::AiCombat::updateLOS(
        const MWWorld::Ptr& actor, const MWWorld::Ptr& target, float duration, MWMechanics::AiCombatStorage& storage)
    {
        const float losUpdateDuration = 0.5f;
        if (storage.mUpdateLOSTimer <= 0.f)
        {
            storage.mLOS = MWBase::Environment::get().getWorld()->getLOS(actor, target);
            storage.mUpdateLOSTimer = losUpdateDuration;
        }
        else
            storage.mUpdateLOSTimer -= duration;
    }

    void MWMechanics::AiCombat::updateFleeing(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, float duration,
        MWWorld::MovementDirectionFlags supportedMovementDirections, AiCombatStorage& storage)
    {
        const float blindRunDuration = 1.0f;

        updateLOS(actor, target, duration, storage);

        AiCombatStorage::FleeState& state = storage.mFleeState;
        switch (state)
        {
            case AiCombatStorage::FleeState_None:
                return;

            case AiCombatStorage::FleeState_Idle:
            {
                float triggerDist = getMaxAttackDistance(target);
                const MWWorld::Cell* cellVariant = storage.mCell->getCell();
                if (storage.mLOS && (triggerDist >= 1000 || getDistanceMinusHalfExtents(actor, target) <= triggerDist))
                {
                    const ESM::Pathgrid* pathgrid
                        = MWBase::Environment::get().getESMStore()->get<ESM::Pathgrid>().search(*cellVariant);

                    bool runFallback = true;

                    if (pathgrid != nullptr && !pathgrid->mPoints.empty()
                        && !actor.getClass().isPureWaterCreature(actor))
                    {
                        ESM::Pathgrid::PointList points;
                        const Misc::CoordinateConverter coords
                            = Misc::makeCoordinateConverter(*storage.mCell->getCell());

                        osg::Vec3f localPos = actor.getRefData().getPosition().asVec3();
                        coords.toLocal(localPos);

                        const std::size_t closestPointIndex = Misc::getClosestPoint(*pathgrid, localPos);
                        for (std::size_t i = 0; i < pathgrid->mPoints.size(); i++)
                        {
                            if (i != closestPointIndex
                                && getPathGridGraph(pathgrid).isPointConnected(closestPointIndex, i))
                            {
                                points.push_back(pathgrid->mPoints[i]);
                            }
                        }

                        if (!points.empty())
                        {
                            auto& prng = MWBase::Environment::get().getWorld()->getPrng();
                            ESM::Pathgrid::Point dest = points[Misc::Rng::rollDice(points.size(), prng)];
                            coords.toWorld(dest);

                            state = AiCombatStorage::FleeState_RunToDestination;
                            storage.mFleeDest = ESM::Pathgrid::Point(dest.mX, dest.mY, dest.mZ);

                            runFallback = false;
                        }
                    }

                    if (runFallback)
                    {
                        state = AiCombatStorage::FleeState_RunBlindly;
                        storage.mFleeBlindRunTimer = 0.0f;
                    }
                }
            }
            break;

            case AiCombatStorage::FleeState_RunBlindly:
            {
                // timer to prevent twitchy movement that can be observed in vanilla MW
                if (storage.mFleeBlindRunTimer < blindRunDuration)
                {
                    storage.mFleeBlindRunTimer += duration;

                    storage.mMovement.mRotation[0] = -actor.getRefData().getPosition().rot[0];
                    storage.mMovement.mRotation[2] = osg::PIf
                        + getZAngleToDir(
                            target.getRefData().getPosition().asVec3() - actor.getRefData().getPosition().asVec3());
                    storage.mMovement.mPosition[1] = 1;
                    updateActorsMovement(actor, duration, storage);
                }
                else
                    state = AiCombatStorage::FleeState_Idle;
            }
            break;

            case AiCombatStorage::FleeState_RunToDestination:
            {
                static const float fFleeDistance = MWBase::Environment::get()
                                                       .getESMStore()
                                                       ->get<ESM::GameSetting>()
                                                       .find("fFleeDistance")
                                                       ->mValue.getFloat();

                float dist
                    = (actor.getRefData().getPosition().asVec3() - target.getRefData().getPosition().asVec3()).length();
                if ((dist > fFleeDistance && !storage.mLOS)
                    || pathTo(
                        actor, Misc::Convert::makeOsgVec3f(storage.mFleeDest), duration, supportedMovementDirections))
                {
                    state = AiCombatStorage::FleeState_Idle;
                }
            }
            break;
        };
    }

    void AiCombat::updateActorsMovement(const MWWorld::Ptr& actor, float duration, AiCombatStorage& storage)
    {
        if (storage.mJediwindVaultTime > 0.f)
        {
            // Jediwind: a vault flies by itself to where it was aimed (steps in the air would carry it
            // on past); the heading holds while it rises, then follows the target.
            MWMechanics::Movement& vault = actor.getClass().getMovementSettings(actor);
            vault.mPosition[0] = 0.f;
            vault.mPosition[1] = 0.f;
            vault.mPosition[2] = 0.f;
            vault.mRotation[0] = vault.mRotation[2] = 0.f;
            const auto power = static_cast<Jediwind::Combat::ForcePower>(
                actor.getClass().getCreatureStats(actor).getJediwindCombat().mForceInUse);
            if (storage.mJediwindVaultFlying && power != Jediwind::Combat::ForcePower::Jump)
                rotateActorOnAxis(actor, 2, vault, storage);
            return;
        }
        // apply combat movement
        float deltaAngle = storage.mMovement.mRotation[2] - actor.getRefData().getPosition().rot[2];
        osg::Vec2f movement = Misc::rotateVec2f(
            osg::Vec2f(storage.mMovement.mPosition[0], storage.mMovement.mPosition[1]), -deltaAngle);

        MWMechanics::Movement& actorMovementSettings = actor.getClass().getMovementSettings(actor);
        actorMovementSettings.mPosition[0] = movement.x();
        actorMovementSettings.mPosition[1] = movement.y();
        actorMovementSettings.mPosition[2] = storage.mMovement.mPosition[2];

        rotateActorOnAxis(actor, 2, actorMovementSettings, storage);
        rotateActorOnAxis(actor, 0, actorMovementSettings, storage);
    }

    void AiCombat::rotateActorOnAxis(
        const MWWorld::Ptr& actor, int axis, MWMechanics::Movement& actorMovementSettings, AiCombatStorage& storage)
    {
        actorMovementSettings.mRotation[axis] = 0;
        bool isRangedCombat = false;
        storage.mCurrentAction->getCombatRange(isRangedCombat);
        float eps = isRangedCombat ? osg::DegreesToRadians(0.5f) : osg::DegreesToRadians(3.f);
        float targetAngleRadians = storage.mMovement.mRotation[axis];
        storage.mRotateMove = !smoothTurn(actor, targetAngleRadians, axis, eps);
    }

    void AiCombat::writeState(ESM::AiSequence::AiSequence& sequence) const
    {
        auto combat = std::make_unique<ESM::AiSequence::AiCombat>();
        combat->mTargetActor = mTargetActor;

        ESM::AiSequence::AiPackageContainer package;
        package.mType = ESM::AiSequence::Ai_Combat;
        package.mPackage = std::move(combat);
        sequence.mPackages.push_back(std::move(package));
    }

    AiCombatStorage::AiCombatStorage()
        : mAttackCooldown(0.0f)
        , mReaction(MWBase::Environment::get().getWorld()->getPrng())
        , mTimerCombatMove(0.0f)
        , mReadyToAttack(false)
        , mAttack(false)
        , mAttackRange(0.0f)
        , mCombatMove(false)
        , mRotateMove(false)
        , mLastTargetPos(0, 0, 0)
        , mCell(nullptr)
        , mCurrentAction()
        , mActionCooldown(0.0f)
        , mStrength()
        , mForceNoShortcut(false)
        , mShortcutFailPos()
        , mMovement()
        , mFleeState(FleeState_None)
        , mLOS(false)
        , mUpdateLOSTimer(0.0f)
        , mFleeBlindRunTimer(0.0f)
        , mUseCustomDestination(false)
        , mCustomDestination()
    {
    }

    void AiCombatStorage::startCombatMove(bool isDistantCombat, float distToTarget, float rangeAttack,
        const MWWorld::Ptr& actor, const MWWorld::Ptr& target)
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();

        // get the range of the target's weapon
        MWWorld::Ptr targetWeapon = MWWorld::Ptr();
        const MWWorld::Class& targetClass = target.getClass();

        if (targetClass.hasInventoryStore(target))
        {
            int weapType = ESM::Weapon::None;
            MWWorld::ContainerStoreIterator weaponSlot = MWMechanics::getActiveWeapon(target, &weapType);
            if (weapType > ESM::Weapon::None)
                targetWeapon = *weaponSlot;
        }

        bool targetUsesRanged = false;
        float rangeAttackOfTarget = ActionWeapon(targetWeapon).getCombatRange(targetUsesRanged);

        if (mMovement.mPosition[0])
        {
            mTimerCombatMove = 0.1f + 0.1f * Misc::Rng::rollClosedProbability(prng);
            mCombatMove = true;
        }
        // dodge movements (for NPCs and bipedal creatures)
        // Note: do not use for ranged combat yet since in couple with back up behaviour can move actor out of cliff
        else if (actor.getClass().isBipedal(actor) && !isDistantCombat)
        {
            float moveDuration = 0;
            double angleToTarget
                = Misc::normalizeAngle(mMovement.mRotation[2] - actor.getRefData().getPosition().rot[2]);
            // Apply a big side step if enemy tries to get around and come from behind.
            // Otherwise apply a random side step (kind of dodging) with some probability
            // if actor is within range of target's weapon.
            if (std::abs(angleToTarget) > osg::PI / 4)
                moveDuration = 0.2f;
            else if (distToTarget <= rangeAttackOfTarget && Misc::Rng::rollClosedProbability(prng) < 0.25)
                moveDuration = 0.1f + 0.1f * Misc::Rng::rollClosedProbability(prng);
            if (moveDuration > 0)
            {
                mMovement.mPosition[0] = Misc::Rng::rollProbability(prng) < 0.5 ? 1.0f : -1.0f; // to the left/right
                mTimerCombatMove = moveDuration;
                mCombatMove = true;
            }
        }

        mMovement.mPosition[1] = 0;
        if (isDistantCombat)
        {
            // Backing up behaviour
            // Actor backs up slightly further away than opponent's weapon range
            // (in vanilla - only as far as opponent's weapon range),
            // or not at all if opponent is using a ranged weapon

            if (targetUsesRanged
                || distToTarget > rangeAttackOfTarget * 1.5) // Don't back up if the target is wielding ranged weapon
                return;

            // actor should not back up into water
            if (MWBase::Environment::get().getWorld()->isUnderwater(MWWorld::ConstPtr(actor), 0.5f))
                return;

            int mask
                = MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap | MWPhysics::CollisionType_Door;

            // Actor can not back up if there is no free space behind
            // Currently we take the 35% of actor's height from the ground as vector height.
            // This approach allows us to detect small obstacles (e.g. crates) and curved walls.
            osg::Vec3f halfExtents = MWBase::Environment::get().getWorld()->getHalfExtents(actor);
            osg::Vec3f pos = actor.getRefData().getPosition().asVec3();
            osg::Vec3f source = pos + osg::Vec3f(0, 0, 0.75f * halfExtents.z());
            osg::Vec3f fallbackDirection = actor.getRefData().getBaseNode()->getAttitude() * osg::Vec3f(0, -1, 0);
            osg::Vec3f destination = source + fallbackDirection * (halfExtents.y() + 16);

            const auto* rayCasting = MWBase::Environment::get().getWorld()->getRayCasting();
            bool isObstacleDetected = rayCasting->castRay(source, destination, mask).mHit;
            if (isObstacleDetected)
                return;

            // Check if there is nothing behind - probably actor is near cliff.
            // A current approach: cast ray 1.5-yard ray down in 1.5 yard behind actor from 35% of actor's height.
            // If we did not hit anything, there is a cliff behind actor.
            source = pos + osg::Vec3f(0, 0, 0.75f * halfExtents.z()) + fallbackDirection * (halfExtents.y() + 96);
            destination = source - osg::Vec3f(0, 0, 0.75f * halfExtents.z() + 96);
            bool isCliffDetected = !rayCasting->castRay(source, destination, mask).mHit;
            if (isCliffDetected)
                return;

            mMovement.mPosition[1] = -1;
        }
    }

    void AiCombatStorage::updateCombatMove(float duration)
    {
        if (mCombatMove)
        {
            mTimerCombatMove -= duration;
            if (mTimerCombatMove <= 0)
            {
                stopCombatMove();
            }
        }
    }

    void AiCombatStorage::stopCombatMove()
    {
        mTimerCombatMove = 0;
        mMovement.mPosition[0] = 0;
        mCombatMove = false;
    }

    void AiCombatStorage::startAttackIfReady(const MWWorld::Ptr& actor, CharacterController& characterController,
        const ESM::Weapon* weapon, bool distantCombat, bool canShout)
    {
        if (mReadyToAttack && characterController.readyToStartAttack())
        {
            if (mAttackCooldown <= 0)
            {
                mAttack = true; // attack starts just now
                actor.getClass().getCreatureStats(actor).setAttackingOrSpell(true);

                if (!distantCombat)
                    characterController.setAIAttackType(chooseBestAttack(weapon));

                auto& prng = MWBase::Environment::get().getWorld()->getPrng();
                mStrength = Misc::Rng::rollClosedProbability(prng);

                const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();

                float baseDelay = store.get<ESM::GameSetting>().find("fCombatDelayCreature")->mValue.getFloat();
                if (actor.getClass().isNpc())
                {
                    baseDelay = store.get<ESM::GameSetting>().find("fCombatDelayNPC")->mValue.getFloat();
                }

                if (canShout)
                {
                    // Say a provoking combat phrase
                    const int iVoiceAttackOdds
                        = store.get<ESM::GameSetting>().find("iVoiceAttackOdds")->mValue.getInteger();
                    if (Misc::Rng::roll0to99(prng) < iVoiceAttackOdds)
                    {
                        MWBase::Environment::get().getDialogueManager()->say(actor, ESM::RefId::stringRefId("attack"));
                    }
                }
                mAttackCooldown = std::min(baseDelay + 0.01f * Misc::Rng::roll0to99(prng), baseDelay + 0.9f);

                // Jediwind duel AI: attack stays held for a whole combo, longer and sooner again
                // the better the swordsman.
                mJediwindComboSwings = 0;
                const Jediwind::Combat::SaberStyle style = characterController.getJediwindDuelStyle();
                if (!distantCombat && Settings::jediwind().mJediAcademyDuelAi
                    && style != Jediwind::Combat::SaberStyle::None)
                {
                    const ESM::WeaponType* weaponType
                        = weapon != nullptr ? getWeaponType(weapon->mData.mType) : nullptr;
                    const float skill = actor.getClass().getSkill(
                        actor, weaponType != nullptr ? weaponType->mSkill : ESM::Skill::HandToHand);
                    mJediwindComboSwings = Jediwind::Combat::comboLength(
                        jediwindDuelAgility(actor, skill), Jediwind::Combat::chainLimit(style), Misc::Rng::rollProbability(prng));
                    mJediwindComboStart = characterController.getJediwindSwingCount();
                    mJediwindComboTime = 0.f;
                    mAttackCooldown *= Jediwind::Combat::attackPauseScale(jediwindDuelAgility(actor, skill));
                    if (jediwindDuelApplies(actor))
                        mAttackCooldown *= Jediwind::Combat::sDuelComboPause;
                }
            }
            else if (mJediwindComboSwings == 0) // else it runs in updateAttack
                mAttackCooldown -= AI_REACTION_TIME;
        }
    }

    void AiCombatStorage::updateAttack(
        const MWWorld::Ptr& actor, CharacterController& characterController, float duration)
    {
        // Jediwind: a combo holds attack until its last swing is on its way (the swings flow on by
        // themselves), it is knocked out of it, or it has gone on long enough to be stuck.
        constexpr float sComboLimit = 8.f;
        if (mAttack && mJediwindComboSwings > 0)
        {
            mJediwindComboTime += duration;
            const CreatureStats& stats = actor.getClass().getCreatureStats(actor);
            mAttack = characterController.getJediwindSwingCount() - mJediwindComboStart < mJediwindComboSwings
                && mJediwindComboTime < sComboLimit && !stats.getKnockedDown() && !stats.getHitRecovery()
                && !stats.isParalyzed() && !characterController.isJediwindSpecialActive() // a special move is the whole attack
                && !characterController.isJediwindLocked(); // a saber lock ends the combo: a new attack follows it
        }
        else if (mAttack)
        {
            float attackStrength = characterController.calculateWindUp();
            mAttack
                = !characterController.readyToPrepareAttack() && attackStrength < mStrength && attackStrength != -1.f;
        }
        // Between combos a duellist's pause runs on while it parries, hops or flinches, so one under
        // pressure strikes back as soon as it can (Morrowind's only runs while it could attack).
        if (mJediwindComboSwings > 0 && !mAttack && !characterController.isJediwindSwinging())
            mAttackCooldown -= duration;
        actor.getClass().getCreatureStats(actor).setAttackingOrSpell(mAttack);
    }

    void AiCombatStorage::stopAttack()
    {
        mMovement.mPosition[0] = 0;
        mMovement.mPosition[1] = 0;
        mMovement.mPosition[2] = 0;
        mReadyToAttack = false;
        mAttack = false;
    }

    void AiCombatStorage::startFleeing()
    {
        stopFleeing();
        mFleeState = FleeState_Idle;
    }

    void AiCombatStorage::stopFleeing()
    {
        mMovement.mPosition[0] = 0;
        mMovement.mPosition[1] = 0;
        mMovement.mPosition[2] = 0;
        mFleeState = FleeState_None;
        mFleeDest = ESM::Pathgrid::Point(0, 0, 0);
    }

    bool AiCombatStorage::isFleeing() const
    {
        return mFleeState != FleeState_None;
    }
}

namespace
{

    std::string_view chooseBestAttack(const ESM::Weapon* weapon)
    {
        if (weapon != nullptr)
        {
            // the more damage attackType deals the more probability it has
            int slash = (weapon->mData.mSlash[0] + weapon->mData.mSlash[1]) / 2;
            int chop = (weapon->mData.mChop[0] + weapon->mData.mChop[1]) / 2;
            int thrust = (weapon->mData.mThrust[0] + weapon->mData.mThrust[1]) / 2;

            auto& prng = MWBase::Environment::get().getWorld()->getPrng();
            float roll = Misc::Rng::rollClosedProbability(prng) * (slash + chop + thrust);
            if (roll <= slash)
                return "slash";
            else if (roll <= (slash + thrust))
                return "thrust";
            else
                return "chop";
        }
        return MWMechanics::CharacterController::getRandomAttackType();
    }

    osg::Vec3f AimDirToMovingTarget(const MWWorld::Ptr& actor, const MWWorld::Ptr& target,
        const osg::Vec3f& vLastTargetPos, float duration, int weapType, float strength)
    {
        float projSpeed;
        const MWWorld::Store<ESM::GameSetting>& gmst
            = MWBase::Environment::get().getESMStore()->get<ESM::GameSetting>();

        // get projectile speed (depending on weapon type)
        if (MWMechanics::getWeaponType(weapType)->mWeaponClass == ESM::WeaponType::Thrown)
        {
            static float fThrownWeaponMinSpeed = gmst.find("fThrownWeaponMinSpeed")->mValue.getFloat();
            static float fThrownWeaponMaxSpeed = gmst.find("fThrownWeaponMaxSpeed")->mValue.getFloat();

            projSpeed = fThrownWeaponMinSpeed + (fThrownWeaponMaxSpeed - fThrownWeaponMinSpeed) * strength;
        }
        else if (weapType != 0)
        {
            static float fProjectileMinSpeed = gmst.find("fProjectileMinSpeed")->mValue.getFloat();
            static float fProjectileMaxSpeed = gmst.find("fProjectileMaxSpeed")->mValue.getFloat();

            projSpeed = fProjectileMinSpeed + (fProjectileMaxSpeed - fProjectileMinSpeed) * strength;
        }
        else // weapType is 0 ==> it's a target spell projectile
        {
            projSpeed = gmst.find("fTargetSpellMaxSpeed")->mValue.getFloat();
        }

        // idea: perpendicular to dir to target speed components of target move vector and projectile vector should be
        // the same

        osg::Vec3f vTargetPos = target.getRefData().getPosition().asVec3();
        osg::Vec3f vDirToTarget = MWBase::Environment::get().getWorld()->aimToTarget(actor, target, true);
        float distToTarget = vDirToTarget.length();

        osg::Vec3f vTargetMoveDir = vTargetPos - vLastTargetPos;
        vTargetMoveDir /= duration; // |vTargetMoveDir| is target real speed in units/sec now

        osg::Vec3f vPerpToDir = vDirToTarget ^ osg::Vec3f(0, 0, 1); // cross product

        vPerpToDir.normalize();
        osg::Vec3f vDirToTargetNormalized = vDirToTarget;
        vDirToTargetNormalized.normalize();

        // dot product
        float velPerp = vTargetMoveDir * vPerpToDir;
        float velDir = vTargetMoveDir * vDirToTargetNormalized;

        // time to collision between target and projectile
        float tCollision;

        float projVelDirSquared = projSpeed * projSpeed - velPerp * velPerp;
        if (projVelDirSquared > 0)
        {
            osg::Vec3f vTargetMoveDirNormalized = vTargetMoveDir;
            vTargetMoveDirNormalized.normalize();

            float projDistDiff = vDirToTarget * vTargetMoveDirNormalized; // dot product
            projDistDiff = std::sqrt(distToTarget * distToTarget - projDistDiff * projDistDiff);

            tCollision = projDistDiff / (std::sqrt(projVelDirSquared) - velDir);
        }
        else
            tCollision = 0; // speed of projectile is not enough to reach moving target

        return vDirToTarget + vTargetMoveDir * tCollision;
    }

}
