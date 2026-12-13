/*
 * OpenMW - The completely unofficial reimplementation of Morrowind
 *
 * This file (character.cpp) is part of the OpenMW package.
 *
 * OpenMW is distributed as free software: you can redistribute it
 * and/or modify it under the terms of the GNU General Public License
 * version 3, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * version 3 along with this program. If not, see
 * https://www.gnu.org/licenses/ .
 */

#include "character.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <limits>
#include <optional>
#include <sstream>
#include <unordered_set>
#include <utility>

#include <components/esm/records.hpp>
#include <components/misc/constants.hpp>
#include <components/misc/mathutil.hpp>
#include <components/misc/resourcehelpers.hpp>
#include <components/misc/rng.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/conversion.hpp>

#include <components/settings/values.hpp>
#include <components/jediwind/combat/alignment.hpp>
#include <components/jediwind/combat/bladeclash.hpp>
#include <components/jediwind/combat/duelmode.hpp>
#include <components/jediwind/combat/guard.hpp>
#include <components/jediwind/combat/gunner.hpp>
#include <components/jediwind/combat/locomotion.hpp>
#include <components/jediwind/combat/reaction.hpp>
#include <components/jediwind/combat/saberstyle.hpp>
#include <components/jediwind/effects/effectinstance.hpp>
#include <components/jediwind/effects/effectloader.hpp>
#include <components/jediwind/effects/forceeffects.hpp>
#include <components/jediwind/effects/forceshell.hpp>
#include <components/jediwind/effects/lightningbolt.hpp>

#include <osg/Transform>
#include <components/jediwind/rpg/starwind.hpp>
#include <components/jediwind/saber/saberloader.hpp>
#include <components/resource/resourcesystem.hpp>

#include <components/sceneutil/positionattitudetransform.hpp>

#include "../mwrender/animation.hpp"
#include "../mwrender/camera.hpp"
#include "../mwphysics/raycasting.hpp"
#include "damagesourcetype.hpp"

#include "../mwbase/environment.hpp"
#include "../mwbase/luamanager.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"

#include "jediwindbalance.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/inventorystore.hpp"
#include "../mwworld/player.hpp"
#include "../mwworld/spellcaststate.hpp"

#include "actorutil.hpp"
#include "aicombataction.hpp"
#include "aipackage.hpp"
#include "combat.hpp"
#include "creaturestats.hpp"
#include "jediwindblaster.hpp"
#include <components/jediwind/combat/deflect.hpp>
#include <components/jediwind/combat/jediai.hpp>

#include <components/jediwind/weapons/viewweapon.hpp>
#include "jediwindbodies.hpp"
#include "jediwindsaberfx.hpp"
#include "movement.hpp"
#include "npcstats.hpp"
#include "security.hpp"
#include "spellcasting.hpp"
#include "weapontype.hpp"

namespace
{

    std::string_view getBestAttack(const ESM::Weapon* weapon)
    {
        int slash = weapon->mData.mSlash[0] + weapon->mData.mSlash[1];
        int chop = weapon->mData.mChop[0] + weapon->mData.mChop[1];
        int thrust = weapon->mData.mThrust[0] + weapon->mData.mThrust[1];
        if (slash == chop && slash == thrust)
            return "slash";
        else if (thrust >= chop && thrust >= slash)
            return "thrust";
        else if (slash >= chop && slash >= thrust)
            return "slash";
        else
            return "chop";
    }

    // Converts a movement Run state to its equivalent Walk state, if there is one.
    MWMechanics::CharacterState runStateToWalkState(MWMechanics::CharacterState state)
    {
        using namespace MWMechanics;
        switch (state)
        {
            case CharState_RunForward:
                return CharState_WalkForward;
            case CharState_RunBack:
                return CharState_WalkBack;
            case CharState_RunLeft:
                return CharState_WalkLeft;
            case CharState_RunRight:
                return CharState_WalkRight;
            case CharState_SwimRunForward:
                return CharState_SwimWalkForward;
            case CharState_SwimRunBack:
                return CharState_SwimWalkBack;
            case CharState_SwimRunLeft:
                return CharState_SwimWalkLeft;
            case CharState_SwimRunRight:
                return CharState_SwimWalkRight;
            default:
                return state;
        }
    }

    // Converts a Hit state to its equivalent Death state.
    MWMechanics::CharacterState hitStateToDeathState(MWMechanics::CharacterState state)
    {
        using namespace MWMechanics;
        switch (state)
        {
            case CharState_SwimKnockDown:
                return CharState_SwimDeathKnockDown;
            case CharState_SwimKnockOut:
                return CharState_SwimDeathKnockOut;
            case CharState_KnockDown:
                return CharState_DeathKnockDown;
            case CharState_KnockOut:
                return CharState_DeathKnockOut;
            default:
                return CharState_None;
        }
    }

    // Converts a movement state to its equivalent base animation group as long as it is a movement state.
    std::string_view movementStateToAnimGroup(MWMechanics::CharacterState state)
    {
        using namespace MWMechanics;
        switch (state)
        {
            case CharState_WalkForward:
                return "walkforward";
            case CharState_WalkBack:
                return "walkback";
            case CharState_WalkLeft:
                return "walkleft";
            case CharState_WalkRight:
                return "walkright";

            case CharState_SwimWalkForward:
                return "swimwalkforward";
            case CharState_SwimWalkBack:
                return "swimwalkback";
            case CharState_SwimWalkLeft:
                return "swimwalkleft";
            case CharState_SwimWalkRight:
                return "swimwalkright";

            case CharState_RunForward:
                return "runforward";
            case CharState_RunBack:
                return "runback";
            case CharState_RunLeft:
                return "runleft";
            case CharState_RunRight:
                return "runright";

            case CharState_SwimRunForward:
                return "swimrunforward";
            case CharState_SwimRunBack:
                return "swimrunback";
            case CharState_SwimRunLeft:
                return "swimrunleft";
            case CharState_SwimRunRight:
                return "swimrunright";

            case CharState_SneakForward:
                return "sneakforward";
            case CharState_SneakBack:
                return "sneakback";
            case CharState_SneakLeft:
                return "sneakleft";
            case CharState_SneakRight:
                return "sneakright";

            case CharState_TurnLeft:
                return "turnleft";
            case CharState_TurnRight:
                return "turnright";
            case CharState_SwimTurnLeft:
                return "swimturnleft";
            case CharState_SwimTurnRight:
                return "swimturnright";
            default:
                return {};
        }
    }

    // Converts a death state to its equivalent animation group as long as it is a death state.
    std::string_view deathStateToAnimGroup(MWMechanics::CharacterState state)
    {
        using namespace MWMechanics;
        switch (state)
        {
            case CharState_SwimDeath:
                return "swimdeath";
            case CharState_SwimDeathKnockDown:
                return "swimdeathknockdown";
            case CharState_SwimDeathKnockOut:
                return "swimdeathknockout";
            case CharState_DeathKnockDown:
                return "deathknockdown";
            case CharState_DeathKnockOut:
                return "deathknockout";
            case CharState_Death1:
                return "death1";
            case CharState_Death2:
                return "death2";
            case CharState_Death3:
                return "death3";
            case CharState_Death4:
                return "death4";
            case CharState_Death5:
                return "death5";
            default:
                return {};
        }
    }

    // Converts a hit state to its equivalent animation group as long as it is a hit state.
    std::string hitStateToAnimGroup(MWMechanics::CharacterState state)
    {
        using namespace MWMechanics;
        switch (state)
        {
            case CharState_SwimHit:
                return "swimhit";
            case CharState_SwimKnockDown:
                return "swimknockdown";
            case CharState_SwimKnockOut:
                return "swimknockout";

            case CharState_Hit:
                return "hit";
            case CharState_KnockDown:
                return "knockdown";
            case CharState_KnockOut:
                return "knockout";

            case CharState_Block:
                return "shield";

            default:
                return {};
        }
    }

    // Converts an idle state to its equivalent animation group.
    std::string idleStateToAnimGroup(MWMechanics::CharacterState state)
    {
        using namespace MWMechanics;
        switch (state)
        {
            case CharState_IdleSwim:
                return "idleswim";
            case CharState_IdleSneak:
                return "idlesneak";
            case CharState_Idle:
            case CharState_SpecialIdle:
                return "idle";
            default:
                return {};
        }
    }

    MWRender::Animation::AnimPriority getIdlePriority(MWMechanics::CharacterState state)
    {
        using namespace MWMechanics;
        MWRender::Animation::AnimPriority priority(Priority_Default);
        switch (state)
        {
            case CharState_IdleSwim:
                return Priority_SwimIdle;
            case CharState_IdleSneak:
                priority[MWRender::BoneGroup_LowerBody] = Priority_SneakIdleLowerBody;
                [[fallthrough]];
            default:
                return priority;
        }
    }

    float getFallDamage(const MWWorld::Ptr& ptr, float fallHeight)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const MWWorld::Store<ESM::GameSetting>& store = world->getStore().get<ESM::GameSetting>();

        const float fallDistanceMin = store.find("fFallDamageDistanceMin")->mValue.getFloat();

        if (fallHeight >= fallDistanceMin)
        {
            const float acrobaticsSkill
                = MWMechanics::jediwindDuelAgility(ptr, ptr.getClass().getSkill(ptr, ESM::Skill::Acrobatics));
            const float jumpSpellBonus = ptr.getClass()
                                             .getCreatureStats(ptr)
                                             .getMagicEffects()
                                             .getOrDefault(ESM::MagicEffect::Jump)
                                             .getMagnitude();
            const float fallAcroBase = store.find("fFallAcroBase")->mValue.getFloat();
            const float fallAcroMult = store.find("fFallAcroMult")->mValue.getFloat();
            const float fallDistanceBase = store.find("fFallDistanceBase")->mValue.getFloat();
            const float fallDistanceMult = store.find("fFallDistanceMult")->mValue.getFloat();

            float x = fallHeight - fallDistanceMin;
            x -= (1.5f * acrobaticsSkill) + jumpSpellBonus;
            x = std::max(0.0f, x);

            float a = fallAcroBase + fallAcroMult * (100 - acrobaticsSkill);
            x = fallDistanceBase + fallDistanceMult * x;
            x *= a;

            return x;
        }
        return 0.f;
    }

    bool isRealWeapon(int weaponType)
    {
        return weaponType != ESM::Weapon::HandToHand && weaponType != ESM::Weapon::Spell
            && weaponType != ESM::Weapon::None;
    }

}

namespace MWMechanics
{
    std::string CharacterController::chooseRandomGroup(const std::string& prefix, int* num) const
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();

        int numAnims = 0;
        while (mAnimation->hasAnimation(prefix + std::to_string(numAnims + 1)))
            ++numAnims;

        int roll = Misc::Rng::rollDice(numAnims, prng) + 1; // [1, numAnims]
        if (num)
            *num = roll;
        return prefix + std::to_string(roll);
    }

    void CharacterController::clearStateAnimation(std::string& anim) const
    {
        if (anim.empty())
            return;
        if (mAnimation)
            mAnimation->disable(anim);
        anim.clear();
    }

    void CharacterController::resetCurrentJumpState()
    {
        clearStateAnimation(mCurrentJump);
        mJumpState = JumpState_None;
    }

    void CharacterController::resetCurrentMovementState()
    {
        clearStateAnimation(mCurrentMovement);
        mMovementState = CharState_None;
        mMovementAnimationHasMovement = false;
    }

    void CharacterController::resetCurrentIdleState()
    {
        clearStateAnimation(mCurrentIdle);
        mIdleState = CharState_None;
    }

    void CharacterController::resetCurrentHitState()
    {
        clearStateAnimation(mCurrentHit);
        mHitState = CharState_None;
    }

    void CharacterController::resetCurrentWeaponState()
    {
        clearStateAnimation(mCurrentWeapon);
        mUpperBodyState = UpperBodyState::None;
    }

    void CharacterController::resetCurrentDeathState()
    {
        clearStateAnimation(mCurrentDeath);
        mDeathState = CharState_None;
    }

    void CharacterController::refreshHitRecoilAnims()
    {
        auto& charClass = mPtr.getClass();
        if (!charClass.isActor())
            return;
        const auto world = MWBase::Environment::get().getWorld();
        auto& stats = charClass.getCreatureStats(mPtr);
        bool knockout = stats.getFatigue().getCurrent() < 0 || stats.getFatigue().getBase() == 0;
        bool recovery = stats.getHitRecovery();
        bool knockdown = stats.getKnockedDown();
        bool block = stats.getBlock() && !knockout && !recovery && !knockdown;
        bool isSwimming = world->isSwimming(mPtr);

        stats.setBlock(false);

        if (mPtr == getPlayer() && mHitState == CharState_Block && block)
        {
            mHitState = CharState_None;
            resetCurrentIdleState();
        }

        if (!mPtr.getClass().isNpc() && mUpperBodyState > UpperBodyState::WeaponEquipped)
        {
            recovery = false;
            stats.setHitRecovery(false);
        }

        if (mHitState != CharState_None)
        {
            // Jediwind: a Jedi Academy knockdown lasts until its get-up ends,
            // however long Morrowind's knockdown animation runs.
            const bool jediwindDown = mJediwindDownPhase != JediwindDownPhase::None;
            // A saber fighter is quick to recover from a flinch.
            const bool jediwindFlinch = mHitState == CharState_Hit
                && getJediwindDuelStyle() != Jediwind::Combat::SaberStyle::None;
            // So is an NPC with a gun: the flinch drops its arm, and the gun with it.
            const bool gunnerFlinch = mHitState == CharState_Hit && !jediwindFlinch && mPtr != getPlayer()
                && mJediwindReaction == JediwindReaction::Pain && mUpperBodyState != UpperBodyState::None
                && jediwindHeldBlaster(mPtr).has_value();
            const bool flinchOver = (jediwindFlinch && mJediwindFlinchTime >= Jediwind::Combat::sFlinchTime)
                || (gunnerFlinch && mJediwindFlinchTime >= Jediwind::Combat::sGunnerFlinchTime);
            const bool ended = jediwindDown ? mJediwindDownPhase == JediwindDownPhase::Done
                                            : flinchOver || !mAnimation->isPlaying(mCurrentHit);
            if (ended)
            {
                if (isKnockedOut() && mCurrentHit.empty() && knockout)
                    return;

                if ((jediwindDown || flinchOver) && !mCurrentHit.empty())
                    mAnimation->disable(mCurrentHit);
                if (jediwindFlinch)
                    mJediwindPoise = Jediwind::Combat::sPoiseTime;
                mHitState = CharState_None;
                mCurrentHit.clear();
                stats.setKnockedDown(false);
                stats.setHitRecovery(false);
                resetCurrentIdleState();
            }
            else if (isKnockedOut())
                mAnimation->setLoopingEnabled(mCurrentHit, knockout);
            return;
        }

        // Jediwind: a saber fighter just out of a flinch is not staggered again at once.
        if (recovery && !knockdown && !knockout && mJediwindPoise > 0.f)
        {
            recovery = false;
            stats.setHitRecovery(false);
        }

        if (!knockout && !knockdown && !recovery && !block)
            return;

        MWRender::Animation::AnimPriority priority(Priority_Knockdown);
        std::string_view startKey = "start";
        std::string_view stopKey = "stop";
        if (knockout)
        {
            mHitState = isSwimming ? CharState_SwimKnockOut : CharState_KnockOut;
            stats.setKnockedDown(true);
        }
        else if (knockdown)
        {
            mHitState = isSwimming ? CharState_SwimKnockDown : CharState_KnockDown;
        }
        else if (recovery)
        {
            mHitState = isSwimming ? CharState_SwimHit : CharState_Hit;
            priority = Priority_Hit;
        }
        else if (block)
        {
            mHitState = CharState_Block;
            priority = Priority_Hit;
            priority[MWRender::BoneGroup_LeftArm] = Priority_Block;
            priority[MWRender::BoneGroup_LowerBody] = Priority_WeaponLowerBody;
            startKey = "block start";
            stopKey = "block stop";
        }

        mCurrentHit = hitStateToAnimGroup(mHitState);

        if (isRecovery())
        {
            mCurrentHit = chooseRandomGroup(mCurrentHit);
            if (mHitState == CharState_SwimHit && !mAnimation->hasAnimation(mCurrentHit))
                mCurrentHit = chooseRandomGroup(hitStateToAnimGroup(CharState_Hit));
        }

        // Cancel upper body animations
        if (isKnockedOut() || isKnockedDown())
        {
            if (!mCurrentWeapon.empty())
                mAnimation->disable(mCurrentWeapon);
            if (mUpperBodyState > UpperBodyState::WeaponEquipped)
            {
                mUpperBodyState = UpperBodyState::WeaponEquipped;
                if (mWeaponType > ESM::Weapon::None)
                    mAnimation->showWeapons(true);
            }
            else if (mUpperBodyState < UpperBodyState::WeaponEquipped)
            {
                mUpperBodyState = UpperBodyState::None;
            }
        }

        if (!mAnimation->hasAnimation(mCurrentHit))
        {
            mCurrentHit.clear();
            return;
        }

        playBlendedAnimation(mCurrentHit, priority, MWRender::BlendMask_All, true, 1, startKey, stopKey, 0.0f,
            std::numeric_limits<uint32_t>::max());
    }

    void CharacterController::refreshJumpAnims(JumpingState jump, bool force)
    {
        if (!force && jump == mJumpState)
            return;

        if (jump == JumpState_None)
        {
            if (!mCurrentJump.empty())
                resetCurrentIdleState();
            resetCurrentJumpState();
            return;
        }

        std::string_view weapShortGroup = getWeaponShortGroup(mWeaponType);
        std::string jumpAnimName = "jump";
        jumpAnimName += weapShortGroup;
        MWRender::Animation::BlendMask jumpmask = MWRender::BlendMask_All;
        if (!weapShortGroup.empty() && !mAnimation->hasAnimation(jumpAnimName))
            jumpAnimName = fallbackShortWeaponGroup("jump", &jumpmask);

        if (!mAnimation->hasAnimation(jumpAnimName))
        {
            if (!mCurrentJump.empty())
                resetCurrentIdleState();
            resetCurrentJumpState();
            return;
        }

        bool startAtLoop = (jump == mJumpState);
        mJumpState = jump;
        clearStateAnimation(mCurrentJump);

        mCurrentJump = jumpAnimName;
        if (mJumpState == JumpState_InAir)
            playBlendedAnimation(jumpAnimName, Priority_Jump, jumpmask, false, 1.0f,
                startAtLoop ? "loop start" : "start", "stop", 0.f, std::numeric_limits<uint32_t>::max());
        else if (mJumpState == JumpState_Landing)
            playBlendedAnimation(jumpAnimName, Priority_Jump, jumpmask, true, 1.0f, "loop stop", "stop", 0.0f, 0);
    }

    bool CharacterController::onOpen() const
    {
        if (mPtr.getType() == ESM::Container::sRecordId && mAnimation)
        {
            if (!mAnimation->hasAnimation("containeropen"))
                return true;

            if (mAnimation->isPlaying("containeropen"))
                return false;

            if (mAnimation->isPlaying("containerclose"))
                return false;

            mAnimation->play(
                "containeropen", Priority_Scripted, MWRender::BlendMask_All, false, 1.0f, "start", "stop", 0.f, 0);
            if (mAnimation->isPlaying("containeropen"))
                return false;
        }

        return true;
    }

    void CharacterController::onClose() const
    {
        if (mPtr.getType() == ESM::Container::sRecordId)
        {
            if (!mAnimation || !mAnimation->hasAnimation("containerclose"))
                return;

            float complete, startPoint = 0.f;
            bool animPlaying = mAnimation->getInfo("containeropen", &complete);
            if (animPlaying)
                startPoint = 1.f - complete;

            mAnimation->play("containerclose", Priority_Scripted, MWRender::BlendMask_All, false, 1.0f, "start", "stop",
                startPoint, 0);
        }
    }

    std::string_view CharacterController::getWeaponAnimation(int weaponType) const
    {
        std::string_view weaponGroup = getWeaponType(weaponType)->mLongGroup;
        if (isRealWeapon(weaponType) && !mAnimation->hasAnimation(weaponGroup))
        {
            static const std::string_view oneHandFallback = getWeaponType(ESM::Weapon::LongBladeOneHand)->mLongGroup;
            static const std::string_view twoHandFallback = getWeaponType(ESM::Weapon::LongBladeTwoHand)->mLongGroup;

            const ESM::WeaponType* weapInfo = getWeaponType(weaponType);

            // For real two-handed melee weapons use 2h swords animations as fallback, otherwise use the 1h ones
            if (weapInfo->mFlags & ESM::WeaponType::TwoHanded && weapInfo->mWeaponClass == ESM::WeaponType::Melee)
                weaponGroup = twoHandFallback;
            else
                weaponGroup = oneHandFallback;
        }
        else if (weaponType == ESM::Weapon::HandToHand && !mPtr.getClass().isBipedal(mPtr))
            return "attack1";

        return weaponGroup;
    }

    std::string_view CharacterController::getWeaponShortGroup(int weaponType) const
    {
        if (weaponType == ESM::Weapon::HandToHand && !mPtr.getClass().isBipedal(mPtr))
            return {};
        return getWeaponType(weaponType)->mShortGroup;
    }

    std::string CharacterController::fallbackShortWeaponGroup(
        const std::string& baseGroupName, MWRender::Animation::BlendMask* blendMask) const
    {
        if (!isRealWeapon(mWeaponType))
        {
            if (blendMask != nullptr)
                *blendMask = MWRender::BlendMask_LowerBody;

            return baseGroupName;
        }

        static const std::string_view oneHandFallback = getWeaponShortGroup(ESM::Weapon::LongBladeOneHand);
        static const std::string_view twoHandFallback = getWeaponShortGroup(ESM::Weapon::LongBladeTwoHand);

        std::string groupName = baseGroupName;
        const ESM::WeaponType* weapInfo = getWeaponType(mWeaponType);

        // For real two-handed melee weapons use 2h swords animations as fallback, otherwise use the 1h ones
        if (weapInfo->mFlags & ESM::WeaponType::TwoHanded && weapInfo->mWeaponClass == ESM::WeaponType::Melee)
            groupName += twoHandFallback;
        else
            groupName += oneHandFallback;

        // Special case for crossbows - we should apply 1h animations a fallback only for lower body
        if (mWeaponType == ESM::Weapon::MarksmanCrossbow && blendMask != nullptr)
            *blendMask = MWRender::BlendMask_LowerBody;

        if (!mAnimation->hasAnimation(groupName))
        {
            groupName = baseGroupName;
            if (blendMask != nullptr)
                *blendMask = MWRender::BlendMask_LowerBody;
        }

        return groupName;
    }

    void CharacterController::refreshMovementAnims(CharacterState movement, bool force)
    {
        if (movement == mMovementState && !force)
            return;

        std::string_view movementAnimGroup = movementStateToAnimGroup(movement);

        if (movementAnimGroup.empty())
        {
            if (!mCurrentMovement.empty())
                resetCurrentIdleState();
            resetCurrentMovementState();
            return;
        }
        std::string movementAnimName{ movementAnimGroup };

        mMovementState = movement;
        std::string::size_type swimpos = movementAnimName.find("swim");
        if (!mAnimation->hasAnimation(movementAnimName))
        {
            if (swimpos != std::string::npos)
            {
                movementAnimName.erase(swimpos, 4);
                swimpos = std::string::npos;
            }
        }

        MWRender::Animation::BlendMask movemask = MWRender::BlendMask_All;

        std::string_view weapShortGroup = getWeaponShortGroup(mWeaponType);

        // Non-biped creatures don't use spellcasting-specific movement animations.
        if (!isRealWeapon(mWeaponType) && !mPtr.getClass().isBipedal(mPtr))
            weapShortGroup = {};

        if (swimpos == std::string::npos && !weapShortGroup.empty())
        {
            std::string weapMovementAnimName;
            // Spellcasting stance turning is a special case
            if (mWeaponType == ESM::Weapon::Spell && isTurning())
            {
                weapMovementAnimName = weapShortGroup;
                weapMovementAnimName += movementAnimName;
            }
            else
            {
                weapMovementAnimName = movementAnimName;
                weapMovementAnimName += weapShortGroup;
            }

            if (!mAnimation->hasAnimation(weapMovementAnimName))
                weapMovementAnimName = fallbackShortWeaponGroup(movementAnimName, &movemask);

            movementAnimName = std::move(weapMovementAnimName);
        }

        if (!mAnimation->hasAnimation(movementAnimName))
        {
            std::string::size_type runpos = movementAnimName.find("run");
            if (runpos != std::string::npos)
                movementAnimName.replace(runpos, 3, "walk");

            if (!mAnimation->hasAnimation(movementAnimName))
            {
                if (!mCurrentMovement.empty())
                    resetCurrentIdleState();
                resetCurrentMovementState();
                return;
            }
        }

        // If we're playing the same animation, start it from the point it ended
        float startpoint = 0.f;
        if (!mCurrentMovement.empty() && movementAnimName == mCurrentMovement)
            mAnimation->getInfo(mCurrentMovement, &startpoint);

        mMovementAnimationHasMovement = true;

        clearStateAnimation(mCurrentMovement);
        mCurrentMovement = std::move(movementAnimName);

        // For non-flying creatures, MW uses the Walk animation to calculate the animation velocity
        // even if we are running. This must be replicated, otherwise the observed speed would differ drastically.
        mAdjustMovementAnimSpeed = true;
        if (mPtr.getClass().getType() == ESM::Creature::sRecordId
            && !(mPtr.get<ESM::Creature>()->mBase->mFlags & ESM::Creature::Flies))
        {
            CharacterState walkState = runStateToWalkState(mMovementState);
            std::string_view anim = movementStateToAnimGroup(walkState);

            mMovementAnimSpeed = mAnimation->getVelocity(anim);
            if (mMovementAnimSpeed <= 1.0f)
            {
                // Another bug: when using a fallback animation (e.g. RunForward as fallback to SwimRunForward),
                // then the equivalent Walk animation will not use a fallback, and if that animation doesn't exist
                // we will play without any scaling.
                // Makes the speed attribute of most water creatures totally useless.
                // And again, this can not be fixed without patching game data.
                mAdjustMovementAnimSpeed = false;
                mMovementAnimSpeed = 1.f;
            }
        }
        else
        {
            mMovementAnimSpeed = mAnimation->getVelocity(mCurrentMovement);

            if (mMovementAnimSpeed <= 1.0f)
            {
                // The first person anims don't have any velocity to calculate a speed multiplier from.
                // We use the third person velocities instead.
                // FIXME: should be pulled from the actual animation, but it is not presently loaded.
                bool sneaking = mMovementState == CharState_SneakForward || mMovementState == CharState_SneakBack
                    || mMovementState == CharState_SneakLeft || mMovementState == CharState_SneakRight;
                mMovementAnimSpeed = (sneaking ? 33.5452f : (isRunning() ? 222.857f : 154.064f));
                mMovementAnimationHasMovement = false;
            }
        }

        playBlendedAnimation(mCurrentMovement, Priority_Movement, movemask, false, 1.f, "start", "stop", startpoint,
            std::numeric_limits<uint32_t>::max(), true);
    }

    void CharacterController::refreshIdleAnims(CharacterState idle, bool force)
    {
        // FIXME: if one of the below states is close to their last animation frame (i.e. will be disabled in the coming
        // update), the idle animation should be displayed
        if (((mUpperBodyState != UpperBodyState::None && mUpperBodyState != UpperBodyState::WeaponEquipped)
                || mMovementState != CharState_None || !mCurrentHit.empty())
            && !mPtr.getClass().isBipedal(mPtr))
        {
            resetCurrentIdleState();
            return;
        }

        if (!force && idle == mIdleState && (mAnimation->isPlaying(mCurrentIdle) || !mAnimQueue.empty()))
            return;

        mIdleState = idle;

        std::string idleGroup = idleStateToAnimGroup(mIdleState);
        if (idleGroup.empty())
        {
            resetCurrentIdleState();
            return;
        }

        MWRender::Animation::AnimPriority priority = getIdlePriority(mIdleState);
        size_t numLoops = std::numeric_limits<uint32_t>::max();

        // Only play "idleswim" or "idlesneak" if they exist. Otherwise, fallback to
        // "idle"+weapon or "idle".
        bool fallback = mIdleState != CharState_Idle && !mAnimation->hasAnimation(idleGroup);
        if (fallback)
        {
            priority = getIdlePriority(CharState_Idle);
            idleGroup = idleStateToAnimGroup(CharState_Idle);
        }

        if (fallback || mIdleState == CharState_Idle || mIdleState == CharState_SpecialIdle)
        {
            std::string_view weapShortGroup = getWeaponShortGroup(mWeaponType);
            if (!weapShortGroup.empty())
            {
                std::string weapIdleGroup = idleGroup;
                weapIdleGroup += weapShortGroup;
                if (!mAnimation->hasAnimation(weapIdleGroup))
                    weapIdleGroup = fallbackShortWeaponGroup(idleGroup);
                idleGroup = std::move(weapIdleGroup);

                // play until the Loop Stop key 2 to 5 times, then play until the Stop key
                // this replicates original engine behavior for the "Idle1h" 1st-person animation
                auto& prng = MWBase::Environment::get().getWorld()->getPrng();
                numLoops = 1 + Misc::Rng::rollDice(4, prng);
            }
        }

        if (!mAnimation->hasAnimation(idleGroup))
        {
            resetCurrentIdleState();
            return;
        }

        float startPoint = 0.f;
        // There is no need to restart anim if the new and old anims are the same.
        // Just update the number of loops.
        if (mCurrentIdle == idleGroup)
            mAnimation->getInfo(mCurrentIdle, &startPoint);

        clearStateAnimation(mCurrentIdle);
        mCurrentIdle = std::move(idleGroup);
        playBlendedAnimation(mCurrentIdle, priority, MWRender::BlendMask_All, false, 1.0f, "start", "stop", startPoint,
            static_cast<uint32_t>(numLoops), true);
    }

    void CharacterController::refreshCurrentAnims(
        CharacterState idle, CharacterState movement, JumpingState jump, bool force)
    {
        // If the current animation is scripted, do not touch it
        if (isScriptedAnimPlaying())
            return;

        refreshHitRecoilAnims();
        refreshJumpAnims(jump, force);
        refreshMovementAnims(movement, force);

        // idle handled last as it can depend on the other states
        refreshIdleAnims(idle, force);
    }

    void CharacterController::playDeath(float startpoint, CharacterState death)
    {
        mDeathState = death;
        mCurrentDeath = deathStateToAnimGroup(mDeathState);
        mPtr.getClass().getCreatureStats(mPtr).setDeathAnimation(
            static_cast<signed char>(mDeathState - CharState_Death1));

        // For dead actors, refreshCurrentAnims is no longer called, so we need to disable the movement state manually.
        // Note that these animations wouldn't actually be visible (due to the Death animation's priority being higher).
        // However, they could still trigger text keys, such as Hit events, or sounds.
        resetCurrentMovementState();
        resetCurrentWeaponState();
        resetCurrentHitState();
        resetCurrentIdleState();
        resetCurrentJumpState();

        playBlendedAnimation(
            mCurrentDeath, Priority_Death, MWRender::BlendMask_All, false, 1.0f, "start", "stop", startpoint, 0);
    }

    CharacterState CharacterController::chooseRandomDeathState() const
    {
        int selected = 0;
        chooseRandomGroup("death", &selected);
        return static_cast<CharacterState>(CharState_Death1 + (selected - 1));
    }

    void CharacterController::playRandomDeath(float startpoint)
    {
        if (mPtr == getPlayer())
        {
            // The first-person animations do not include death, so we need to
            // force-switch to third person before playing the death animation.
            MWBase::Environment::get().getWorld()->useDeathCamera();
        }

        mDeathState = hitStateToDeathState(mHitState);
        if (mDeathState == CharState_None && MWBase::Environment::get().getWorld()->isSwimming(mPtr))
            mDeathState = CharState_SwimDeath;

        if (mDeathState == CharState_None
            || (mAnimation && !mAnimation->hasAnimation(deathStateToAnimGroup(mDeathState))))
            mDeathState = chooseRandomDeathState();

        // Do not interrupt scripted animation by death
        if (!mAnimation || isScriptedAnimPlaying())
            return;

        playDeath(startpoint, mDeathState);
    }

    std::string CharacterController::chooseRandomAttackAnimation() const
    {
        std::string result;
        bool isSwimming = MWBase::Environment::get().getWorld()->isSwimming(mPtr);

        if (isSwimming)
            result = chooseRandomGroup("swimattack");

        if (!isSwimming || !mAnimation->hasAnimation(result))
            result = chooseRandomGroup("attack");

        return result;
    }

    CharacterController::CharacterController(const MWWorld::Ptr& ptr, MWRender::Animation& anim)
        : mPtr(ptr)
        , mAnimation(&anim)
    {
        mAnimation->setTextKeyListener(this);

        const MWWorld::Class& cls = mPtr.getClass();
        if (cls.isActor())
        {
            /* Accumulate along X/Y only for now, until we can figure out how we should
             * handle knockout and death which moves the character down. */
            mAnimation->setAccumulation(osg::Vec3f(1.0f, 1.0f, 0.0f));

            if (cls.hasInventoryStore(mPtr))
            {
                getActiveWeapon(mPtr, &mWeaponType);
                if (mWeaponType != ESM::Weapon::None)
                {
                    mUpperBodyState = UpperBodyState::WeaponEquipped;
                    mCurrentWeapon = getWeaponAnimation(mWeaponType);
                }

                if (mWeaponType != ESM::Weapon::None && mWeaponType != ESM::Weapon::Spell
                    && mWeaponType != ESM::Weapon::HandToHand)
                {
                    mAnimation->showWeapons(true);
                    // Note: controllers for ranged weapon should use time for beginning of animation to play shooting
                    // properly, for other weapons they should use absolute time. Some mods rely on this behaviour (to
                    // rotate throwing projectiles, for example)
                    ESM::WeaponType::Class weaponClass = getWeaponType(mWeaponType)->mWeaponClass;
                    bool useRelativeDuration = weaponClass == ESM::WeaponType::Ranged;
                    mAnimation->setWeaponGroup(mCurrentWeapon, useRelativeDuration);
                }

                mAnimation->showCarriedLeft(updateCarriedLeftVisible(mWeaponType));
            }

            if (!cls.getCreatureStats(mPtr).isDead())
            {
                mIdleState = CharState_Idle;
                if (cls.getCreatureStats(mPtr).getFallHeight() > 0)
                    mJumpState = JumpState_InAir;
            }
            else
            {
                const MWMechanics::CreatureStats& cStats = mPtr.getClass().getCreatureStats(mPtr);
                if (cStats.isDeathAnimationFinished())
                {
                    // Set the death state, but don't play it yet
                    // We will play it in the first frame, but only if no script set the skipAnim flag
                    signed char deathanim = cStats.getDeathAnimation();
                    if (deathanim == -1)
                        mDeathState = chooseRandomDeathState();
                    else
                        mDeathState = static_cast<CharacterState>(CharState_Death1 + deathanim);

                    mFloatToSurface = cStats.getHealth().getBase() != 0;
                }
                // else: nothing to do, will detect death in the next frame and start playing death animation
            }
        }
        else
        {
            /* Don't accumulate with non-actors. */
            mAnimation->setAccumulation(osg::Vec3f(0.f, 0.f, 0.f));

            mIdleState = CharState_Idle;
        }

        // Do not update animation status for dead actors
        if (mDeathState == CharState_None && (!cls.isActor() || !cls.getCreatureStats(mPtr).isDead()))
            refreshCurrentAnims(mIdleState, mMovementState, mJumpState, true);

        mAnimation->runAnimation(0.f);

        unpersistAnimationState();
    }

    CharacterController::~CharacterController()
    {
        detachAnimation();
    }

    void CharacterController::detachAnimation()
    {
        if (mAnimation)
        {
            persistAnimationState();
            mAnimation->setTextKeyListener(nullptr);
            mAnimation = nullptr;
        }
    }

    void CharacterController::handleTextKey(
        std::string_view groupname, SceneUtil::TextKeyMap::ConstIterator key, const SceneUtil::TextKeyMap& map)
    {
        if (!mAnimation)
            return;
        std::string_view evt = key->second;

        MWBase::Environment::get().getLuaManager()->animationTextKey(mPtr, key->second);

        if (evt.substr(0, 7) == "sound: ")
        {
            MWBase::SoundManager* sndMgr = MWBase::Environment::get().getSoundManager();
            sndMgr->playSound3D(mPtr, ESM::RefId::stringRefId(evt.substr(7)), 1.0f, 1.0f);
            return;
        }

        auto& charClass = mPtr.getClass();
        if (evt.substr(0, 10) == "soundgen: ")
        {
            std::string_view soundgen = evt.substr(10);

            // The event can optionally contain volume and pitch modifiers
            float volume = 1.0f;
            float pitch = 1.0f;

            if (soundgen.find(' ') != std::string::npos)
            {
                std::vector<std::string_view> tokens;
                Misc::StringUtils::split(soundgen, tokens);
                soundgen = tokens[0];

                if (tokens.size() >= 2)
                {
                    volume = Misc::StringUtils::toNumeric<float>(tokens[1], volume);
                }

                if (tokens.size() >= 3)
                {
                    pitch = Misc::StringUtils::toNumeric<float>(tokens[2], pitch);
                }
            }

            const ESM::RefId sound = charClass.getSoundIdFromSndGen(mPtr, soundgen);
            if (!sound.empty())
            {
                MWBase::SoundManager* sndMgr = MWBase::Environment::get().getSoundManager();
                if (soundgen == "left" || soundgen == "right")
                {
                    sndMgr->playSound3D(
                        mPtr, sound, volume, pitch, MWSound::Type::Foot, MWSound::PlayMode::NoPlayerLocal);
                }
                else
                {
                    sndMgr->playSound3D(mPtr, sound, volume, pitch);
                }
            }
            return;
        }

        if (evt.substr(0, groupname.size()) != groupname || evt.substr(groupname.size(), 2) != ": ")
        {
            // Not ours, skip it
            return;
        }

        std::string_view action = evt.substr(groupname.size() + 2);
        if (action == "equip attach")
        {
            if (groupname == "shield")
                mAnimation->showCarriedLeft(true);
            else if (mUpperBodyState == UpperBodyState::Equipping && mJediwindDraw != JediwindDraw::Drawing)
                mAnimation->showWeapons(true);
        }
        else if (action == "unequip detach")
        {
            if (groupname == "shield")
                mAnimation->showCarriedLeft(false);
            else if (mUpperBodyState == UpperBodyState::Unequipping && mJediwindDraw != JediwindDraw::Sheathing)
                mAnimation->showWeapons(false);
        }
        else if (action == "chop hit" || action == "slash hit" || action == "thrust hit" || action == "hit")
        {
            int attackType = -1;
            if (action == "hit")
            {
                if (groupname == "attack1" || groupname == "swimattack1")
                    attackType = ESM::Weapon::AT_Chop;
                else if (groupname == "attack2" || groupname == "swimattack2")
                    attackType = ESM::Weapon::AT_Slash;
                else if (groupname == "attack3" || groupname == "swimattack3")
                    attackType = ESM::Weapon::AT_Thrust;
            }
            else if (action == "chop hit")
                attackType = ESM::Weapon::AT_Chop;
            else if (action == "slash hit")
                attackType = ESM::Weapon::AT_Slash;
            else if (action == "thrust hit")
                attackType = ESM::Weapon::AT_Thrust;
            // We want to avoid hit keys that come out of nowhere (e.g. in the follow animation)
            // and processing multiple hit keys for a single attack
            // Jediwind blade swings land by contact instead (Actors::updateJediwindClashes).
            if (mReadyToHit && !mJediwindBladeSwing)
            {
                charClass.hit(mPtr, mAttackStrength, attackType, mAttackVictim, mAttackHitPos, mAttackSuccess);
                mReadyToHit = false;
            }
        }
        else if (isRandomAttackAnimation(groupname) && action == "start")
        {
            std::multimap<float, std::string>::const_iterator hitKey = key;

            // Not all animations have a hit key defined. If there is none, the hit happens with the start key.
            bool hasHitKey = false;
            while (hitKey != map.end())
            {
                if (hitKey->second.starts_with(groupname))
                {
                    std::string_view suffix = std::string_view(hitKey->second).substr(groupname.size());
                    if (suffix == ": hit")
                    {
                        hasHitKey = true;
                        break;
                    }
                    if (suffix == ": stop")
                        break;
                }
                ++hitKey;
            }
            if (!hasHitKey)
            {
                // State update doesn't expect the start key to be the hit key,
                // so we have to do this early.
                prepareHit();

                if (groupname == "attack1" || groupname == "swimattack1")
                    charClass.hit(
                        mPtr, mAttackStrength, ESM::Weapon::AT_Chop, mAttackVictim, mAttackHitPos, mAttackSuccess);
                else if (groupname == "attack2" || groupname == "swimattack2")
                    charClass.hit(
                        mPtr, mAttackStrength, ESM::Weapon::AT_Slash, mAttackVictim, mAttackHitPos, mAttackSuccess);
                else if (groupname == "attack3" || groupname == "swimattack3")
                    charClass.hit(
                        mPtr, mAttackStrength, ESM::Weapon::AT_Thrust, mAttackVictim, mAttackHitPos, mAttackSuccess);
            }
        }
        else if (action == "shoot attach")
            mAnimation->attachArrow();
        else if (action == "shoot release")
        {
            // See notes for melee release above
            if (mReadyToHit)
            {
                mAnimation->releaseArrow(mAttackStrength);
                mReadyToHit = false;
            }
        }
        else if (action == "shoot follow attach")
            mAnimation->attachArrow();
        // Make sure this key is actually for the RangeType we are casting. The flame atronach has
        // the same animation for all range types, so there are 3 "release" keys on the same time, one for each range
        // type.
        else if (groupname == "spellcast" && action == mAttackType + " release")
        {
            if (mCanCast)
                MWBase::Environment::get().getWorld()->castSpell(mPtr, mCastingScriptedSpell);
            mCastingScriptedSpell = false;
            mCanCast = false;
        }
        else if (groupname == "containeropen" && action == "loot")
            MWBase::Environment::get().getWindowManager()->pushGuiMode(MWGui::GM_Container, mPtr);
    }

    void CharacterController::updatePtr(const MWWorld::Ptr& ptr)
    {
        mPtr = ptr;
    }

    void CharacterController::updateIdleStormState(bool inwater) const
    {
        if (!mAnimation->hasAnimation("idlestorm"))
            return;

        bool animPlaying = mAnimation->isPlaying("idlestorm");
        if (mUpperBodyState != UpperBodyState::None || inwater)
        {
            if (animPlaying)
                mAnimation->disable("idlestorm");
            return;
        }

        const auto world = MWBase::Environment::get().getWorld();
        if (world->isInStorm())
        {
            osg::Vec3f stormDirection = world->getStormDirection();
            osg::Vec3f characterDirection = mPtr.getRefData().getBaseNode()->getAttitude() * osg::Vec3f(0, 1, 0);
            stormDirection.normalize();
            characterDirection.normalize();
            if (stormDirection * characterDirection < -0.5f)
            {
                if (!animPlaying)
                {
                    int mask = MWRender::BlendMask_Torso | MWRender::BlendMask_RightArm;
                    playBlendedAnimation("idlestorm", Priority_Storm, mask, true, 1.0f, "start", "stop", 0.0f,
                        std::numeric_limits<uint32_t>::max(), true);
                }
                else
                {
                    mAnimation->setLoopingEnabled("idlestorm", true);
                }
                return;
            }
        }

        if (animPlaying)
        {
            mAnimation->setLoopingEnabled("idlestorm", false);
        }
    }

    bool CharacterController::updateCarriedLeftVisible(const int weaptype) const
    {
        // Shields/torches shouldn't be visible during any operation involving two hands
        // There seems to be no text keys for this purpose, except maybe for "[un]equip start/stop",
        // but they are also present in weapon drawing animation.
        return mAnimation->updateCarriedLeftVisible(weaptype);
    }

    float CharacterController::calculateWindUp() const
    {
        if (!mAnimation || mCurrentWeapon.empty() || mWeaponType == ESM::Weapon::PickProbe
            || isRandomAttackAnimation(mCurrentWeapon))
            return -1.f;

        float minAttackTime = mAnimation->getTextKeyTime(mCurrentWeapon + ": " + mAttackType + " min attack");
        float maxAttackTime = mAnimation->getTextKeyTime(mCurrentWeapon + ": " + mAttackType + " max attack");
        if (minAttackTime == -1.f || minAttackTime >= maxAttackTime)
            return -1.f;

        return std::clamp(
            (mAnimation->getCurrentTime(mCurrentWeapon) - minAttackTime) / (maxAttackTime - minAttackTime), 0.f, 1.f);
    }

    void CharacterController::prepareHit()
    {
        if (mReadyToHit)
            return;

        // Jediwind: the attack was spent on a special move, which hits by itself.
        if (mJediwindSpecialAttack)
            return;

        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        mAttackStrength = calculateWindUp();
        if (mAttackStrength == -1.f)
            mAttackStrength = std::min(1.f, 0.1f + Misc::Rng::rollClosedProbability(prng));
        ESM::WeaponType::Class weapclass = getWeaponType(mWeaponType)->mWeaponClass;
        if (weapclass != ESM::WeaponType::Ranged)
        {
            if (weapclass != ESM::WeaponType::Thrown && jediwindBladeHitsApply())
            {
                // Jediwind: the blade decides who is hit, when it touches them. Jedi Academy
                // swings are not charged: the style sets their strength.
                mAttackStrength
                    = Jediwind::Combat::styleAttackStrength(jediwindStyle());
                mJediwindBladeSwing = true;
                mJediwindSwingHits.clear();
                mAttackSuccess = true;
                mAttackVictim = MWWorld::Ptr();
            }
            else if (weapclass != ESM::WeaponType::Thrown)
            {
                mAttackSuccess = mPtr.getClass().evaluateHit(mPtr, mAttackVictim, mAttackHitPos);
                if (!mAttackSuccess)
                    mAttackStrength = 0.f;
            }
            playSwishSound();
        }

        mReadyToHit = true;
    }

    bool CharacterController::updateWeaponState(float duration)
    {
        // If the current animation is scripted, we can't do anything here.
        if (isScriptedAnimPlaying())
            return false;

        const auto world = MWBase::Environment::get().getWorld();
        auto& prng = world->getPrng();
        MWBase::SoundManager* sndMgr = MWBase::Environment::get().getSoundManager();

        const MWWorld::Class& cls = mPtr.getClass();
        CreatureStats& stats = cls.getCreatureStats(mPtr);
        int weaptype = ESM::Weapon::None;
        if (stats.getDrawState() == DrawState::Weapon)
            weaptype = ESM::Weapon::HandToHand;
        else if (stats.getDrawState() == DrawState::Spell)
            weaptype = ESM::Weapon::Spell;

        const bool isWerewolf = cls.isNpc() && cls.getNpcStats(mPtr).isWerewolf();

        const ESM::RefId* downSoundId = nullptr;
        // Jediwind: a lightsaber is heard igniting and going out (MWRender::JediwindSaber), not as a blade
        // in a scabbard.
        const auto isJediwindSaber = [](const MWWorld::Ptr& item) {
            return !item.isEmpty() && item.getType() == ESM::Weapon::sRecordId
                && Jediwind::Saber::isSaberModel(item.get<ESM::Weapon>()->mBase->mModel);
        };
        bool weaponChanged = false;
        bool ammunition = true;
        float weapSpeed = 1.f;
        if (cls.hasInventoryStore(mPtr))
        {
            MWWorld::InventoryStore& inv = cls.getInventoryStore(mPtr);
            MWWorld::ContainerStoreIterator weapon = getActiveWeapon(mPtr, &weaptype);
            if (stats.getDrawState() == DrawState::Spell)
                weapon = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);

            MWWorld::Ptr newWeapon;
            if (weapon != inv.end())
            {
                newWeapon = *weapon;
                if (isRealWeapon(mWeaponType) && !isJediwindSaber(newWeapon))
                    downSoundId = &newWeapon.getClass().getDownSoundId(newWeapon);
            }
            // weapon->HtH switch: weapon is empty already, so we need to take sound from previous weapon
            else if (!mWeapon.isEmpty() && weaptype == ESM::Weapon::HandToHand && mWeaponType != ESM::Weapon::Spell
                && !isJediwindSaber(mWeapon))
                downSoundId = &mWeapon.getClass().getDownSoundId(mWeapon);

            if (mWeapon != newWeapon)
            {
                mWeapon = newWeapon;
                weaponChanged = true;
            }

            if (stats.getDrawState() == DrawState::Weapon && !mWeapon.isEmpty()
                && mWeapon.getType() == ESM::Weapon::sRecordId)
            {
                weapSpeed = mWeapon.get<ESM::Weapon>()->mBase->mData.mSpeed;
                MWWorld::ConstContainerStoreIterator ammo = inv.getSlot(MWWorld::InventoryStore::Slot_Ammunition);
                int ammotype = getWeaponType(mWeapon.get<ESM::Weapon>()->mBase->mData.mType)->mAmmoType;
                if (ammotype != ESM::Weapon::None)
                    ammunition = ammo != inv.end() && ammo->get<ESM::Weapon>()->mBase->mData.mType == ammotype;
                // Cancel attack if we no longer have ammunition
                if (!ammunition)
                    setAttackingOrSpell(false);
            }

            MWWorld::ConstContainerStoreIterator torch = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedLeft);
            if (torch != inv.end() && torch->getType() == ESM::Light::sRecordId
                && updateCarriedLeftVisible(mWeaponType))
            {
                if (mAnimation->isPlaying("shield"))
                    mAnimation->disable("shield");

                playBlendedAnimation("torch", Priority_Torch, MWRender::BlendMask_LeftArm, false, 1.0f, "start", "stop",
                    0.0f, std::numeric_limits<uint32_t>::max(), true);
            }
            else if (mAnimation->isPlaying("torch"))
            {
                mAnimation->disable("torch");
            }
        }

        MWRender::Animation::AnimPriority priorityWeapon(Priority_Default);
        if (cls.isBipedal(mPtr))
        {
            // For bipeds, blend weapon animations with lower body animations with higher priority
            // For non-bipeds, movement takes priority
            priorityWeapon = Priority_Weapon;
            priorityWeapon[MWRender::BoneGroup_LowerBody] = Priority_WeaponLowerBody;
        }

        bool forcestateupdate = false;

        // We should not play equipping animation and sound during weapon->weapon transition
        const bool isStillWeapon = isRealWeapon(mWeaponType) && isRealWeapon(weaptype);

        // If the current weapon type was changed in the middle of attack (e.g. by Equip console command or when bound
        // spell expires), we should force actor to the "weapon equipped" state, interrupt attack and update animations.
        // Morrowind does this at the end of the attack (see #4646 and PR 1972).
        // If we decide to cope with the resulting problems, the thrown weapon->H2H case below should be extended.
        if (isStillWeapon && mWeaponType != weaptype && mUpperBodyState > UpperBodyState::WeaponEquipped)
        {
            forcestateupdate = true;
            if (!mCurrentWeapon.empty())
                mAnimation->disable(mCurrentWeapon);
            mUpperBodyState = UpperBodyState::WeaponEquipped;
            setAttackingOrSpell(false);
            mAnimation->showWeapons(true);
        }

        if (!isKnockedOut() && !isKnockedDown() && !isRecovery())
        {
            std::string weapgroup;
            if (((!isWerewolf && cls.isBipedal(mPtr)) || mWeaponType != ESM::Weapon::Spell) && weaptype != mWeaponType
                && mUpperBodyState <= UpperBodyState::AttackWindUp && mUpperBodyState != UpperBodyState::Unequipping
                && !isStillWeapon)
            {
                // We can not play un-equip animation if weapon changed since last update
                if (!weaponChanged)
                {
                    // Note: we do not disable the weapon unequipping animation automatically to avoid body desync
                    weapgroup = getWeaponAnimation(mWeaponType);
                    int unequipMask = MWRender::BlendMask_All;
                    // Jediwind: a lit saber is put away with Jedi Academy's animation.
                    const bool jediwindSheath = jediwindDrawPlays(false) && mAnimation->hasJediwindSaber();
                    if (jediwindSheath)
                    {
                        mJediwindDraw = JediwindDraw::Sheathing;
                        mJediwindDrawTime = 0.f;
                        mJediwindDrawShown = true;
                        mJediwindDrawLit = true;
                    }
                    mUpperBodyState = UpperBodyState::Unequipping;
                    bool useShieldAnims = mAnimation->useShieldAnimations();
                    if (useShieldAnims && mWeaponType != ESM::Weapon::HandToHand && mWeaponType != ESM::Weapon::Spell
                        && !(mWeaponType == ESM::Weapon::None && weaptype == ESM::Weapon::Spell))
                    {
                        unequipMask = unequipMask | ~MWRender::BlendMask_LeftArm;
                        mAnimation->disable("shield");
                        playBlendedAnimation("shield", Priority_Block, MWRender::BlendMask_LeftArm, true, 1.0f,
                            "unequip start", "unequip stop", 0.0f, 0);
                    }
                    else if (mWeaponType == ESM::Weapon::HandToHand)
                        mAnimation->showCarriedLeft(false);

                    mAnimation->disable(weapgroup);
                    playBlendedAnimation(
                        weapgroup, priorityWeapon, unequipMask, false, 1.0f, "unequip start", "unequip stop", 0.0f, 0);

                    mAnimation->detachArrow();

                    // If we do not have the "unequip detach" key, hide weapon manually.
                    if (mAnimation->getTextKeyTime(weapgroup + ": unequip detach") < 0 && !jediwindSheath)
                        mAnimation->showWeapons(false);
                }

                if (downSoundId && !downSoundId->empty())
                {
                    sndMgr->playSound3D(mPtr, *downSoundId, 1.0f, 1.0f);
                }
            }

            float complete;
            bool animPlaying = mAnimation->getInfo(mCurrentWeapon, &complete);
            if (!animPlaying || complete >= 1.0f)
            {
                // Weapon is changed, no current animation (e.g. unequipping or attack).
                // Start equipping animation now.
                if (weaptype != mWeaponType && mUpperBodyState <= UpperBodyState::WeaponEquipped)
                {
                    forcestateupdate = true;
                    bool useShieldAnims = mAnimation->useShieldAnimations();
                    if (!useShieldAnims)
                        mAnimation->showCarriedLeft(updateCarriedLeftVisible(weaptype));

                    weapgroup = getWeaponAnimation(weaptype);

                    // Note: controllers for ranged weapon should use time for beginning of animation to play shooting
                    // properly, for other weapons they should use absolute time. Some mods rely on this behaviour (to
                    // rotate throwing projectiles, for example)
                    ESM::WeaponType::Class weaponClass = getWeaponType(weaptype)->mWeaponClass;
                    bool useRelativeDuration = weaponClass == ESM::WeaponType::Ranged;
                    mAnimation->setWeaponGroup(weapgroup, useRelativeDuration);

                    if (!isStillWeapon)
                    {
                        if (animPlaying)
                            mAnimation->disable(mCurrentWeapon);
                        if (weaptype != ESM::Weapon::None)
                        {
                            mAnimation->showWeapons(false);
                            // Jediwind: a saber is drawn with Jedi Academy's animation, its hilt
                            // shown and its blade lit at that animation's times (updateJediwindDraw).
                            const bool jediwindDraw = weaptype != ESM::Weapon::Spell && jediwindDrawPlays(true);
                            mJediwindDraw = jediwindDraw ? JediwindDraw::Drawing : JediwindDraw::None;
                            mJediwindDrawTime = 0.f;
                            mJediwindDrawShown = false;
                            mJediwindDrawLit = false;
                            mAnimation->setJediwindSaberLit(!jediwindDraw);
                            int equipMask = MWRender::BlendMask_All;
                            mUpperBodyState = UpperBodyState::Equipping;
                            mResetIdleOnAttackEnd = true;
                            if (useShieldAnims && weaptype != ESM::Weapon::Spell)
                            {
                                equipMask = equipMask | ~MWRender::BlendMask_LeftArm;
                                mAnimation->disable("shield");
                                playBlendedAnimation("shield", Priority_Block, MWRender::BlendMask_LeftArm, true, 1.0f,
                                    "equip start", "equip stop", 0.0f, 0);
                            }

                            if (weaptype != ESM::Weapon::Spell || cls.isBipedal(mPtr))
                            {
                                playBlendedAnimation(weapgroup, priorityWeapon, equipMask, false, 1.0f, "equip start",
                                    "equip stop", 0.0f, 0);
                            }

                            // If we do not have the "equip attach" key, show weapon manually.
                            if (weaptype != ESM::Weapon::Spell && !jediwindDraw
                                && mAnimation->getTextKeyTime(weapgroup + ": equip attach") < 0)
                            {
                                mAnimation->showWeapons(true);
                            }

                            if (!mWeapon.isEmpty() && mWeaponType != ESM::Weapon::HandToHand && isRealWeapon(weaptype)
                                && !isJediwindSaber(mWeapon))
                            {
                                const ESM::RefId& upSoundId = mWeapon.getClass().getUpSoundId(mWeapon);
                                if (!upSoundId.empty())
                                    sndMgr->playSound3D(mPtr, upSoundId, 1.0f, 1.0f);
                            }
                        }
                    }

                    if (isWerewolf)
                    {
                        const MWWorld::ESMStore& store = world->getStore();
                        const ESM::Sound* sound = store.get<ESM::Sound>().searchRandom("WolfEquip", prng);
                        if (sound)
                        {
                            sndMgr->playSound3D(mPtr, sound->mId, 1.0f, 1.0f);
                        }
                    }

                    mWeaponType = weaptype;
                    mCurrentWeapon = weapgroup;
                }

                // Make sure that we disabled unequipping animation
                if (mUpperBodyState == UpperBodyState::Unequipping)
                {
                    resetCurrentWeaponState();
                    mWeaponType = ESM::Weapon::None;
                }
            }
        }

        if (isWerewolf)
        {
            const ESM::RefId wolfRun = ESM::RefId::stringRefId("WolfRun");
            if (isRunning() && !world->isSwimming(mPtr) && mWeaponType == ESM::Weapon::None)
            {
                if (!sndMgr->getSoundPlaying(mPtr, wolfRun))
                    sndMgr->playSound3D(mPtr, wolfRun, 1.0f, 1.0f, MWSound::Type::Sfx, MWSound::PlayMode::Loop);
            }
            else
                sndMgr->stopSound3D(mPtr, wolfRun);
        }

        float complete = 0.f;
        bool animPlaying = false;
        ESM::WeaponType::Class weapclass = getWeaponType(mWeaponType)->mWeaponClass;
        // Jediwind: a saber swing ends with its Jedi Academy sequence, without Morrowind's
        // follow-through, so a held attack goes straight on into the next swing.
        if (std::exchange(mJediwindEndNativeAttack, false)
            && (mUpperBodyState == UpperBodyState::AttackRelease || mUpperBodyState == UpperBodyState::AttackEnd))
        {
            mAnimation->disable(mCurrentWeapon);
            mUpperBodyState = UpperBodyState::WeaponEquipped;
        }
        // A saber lock ends the attack that led to it, also one still winding up: left to run
        // it would come out after the lock, with nothing to show for it.
        if (std::exchange(mJediwindCancelNativeAttack, false)
            && (mUpperBodyState == UpperBodyState::AttackWindUp || mUpperBodyState == UpperBodyState::AttackRelease
                || mUpperBodyState == UpperBodyState::AttackEnd))
        {
            mAnimation->disable(mCurrentWeapon);
            mUpperBodyState = UpperBodyState::WeaponEquipped;
        }
        // Jediwind: no attack starts in a saber lock or while its end (or a stagger) plays, and with
        // a saber Morrowind's attacks begin when Jedi Academy's swings do.
        bool attackWanted = getAttackingOrSpell();
        // Jediwind: a gun is fired Jedi Academy's way, not drawn back and let go.
        if (updateJediwindGun(duration))
            attackWanted = false;
        if (weapclass == ESM::WeaponType::Melee)
            attackWanted = wantsJediwindAttack(attackWanted);
        if (attackWanted && !mJediwindLocked && !mJediwindBreaking)
        {
            mResetIdleOnAttackEnd = true;
            if (mUpperBodyState == UpperBodyState::WeaponEquipped
                && (mHitState == CharState_None || mHitState == CharState_Block))
            {
                mAttackStrength = -1.f;
                mReadyToHit = false;

                // Randomize attacks for non-bipedal creatures
                if (!cls.isBipedal(mPtr)
                    && (!mAnimation->hasAnimation(mCurrentWeapon) || isRandomAttackAnimation(mCurrentWeapon)))
                {
                    mCurrentWeapon = chooseRandomAttackAnimation();
                }

                if (mWeaponType == ESM::Weapon::Spell)
                {
                    // Unset casting flag, otherwise pressing the mouse button down would
                    // continue casting every frame if there is no animation
                    setAttackingOrSpell(false);
                    if (mPtr == getPlayer())
                    {
                        // For the player, set the spell we want to cast
                        // This has to be done at the start of the casting animation,
                        // *not* when selecting a spell in the GUI (otherwise you could change the spell mid-animation)
                        const ESM::RefId& selectedSpell
                            = MWBase::Environment::get().getWindowManager()->getSelectedSpell();
                        stats.getSpells().setSelectedSpell(selectedSpell);
                    }
                    ESM::RefId spellid = stats.getSpells().getSelectedSpell();
                    bool isMagicItem = false;

                    // Play hand VFX and allow castSpell use (assuming an animation is going to be played) if
                    // spellcasting is successful. Scripted spellcasting bypasses restrictions.
                    MWWorld::SpellCastState spellCastResult = MWWorld::SpellCastState::Success;
                    if (!mCastingScriptedSpell)
                        spellCastResult = world->startSpellCast(mPtr);
                    mCanCast = spellCastResult == MWWorld::SpellCastState::Success;

                    if (spellid.empty())
                    {
                        const MWWorld::ContainerStore& inv = cls.getContainerStore(mPtr);
                        if (inv.getSelectedEnchantItem() != inv.end())
                        {
                            const MWWorld::ConstPtr& enchantItem = *inv.getSelectedEnchantItem();
                            spellid = enchantItem.getClass().getEnchantment(enchantItem);
                            isMagicItem = true;
                        }
                    }

                    if (isMagicItem && !Settings::game().mUseMagicItemAnimations)
                    {
                        world->breakInvisibility(mPtr);
                        // Enchanted items by default do not use casting animations
                        world->castSpell(mPtr);
                        // Spellcasting animation needs to "play" for at least one frame to reset the aiming factor
                        animPlaying = true;
                        mUpperBodyState = UpperBodyState::Casting;
                        // But idle should not be reset
                        mResetIdleOnAttackEnd = false;
                    }
                    // Play the spellcasting animation/VFX if the spellcasting was successful or failed due to
                    // insufficient magicka. Used up powers are exempt from this from some reason.
                    else if (!spellid.empty() && spellCastResult != MWWorld::SpellCastState::PowerAlreadyUsed)
                    {
                        world->breakInvisibility(mPtr);
                        MWMechanics::CastSpell cast(mPtr, {}, false, mCastingScriptedSpell);

                        const std::vector<ESM::IndexedENAMstruct>* effects{ nullptr };
                        const MWWorld::ESMStore& store = world->getStore();
                        if (isMagicItem)
                        {
                            const ESM::Enchantment* enchantment = store.get<ESM::Enchantment>().find(spellid);
                            effects = &enchantment->mEffects.mList;
                            cast.playSpellCastingEffects(enchantment);
                        }
                        else
                        {
                            const ESM::Spell* spell = store.get<ESM::Spell>().find(spellid);
                            effects = &spell->mEffects.mList;
                            cast.playSpellCastingEffects(spell);
                        }
                        if (!effects->empty())
                        {
                            if (mCanCast)
                            {
                                const ESM::MagicEffect* effect = store.get<ESM::MagicEffect>().find(
                                    effects->back().mData.mEffectID); // use last effect of list for color of VFX_Hands

                                const ESM::Static* castStatic
                                    = world->getStore().get<ESM::Static>().find(ESM::RefId::stringRefId("VFX_Hands"));

                                const VFS::Path::Normalized castStaticModel
                                    = Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(castStatic->mModel));

                                if (mAnimation->getNode("Bip01 L Hand"))
                                    mAnimation->addEffect(
                                        castStaticModel.value(), "", false, "Bip01 L Hand", effect->mParticle);

                                if (mAnimation->getNode("Bip01 R Hand"))
                                    mAnimation->addEffect(
                                        castStaticModel.value(), "", false, "Bip01 R Hand", effect->mParticle);
                            }
                            // first effect used for casting animation
                            const ESM::ENAMstruct& firstEffect = effects->front().mData;

                            std::string startKey;
                            std::string stopKey;
                            if (isRandomAttackAnimation(mCurrentWeapon))
                            {
                                startKey = "start";
                                stopKey = "stop";
                                if (mCanCast)
                                    world->castSpell(mPtr,
                                        mCastingScriptedSpell); // No "release" text key to use, so cast immediately
                                mCastingScriptedSpell = false;
                                mCanCast = false;
                            }
                            else
                            {
                                switch (firstEffect.mRange)
                                {
                                    case 0:
                                        mAttackType = "self";
                                        break;
                                    case 1:
                                        mAttackType = "touch";
                                        break;
                                    case 2:
                                        mAttackType = "target";
                                        break;
                                }

                                startKey = mAttackType + " start";
                                stopKey = mAttackType + " stop";
                            }
                            playBlendedAnimation(mCurrentWeapon, priorityWeapon, MWRender::BlendMask_All, false, 1,
                                startKey, stopKey, 0.0f, 0);
                            mUpperBodyState = UpperBodyState::Casting;
                        }
                    }
                }
                else
                {
                    std::string startKey = "start";
                    std::string stopKey = "stop";

                    MWBase::LuaManager::ActorControls* actorControls
                        = MWBase::Environment::get().getLuaManager()->getActorControls(mPtr);
                    const bool aiInactive
                        = actorControls->mDisableAI || !MWBase::Environment::get().getMechanicsManager()->isAIActive();
                    if (mWeaponType != ESM::Weapon::PickProbe && !isRandomAttackAnimation(mCurrentWeapon))
                    {
                        if (weapclass == ESM::WeaponType::Ranged || weapclass == ESM::WeaponType::Thrown)
                            mAttackType = "shoot";
                        else if (mPtr == getPlayer())
                        {
                            if (Settings::game().mBestAttack)
                            {
                                if (!mWeapon.isEmpty() && mWeapon.getType() == ESM::Weapon::sRecordId)
                                {
                                    mAttackType = getBestAttack(mWeapon.get<ESM::Weapon>()->mBase);
                                }
                                else
                                {
                                    // There is no "best attack" for Hand-to-Hand
                                    mAttackType = getRandomAttackType();
                                }
                            }
                            else
                            {
                                mAttackType = getMovementBasedAttackType();
                            }
                        }
                        else if (aiInactive)
                        {
                            mAttackType = getDesiredAttackType();
                            if (mAttackType == "")
                                mAttackType = getRandomAttackType();
                        }

                        // else if (mPtr != getPlayer()) use mAttackType set by AiCombat
                        startKey = mAttackType + ' ' + startKey;
                        stopKey = mAttackType + " max attack";
                    }

                    mUpperBodyState = UpperBodyState::AttackWindUp;
                    mJediwindLeadInTime = 0.f;

                    // Reset the attack results when the attack starts.
                    // Strictly speaking this should probably be done when the attack ends,
                    // but the attack animation might be cancelled in a myriad different ways.
                    mAttackSuccess = false;
                    mAttackVictim = MWWorld::Ptr();
                    mAttackHitPos = osg::Vec3f();

                    playBlendedAnimation(mCurrentWeapon, priorityWeapon, MWRender::BlendMask_All, false, weapSpeed,
                        startKey, stopKey, 0.0f, 0);
                }
            }
        }

        // Random attack and pick/probe animations never have wind up and are played to their end.
        // Other animations must be released when the attack state is unset.
        // Jediwind: a saber's attack goes when its Jedi Academy swing begins (nothing is charged),
        // whether the button is still down or not: once started, an attack is carried through.
        // (With a limit, should the move that leads to the swing be cut off.)
        const bool jediwindBlade = weapclass == ESM::WeaponType::Melee && jediwindBladeHitsApply();
        constexpr float sJediwindLeadInLimit = 2.f;
        const bool jediwindGoes = mJediwindSpecialAttack || mJediwindLeadInTime >= sJediwindLeadInLimit
            || (mJediwindChain && mJediwindChain->getPhase() == Jediwind::Combat::SaberChain::Phase::Attacking);
        if (mUpperBodyState == UpperBodyState::AttackWindUp
            && (mWeaponType == ESM::Weapon::PickProbe || isRandomAttackAnimation(mCurrentWeapon)
                || (jediwindBlade ? jediwindGoes : !getAttackingOrSpell())))
        {
            mJediwindSwingOwed = false;
            mUpperBodyState = UpperBodyState::AttackRelease;
            world->breakInvisibility(mPtr);
            if (mWeaponType == ESM::Weapon::PickProbe)
            {
                // TODO: this will only work for the player, and needs to be fixed if NPCs should ever use
                // lockpicks/probes.
                MWWorld::Ptr target = world->getFocusObject();

                if (!target.isEmpty())
                {
                    std::string_view resultMessage, resultSound;
                    if (mWeapon.getType() == ESM::Lockpick::sRecordId)
                        Security(mPtr).pickLock(target, mWeapon, resultMessage, resultSound);
                    else if (mWeapon.getType() == ESM::Probe::sRecordId)
                        Security(mPtr).probeTrap(target, mWeapon, resultMessage, resultSound);
                    if (!resultMessage.empty())
                        MWBase::Environment::get().getWindowManager()->messageBox(resultMessage);
                    if (!resultSound.empty())
                        sndMgr->playSound3D(target, ESM::RefId::stringRefId(resultSound), 1.0f, 1.0f);
                }
            }
            // Evaluate the attack results and play the swish sound.
            // Attack animations with no hit key do this earlier.
            else
            {
                prepareHit();
            }

            if (mWeaponType == ESM::Weapon::PickProbe || isRandomAttackAnimation(mCurrentWeapon))
                mUpperBodyState = UpperBodyState::AttackEnd;
        }

        if (mUpperBodyState == UpperBodyState::AttackRelease)
        {
            // The release state might have been reached before reaching the wind-up section. We'll play the new section
            // only when the wind-up section is reached.
            float currentTime = mAnimation->getCurrentTime(mCurrentWeapon);
            float minAttackTime = mAnimation->getTextKeyTime(mCurrentWeapon + ": " + mAttackType + " min attack");
            float maxAttackTime = mAnimation->getTextKeyTime(mCurrentWeapon + ": " + mAttackType + " max attack");
            if (minAttackTime <= currentTime && currentTime <= maxAttackTime)
            {
                std::string hit = mAttackType != "shoot" ? "hit" : "release";

                float startPoint = 0.f;

                // Skip a bit of the pre-hit section based on the attack strength
                if (minAttackTime != -1.f && minAttackTime < maxAttackTime)
                {
                    startPoint = 1.f - mAttackStrength;
                    float minHitTime = mAnimation->getTextKeyTime(mCurrentWeapon + ": " + mAttackType + " min hit");
                    float hitTime = mAnimation->getTextKeyTime(mCurrentWeapon + ": " + mAttackType + ' ' + hit);
                    if (maxAttackTime <= minHitTime && minHitTime < hitTime)
                        startPoint *= (minHitTime - maxAttackTime) / (hitTime - maxAttackTime);
                }

                mAnimation->disable(mCurrentWeapon);
                playBlendedAnimation(mCurrentWeapon, priorityWeapon, MWRender::BlendMask_All, false, weapSpeed,
                    mAttackType + " max attack", mAttackType + ' ' + hit, startPoint, 0);
            }

            animPlaying = mAnimation->getInfo(mCurrentWeapon, &complete);

            // Try playing the "follow" section if the attack animation ended naturally or didn't play at all.
            if (!animPlaying || (currentTime >= maxAttackTime && complete >= 1.f))
            {
                std::string start = "follow start";
                std::string stop = "follow stop";

                if (mAttackType != "shoot")
                {
                    std::string strength = mAttackStrength < 0.33f ? "small"
                        : mAttackStrength < 0.66f                  ? "medium"
                                                                   : "large";
                    start = strength + ' ' + start;
                    stop = strength + ' ' + stop;
                }

                mReadyToHit = false;

                if (animPlaying)
                    mAnimation->disable(mCurrentWeapon);
                playBlendedAnimation(mCurrentWeapon, priorityWeapon, MWRender::BlendMask_All, false, weapSpeed,
                    mAttackType + ' ' + start, mAttackType + ' ' + stop, 0.0f, 0);
                mUpperBodyState = UpperBodyState::AttackEnd;

                animPlaying = mAnimation->getInfo(mCurrentWeapon, &complete);
            }
        }

        if (!animPlaying)
            animPlaying = mAnimation->getInfo(mCurrentWeapon, &complete);

        if (!animPlaying || complete >= 1.f)
        {
            if (mUpperBodyState == UpperBodyState::Equipping || mUpperBodyState == UpperBodyState::AttackEnd
                || mUpperBodyState == UpperBodyState::Casting)
            {
                if (ammunition && mWeaponType == ESM::Weapon::MarksmanCrossbow)
                    mAnimation->attachArrow();

                // Cancel stagger animation at the end of an attack to avoid abrupt transitions
                // in favor of a different abrupt transition, like Morrowind
                if (mUpperBodyState != UpperBodyState::Equipping && isRecovery())
                    mAnimation->disable(mCurrentHit);

                if (animPlaying)
                    mAnimation->disable(mCurrentWeapon);

                // Skip Thrown->H2H idle transition (e.g., if we've run out of ammo)
                // In Morrowind this isn't actually specific to this transition
                // See the weapon->weapon mid-attack skip logic above
                if (mUpperBodyState == UpperBodyState::AttackEnd)
                {
                    if (weapclass == ESM::WeaponType::Thrown && weaptype == ESM::Weapon::HandToHand)
                    {
                        forcestateupdate = true;
                        mWeaponType = weaptype;
                        mCurrentWeapon = getWeaponAnimation(mWeaponType);
                        mAnimation->showWeapons(false);
                    }
                }
                // We should not break swim and sneak animations
                if (mResetIdleOnAttackEnd && mIdleState != CharState_IdleSneak && mIdleState != CharState_IdleSwim)
                {
                    resetCurrentIdleState();
                }

                mUpperBodyState = UpperBodyState::WeaponEquipped;
            }
            else if (mUpperBodyState == UpperBodyState::Unequipping)
            {
                if (animPlaying)
                    mAnimation->disable(mCurrentWeapon);
                mUpperBodyState = UpperBodyState::None;
                mWeaponType = ESM::Weapon::None;
            }
        }

        mAnimation->setPitchFactor(0.f);
        if (mUpperBodyState > UpperBodyState::WeaponEquipped
            && (weapclass == ESM::WeaponType::Ranged || weapclass == ESM::WeaponType::Thrown))
        {
            mAnimation->setPitchFactor(1.f);

            // A smooth transition can be provided if a pre-wind-up section is defined. Random attack animations never
            // have one.
            if (mUpperBodyState == UpperBodyState::AttackWindUp && !isRandomAttackAnimation(mCurrentWeapon))
            {
                float currentTime = mAnimation->getCurrentTime(mCurrentWeapon);
                float minAttackTime = mAnimation->getTextKeyTime(mCurrentWeapon + ": " + mAttackType + " min attack");
                float startTime = mAnimation->getTextKeyTime(mCurrentWeapon + ": " + mAttackType + " start");
                if (startTime <= currentTime && currentTime < minAttackTime)
                    mAnimation->setPitchFactor((currentTime - startTime) / (minAttackTime - startTime));
            }
            else if (mUpperBodyState == UpperBodyState::AttackEnd)
            {
                // technically we do not need a pitch for crossbow reload animation,
                // but we should avoid abrupt repositioning
                if (mWeaponType == ESM::Weapon::MarksmanCrossbow)
                    mAnimation->setPitchFactor(std::max(0.f, 1.f - complete * 10.f));
                else
                    mAnimation->setPitchFactor(1.f - complete);
            }
        }

        mAnimation->setAccurateAiming(mUpperBodyState > UpperBodyState::WeaponEquipped);

        return forcestateupdate;
    }

    void CharacterController::updateAnimQueue()
    {
        if (mAnimQueue.empty())
            return;

        if (!mAnimation->isPlaying(mAnimQueue.front().mGroup))
        {
            // Playing animations through mwscript is weird. If an animation is
            // a looping animation (idle or other cyclical animations), then they
            // will end as expected. However, if they are non-looping animations, they
            // will stick around forever or until another animation appears in the queue.
            bool shouldPlayOrRestart = mAnimQueue.size() > 1;
            if (shouldPlayOrRestart || !mAnimQueue.front().mScripted
                || (mAnimQueue.front().mLoopCount == 0 && mAnimQueue.front().mLooping))
            {
                mAnimation->setPlayScriptedOnly(false);
                mAnimation->disable(mAnimQueue.front().mGroup);
                mAnimQueue.pop_front();
                shouldPlayOrRestart = true;
            }
            else
                // A non-looping animation will stick around forever, so only restart if the animation
                // actually was removed for some reason.
                shouldPlayOrRestart = !mAnimation->getInfo(mAnimQueue.front().mGroup)
                    && mAnimation->hasAnimation(mAnimQueue.front().mGroup);

            if (shouldPlayOrRestart)
            {
                // Move on to the remaining items of the queue
                playAnimQueue();
            }
        }
        else
        {
            float complete;
            uint32_t loopcount;
            mAnimation->getInfo(mAnimQueue.front().mGroup, &complete, nullptr, &loopcount);
            mAnimQueue.front().mLoopCount = loopcount;
            mAnimQueue.front().mTime = complete;
        }

        if (!mAnimQueue.empty())
            mAnimation->setLoopingEnabled(mAnimQueue.front().mGroup, mAnimQueue.size() <= 1);
    }

    void CharacterController::playAnimQueue(bool loopStart)
    {
        if (!mAnimQueue.empty())
        {
            clearStateAnimation(mCurrentIdle);
            mIdleState = CharState_SpecialIdle;
            auto priority = mAnimQueue.front().mScripted ? Priority_Scripted : Priority_Default;
            mAnimation->setPlayScriptedOnly(mAnimQueue.front().mScripted);
            if (mAnimQueue.front().mScripted)
                mAnimation->play(mAnimQueue.front().mGroup, priority, MWRender::BlendMask_All, false,
                    mAnimQueue.front().mSpeed, (loopStart ? "loop start" : mAnimQueue.front().mStartKey),
                    mAnimQueue.front().mStopKey, mAnimQueue.front().mTime, mAnimQueue.front().mLoopCount,
                    mAnimQueue.front().mLooping);
            else
                playBlendedAnimation(mAnimQueue.front().mGroup, priority, MWRender::BlendMask_All, false,
                    mAnimQueue.front().mSpeed, (loopStart ? "loop start" : mAnimQueue.front().mStartKey),
                    mAnimQueue.front().mStopKey, mAnimQueue.front().mTime, mAnimQueue.front().mLoopCount,
                    mAnimQueue.front().mLooping);
        }
    }

    void CharacterController::update(float duration)
    {
        if (!mAnimation)
            return;
        MWBase::World* world = MWBase::Environment::get().getWorld();
        MWBase::SoundManager* sndMgr = MWBase::Environment::get().getSoundManager();
        const MWWorld::Class& cls = mPtr.getClass();
        osg::Vec3f movement(0.f, 0.f, 0.f);
        float speed = 0.f;

        updateMagicEffects();

        bool isPlayer = mPtr == MWMechanics::getPlayer();
        bool isFirstPersonPlayer = isPlayer && MWBase::Environment::get().getWorld()->isFirstPerson();
        bool godmode = isPlayer && MWBase::Environment::get().getWorld()->getGodModeState();

        float scale = mPtr.getCellRef().getScale();

        if (!Settings::game().mNormaliseRaceSpeed && cls.isNpc())
        {
            const ESM::NPC* npc = mPtr.get<ESM::NPC>()->mBase;
            const ESM::Race* race = world->getStore().get<ESM::Race>().find(npc->mRace);
            float weight = npc->isMale() ? race->mData.mMaleWeight : race->mData.mFemaleWeight;
            scale *= weight;
        }

        if (cls.isActor() && cls.getCreatureStats(mPtr).wasTeleported())
        {
            mSmoothedSpeed = osg::Vec2f();
            cls.getCreatureStats(mPtr).setTeleported(false);
        }

        if (!cls.isActor())
            updateAnimQueue();
        else if (!cls.getCreatureStats(mPtr).isDead())
        {
            bool onground = world->isOnGround(mPtr);
            bool inwater = world->isSwimming(mPtr);
            bool flying = world->isFlying(mPtr);
            bool solid = world->isActorCollisionEnabled(mPtr);
            // Can't run and sneak while flying (see speed formula in Npc/Creature::getSpeed)
            bool sneak
                = cls.getCreatureStats(mPtr).getStance(MWMechanics::CreatureStats::Stance_Sneak) && !flying && !inwater;
            bool isrunning = cls.getCreatureStats(mPtr).getStance(MWMechanics::CreatureStats::Stance_Run) && !flying;
            CreatureStats& stats = cls.getCreatureStats(mPtr);
            Movement& movementSettings = cls.getMovementSettings(mPtr);
            // Jediwind: the swing direction comes from this frame's movement input,
            // which is cleared below once it has been turned into movement.
            mJediwindMoveInput = osg::Vec2f(movementSettings.mPosition[0], movementSettings.mPosition[1]);
            if (isPlayer && stats.getKnockedDown())
                mJediwindMoveInput = osg::Vec2f(stats.getJediwindCombat().mDownRight, stats.getJediwindCombat().mDownForward);
            // Jediwind duel AI: a leap at the target jumps forward from the ground, saber ready.
            if (mJediwindAiLeap && onground && !inwater && !flying && mJediwindChain
                && mUpperBodyState == UpperBodyState::WeaponEquipped && mJumpState == JumpState_None)
            {
                mJediwindAiLeap = false;
                mJediwindAiLeapAttack = true;
                mJediwindAiLeapWait = 0.f;
                movementSettings.mPosition[1] = 1.f;
                movementSettings.mPosition[2] = 1.f;
                mJediwindMoveInput = osg::Vec2f(0.f, 1.f);
                Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                    << " leaps at its target";
            }
            mJediwindJumpInputBefore = mJediwindJumpInput;
            mJediwindJumpInput = movementSettings.mPosition[2] > 0.f;

            // Force Jump Logic

            bool isMoving
                = (std::abs(movementSettings.mPosition[0]) > .5 || std::abs(movementSettings.mPosition[1]) > .5);
            if (!inwater && !flying)
            {
                // Force Jump
                if (stats.getMovementFlag(MWMechanics::CreatureStats::Flag_ForceJump))
                    movementSettings.mPosition[2] = onground ? 1.f : 0.f;
                // Force Move Jump, only jump if they're otherwise moving
                if (stats.getMovementFlag(MWMechanics::CreatureStats::Flag_ForceMoveJump) && isMoving)
                    movementSettings.mPosition[2] = onground ? 1.f : 0.f;
            }

            osg::Vec3f rot = cls.getRotationVector(mPtr);
            osg::Vec3f vec(movementSettings.asVec3());
            movementSettings.mSpeedFactor = std::min(vec.length(), 1.f);
            vec.normalize();

            const bool smoothMovement = Settings::game().mSmoothMovement;
            if (smoothMovement)
            {
                float angle = mPtr.getRefData().getPosition().rot[2];
                osg::Vec2f targetSpeed
                    = Misc::rotateVec2f(osg::Vec2f(vec.x(), vec.y()), -angle) * movementSettings.mSpeedFactor;
                osg::Vec2f delta = targetSpeed - mSmoothedSpeed;
                float speedDelta = movementSettings.mSpeedFactor - mSmoothedSpeed.length();
                float deltaLen = delta.length();

                float maxDelta;
                if (isFirstPersonPlayer)
                    maxDelta = 1;
                else if (std::abs(speedDelta) < deltaLen / 2)
                    // Turning is smooth for player and less smooth for NPCs (otherwise NPC can miss a path point).
                    maxDelta = duration * (isPlayer ? 1.0f / Settings::game().mSmoothMovementPlayerTurningDelay : 6.f);
                else if (isPlayer && speedDelta < -deltaLen / 2)
                    // As soon as controls are released, mwinput switches player from running to walking.
                    // So stopping should be instant for player, otherwise it causes a small twitch.
                    maxDelta = 1;
                else // In all other cases speeding up and stopping are smooth.
                    maxDelta = duration * 3.f;

                if (deltaLen > maxDelta)
                    delta *= maxDelta / deltaLen;
                mSmoothedSpeed += delta;

                osg::Vec2f newSpeed = Misc::rotateVec2f(mSmoothedSpeed, angle);
                movementSettings.mSpeedFactor = newSpeed.normalize();
                vec.x() = newSpeed.x();
                vec.y() = newSpeed.y();

                const float eps = 0.001f;
                if (movementSettings.mSpeedFactor < eps)
                {
                    movementSettings.mSpeedFactor = 0;
                    vec.x() = 0;
                    vec.y() = 1;
                }
                else if ((vec.y() < 0) != mIsMovingBackward)
                {
                    if (targetSpeed.length() < eps || (movementSettings.mPosition[1] < 0) == mIsMovingBackward)
                        vec.y() = mIsMovingBackward ? -eps : eps;
                }
                vec.normalize();
            }

            float effectiveRotation = rot.z();
            bool canMove = cls.getMaxSpeed(mPtr) > 0;
            const bool turnToMovementDirection = Settings::game().mTurnToMovementDirection;
            const bool isBiped = mPtr.getClass().isBipedal(mPtr);
            if (!isBiped || !turnToMovementDirection || isFirstPersonPlayer)
            {
                movementSettings.mIsStrafing = std::abs(vec.x()) > std::abs(vec.y()) * 2;
                stats.setSideMovementAngle(0);
            }
            else if (canMove)
            {
                float targetMovementAngle
                    = vec.y() >= 0 ? std::atan2(-vec.x(), vec.y()) : std::atan2(vec.x(), -vec.y());
                movementSettings.mIsStrafing = (stats.getDrawState() != MWMechanics::DrawState::Nothing || inwater)
                    && std::abs(targetMovementAngle) > osg::DegreesToRadians(60.0f);
                if (movementSettings.mIsStrafing)
                    targetMovementAngle = 0;
                float delta = targetMovementAngle - stats.getSideMovementAngle();
                float cosDelta = cosf(delta);

                if ((vec.y() < 0) == mIsMovingBackward)
                    movementSettings.mSpeedFactor
                        *= std::min(std::max(cosDelta, 0.f) + 0.3f, 1.f); // slow down when turn
                if (std::abs(delta) < osg::DegreesToRadians(20.0f))
                    mIsMovingBackward = vec.y() < 0;

                float maxDelta = osg::PIf * duration * (2.5f - cosDelta);
                delta = std::clamp(delta, -maxDelta, maxDelta);
                stats.setSideMovementAngle(stats.getSideMovementAngle() + delta);
                effectiveRotation += delta;
            }

            mAnimation->setLegsYawRadians(stats.getSideMovementAngle());
            if (stats.getDrawState() == MWMechanics::DrawState::Nothing || inwater)
                mAnimation->setUpperBodyYawRadians(stats.getSideMovementAngle() / 2);
            else
                mAnimation->setUpperBodyYawRadians(stats.getSideMovementAngle() / 4);
            if (smoothMovement && !isPlayer && !inwater)
                mAnimation->setUpperBodyYawRadians(mAnimation->getUpperBodyYawRadians() + mAnimation->getHeadYaw() / 2);

            speed = cls.getCurrentSpeed(mPtr);
            vec.x() *= speed;
            vec.y() *= speed;

            if (isKnockedOut() || isKnockedDown() || isRecovery() || isScriptedAnimPlaying())
                vec = osg::Vec3f();

            CharacterState movestate = CharState_None;
            CharacterState idlestate = CharState_None;
            JumpingState jumpstate = JumpState_None;

            const MWWorld::Store<ESM::GameSetting>& gmst = world->getStore().get<ESM::GameSetting>();
            if (vec.x() != 0.f || vec.y() != 0.f)
            {
                // advance athletics
                if (isPlayer)
                {
                    if (inwater)
                    {
                        mSecondsOfSwimming += duration;
                        while (mSecondsOfSwimming > 1)
                        {
                            cls.skillUsageSucceeded(mPtr, ESM::Skill::Athletics, ESM::Skill::Athletics_SwimOneSecond);
                            mSecondsOfSwimming -= 1;
                        }
                    }
                    else if (isrunning && !sneak)
                    {
                        mSecondsOfRunning += duration;
                        while (mSecondsOfRunning > 1)
                        {
                            cls.skillUsageSucceeded(mPtr, ESM::Skill::Athletics, ESM::Skill::Athletics_RunOneSecond);
                            mSecondsOfRunning -= 1;
                        }
                    }
                }

                if (!godmode)
                {
                    // reduce fatigue
                    float fatigueLoss = 0.f;
                    static const float fFatigueRunBase = gmst.find("fFatigueRunBase")->mValue.getFloat();
                    static const float fFatigueRunMult = gmst.find("fFatigueRunMult")->mValue.getFloat();
                    static const float fFatigueSwimWalkBase = gmst.find("fFatigueSwimWalkBase")->mValue.getFloat();
                    static const float fFatigueSwimRunBase = gmst.find("fFatigueSwimRunBase")->mValue.getFloat();
                    static const float fFatigueSwimWalkMult = gmst.find("fFatigueSwimWalkMult")->mValue.getFloat();
                    static const float fFatigueSwimRunMult = gmst.find("fFatigueSwimRunMult")->mValue.getFloat();
                    static const float fFatigueSneakBase = gmst.find("fFatigueSneakBase")->mValue.getFloat();
                    static const float fFatigueSneakMult = gmst.find("fFatigueSneakMult")->mValue.getFloat();

                    if (cls.getEncumbrance(mPtr) <= cls.getCapacity(mPtr))
                    {
                        const float encumbrance = cls.getNormalizedEncumbrance(mPtr);
                        if (sneak)
                            fatigueLoss = fFatigueSneakBase + encumbrance * fFatigueSneakMult;
                        else
                        {
                            if (inwater)
                            {
                                if (!isrunning)
                                    fatigueLoss = fFatigueSwimWalkBase + encumbrance * fFatigueSwimWalkMult;
                                else
                                    fatigueLoss = fFatigueSwimRunBase + encumbrance * fFatigueSwimRunMult;
                            }
                            else if (isrunning)
                                fatigueLoss = fFatigueRunBase + encumbrance * fFatigueRunMult;
                        }
                    }
                    fatigueLoss *= duration;
                    fatigueLoss *= movementSettings.mSpeedFactor;
                    DynamicStat<float> fatigue = cls.getCreatureStats(mPtr).getFatigue();
                    fatigue.setCurrent(fatigue.getCurrent() - fatigueLoss, fatigue.getCurrent() < 0);
                    cls.getCreatureStats(mPtr).setFatigue(fatigue);
                }
            }

            bool wasInJump = mInJump;
            mInJump = false;
            const float jumpHeight = cls.getJump(mPtr);
            if (jumpHeight <= 0.f || sneak || inwater || flying || !solid)
            {
                vec.z() = 0.f;
                // Following code might assign some vertical movement regardless, need to reset this manually
                // This is used for jumping detection
                movementSettings.mPosition[2] = 0;
            }

            if (!inwater && !flying && solid)
            {
                // In the air (either getting up —ascending part of jump— or falling).
                if (!onground)
                {
                    mInJump = true;
                    jumpstate = JumpState_InAir;

                    static const float fJumpMoveBase = gmst.find("fJumpMoveBase")->mValue.getFloat();
                    static const float fJumpMoveMult = gmst.find("fJumpMoveMult")->mValue.getFloat();
                    float factor = fJumpMoveBase
                        + fJumpMoveMult * jediwindDuelAgility(mPtr, mPtr.getClass().getSkill(mPtr, ESM::Skill::Acrobatics))
                            / 100.f;
                    factor = std::min(1.f, factor);
                    vec.x() *= factor;
                    vec.y() *= factor;
                    vec.z() = 0.0f;
                }
                // Started a jump.
                else if (mJumpState != JumpState_InAir && vec.z() > 0.f)
                {
                    mInJump = true;
                    if (vec.x() == 0 && vec.y() == 0)
                        vec.z() = jumpHeight;
                    else
                    {
                        osg::Vec3f lat(vec.x(), vec.y(), 0.0f);
                        lat.normalize();
                        vec = osg::Vec3f(lat.x(), lat.y(), 1.0f) * jumpHeight * 0.707f;
                    }
                }
            }

            if (!mInJump)
            {
                if (mJumpState == JumpState_InAir && !flying && solid && wasInJump)
                {
                    float height = cls.getCreatureStats(mPtr).land(isPlayer);
                    // Jediwind: up a wall or by the Force, only what lies below the take-off counts as a fall.
                    if (std::exchange(mJediwindSafeFall, false))
                        height = std::min(
                            height, std::max(0.f, mJediwindGroundHeight - mPtr.getRefData().getPosition().pos[2]));
                    float healthLost = 0.f;
                    if (!inwater)
                        healthLost = getFallDamage(mPtr, height);

                    if (healthLost > 0.0f)
                    {
                        const float fatigueTerm = cls.getCreatureStats(mPtr).getFatigueTerm();

                        // inflict fall damages
                        if (!godmode)
                        {
                            DynamicStat<float> health = cls.getCreatureStats(mPtr).getHealth();
                            float realHealthLost = healthLost * (1.0f - 0.25f * fatigueTerm);
                            health.setCurrent(health.getCurrent() - realHealthLost);
                            cls.getCreatureStats(mPtr).setHealth(health);
                            sndMgr->playSound3D(mPtr, ESM::RefId::stringRefId("Health Damage"), 1.0f, 1.0f);
                            if (isPlayer)
                                MWBase::Environment::get().getWindowManager()->activateHitOverlay();
                        }

                        const float acrobaticsSkill = jediwindDuelAgility(mPtr, cls.getSkill(mPtr, ESM::Skill::Acrobatics));
                        if (healthLost > (acrobaticsSkill * fatigueTerm))
                        {
                            if (!godmode)
                                cls.getCreatureStats(mPtr).setKnockedDown(true);
                        }
                        else
                        {
                            // report acrobatics progression
                            if (isPlayer)
                                cls.skillUsageSucceeded(mPtr, ESM::Skill::Acrobatics, ESM::Skill::Acrobatics_Fall);
                        }
                    }

                    if (mPtr.getClass().isNpc())
                    {
                        std::string_view sound;
                        osg::Vec3f pos(mPtr.getRefData().getPosition().asVec3());
                        if (world->isUnderwater(mPtr.getCell(), pos) || world->isWalkingOnWater(mPtr))
                            sound = "DefaultLandWater";
                        else if (onground)
                            sound = "DefaultLand";

                        if (!sound.empty())
                            sndMgr->playSound3D(mPtr, ESM::RefId::stringRefId(sound), 1.f, 1.f, MWSound::Type::Foot,
                                MWSound::PlayMode::NoPlayerLocal);
                    }
                }

                if (mAnimation->isPlaying(mCurrentJump))
                    jumpstate = JumpState_Landing;

                vec.z() = 0.0f;

                if (movementSettings.mIsStrafing)
                {
                    if (vec.x() > 0.0f)
                        movestate = (inwater ? (isrunning ? CharState_SwimRunRight : CharState_SwimWalkRight)
                                             : (sneak ? CharState_SneakRight
                                                      : (isrunning ? CharState_RunRight : CharState_WalkRight)));
                    else if (vec.x() < 0.0f)
                        movestate = (inwater
                                ? (isrunning ? CharState_SwimRunLeft : CharState_SwimWalkLeft)
                                : (sneak ? CharState_SneakLeft : (isrunning ? CharState_RunLeft : CharState_WalkLeft)));
                }
                else if (vec.length2() > 0.0f)
                {
                    if (vec.y() >= 0.0f)
                        movestate = (inwater ? (isrunning ? CharState_SwimRunForward : CharState_SwimWalkForward)
                                             : (sneak ? CharState_SneakForward
                                                      : (isrunning ? CharState_RunForward : CharState_WalkForward)));
                    else
                        movestate = (inwater
                                ? (isrunning ? CharState_SwimRunBack : CharState_SwimWalkBack)
                                : (sneak ? CharState_SneakBack : (isrunning ? CharState_RunBack : CharState_WalkBack)));
                }
                else
                {
                    // It seems only bipedal actors use turning animations.
                    // Also do not use turning animations in the first-person view and when sneaking.
                    if (!sneak && !isFirstPersonPlayer && isBiped)
                    {
                        if (effectiveRotation > 0.f)
                            movestate = inwater ? CharState_SwimTurnRight : CharState_TurnRight;
                        else if (effectiveRotation < 0.f)
                            movestate = inwater ? CharState_SwimTurnLeft : CharState_TurnLeft;
                    }
                }
            }

            if (turnToMovementDirection && !isFirstPersonPlayer && isBiped
                && (movestate == CharState_SwimRunForward || movestate == CharState_SwimWalkForward
                    || movestate == CharState_SwimRunBack || movestate == CharState_SwimWalkBack))
            {
                float swimmingPitch = mAnimation->getBodyPitchRadians();
                float targetSwimmingPitch = -mPtr.getRefData().getPosition().rot[0];
                float maxSwimPitchDelta = 3.0f * duration;
                swimmingPitch += std::clamp(targetSwimmingPitch - swimmingPitch, -maxSwimPitchDelta, maxSwimPitchDelta);
                mAnimation->setBodyPitchRadians(swimmingPitch);
            }
            else
                mAnimation->setBodyPitchRadians(0);

            if (inwater && isPlayer && !isFirstPersonPlayer && Settings::game().mSwimUpwardCorrection)
            {
                const float swimUpwardCoef = Settings::game().mSwimUpwardCoef;
                vec.z() = std::abs(vec.y()) * swimUpwardCoef;
                vec.y() *= std::sqrt(1.0f - swimUpwardCoef * swimUpwardCoef);
            }

            if (isBiped)
            {
                if (mTurnAnimationThreshold > 0)
                    mTurnAnimationThreshold -= duration;

                if (movestate == CharState_TurnRight || movestate == CharState_TurnLeft
                    || movestate == CharState_SwimTurnRight || movestate == CharState_SwimTurnLeft)
                {
                    mTurnAnimationThreshold = 0.05f;
                }
                else if (movestate == CharState_None && isTurning() && mTurnAnimationThreshold > 0)
                {
                    movestate = mMovementState;
                }
            }

            if (movestate != CharState_None)
            {
                clearAnimQueue();
                jumpstate = JumpState_None;
            }

            updateAnimQueue();
            if (!mAnimQueue.empty())
                idlestate = CharState_SpecialIdle;
            else if (sneak && !mInJump)
                idlestate = CharState_IdleSneak;
            else
                idlestate = CharState_Idle;

            if (inwater)
                idlestate = CharState_IdleSwim;

            if (!mSkipAnim)
            {
                refreshCurrentAnims(idlestate, movestate, jumpstate, updateWeaponState(duration));
                updateIdleStormState(inwater);
            }

            if (isTurning())
            {
                if (duration > 0)
                {
                    float turnSpeed = std::min(1.5f, std::abs(rot.z()) / duration / static_cast<float>(osg::PI));
                    mAnimation->adjustSpeedMult(mCurrentMovement, turnSpeed);
                }
            }
            else if (mMovementState != CharState_None && mAdjustMovementAnimSpeed)
            {
                // Vanilla caps the played animation speed.
                const float maxSpeedMult = 10.f;
                const float speedMult = speed / mMovementAnimSpeed;
                mAnimation->adjustSpeedMult(mCurrentMovement, std::min(maxSpeedMult, speedMult));
                // Make sure the actual speed is the "expected" speed even though the animation is slower
                if (isMovementAnimationControlled())
                    scale *= std::max(1.f, speedMult / maxSpeedMult);
            }

            // Jediwind: on a wall, and in the long jump, the actor faces the way the move has it.
            if (mJediwindFacing)
            {
                constexpr float turnSpeed = 12.f; // radians per second
                rot.z() = std::clamp(
                    static_cast<float>(Misc::normalizeAngle(*mJediwindFacing - mPtr.getRefData().getPosition().rot[2])),
                    -turnSpeed * duration, turnSpeed * duration);
            }

            if (!mSkipAnim)
            {
                if (!isKnockedDown() && !isKnockedOut())
                {
                    if (rot != osg::Vec3f())
                        world->rotateObject(mPtr, rot, true);
                }
                else // avoid z-rotating for knockdown
                {
                    if (rot.x() != 0 && rot.y() != 0)
                    {
                        rot.z() = 0.0f;
                        world->rotateObject(mPtr, rot, true);
                    }
                }

                updateHeadTracking(duration);
            }

            movement = vec;
            mJediwindTravel = osg::Vec2f(vec.x(), vec.y());
            movementSettings.mPosition[0] = movementSettings.mPosition[1] = 0;

            // Can't reset jump state (mPosition[2]) here in full; we don't know for sure whether the PhysicsSystem will
            // actually handle it in this frame due to the fixed minimum timestep used for the physics update. It will
            // be reset in PhysicsSystem::move once the jump is handled.
            if (movement.z() == 0.f)
                movementSettings.mPosition[2] = 0;
        }
        else if (cls.getCreatureStats(mPtr).isDead())
        {
            // initial start of death animation for actors that started the game as dead
            // not done in constructor since we need to give scripts a chance to set the mSkipAnim flag
            if (!mSkipAnim && mDeathState != CharState_None && mCurrentDeath.empty())
            {
                // Fast-forward death animation to end for persisting corpses or corpses after end of death animation
                if (cls.isPersistent(mPtr) || cls.getCreatureStats(mPtr).isDeathAnimationFinished())
                    playDeath(1.f, mDeathState);
            }
        }

        osg::Vec3f movementFromAnimation
            = mAnimation->runAnimation(mSkipAnim && !isScriptedAnimPlaying() ? 0.f : duration);

        if (mPtr.getClass().isActor() && !isScriptedAnimPlaying())
        {
            if (isMovementAnimationControlled())
            {
                if (duration != 0.f && movementFromAnimation != osg::Vec3f())
                {
                    movementFromAnimation /= duration;

                    // Ensure we're moving in the right general direction.
                    // In vanilla, all horizontal movement is taken from animations, even when moving diagonally (which
                    // doesn't have a corresponding animation). So to achieve diagonal movement, we have to rotate the
                    // movement taken from the animation to the intended direction.
                    //
                    // Note that while a complete movement animation cycle will have a well defined direction, no
                    // individual frame will, and therefore we have to determine the direction based on the currently
                    // playing cycle instead.
                    if (speed > 0.f)
                    {
                        float animMovementAngle = getAnimationMovementDirection();
                        float targetMovementAngle = std::atan2(-movement.x(), movement.y());
                        float diff = targetMovementAngle - animMovementAngle;
                        movementFromAnimation = osg::Quat(diff, osg::Vec3f(0, 0, 1)) * movementFromAnimation;
                    }

                    movement = movementFromAnimation;
                }
                else
                {
                    movement = osg::Vec3f();
                }
            }
            else if (mSkipAnim)
            {
                movement = osg::Vec3f();
            }

            if (mFloatToSurface && world->isSwimming(mPtr))
            {
                if (cls.getCreatureStats(mPtr).isDead()
                    || (!godmode
                        && cls.getCreatureStats(mPtr)
                                .getMagicEffects()
                                .getOrDefault(ESM::MagicEffect::Paralyze)
                                .getModifier()
                            > 0))
                {
                    movement.z() = 1.0;
                }
            }

            // Jediwind: a saber lock holds both fighters in place; a lunge carries the attacker forward; a kick steps in.
            const MWMechanics::JediwindCombatState* jediwindState
                = cls.isActor() ? &cls.getCreatureStats(mPtr).getJediwindCombat() : nullptr;
            if (mJediwindLocked || mJediwindGripped || mJediwindResisting)
            {
                // Held in a lock or a grip, or holding against a push. A lock settles the
                // two at the distance where their blades cross (MWMechanics::Actors).
                movement.x() = 0.f;
                movement.y() = mJediwindLocked ? mJediwindLockSlide : 0.f;
            }
            else if (jediwindState != nullptr && jediwindState->mShoveTime > 0.f)
            {
                // Pushed or pulled by the Force: slide in the world direction given.
                const float yaw = mPtr.getRefData().getPosition().rot[2];
                const osg::Vec2f shove(jediwindState->mShoveX, jediwindState->mShoveY);
                movement.x() = shove * osg::Vec2f(std::cos(yaw), -std::sin(yaw));
                movement.y() = shove * osg::Vec2f(std::sin(yaw), std::cos(yaw));
            }
            else if (mJediwindForcePower == Jediwind::Combat::ForcePower::Jump)
            {
                // A Force jump flies the jumper, as a wall move does (pitch undone).
                const Jediwind::Combat::WallVelocity& v = mJediwindForceJumpVelocity;
                const float pitch = mPtr.getRefData().getPosition().rot[0];
                movement = osg::Quat(-pitch, osg::Vec3f(-1.f, 0.f, 0.f)) * osg::Vec3f(v.mRight, v.mForward, v.mUp);
            }
            else if (const float lunge = Jediwind::Combat::specialForwardSpeed(
                         mJediwindChain ? mJediwindChain->getStyle() : Jediwind::Combat::SaberStyle::None,
                         mJediwindSpecial, mJediwindSpecialTime);
                     lunge > 0.f)
            {
                movement.x() = 0.f;
                movement.y() = lunge;
            }
            else if (mJediwindSpecial == Jediwind::Combat::SpecialMove::Kick && !mJediwindKickDone
                && mJediwindKickStep.length2() > 0.f)
            {
                // A kick steps in at an enemy just out of reach.
                movement.x() = mJediwindKickStep.x();
                movement.y() = mJediwindKickStep.y();
            }
            else if (mJediwindDownPhase != JediwindDownPhase::None)
            {
                // Knocked down: no sliding about, except a rolling get-up.
                osg::Vec2f roll;
                if (mJediwindDownPhase == JediwindDownPhase::GettingUp
                    && mJediwindGetUp.mRoll != Jediwind::Combat::Direction::Up
                    && mJediwindDownTime < Jediwind::Combat::sGetUpRollMoveTime)
                    roll = jediwindLocalDirection(mJediwindGetUp.mRoll) * Jediwind::Combat::sGetUpRollSpeed;
                movement.x() = roll.x();
                movement.y() = roll.y();
            }
            else if (mJediwindReaction == JediwindReaction::Death)
            {
                // A Jedi Academy death has its own travel in the pose: Morrowind's death,
                // which runs unseen under it, must not carry the body along the ground.
                movement.x() = 0.f;
                movement.y() = 0.f;
                if (mAnimation->isJediAcademyRagdollAlone())
                {
                    // A body that moves by itself takes its actor along: it is searched,
                    // seen and saved where it lies.
                    const osg::Vec3f position = mPtr.getRefData().getPosition().asVec3();
                    osg::Vec3f off = jediwindBodyPosition(mPtr) - position;
                    const float height = off.z() - 10.f; // a pelvis lying on the ground
                    off.z() = 0.f;
                    // It goes straight there: walking, it would be stopped by what the body
                    // flew over. Its own weight keeps it on the ground.
                    if (std::abs(height) > 30.f)
                        off.z() = height;
                    if (off.length2() > 5.f * 5.f)
                    {
                        osg::Vec3f follow = off * std::min(1.f, 8.f * duration);
                        constexpr float most = 60.f;
                        if (const float length = follow.length(); length > most)
                            follow *= most / length;
                        world->moveObjectBy(mPtr, follow, false);
                    }
                }
            }
            else if (mJediwindRoll != Jediwind::Combat::Direction::Up)
            {
                // A roll or cartwheel travels for most of its length.
                const float rollTime = mJediwindHop ? Jediwind::Combat::sHopMoveTime : Jediwind::Combat::sRollMoveTime;
                const float rollSpeed = mJediwindHop ? Jediwind::Combat::sHopSpeed : Jediwind::Combat::sRollSpeed;
                const osg::Vec2f roll
                    = mJediwindRollTime < rollTime ? jediwindLocalDirection(mJediwindRoll) * rollSpeed : osg::Vec2f();
                movement.x() = roll.x();
                movement.y() = roll.y();
            }
            else if (mJediwindWall != Jediwind::Combat::WallMove::None)
            {
                // A wall move flies the actor: the physics turn a flying actor's
                // movement by its pitch as well as its heading, so undo the pitch.
                const Jediwind::Combat::WallVelocity v
                    = Jediwind::Combat::wallMoveVelocity(mJediwindWall, mJediwindWallTime);
                const float pitch = mPtr.getRefData().getPosition().rot[0];
                movement = osg::Quat(-pitch, osg::Vec3f(-1.f, 0.f, 0.f)) * osg::Vec3f(v.mRight, v.mForward, v.mUp);
            }
            else if (mJediwindNoControl > 0.f)
            {
                // Sprung off a wall: the spring carries the actor, not its legs.
                movement.x() = 0.f;
                movement.y() = 0.f;
            }
            movement.x() *= scale;
            movement.y() *= scale;
            world->queueMovement(mPtr, movement);
        }

        updateJediwindMovement(speed, duration);
        mSkipAnim = false;

        updateJediwindCombat(duration);

        mAnimation->enableHeadAnimation(cls.isActor() && !cls.getCreatureStats(mPtr).isDead());
    }

    void CharacterController::persistAnimationState() const
    {
        ESM::AnimationState& state = mPtr.getRefData().getAnimationState();

        state.mScriptedAnims.clear();
        for (AnimationQueue::const_iterator iter = mAnimQueue.begin(); iter != mAnimQueue.end(); ++iter)
        {
            // TODO: Probably want to presist lua animations too
            if (!iter->mScripted)
                continue;

            ESM::AnimationState::ScriptedAnimation anim;
            anim.mGroup = iter->mGroup;

            if (iter == mAnimQueue.begin() && mAnimation)
            {
                float complete;
                uint32_t loopcount;
                mAnimation->getInfo(anim.mGroup, &complete, nullptr, &loopcount);
                anim.mTime = complete;
                anim.mLoopCount = loopcount;
            }
            else
            {
                anim.mLoopCount = iter->mLoopCount;
                anim.mTime = 0.f;
            }

            state.mScriptedAnims.push_back(std::move(anim));
        }
    }

    void CharacterController::unpersistAnimationState()
    {
        const ESM::AnimationState& state = mPtr.getRefData().getAnimationState();

        if (!state.mScriptedAnims.empty())
        {
            clearAnimQueue();
            for (const ESM::AnimationState::ScriptedAnimation& animation : state.mScriptedAnims)
            {
                AnimationQueueEntry entry;
                entry.mGroup = animation.mGroup;
                entry.mLoopCount = static_cast<uint32_t>(
                    std::min<uint64_t>(animation.mLoopCount, std::numeric_limits<uint32_t>::max()));
                entry.mLooping = mAnimation->isLoopingAnimation(entry.mGroup);
                entry.mScripted = true;
                entry.mStartKey = "start";
                entry.mStopKey = "stop";
                entry.mSpeed = 1.f;
                entry.mTime = animation.mTime;
                if (animation.mAbsolute)
                {
                    float start = mAnimation->getTextKeyTime(animation.mGroup + ": start");
                    float stop = mAnimation->getTextKeyTime(animation.mGroup + ": stop");
                    float time = std::clamp(animation.mTime, start, stop);
                    entry.mTime = (time - start) / (stop - start);
                }

                mAnimQueue.push_back(std::move(entry));
            }

            playAnimQueue();
        }
    }

    void CharacterController::playBlendedAnimation(const std::string& groupname, const MWRender::AnimPriority& priority,
        int blendMask, bool autodisable, float speedmult, std::string_view start, std::string_view stop,
        float startpoint, uint32_t loops, bool loopfallback) const
    {
        if (mLuaAnimations)
            MWBase::Environment::get().getLuaManager()->playAnimation(mPtr, groupname, priority, blendMask, autodisable,
                speedmult, start, stop, startpoint, loops, loopfallback);
        else
            mAnimation->play(
                groupname, priority, blendMask, autodisable, speedmult, start, stop, startpoint, loops, loopfallback);
    }

    bool CharacterController::playGroup(std::string_view groupname, int mode, uint32_t count, bool scripted)
    {
        if (!mAnimation || !mAnimation->hasAnimation(groupname))
            return false;

        // We should not interrupt scripted animations with non-scripted ones
        if (isScriptedAnimPlaying() && !scripted)
            return true;

        bool looping = mAnimation->isLoopingAnimation(groupname);

        // If this animation is a looped animation that is already playing
        // and has not yet reached the end of the loop, allow it to continue animating with its existing loop count
        // and remove any other animations that were queued.
        // This emulates observed behavior from the original allows the script "OutsideBanner" to animate banners
        // correctly.
        if (!mAnimQueue.empty() && mAnimQueue.front().mGroup == groupname && looping
            && mAnimation->isPlaying(groupname))
        {
            float endOfLoop = mAnimation->getTextKeyTime(mAnimQueue.front().mGroup + ": loop stop");

            if (endOfLoop < 0) // if no Loop Stop key was found, use the Stop key
                endOfLoop = mAnimation->getTextKeyTime(mAnimQueue.front().mGroup + ": stop");

            if (endOfLoop > 0 && (mAnimation->getCurrentTime(mAnimQueue.front().mGroup) < endOfLoop))
            {
                mAnimQueue.resize(1);
                return true;
            }
        }

        // The loop count in vanilla is weird.
        // if played with a count of 0, all objects play exactly once from start to stop.
        // But if the count is x > 0, actors and non-actors behave differently. actors will loop
        // exactly x times, while non-actors will loop x+1 instead.
        if (mPtr.getClass().isActor() && count > 0)
            count--;

        AnimationQueueEntry entry;
        entry.mGroup = groupname;
        entry.mLoopCount = count;
        entry.mTime = 0.f;
        // "PlayGroup idle" is a special case, used to remove to stop scripted animations playing
        entry.mScripted = (scripted && groupname != "idle");
        entry.mLooping = looping;
        entry.mSpeed = 1.f;
        entry.mStartKey = ((mode == 2) ? "loop start" : "start");
        entry.mStopKey = "stop";

        bool playImmediately = false;

        if (mode != 0 || mAnimQueue.empty() || !isAnimPlaying(mAnimQueue.front().mGroup))
        {
            clearAnimQueue(scripted);

            playImmediately = true;
        }
        else
        {
            mAnimQueue.resize(1);
        }

        mAnimQueue.push_back(std::move(entry));

        if (playImmediately)
            playAnimQueue(mode == 2);

        return true;
    }

    bool CharacterController::playGroupLua(std::string_view groupname, float speed, std::string_view startKey,
        std::string_view stopKey, uint32_t loops, bool forceLoop)
    {
        // Note: In mwscript, "idle" is a special case used to clear the anim queue.
        // In lua we offer an explicit clear method instead so this method does not treat "idle" special.

        if (!mAnimation || !mAnimation->hasAnimation(groupname))
            return false;

        AnimationQueueEntry entry;
        entry.mGroup = groupname;
        // Note: MWScript gives one less loop to actors than non-actors.
        // But this is the Lua version. We don't need to reproduce this weirdness here.
        entry.mLoopCount = loops;
        entry.mStartKey = startKey;
        entry.mStopKey = stopKey;
        entry.mLooping = mAnimation->isLoopingAnimation(groupname) || forceLoop;
        entry.mScripted = true;
        entry.mSpeed = speed;
        entry.mTime = 0;

        if (mAnimQueue.size() > 1)
            mAnimQueue.resize(1);
        mAnimQueue.push_back(std::move(entry));

        if (mAnimQueue.size() == 1)
            playAnimQueue();

        return true;
    }

    void CharacterController::enableLuaAnimations(bool enable)
    {
        mLuaAnimations = enable;
    }

    void CharacterController::skipAnim()
    {
        mSkipAnim = true;
    }

    bool CharacterController::isScriptedAnimPlaying() const
    {
        // If the front of the anim queue is scripted, morrowind treats it as if it's
        // still playing even if it's actually done.
        if (!mAnimQueue.empty())
            return mAnimQueue.front().mScripted;

        return false;
    }

    bool CharacterController::isAnimPlaying(std::string_view groupName) const
    {
        if (mAnimation == nullptr)
            return false;
        return mAnimation->isPlaying(groupName);
    }

    bool CharacterController::isMovementAnimationControlled() const
    {
        if (mHitState != CharState_None || mDeathState != CharState_None)
            return true;

        if (Settings::game().mPlayerMovementIgnoresAnimation && mPtr == getPlayer())
            return false;

        if (mInJump)
            return false;

        bool movementAnimationControlled = mIdleState != CharState_None;
        if (mMovementState != CharState_None)
            movementAnimationControlled = mMovementAnimationHasMovement;
        return movementAnimationControlled;
    }

    void CharacterController::clearAnimQueue(bool clearScriptedAnims)
    {
        // Do not interrupt scripted animations, if we want to keep them
        if (mAnimation && (!isScriptedAnimPlaying() || clearScriptedAnims) && !mAnimQueue.empty())
            mAnimation->disable(mAnimQueue.front().mGroup);

        if (clearScriptedAnims)
        {
            if (mAnimation)
                mAnimation->setPlayScriptedOnly(false);
            mAnimQueue.clear();
            return;
        }

        std::erase_if(mAnimQueue, [](const AnimationQueueEntry& entry) { return !entry.mScripted; });
    }

    void CharacterController::forceStateUpdate()
    {
        if (!mAnimation)
            return;
        clearAnimQueue();

        // Make sure we canceled the current attack or spellcasting,
        // because we disabled attack animations anyway.
        mCanCast = false;
        mCastingScriptedSpell = false;
        setAttackingOrSpell(false);
        if (mUpperBodyState != UpperBodyState::None)
            mUpperBodyState = UpperBodyState::WeaponEquipped;

        refreshCurrentAnims(mIdleState, mMovementState, mJumpState, true);

        if (mDeathState != CharState_None)
        {
            playRandomDeath();
        }

        updateAnimQueue();

        mAnimation->runAnimation(0.f);
    }

    CharacterController::KillResult CharacterController::kill()
    {
        if (mDeathState == CharState_None)
        {
            playRandomDeath();
            resetCurrentIdleState();
            return Result_DeathAnimStarted;
        }

        MWMechanics::CreatureStats& cStats = mPtr.getClass().getCreatureStats(mPtr);
        if (isAnimPlaying(mCurrentDeath))
            return Result_DeathAnimPlaying;
        if (!cStats.isDeathAnimationFinished())
        {
            cStats.setDeathAnimationFinished(true);
            return Result_DeathAnimJustFinished;
        }
        return Result_DeathAnimFinished;
    }

    void CharacterController::resurrect()
    {
        if (mDeathState == CharState_None)
            return;

        resetCurrentDeathState();
        mWeaponType = ESM::Weapon::None;
    }

    void CharacterController::updateContinuousVfx() const
    {
        // Keeping track of when to stop a continuous VFX seems to be very difficult to do inside the spells code,
        // as it's extremely spread out (ActiveSpells, Spells, InventoryStore effects, etc...) so we do it here.

        // Stop any effects that are no longer active
        std::vector<std::string_view> effects = mAnimation->getLoopingEffects();

        for (std::string_view effectStr : effects)
        {
            auto effectId = ESM::RefId::deserializeText(effectStr);

            if (MWBase::Environment::get().getESMStore()->get<ESM::MagicEffect>().search(effectId)
                && (mPtr.getClass().getCreatureStats(mPtr).isDeathAnimationFinished()
                    || mPtr.getClass()
                            .getCreatureStats(mPtr)
                            .getMagicEffects()
                            .getOrDefault(MWMechanics::EffectKey(effectId))
                            .getMagnitude()
                        <= 0))
                mAnimation->removeEffect(effectStr);
        }
    }

    void CharacterController::updateMagicEffects() const
    {
        if (!mPtr.getClass().isActor())
            return;

        float light = mPtr.getClass()
                          .getCreatureStats(mPtr)
                          .getMagicEffects()
                          .getOrDefault(ESM::MagicEffect::Light)
                          .getMagnitude();
        mAnimation->setLightEffect(light);

        // If you're dead you don't care about whether you've started/stopped being a vampire or not
        if (mPtr.getClass().getCreatureStats(mPtr).isDead())
            return;

        bool vampire = mPtr.getClass()
                           .getCreatureStats(mPtr)
                           .getMagicEffects()
                           .getOrDefault(ESM::MagicEffect::Vampirism)
                           .getMagnitude()
            > 0.0f;
        mAnimation->setVampire(vampire);
    }

    void CharacterController::setVisibility(float visibility) const
    {
        if (!mAnimation)
            return;
        // We should take actor's invisibility in account
        if (mPtr.getClass().isActor())
        {
            float alpha = 1.f;
            if (mPtr.getClass()
                    .getCreatureStats(mPtr)
                    .getMagicEffects()
                    .getOrDefault(ESM::MagicEffect::Invisibility)
                    .getModifier()) // Ignore base magnitude (see bug #3555).
            {
                if (mPtr == getPlayer())
                    alpha = 0.25f;
                else
                    alpha = 0.05f;
            }
            float chameleon = mPtr.getClass()
                                  .getCreatureStats(mPtr)
                                  .getMagicEffects()
                                  .getOrDefault(ESM::MagicEffect::Chameleon)
                                  .getMagnitude();
            if (chameleon)
            {
                alpha *= std::clamp(1.f - chameleon / 100.f, 0.25f, 0.75f);
            }

            visibility = std::min(visibility, alpha);
        }

        // TODO: implement a dithering shader rather than just change object transparency.
        mAnimation->setAlpha(visibility);
    }

    std::string_view CharacterController::getMovementBasedAttackType() const
    {
        float* move = mPtr.getClass().getMovementSettings(mPtr).mPosition;
        if (std::abs(move[1]) > std::abs(move[0]) + 0.2f) // forward-backward
            return "thrust";
        if (std::abs(move[0]) > std::abs(move[1]) + 0.2f) // sideway
            return "slash";
        return "chop";
    }

    bool CharacterController::isRandomAttackAnimation(std::string_view group)
    {
        return (group == "attack1" || group == "swimattack1" || group == "attack2" || group == "swimattack2"
            || group == "attack3" || group == "swimattack3");
    }

    bool CharacterController::isAttackPreparing() const
    {
        return mUpperBodyState == UpperBodyState::AttackWindUp;
    }

    bool CharacterController::isCastingSpell() const
    {
        return mCastingScriptedSpell || mUpperBodyState == UpperBodyState::Casting;
    }

    bool CharacterController::isReadyToBlock() const
    {
        return mAnimation && updateCarriedLeftVisible(mWeaponType);
    }

    bool CharacterController::isKnockedDown() const
    {
        return mHitState == CharState_KnockDown || mHitState == CharState_SwimKnockDown;
    }

    bool CharacterController::isKnockedOut() const
    {
        return mHitState == CharState_KnockOut || mHitState == CharState_SwimKnockOut;
    }

    bool CharacterController::isTurning() const
    {
        return mMovementState == CharState_TurnLeft || mMovementState == CharState_TurnRight
            || mMovementState == CharState_SwimTurnLeft || mMovementState == CharState_SwimTurnRight;
    }

    bool CharacterController::isRecovery() const
    {
        return mHitState == CharState_Hit || mHitState == CharState_SwimHit;
    }

    bool CharacterController::isAttackingOrSpell() const
    {
        return mUpperBodyState != UpperBodyState::None && mUpperBodyState != UpperBodyState::WeaponEquipped;
    }

    bool CharacterController::isSneaking() const
    {
        return mIdleState == CharState_IdleSneak || mMovementState == CharState_SneakForward
            || mMovementState == CharState_SneakBack || mMovementState == CharState_SneakLeft
            || mMovementState == CharState_SneakRight;
    }

    bool CharacterController::isRunning() const
    {
        return mMovementState == CharState_RunForward || mMovementState == CharState_RunBack
            || mMovementState == CharState_RunLeft || mMovementState == CharState_RunRight
            || mMovementState == CharState_SwimRunForward || mMovementState == CharState_SwimRunBack
            || mMovementState == CharState_SwimRunLeft || mMovementState == CharState_SwimRunRight;
    }

    void CharacterController::setAttackingOrSpell(bool attackingOrSpell) const
    {
        mPtr.getClass().getCreatureStats(mPtr).setAttackingOrSpell(attackingOrSpell);
    }

    void CharacterController::castSpell(const ESM::RefId& spellId, bool scriptedSpell)
    {
        setAttackingOrSpell(true);
        mCastingScriptedSpell = scriptedSpell;
        ActionSpell action = ActionSpell(spellId);
        action.prepare(mPtr);
    }

    void CharacterController::setAIAttackType(std::string_view attackType)
    {
        mAttackType = attackType;
    }

    std::string_view CharacterController::getRandomAttackType()
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        float random = Misc::Rng::rollProbability(world->getPrng());
        if (random >= 2 / 3.f)
            return "thrust";
        if (random >= 1 / 3.f)
            return "slash";
        return "chop";
    }

    bool CharacterController::readyToPrepareAttack() const
    {
        return (mHitState == CharState_None || mHitState == CharState_Block)
            && mUpperBodyState <= UpperBodyState::WeaponEquipped;
    }

    bool CharacterController::readyToStartAttack() const
    {
        if (mHitState != CharState_None && mHitState != CharState_Block)
            return false;

        return mUpperBodyState == UpperBodyState::WeaponEquipped && !mJediwindLocked && !mJediwindBreaking
            && mJediwindForcePower == Jediwind::Combat::ForcePower::None;
    }

    float CharacterController::getAttackStrength() const
    {
        return mAttackStrength;
    }

    bool CharacterController::getAttackingOrSpell() const
    {
        return mPtr.getClass().getCreatureStats(mPtr).getAttackingOrSpell();
    }

    std::string_view CharacterController::getDesiredAttackType() const
    {
        return mPtr.getClass().getCreatureStats(mPtr).getAttackType();
    }

    void CharacterController::setActive(int active) const
    {
        if (mAnimation)
            mAnimation->setActive(active);
    }

    void CharacterController::setHeadTrackTarget(const MWWorld::ConstPtr& target)
    {
        mHeadTrackTarget = target;
    }

    void CharacterController::playSwishSound() const
    {
        // Jediwind: a lit saber hums through the air (Jedi Academy's saberhup sounds).
        if (mJediwindBladeSwing && hasJediwindLitBlade(mPtr))
        {
            playJediwindSaberSound(mPtr, "saberhup", 9);
            return;
        }
        static ESM::RefId weaponSwish = ESM::RefId::stringRefId("Weapon Swish");
        const ESM::RefId* soundId = &weaponSwish;
        float volume = 0.98f + mAttackStrength * 0.02f;
        float pitch = 0.75f + mAttackStrength * 0.4f;

        const MWWorld::Class& cls = mPtr.getClass();
        if (cls.isNpc() && cls.getNpcStats(mPtr).isWerewolf())
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            const MWWorld::ESMStore& store = world->getStore();
            const ESM::Sound* sound = store.get<ESM::Sound>().searchRandom("WolfSwing", world->getPrng());
            if (sound)
                soundId = &sound->mId;
        }

        if (!soundId->empty())
            MWBase::Environment::get().getSoundManager()->playSound3D(mPtr, *soundId, volume, pitch);
    }

    float CharacterController::getAnimationMovementDirection() const
    {
        if (!mAnimation)
            return 0.f;
        switch (mMovementState)
        {
            case CharState_RunLeft:
            case CharState_SneakLeft:
            case CharState_SwimWalkLeft:
            case CharState_SwimRunLeft:
            case CharState_WalkLeft:
                return osg::PI_2f;
            case CharState_RunRight:
            case CharState_SneakRight:
            case CharState_SwimWalkRight:
            case CharState_SwimRunRight:
            case CharState_WalkRight:
                return -osg::PI_2f;
            case CharState_RunForward:
            case CharState_SneakForward:
            case CharState_SwimRunForward:
            case CharState_SwimWalkForward:
            case CharState_WalkForward:
                return mAnimation->getLegsYawRadians();
            case CharState_RunBack:
            case CharState_SneakBack:
            case CharState_SwimWalkBack:
            case CharState_SwimRunBack:
            case CharState_WalkBack:
                return mAnimation->getLegsYawRadians() - osg::PIf;
            default:
                return 0.0f;
        }
    }

    bool CharacterController::updateJediwindGun(float duration)
    {
        using namespace Jediwind::Weapons;
        if (mPtr != getPlayer())
            return false;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        JediwindCombatState& combat = stats.getJediwindCombat();
        std::optional<Gun> gun;
        if (mWeaponType == ESM::Weapon::MarksmanCrossbow && !mWeapon.isEmpty())
            gun = jediwindGun(mWeapon);
        if (!gun)
        {
            if (mJediwindGun)
            {
                mJediwindGun.reset();
                mJediwindTrigger.reset();
                combat.mGunCharge = 0.f;
                combat.mGunScope = 0.f;
            }
            return false;
        }
        const bool drawn = mUpperBodyState == UpperBodyState::WeaponEquipped && stats.getDrawState() == DrawState::Weapon;
        if (gun != mJediwindGun)
        {
            mJediwindGun = gun;
            mJediwindTrigger.reset();
        }
        const MWBase::World* world = MWBase::Environment::get().getWorld();
        const GunSpec& spec = installedGun(*gun, *MWBase::Environment::get().getResourceSystem()->getVFS()).mSpec;

        TriggerInput input;
        input.mDuration = duration;
        input.mPrimary = getAttackingOrSpell();
        input.mAlt = combat.mHoldsAltFire;
        input.mReady = drawn && !isDead() && !isKnockedDown() && !isKnockedOut()
            && (mHitState == CharState_None || mHitState == CharState_Block);
        input.mCells = jediwindLoadedCells(mPtr);
        const TriggerResult result = mJediwindTrigger.update(spec, input);
        if (result.mEmpty)
            jediwindGunEmpty(mPtr);
        if (result.mChargeStarted)
            jediwindGunCharging(mPtr, *gun, input.mAlt);
        if (result.mShot)
        {
            // Along the line of sight, from beside the eye in first person (where the gun is
            // drawn) and from the gun's muzzle otherwise.
            const ESM::Position& position = mPtr.getRefData().getPosition();
            const osg::Quat orient = osg::Quat(position.rot[0], osg::Vec3f(-1, 0, 0))
                * osg::Quat(position.rot[2], osg::Vec3f(0, 0, -1));
            JediwindGunAim aim;
            aim.mForward = orient * osg::Vec3f(0, 1, 0);
            aim.mRight = orient * osg::Vec3f(1, 0, 0);
            aim.mUp = orient * osg::Vec3f(0, 0, 1);
            if (world->isFirstPerson())
            {
                aim.mMuzzle = osg::Vec3f(MWBase::Environment::get().getWorld()->getCamera()->getTrackedPosition())
                    + aim.mForward * 18.f + aim.mRight * 7.f - aim.mUp * 7.f;
                // The gun is beside the eye, the crosshair in the middle of the view: the bolt
                // goes to where the crosshair rests, not past its side.
                aim.mForward = convergedAim(aim.mMuzzle, aim.mForward, jediwindPlayerSight().mPoint);
            }
            else if (const std::optional<osg::Vec3f> muzzle = mAnimation->getJediwindMuzzle())
                aim.mMuzzle = *muzzle;
            else
                aim.mMuzzle = world->getActorHeadTransform(mPtr).getTrans() + aim.mForward * 30.f;
            if (jediwindFireGun(mPtr, result.mShot->mAlt, result.mShot->mCharge, aim))
            {
                const FireMode& mode = result.mShot->mAlt ? spec.mAlt : spec.mPrimary;
                mAnimation->jediwindGunKick(mode.mKick * (1.f + 0.6f * result.mShot->mCharge));
                // Seen from outside: Jedi Academy's firing sequence, and the gun stays aimed.
                combat.mBlasterShot = true;
            }
        }
        combat.mGunCharge = mJediwindTrigger.charge(spec);
        // A scope (the disruptor's second trigger) is looked through for as long as it is held.
        combat.mGunScope = mJediwindTrigger.charging() && world->isFirstPerson()
            ? (mJediwindTrigger.chargingAlt() ? spec.mAlt : spec.mPrimary).mScope
            : 0.f;
        return true;
    }

    void CharacterController::stopJediwindBlaster(bool owned)
    {

        mJediwindBlaster = Jediwind::Combat::BlasterGrip::None;
        mJediwindBlasterFiring = false;
        mJediwindBlasterAimTime = 0.f;
        if (owned)
        {
            mAnimation->stopJediAcademy();
            mJediwindSequence.clear();
        }
    }

    bool CharacterController::updateJediwindBlaster(float duration, bool owned)
    {
        // Jediwind: with [Jediwind] ranged weapons as blasters, a drawn bow is held
        // as Jedi Academy holds a pistol and a crossbow as it holds a rifle, on the
        // upper body only, so the legs keep walking and running natively. The pose
        // is lowered, and aimed while attacking and for a moment after each shot;
        // every shot plays Jedi Academy's firing sequence once. A shot is Morrowind's
        // attack release, or a Lua script's (types.Actor.playJediwindBlasterShot) for
        // mods that fire blasters themselves. The player in first person, and an
        // actor whose blaster a Lua script animates (a reload), stay native.
        using namespace Jediwind::Combat;
        JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        const bool shotRequest = std::exchange(combat.mBlasterShot, false);
        BlasterGrip grip = Settings::jediwind().mRangedAsBlasters ? blasterGripForWeaponType(mWeaponType)
                                                                  : BlasterGrip::None;
        // One of Jediwind's own blasters is held as what it is, whatever the setting.
        if (blasterGripForWeaponType(mWeaponType) != BlasterGrip::None)
            if (const auto gun = jediwindHeldBlaster(mPtr))
                grip = *gun == Jediwind::Saber::BlasterModelKind::Rifle ? BlasterGrip::Rifle : BlasterGrip::Pistol;
        if (grip == BlasterGrip::None)
        {
            if (mJediwindBlaster != BlasterGrip::None)
                stopJediwindBlaster(owned);
            return false;
        }
        const bool drawn = mUpperBodyState == UpperBodyState::WeaponEquipped
            || mUpperBodyState == UpperBodyState::AttackWindUp || mUpperBodyState == UpperBodyState::AttackRelease
            || mUpperBodyState == UpperBodyState::AttackEnd;
        const bool firstPerson = mPtr == getPlayer() && MWBase::Environment::get().getWorld()->isFirstPerson();
        if (!drawn || firstPerson || combat.mBlasterPaused || isDead() || isKnockedDown() || isKnockedOut()
            || mHitState != CharState_None || mJumpState != JumpState_None)
        {
            if (mJediwindBlaster != BlasterGrip::None)
                stopJediwindBlaster(owned);
            return false;
        }
        if (mJediwindBlaster != grip)
        {
            // Newly drawn, or another kind of blaster: start from the lowered pose.
            mJediwindBlaster = grip;
            mJediwindBlasterFiring = false;
            mJediwindBlasterAimTime = 0.f;
        }
        mAnimation->setJediAcademyUpperBodyOnly(true);

        // Morrowind's release fires once per attack.
        bool shot = shotRequest;
        if (mUpperBodyState == UpperBodyState::AttackRelease)
        {
            if (!mJediwindBlasterReleased)
                shot = true;
            mJediwindBlasterReleased = true;
        }
        else
            mJediwindBlasterReleased = false;

        // An NPC in a fight keeps its gun up, as Jedi Academy's troopers do: a shot from a gun still on
        // its way up from the hip would leave a muzzle that points across the body.
        const bool fighting = mPtr != getPlayer()
            && mPtr.getClass().getCreatureStats(mPtr).getAiSequence().isInCombat();
        if (shot || mUpperBodyState == UpperBodyState::AttackWindUp || mJediwindAttackHeld || fighting)
            mJediwindBlasterAimTime = blasterAimHold;
        else
            mJediwindBlasterAimTime = std::max(0.f, mJediwindBlasterAimTime - duration);

        if (shot)
        {
            const std::string fire(blasterFireSequence(grip));
            if (mAnimation->hasJediAcademySequence(fire) && mAnimation->playJediAcademy(fire, 1.f, false, true))
            {
                mJediwindSequence = fire;
                mJediwindBlasterFiring = true;
                return true;
            }
        }
        if (mJediwindBlasterFiring && owned && !mAnimation->getJediAcademySequence().empty()
            && !mAnimation->isJediAcademyFinished())
            return true; // the shot plays out
        mJediwindBlasterFiring = false;

        const std::string pose(blasterPoseSequence(grip, mJediwindBlasterAimTime > 0.f));
        if (owned && mAnimation->getJediAcademySequence() == pose)
            return true;
        if (!mAnimation->hasJediAcademySequence(pose) || !mAnimation->playJediAcademy(pose, 1.f, true))
        {
            // No Jedi Academy animation for this actor: Morrowind's own.
            mJediwindUnsupported = !mAnimation->hasJediAcademySequence(pose);
            stopJediwindBlaster(owned);
            return false;
        }
        mJediwindSequence = pose;
        return true;
    }

    bool CharacterController::jediwindSwingMotionApplies() const
    {
        return !(mPtr == getPlayer() && MWBase::Environment::get().getWorld()->isFirstPerson());
    }

    float CharacterController::jediwindFatigueLeft() const
    {
        const DynamicStat<float>& fatigue = mPtr.getClass().getCreatureStats(mPtr).getFatigue();
        return fatigue.getModified() > 0.f ? std::clamp(fatigue.getCurrent() / fatigue.getModified(), 0.f, 1.f) : 0.f;
    }

    void CharacterController::playJediwindStep(const Jediwind::Combat::ChainStep& step, bool swing)
    {
        if (step.mSequence.empty())
            return; // keep holding the current pose
        // One-shots (starts, swings, transitions, returns) hold their last
        // frame so the saber never fades to native between steps.
        // Swings, starts, transitions and returns play at the fighter's swing
        // speed; looping stances at their own pace.
        // The moves between swings have a pace of their own in some styles (transitionSpeed).
        float speed = step.mLoop ? 1.f : getJediwindSwingSpeed() * step.mSpeed;
        const bool motion = mJediwindChain && mJediwindChain->getStyle() != Jediwind::Combat::SaberStyle::None
            && jediwindSwingMotionApplies();
        if (swing && motion && !jediwindDuelApplies(mPtr)) // Duel Mode keeps Jedi Academy's own time
            speed *= mJediwindSwingVariation.mSpeed;
        if (mJediwindChain && mJediwindChain->getStyle() != Jediwind::Combat::SaberStyle::None)
            mAnimation->setJediwindStance(Jediwind::Combat::stanceSequence(mJediwindChain->getStyle()));
        mAnimation->setJediwindStaffGrip(
            mJediwindChain && mJediwindChain->getStyle() == Jediwind::Combat::SaberStyle::Staff);
        if (speed != 1.f)
            Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString() << " plays "
                                << step.mSequence << " at speed " << speed;
        if (!mAnimation->playJediAcademy(
                step.mSequence, speed, step.mLoop, !step.mLoop, step.mBlend, step.mSettle, step.mCarry))
        {
            mJediwindUnsupported = true;
            mJediwindSequence.clear();
            return;
        }
        mJediwindSequence = step.mSequence;
        if (motion)
        {
            // The swing's variation from its lead-in to its end (a bounce included: the blade
            // springs back to where this swing began); the blade's weight in everything.
            using Jediwind::Combat::SaberChain;
            const SaberChain::Phase phase = mJediwindChain->getPhase();
            const bool varied = phase == SaberChain::Phase::WindingUp || phase == SaberChain::Phase::Attacking
                || phase == SaberChain::Phase::Bouncing;
            mAnimation->setJediwindSwingMotion(varied ? mJediwindSwingVariation : Jediwind::Combat::SwingVariation{},
                Jediwind::Combat::bladeWeight(
                    mJediwindChain->getStyle(), Settings::jediwind().mBladeWeight, jediwindFatigueLeft()));
        }
    }

    std::optional<Jediwind::Combat::BladeSegment> CharacterController::getJediwindBlade() const
    {
        if (mJediwindSequence.empty() || !mJediwindChain
            || mJediwindChain->getStyle() == Jediwind::Combat::SaberStyle::None)
            return std::nullopt;
        return mAnimation->getJediwindBlade();
    }

    std::optional<Jediwind::Combat::BladeSegment> CharacterController::getJediwindOffhandBlade() const
    {
        if (mJediwindSequence.empty() || !mJediwindChain
            || mJediwindChain->getStyle() != Jediwind::Combat::SaberStyle::Dual)
            return std::nullopt;
        return mAnimation->getJediwindOffhandBlade();
    }

    std::optional<Jediwind::Combat::BladeSegment> CharacterController::exchangeJediwindOffhandBlade(
        const std::optional<Jediwind::Combat::BladeSegment>& current)
    {
        return std::exchange(mJediwindPreviousOffhandBlade, current);
    }

    std::optional<Jediwind::Combat::BladeSegment> CharacterController::exchangeJediwindBlade(
        const std::optional<Jediwind::Combat::BladeSegment>& current)
    {
        return std::exchange(mJediwindPreviousBlade, current);
    }

    bool CharacterController::isJediwindSwinging() const
    {
        return !mJediwindClashed && !mJediwindLocked && !mJediwindBreaking && !mJediwindSequence.empty() && mJediwindChain
            && mJediwindChain->getPhase() == Jediwind::Combat::SaberChain::Phase::Attacking;
    }

    void CharacterController::jediwindClash()
    {
        if (!mJediwindChain)
            return;
        mJediwindClashed = true;
        // The swing ends against the other blade: its hit is dropped.
        mReadyToHit = false;
        mJediwindBladeSwing = false;
        playJediwindStep(mJediwindChain->bounce());
    }

    float CharacterController::getJediwindBladeMass() const
    {
        return Jediwind::Combat::bladeMass(
            mJediwindChain ? mJediwindChain->getStyle() : Jediwind::Combat::SaberStyle::None);
    }

    void CharacterController::jediwindKnockBlade(
        const osg::Vec3f& contact, const osg::Vec3f& knock, const char* what)
    {
        using namespace Jediwind::Combat;
        const float scale = Settings::jediwind().mBladeContact;
        // A lock holds the blades itself.
        if (!(scale > 0.f) || !mJediwindChain || mJediwindLocked || isDead() || !jediwindSwingMotionApplies())
            return;
        osg::Vec3f chest = mPtr.getRefData().getPosition().asVec3();
        chest.z() += MWBase::Environment::get().getWorld()->getHalfExtents(mPtr).z() * 1.4f;
        const osg::Vec3f spin = knockSpin(contact, chest, knock * scale);
        if (!(spin.length() > 0.2f))
            return;
        mAnimation->strikeJediwindBlade(spin, recoilSpring(mJediwindChain->getStyle()));
        Log(Debug::Verbose) << "Jediwind: blade of " << mPtr.getCellRef().getRefId().toDebugString() << " is knocked by "
                            << what << ": " << knock.length() << " units/s, spin " << spin.length();
    }

    void CharacterController::jediwindEnterFlesh(const Jediwind::Combat::BodyCapsule& body,
        const Jediwind::Combat::BladeSegment& blade, const osg::Vec3f& contact, const osg::Vec3f& speed)
    {
        using namespace Jediwind::Combat;
        const float scale = Settings::jediwind().mBladeContact;
        if (!(scale > 0.f) || !mJediwindChain || mJediwindLocked || !jediwindSwingMotionApplies())
            return;
        // A kata strikes the same body again and again: while it stays in, that is one passage.
        if (!isJediwindSpecialActive() || !mJediwindFleshHolds)
        {
            mJediwindFleshTime = 0.f;
            mJediwindFleshBitten = false;
        }
        mJediwindFlesh = body;
        mJediwindFleshHolds = true;
        mAnimation->setJediwindSwingRate(fleshRate(getJediwindBladeMass(), scale));
        jediwindBite(blade, contact, speed);
    }

    void CharacterController::jediwindBite(
        const Jediwind::Combat::BladeSegment& blade, const osg::Vec3f& contact, const osg::Vec3f& speed)
    {
        using namespace Jediwind::Combat;
        // Once a passage, when the blade really goes: a lunge touches its victim before it starts to move.
        if (mJediwindFleshBitten || speed.length() < sSlowestBite)
            return;
        mJediwindFleshBitten = true;
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        const float roll = 2.f * Misc::Rng::rollClosedProbability(prng) - 1.f;
        jediwindKnockBlade(contact,
            fleshKnock(speed, blade.mTip - blade.mBase, getJediwindBladeMass(), roll,
                isJediwindSpecialActive() ? sSpecialFleshTurn : 1.f),
            "a body");
    }

    void CharacterController::updateJediwindFlesh(const Jediwind::Combat::BladeSegment& blade,
        const std::optional<osg::Vec3f>& contact, const osg::Vec3f& speed, float duration)
    {
        using namespace Jediwind::Combat;
        if (!mJediwindFlesh)
            return;
        const bool special = isJediwindSpecialActive();
        if (!mJediwindFleshHolds)
        {
            // Between two passages of a special move.
            if (!special)
                mJediwindFlesh.reset();
            else if (!contact)
                mJediwindFleshLeft = true;
            else if (mJediwindFleshLeft && speed.length() >= sSlowestBite)
                jediwindEnterFlesh(BodyCapsule(*mJediwindFlesh), blade, *contact, speed);
            return;
        }
        mJediwindFleshTime += duration;
        if (contact && mJediwindFleshTime < sLongestFleshDrag)
        {
            jediwindBite(blade, *contact, speed);
            return;
        }
        mJediwindFleshHolds = false;
        mJediwindFleshLeft = !contact;
        if (!special)
            mJediwindFlesh.reset();
        mAnimation->setJediwindSwingRate(1.f);
        Log(Debug::Verbose) << "Jediwind: blade of " << mPtr.getCellRef().getRefId().toDebugString()
                            << " is through, " << mJediwindFleshTime << " s in the body";
    }

    void CharacterController::updateJediwindMovement(float speed, float duration)
    {
        using namespace Jediwind::Combat;
        if (!Settings::jediwind().mJediAcademyMovement || !mPtr.getClass().isNpc()
            || mAnimation->isJediwindFirstPerson() || isDead() || mSkipAnim || isScriptedAnimPlaying()
            || mIdleState == CharState_SpecialIdle || isKnockedDown() || isKnockedOut() || isRecovery())
        {
            mMovementJump.reset();
            mJediwindGaitDirection = Direction::Up;
            mAnimation->setJediAcademyLegsYaw(0.f);
            mAnimation->stopJediAcademyMovement();
            return;
        }

        const SaberStyle style = Settings::jediwind().mMeleeAsSabers ? jediwindStyle() : SaberStyle::None;
        // Equipping, casting, blocking and native attacks can use the arms.
        // At rest and in ordinary travel even non-saber weapons use the JA gait.
        mAnimation->setJediAcademyMovementUpperBody(!isAttackingOrSpell() && mHitState != CharState_Block);

        const auto current = mAnimation->getJediAcademyMovement();
        if (mInJump || mMovementJump)
        {
            // In the air and landing the legs are square under the body.
            mJediwindGaitDirection = Direction::Up;
            mAnimation->setJediAcademyLegsYaw(0.f);
        }
        if (mInJump)
        {
            const bool newJump = !mMovementJump || current == mMovementJump->mLand;
            const bool launch = newJump && mJediwindJumpInput;
            if (newJump)
                mMovementJump = jumpSequences(inputDirection(mJediwindMoveInput.x(), mJediwindMoveInput.y()), false);
            const bool takingOff = launch
                || (current == mMovementJump->mStart && !mAnimation->isJediAcademyMovementFinished());
            mAnimation->playJediAcademyMovement(takingOff ? mMovementJump->mStart : mMovementJump->mInAir,
                1.f, !takingOff);
            return;
        }
        if (mMovementJump)
        {
            if (mMovementState == CharState_None && mIdleState != CharState_IdleSwim
                && (current != mMovementJump->mLand || !mAnimation->isJediAcademyMovementFinished())
                && mAnimation->playJediAcademyMovement(mMovementJump->mLand, 1.f, false))
                return;
            mMovementJump.reset();
        }

        Direction direction = Direction::Up;
        switch (mMovementState)
        {
            case CharState_WalkForward:
            case CharState_RunForward:
            case CharState_SneakForward:
            case CharState_SwimWalkForward:
            case CharState_SwimRunForward:
                direction = Direction::Forward;
                break;
            case CharState_WalkBack:
            case CharState_RunBack:
            case CharState_SneakBack:
            case CharState_SwimWalkBack:
            case CharState_SwimRunBack:
                direction = Direction::Back;
                break;
            case CharState_WalkLeft:
            case CharState_RunLeft:
            case CharState_SneakLeft:
            case CharState_SwimWalkLeft:
            case CharState_SwimRunLeft:
                direction = Direction::Left;
                break;
            case CharState_WalkRight:
            case CharState_RunRight:
            case CharState_SneakRight:
            case CharState_SwimWalkRight:
            case CharState_SwimRunRight:
                direction = Direction::Right;
                break;
            default:
                break;
        }
        Gait gait = Gait::Stand;
        if (mIdleState == CharState_IdleSwim)
            gait = Gait::Swim;
        else if (isSneaking())
            gait = Gait::Sneak;
        else if (isTurning())
            gait = Gait::Turn;
        else if (direction != Direction::Up)
            gait = isRunning() ? Gait::Run : Gait::Walk;
        // Omnidirectional movement: Morrowind knows four movement states (and plays
        // forward or back for a diagonal). The real travel picks the loop, forward,
        // back or a strafe, and turns the legs under the torso by what is left, so
        // diagonals and everything between have feet that follow the ground.
        float legsYaw = 0.f;
        if (direction != Direction::Up && locomotionTravels(gait, direction))
        {
            const LocomotionHeading heading
                = locomotionHeading(gait, mJediwindTravel.x(), mJediwindTravel.y(), mJediwindGaitDirection);
            if (heading.mDirection != Direction::Up)
            {
                direction = heading.mDirection;
                legsYaw = heading.mLegsYaw;
            }
        }
        auto sequence = locomotionSequence(gait, direction, style);
        const bool travels = locomotionTravels(gait, direction);
        // A walk faster than its loop can show without racing (Morrowind walks backward as
        // fast as forward; Jedi Academy's walk back is a slow shuffle) takes the run loop
        // for that direction when that plays nearer its own pace.
        if (travels && gait == Gait::Walk)
        {
            const float walkRate = locomotionPlaybackSpeed(speed, mAnimation->getJediAcademyGroundSpeed(sequence));
            if (walkRate > sMaxWalkLoopRate)
            {
                const auto runSequence = locomotionSequence(Gait::Run, direction, style);
                const float runRate
                    = locomotionPlaybackSpeed(speed, mAnimation->getJediAcademyGroundSpeed(runSequence));
                if (runSequence != sequence && std::abs(std::log(runRate)) < std::abs(std::log(walkRate)))
                    sequence = runSequence;
            }
        }
        // AI fighters flick between stepping, standing and turning for a frame or
        // two; a new stand or turn waits a moment, so the stride is not broken by
        // every flick. Starting or changing a stride is at once.
        if (!travels && !current.empty() && current != sequence)
        {
            mJediwindMovementSettle += duration;
            if (mJediwindMovementSettle < (mPtr == getPlayer() ? sPlayerMovementSettleTime : sMovementSettleTime))
                return;
        }
        mJediwindMovementSettle = 0.f;
        mJediwindGaitDirection = travels ? direction : Direction::Up;
        mJediwindLegsYaw = travels ? legsYaw : 0.f;
        mAnimation->setJediAcademyLegsYaw(mJediwindLegsYaw);
        const float rate
            = travels ? locomotionPlaybackSpeed(speed, mAnimation->getJediAcademyGroundSpeed(sequence)) : 1.f;
        mJediwindMovementRate = rate;
        mAnimation->playJediAcademyMovement(sequence, rate);
    }

    void CharacterController::updateJediwindViewPitch()
    {
        using Jediwind::Combat::SaberChain;
        // Jedi Academy: the body above the waist follows the view, so the mouse takes the swing
        // up, down and round with it. (Round, the whole body turns here.)
        float pitch = 0.f;
        if (mPtr == getPlayer() && mJediwindChain && mJediwindSpecial == Jediwind::Combat::SpecialMove::None
            && !mJediwindLocked && mJediwindRoll == Jediwind::Combat::Direction::Up && jediwindSwingMotionApplies())
        {
            const SaberChain::Phase phase = mJediwindChain->getPhase();
            if (phase == SaberChain::Phase::WindingUp || phase == SaberChain::Phase::Attacking
                || phase == SaberChain::Phase::Returning || phase == SaberChain::Phase::Bouncing)
                pitch = Jediwind::Combat::swingViewPitch(mPtr.getRefData().getPosition().rot[0]);
        }
        mAnimation->setJediwindViewPitch(pitch);
    }

    void CharacterController::updateJediwindCombat(float duration)
    {
        updateJediwindForceLooks(duration);
        updateJediwindCombatSteps(duration);
        updateJediwindViewPitch();
        if (std::getenv("JEDIWIND_DEBUG_BLADE") != nullptr && mPtr == getPlayer())
        {
            // The blade tip in the actor's own frame, every frame: a steady stance keeps it still.
            if (const auto blade = mAnimation->getJediwindBlade())
            {
                const ESM::Position& pos = mPtr.getRefData().getPosition();
                const osg::Vec3f local
                    = osg::Quat(-pos.rot[2], osg::Vec3f(0, 0, -1)) * (blade->mTip - pos.asVec3());
                Log(Debug::Info) << "Jediwind blade: yaw " << pos.rot[2] << " tip " << local.x() << " " << local.y()
                                 << " " << local.z() << " move " << mMovementState << " seq "
                                 << mAnimation->getJediAcademySequence() << " mv "
                                 << mAnimation->getJediAcademyMovement() << " rate " << mJediwindMovementRate
                                 << " speed " << mJediwindTravel.length() << " legs "
                                 << osg::RadiansToDegrees(mJediwindLegsYaw);
                // In first person what counts is where the blade is in view: from the head.
                if (const osg::Node* head = mAnimation->getNode("Bip01 Head");
                    head != nullptr && mAnimation->isJediwindFirstPerson() && !head->getParentalNodePaths().empty())
                {
                    const osg::Vec3f eyes = osg::computeLocalToWorld(head->getParentalNodePaths()[0]).getTrans();
                    const osg::Vec3f seen = osg::Quat(-pos.rot[2], osg::Vec3f(0, 0, -1)) * (blade->mTip - eyes);
                    Log(Debug::Info) << "Jediwind view: tip " << seen.x() << " " << seen.y() << " " << seen.z()
                                     << " seq " << mAnimation->getJediAcademySequence();
                }
            }
        }
        // A blade swing that is no longer swinging without having touched anyone missed.
        if (mJediwindBladeSwing
            && (!mJediwindChain || mJediwindChain->getPhase() != Jediwind::Combat::SaberChain::Phase::Attacking))
            endJediwindBladeSwing();
    }

    Jediwind::Combat::SaberStyle CharacterController::jediwindStyle() const
    {
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        int& choice = stats.getJediwindCombat().mSaberStyleChoice;
        const Jediwind::Combat::SaberStyle weaponStyle = Jediwind::Combat::styleForWeaponType(mWeaponType);
        if (choice == 0 && mPtr != getPlayer() && mPtr.getClass().isNpc())
        {
            // An NPC picks its single-blade style once, from its Strength and Agility, as a player picks with the
            // style key.
            const Jediwind::Combat::SaberStyle picked = Jediwind::Combat::aiSaberStyle(weaponStyle,
                stats.getAttribute(ESM::Attribute::Strength).getModified(),
                stats.getAttribute(ESM::Attribute::Agility).getModified());
            if (picked != weaponStyle)
                choice = static_cast<int>(picked);
            // With a lightsaber it is Jedi Academy's fighter, whose rank gives its style.
            if (Settings::jediwind().mJediAcademyDuelAi && !mWeapon.isEmpty() && mWeapon.getType() == ESM::Weapon::sRecordId
                && Jediwind::Saber::isSaberModel(mWeapon.get<ESM::Weapon>()->mBase->mModel))
            {
                const Jediwind::Combat::SaberStyle ranked = Jediwind::Combat::jediStyle(
                    Jediwind::Combat::jediRank(mPtr.getClass().getSkill(mPtr, mWeapon.getClass().getEquipmentSkill(mWeapon))),
                    weaponStyle);
                choice = ranked != weaponStyle ? static_cast<int>(ranked) : 0;
            }
        }
        // A second saber lit in the off hand: two sabers fight their own way, whatever was chosen.
        return Jediwind::Combat::withOffhandSaber(
            Jediwind::Combat::chosenSaberStyle(weaponStyle, static_cast<Jediwind::Combat::SaberStyle>(choice)),
            !jediwindOffhandSaber(mPtr).isEmpty());
    }

    bool CharacterController::jediwindBladeHitsApply() const
    {
        return Settings::jediwind().mMeleeAsSabers && !mJediwindUnsupported && !mJediwindSequence.empty()
            && mPtr.getClass().isNpc()
            && jediwindStyle() != Jediwind::Combat::SaberStyle::None;
    }

    namespace
    {
        int jediwindAttackType(std::string_view attackType)
        {
            if (attackType == "slash")
                return ESM::Weapon::AT_Slash;
            if (attackType == "thrust")
                return ESM::Weapon::AT_Thrust;
            return ESM::Weapon::AT_Chop;
        }
    }

    bool CharacterController::jediwindBladeHit(const MWWorld::Ptr& victim, const osg::Vec3f& contact)
    {
        if (!isJediwindBladeSwinging())
            return false;
        // True Balance: one swing goes through everyone it meets, each once, and nobody can stop it.
        const bool balance = jediwindBalanceOf(mPtr);
        if (balance)
        {
            const ESM::RefNum who = victim.getCellRef().getRefNum();
            if (std::find(mJediwindSwingHits.begin(), mJediwindSwingHits.end(), who) != mJediwindSwingHits.end())
                return false;
            mJediwindSwingHits.push_back(who);
        }
        else
        {
            mJediwindBladeSwing = false;
            mJediwindClashed = true; // a swing that has landed no longer clashes or locks
            mReadyToHit = false;
        }
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        combat.mBladeHit = true;
        combat.mBladeImpact = -1;
        const bool unblockable = std::exchange(combat.mUnblockable, combat.mUnblockable || balance);
        mPtr.getClass().hit(mPtr, mAttackStrength, jediwindAttackType(mAttackType), victim, contact, true);
        combat.mUnblockable = unblockable;
        combat.mBladeHit = false;
        return true;
    }

    void CharacterController::endJediwindBladeSwing()
    {
        mJediwindBladeSwing = false;
        if (!mReadyToHit)
            return;
        mReadyToHit = false;
        if (!std::exchange(mJediwindSwingHits, {}).empty())
            return; // True Balance: it went through someone
        // Morrowind's miss: fatigue for the swing, nobody hit.
        mPtr.getClass().hit(mPtr, mAttackStrength, jediwindAttackType(mAttackType), MWWorld::Ptr(), osg::Vec3f(), false);
        Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString() << " swings and misses";
    }

    Jediwind::Combat::SaberStyle CharacterController::getJediwindDuelStyle() const
    {
        // Like jediwindBladeHitsApply, but also while a native movement animation plays.
        if (!Settings::jediwind().mMeleeAsSabers || mJediwindUnsupported || !mPtr.getClass().isNpc() || isDead()
            || mUpperBodyState == UpperBodyState::None)
            return Jediwind::Combat::SaberStyle::None;
        return jediwindStyle();
    }

    bool CharacterController::getJediwindThrownSaber(osg::Vec3f& position, osg::Vec3f& direction) const
    {
        if (!mJediwindThrow.mActive || mJediwindThrow.mReturning)
            return false;
        position = mJediwindThrow.mPosition;
        direction = mJediwindThrow.mDirection;
        return true;
    }

    Jediwind::Combat::SaberStyle CharacterController::getJediwindLockStyle() const
    {
        using namespace Jediwind::Combat;
        // On the move too: a lock stops both fighters where their blades met.
        if (!jediwindBladeHitsApply() || mJediwindLocked || mJediwindBreaking || isDead()
            || isKnockedDown() || isKnockedOut() || mHitState != CharState_None || mJumpState != JumpState_None)
            return SaberStyle::None;
        return jediwindStyle();
    }

    std::string CharacterController::describeJediwind() const
    {
        std::ostringstream out;
        out << mAnimation->getJediAcademySequence() << (mAnimation->isJediAcademyFinished() ? " (done)" : "") << " upper "
            << static_cast<int>(mUpperBodyState) << " hit " << static_cast<int>(mHitState) << " phase "
            << (mJediwindChain ? static_cast<int>(mJediwindChain->getPhase()) : -1);
        const auto flag = [&](bool on, const char* name) {
            if (on)
                out << ' ' << name;
        };
        flag(mJediwindAttackHeld, "held");
        flag(mJediwindLocked, "locked");
        flag(mJediwindBreaking, "breaking");
        flag(mJediwindSpecial != Jediwind::Combat::SpecialMove::None, "special");
        flag(mJediwindSpecialAttack, "spent");
        flag(mJediwindForcePower != Jediwind::Combat::ForcePower::None, "force");
        flag(mJediwindReaction != JediwindReaction::None, "reaction");
        flag(mJediwindRoll != Jediwind::Combat::Direction::Up, "roll");
        flag(mJediwindSwingOwed, "owed");
        flag(mJediwindRest > 0.f, "rests");
        return out.str();
    }

    bool CharacterController::startJediwindLock(const std::string& sequence)
    {
        if (!mAnimation->hasJediAcademySequence(sequence))
            return false;
        mJediwindLocked = true;
        mJediwindLockSlide = 0.f;
        mJediwindBreaking = false;
        mJediwindClashed = true;
        mJediwindBladeSwing = false;
        mReadyToHit = false;
        mJediwindAttackPresses = 0;
        // The swing that led here is over, in every sense: nothing of it may wake after the lock.
        mJediwindEndNativeAttack = false;
        mJediwindCancelNativeAttack = true;
        mJediwindSwingOwed = false;
        if (mJediwindChain)
            mJediwindChain->ready();
        // Held and scrubbed by setJediwindLockProgress (speed 0).
        constexpr float blendIn = 0.2f;
        if (mAnimation->playJediAcademy(sequence, 0.f, false, true, blendIn, true, 0.f))
        {
            mJediwindSequence = sequence;
            mJediwindLockSequence = sequence;
            mAnimation->setJediAcademyUpperBodyOnly(false);
            mAnimation->setJediAcademyProgress(0.5f);
        }
        return true;
    }

    void CharacterController::setJediwindLockProgress(float progress)
    {
        if (mJediwindLocked)
            mAnimation->setJediAcademyProgress(progress);
    }

    bool CharacterController::holdsJediwindLock() const
    {
        return mJediwindLocked && mAnimation->getJediAcademySequence() == mJediwindLockSequence;
    }

    std::optional<Jediwind::Combat::HeldBlade> CharacterController::getJediwindHeldBlade() const
    {
        return mAnimation->getJediwindHeldBlade();
    }

    void CharacterController::setJediwindLockMeeting(const osg::Vec3f& point, float maxAngle)
    {
        if (mJediwindLocked)
            mAnimation->setJediwindBladeTarget(point, maxAngle);
    }

    void CharacterController::endJediwindLock(const std::string& breakSequence)
    {
        if (!mJediwindLocked)
            return;
        const bool held = holdsJediwindLock();
        mJediwindLocked = false;
        mAnimation->clearJediwindBladeTarget();
        if (!held && breakSequence.empty())
            return; // a flinch, a fall or a grip has the animation: it hands it back itself
        if (!breakSequence.empty() && mAnimation->playJediAcademy(breakSequence, 1.f, false, true))
        {
            mJediwindSequence = breakSequence;
            mJediwindBreakSequence = breakSequence;
            mJediwindBreakTime = 0.f;
            mJediwindBreaking = true;
        }
        else if (mJediwindChain)
            playJediwindStep(mJediwindChain->ready());
    }

    void CharacterController::jediwindLockHit(const MWWorld::Ptr& loser, const osg::Vec3f& where)
    {
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        combat.mBladeHit = true;
        combat.mUnblockable = true;
        mPtr.getClass().hit(mPtr, 1.f, ESM::Weapon::AT_Slash, loser, where, true);
        combat.mBladeHit = false;
        combat.mUnblockable = false;
    }

    float CharacterController::jediwindAcrobatics() const
    {
        if (mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat().mEasyAcrobatics || jediwindDuelApplies(mPtr))
            return 100.f;
        return mPtr.getClass().getSkill(mPtr, ESM::Skill::Acrobatics);
    }

    int CharacterController::jediwindJumpLevel() const
    {
        using namespace Jediwind::Combat;
        const JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        if (mPtr == getPlayer() && (combat.mEasyAcrobatics || jediwindDuelRules().mEnabled))
            return sWallGrabJumpLevel;
        return combat.forcePowerLevel(ForcePower::Jump, mPtr.getClass().getSkill(mPtr, ESM::Skill::Mysticism));
    }

    bool CharacterController::jediwindHandsFree() const
    {
        return mPtr == getPlayer() && mUpperBodyState == UpperBodyState::None && !mJediwindUnsupported && mJediwindChain
            && mJediwindChain->getStyle() == Jediwind::Combat::SaberStyle::None
            && !mPtr.getClass().getNpcStats(mPtr).isWerewolf();
    }

    bool CharacterController::startJediwindSpecial(bool inAir, Jediwind::Combat::SpecialMove forced)
    {
        using namespace Jediwind::Combat;
        if (!mJediwindChain)
            return false;
        const SaberStyle style = mJediwindChain->getStyle();
        if (style == SaberStyle::None)
            return false;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        const bool isPlayer = mPtr == getPlayer();

        SpecialInput input;
        input.mSneaking = stats.getStance(CreatureStats::Stance_Sneak);
        input.mAltAttack = mJediwindAltAttack;
        input.mRight = mJediwindMoveInput.x();
        input.mForward = mJediwindMoveInput.y();
        input.mFatigue = stats.getFatigue().getCurrent();
        NearbyEnemies enemies;
        if (!mWeapon.isEmpty())
            input.mSkill = mPtr.getClass().getSkill(mPtr, mWeapon.getClass().getEquipmentSkill(mWeapon));
        const float kickChance
            = isPlayer ? sAiKickChance : aiKickChance(mPtr.getClass().getSkill(mPtr, ESM::Skill::HandToHand));

        // Hostile actors close behind, or lying close in front.
        const osg::Vec3f position = mPtr.getRefData().getPosition().asVec3();
        const float yaw = mPtr.getRefData().getPosition().rot[2];
        const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
        std::vector<MWWorld::Ptr> nearby;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(position, 250.f, nearby);
        for (const MWWorld::Ptr& other : nearby)
        {
            if (other == mPtr || !other.getClass().isActor())
                continue;
            const CreatureStats& otherStats = other.getClass().getCreatureStats(other);
            if (otherStats.isDead())
                continue;
            const bool hostile
                = isPlayer ? otherStats.getAiSequence().isInCombat(mPtr) : stats.getAiSequence().isInCombat(other);
            if (!hostile)
                continue;
            osg::Vec3f toOther = other.getRefData().getPosition().asVec3() - position;
            toOther.z() = 0.f;
            const float distance = toOther.normalize();
            const float facing = forward * toOther;
            if (otherStats.getKnockedDown())
            {
                if (distance < 130.f && facing > 0.7f)
                    input.mDownedEnemyAhead = true;
                continue;
            }
            if (distance < 200.f && facing < -0.5f)
                input.mEnemyBehind = true;
            if (distance < sSurroundReach)
            {
                const float side = osg::Vec3f(std::cos(yaw), -std::sin(yaw), 0.f) * toOther;
                enemies.add(side, facing, distance);
                input.mEnemyAhead = input.mEnemyAhead || facing > 0.7f;
                input.mEnemyRight = input.mEnemyRight || side > 0.7f;
                input.mEnemyLeft = input.mEnemyLeft || side < -0.7f;
            }
        }

        // JEDIWIND_AI_SPECIAL_ROLL and JEDIWIND_AI_KICK_ROLL (0..1) replace the
        // AI's rolls for testing: 0 always tries a special move or a kick.
        auto aiRoll = [](const char* variable) {
            const char* value = std::getenv(variable);
            if (value != nullptr)
                return static_cast<float>(std::atof(value));
            return Misc::Rng::rollProbability(MWBase::Environment::get().getWorld()->getPrng());
        };
        float distance = std::numeric_limits<float>::max();
        if (!isPlayer)
        {
            MWWorld::Ptr target;
            if (stats.getAiSequence().getCombatTarget(target) && !target.isEmpty())
                distance = (target.getRefData().getPosition().asVec3() - position).length();
        }

        // Duel Mode: acrobatics cost a duellist nothing (the kata and the other saber moves still do).
        const auto costOf = [&](SpecialMove special) {
            const bool acrobatic = special == SpecialMove::JumpAttack || special == SpecialMove::RollStab;
            const float cost = specialFatigueCost(special);
            return acrobatic ? jediwindAcrobaticCost(mPtr, cost) : cost;
        };
        const auto kickCostOf
            = [&](KickKind kind) { return jediwindAcrobaticCost(mPtr, kickKindFatigueCost(kind, inAir)); };
        SpecialMove move = SpecialMove::None;
        Direction kick = Direction::Up;
        KickKind kickKind = KickKind::Plain;
        std::string airAttack;
        if (forced == SpecialMove::Lunge && (style == SaberStyle::Dual || style == SaberStyle::Staff))
            forced = SpecialMove::Twirl; // theirs
        if (forced == SpecialMove::Kick)
        {
            // The staff's alternate attack: the way the keys point, or where the enemies are.
            if (style != SaberStyle::Staff)
                return false;
            const KickChoice choice = chooseStaffKick(input.mRight, input.mForward, enemies, inAir);
            kick = choice.mDirection;
            kickKind = choice.mKind;
        }
        else if (inAir && isPlayer)
        {
            // Someone lying ahead is stabbed from above. Else, just after leaving the ground, the
            // style's jump attack for the direction held; without one it is an ordinary swing.
            const bool ahead = input.mForward > 0.5f && std::abs(input.mRight) < 0.3f;
            if (ahead && input.mDownedEnemyAhead && input.mFatigue >= costOf(SpecialMove::StabDown))
                move = SpecialMove::StabDown;
            else if (mJediwindAirTime <= sAirAttackTime && input.mFatigue >= costOf(SpecialMove::JumpAttack))
            {
                airAttack = airAttackSequence(style, input.mRight, input.mForward);
                if (!airAttack.empty())
                    move = SpecialMove::JumpAttack;
            }
            if (move == SpecialMove::None)
                return false;
        }
        else if (inAir)
        {
            // An NPC's leap: a kick, else the style's jump attack.
            kick = chooseAiKick(distance, aiRoll("JEDIWIND_AI_KICK_ROLL"), kickChance);
            if (kick == Direction::Up && input.mFatigue >= costOf(SpecialMove::JumpAttack))
                move = SpecialMove::JumpAttack;
        }
        else if (forced != SpecialMove::None)
        {
            // That move or nothing (no kick in its place).
            if (input.mFatigue < costOf(forced) || specialSequence(style, forced).empty()
                || !mAnimation->hasJediAcademySequence(specialSequence(style, forced)))
                return false;
            move = forced;
        }
        else
        {
            move = isPlayer ? chooseSpecialMove(style, input)
                            : chooseAiSpecialMove(style, input, distance, aiRoll("JEDIWIND_AI_SPECIAL_ROLL"));
            if (move == SpecialMove::None)
            {
                // An NPC's kick: a plain one, or the staff's hilt bash, or with enemies all round
                // what the player's would be. (The player's are the staff's alternate attack, as above.)
                const float kickRoll = isPlayer ? 1.f : aiRoll("JEDIWIND_AI_KICK_ROLL");
                kick = isPlayer ? Direction::Up : chooseAiKick(distance, kickRoll, kickChance);
                if (kick != Direction::Up)
                {
                    kickKind = chooseAiKickKind(style, kickRoll, kickChance);
                    if (style == SaberStyle::Staff)
                        if (const KickKind round = chooseStaffKick(0.f, 0.f, enemies, false).mKind;
                            round != KickKind::Plain)
                            kickKind = round;
                }
                if (kickKind != KickKind::Plain
                    && (input.mFatigue < kickCostOf(kickKind)
                        || !mAnimation->hasJediAcademySequence(kickKindSequence(kickKind))))
                    kickKind = KickKind::Plain;
                if (kickKind != KickKind::Plain)
                    kick = Direction::Forward;
            }
        }
        if (kick != Direction::Up && input.mFatigue >= kickCostOf(kickKind))
            move = SpecialMove::Kick;
        const std::string sequence = !airAttack.empty() ? airAttack
            : move != SpecialMove::Kick                 ? specialSequence(style, move, input.mSneaking)
            : kickKind != KickKind::Plain               ? kickKindSequence(kickKind)
                                                        : kickSequence(kick, inAir);
        if (sequence.empty() && !isPlayer)
            Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                << " attacks without a special move at " << distance << " units";
        if (sequence.empty() || !mAnimation->playJediAcademy(sequence, 1.f, false, true))
            return false;
        mJediwindKickDirection = kick;
        mJediwindKickInAir = inAir;
        mJediwindKickKind = move == SpecialMove::Kick ? kickKind : KickKind::Plain;
        mJediwindKickDone = false;
        mJediwindKickStrike = 0;
        mJediwindKickHits.clear();
        mJediwindKickStep = osg::Vec2f();
        if (move == SpecialMove::Kick && !inAir && kickKind == KickKind::Plain)
        {
            // Step in at an enemy just out of reach so the foot lands.
            const float distanceToTarget
                = findJediwindKickTarget(jediwindKickAim(), sKickReach + sKickStep).second;
            const float speed = distanceToTarget <= sKickReach + sKickStep ? kickStepSpeed(distanceToTarget) : 0.f;
            mJediwindKickStep = jediwindLocalDirection(kick) * speed;
        }
        mJediwindSequence = sequence;
        mAnimation->setJediAcademyUpperBodyOnly(false);
        mJediwindSpecial = move;
        mJediwindSpecialSequence = sequence;
        mJediwindSpecialTime = 0.f;
        mJediwindSpecialAttack = true;
        mJediwindEndNativeAttack = true; // of the swing it goes on from
        mJediwindSwingOwed = false;
        mJediwindSpecialHits.clear();
        Jediwind::Combat::countClash(); // diagnostics: JEDIWIND_SCREENSHOT_ON_CLASH shoots special moves too
        mJediwindChain->ready();
        DynamicStat<float> fatigue = stats.getFatigue();
        fatigue.setCurrent(
            fatigue.getCurrent() - (move == SpecialMove::Kick ? kickCostOf(kickKind) : costOf(move)));
        stats.setFatigue(fatigue);
        Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString() << " starts special move "
                            << sequence;
        return true;
    }

    bool CharacterController::jediwindSpecialHit(const MWWorld::Ptr& victim, const osg::Vec3f& contact)
    {
        using namespace Jediwind::Combat;
        if (!isJediwindSpecialActive() || mJediwindSpecial == SpecialMove::Kick)
            return false; // a kick lands with the foot (landJediwindKick)
        if (mJediwindSpecialTime < specialFirstHitDelay(mJediwindSpecial))
            return false; // still winding up
        const float rehit = specialRehitDelay(mJediwindSpecial);
        auto previous = std::find_if(mJediwindSpecialHits.begin(), mJediwindSpecialHits.end(),
            [&](const std::pair<MWWorld::Ptr, float>& entry) { return entry.first == victim; });
        if (previous != mJediwindSpecialHits.end())
        {
            if (mJediwindSpecialTime - previous->second < rehit)
                return false;
            previous->second = mJediwindSpecialTime;
        }
        else
            mJediwindSpecialHits.emplace_back(victim, mJediwindSpecialTime);

        const int attackType = mJediwindSpecial == SpecialMove::Kata ? ESM::Weapon::AT_Slash : ESM::Weapon::AT_Thrust;
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        combat.mBladeHit = true;
        combat.mBladeImpact = -1;
        const bool unblockable = std::exchange(combat.mUnblockable, combat.mUnblockable || jediwindBalanceOf(mPtr));
        mPtr.getClass().hit(mPtr, 1.f, attackType, victim, contact, true);
        combat.mUnblockable = unblockable;
        combat.mBladeHit = false;
        return true;
    }

    bool CharacterController::updateJediwindJump(Jediwind::Combat::SaberStyle style, bool standing)
    {
        using namespace Jediwind::Combat;
        const bool handsFree = jediwindHandsFree();
        const bool able = (style != SaberStyle::None || handsFree) && !isDead() && !isKnockedDown() && !isKnockedOut()
            && mHitState == CharState_None && mJediwindChain;
        if (!able)
        {
            mJediwindJumpPhase = JediwindJumpPhase::None;
            return false;
        }
        if (handsFree)
        {
            // Nothing drawn: ordinary jumps are the movement layer's (updateJediwindMovement). Only the
            // moves off walls, the rest of a flip from one and the long jump's landing are played here.
            if (mJumpState == JumpState_InAir && mJediwindJumpInput && !mJediwindJumpInputBefore
                && startJediwindWallMove())
                return true;
            const bool playing = mJediwindJumpPhase != JediwindJumpPhase::None && !mJediwindSequence.empty()
                && mAnimation->getJediAcademySequence() == mJediwindSequence && !mAnimation->isJediAcademyFinished();
            const bool grounded = mJumpState != JumpState_InAir && MWBase::Environment::get().getWorld()->isOnGround(mPtr);
            if (grounded && mJediwindJumpPhase != JediwindJumpPhase::None
                && mJediwindJumpPhase != JediwindJumpPhase::Landing && mJediwindJump.mLand == sLongJumpLandSequence
                && mAnimation->playJediAcademy(mJediwindJump.mLand, 1.f, false, true))
            {
                mJediwindSequence = mJediwindJump.mLand;
                mJediwindJumpPhase = JediwindJumpPhase::Landing;
                return true;
            }
            if (playing && mJediwindJumpPhase == (grounded ? JediwindJumpPhase::Landing : JediwindJumpPhase::TakeOff))
                return true;
            mJediwindJumpPhase = JediwindJumpPhase::None;
            return false;
        }
        auto play = [this](const std::string& sequence, bool loop) {
            playJediwindStep({ sequence, loop });
            mAnimation->setJediAcademyUpperBodyOnly(false);
        };
        const bool finished = mAnimation->getJediAcademySequence().empty() || mAnimation->isJediAcademyFinished();
        if (mJumpState == JumpState_InAir)
        {
            if (mJediwindJumpPhase == JediwindJumpPhase::None || mJediwindJumpPhase == JediwindJumpPhase::Landing)
            {
                // Take-off (or a fall): a flip for an acrobat jumping some way.
                const Direction direction = inputDirection(mJediwindMoveInput.x(), mJediwindMoveInput.y());
                const float acrobatics = jediwindAcrobatics();
                const bool flip = jumpFlips(direction, acrobatics);
                mJediwindJump = jumpSequences(direction, flip);
                // A great acrobat turns a sideways jump into an aerial.
                if (jumpAerial(direction, acrobatics) && mAnimation->hasJediAcademySequence(aerialSequence(direction)))
                    mJediwindJump.mStart = aerialSequence(direction);
                mJediwindJumpFlips = flip;
                mJediwindChain->ready();
                play(mJediwindJump.mStart, false);
                mJediwindJumpPhase = JediwindJumpPhase::TakeOff;
                if (flip)
                {
                    Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString() << " flips "
                                        << mJediwindJump.mStart;
                    trainJediwindMove(jumpAerial(direction, acrobatics) ? TrainedMove::Aerial : TrainedMove::Flip);
                }
                return true;
            }
            // An NPC's leap strikes 0.2 s into the air, as the player's attack in the air does.
            constexpr float sAiLeapAttackTime = 0.2f;
            if (mJediwindAiLeapAttack && mJediwindAiLeapWait >= sAiLeapAttackTime && !mJediwindSpecialAttack
                && (mJediwindJumpPhase == JediwindJumpPhase::TakeOff || mJediwindJumpPhase == JediwindJumpPhase::InAir))
            {
                mJediwindAiLeapAttack = false;
                if (startJediwindSpecial(true))
                    return true;
            }
            // Jump pressed again in the air next to a wall: run along it or flip off it.
            if (mJediwindJumpInput && !mJediwindJumpInputBefore && startJediwindWallMove())
                return true;
            if (mJediwindJumpPhase == JediwindJumpPhase::TakeOff && finished)
                mJediwindJumpPhase = JediwindJumpPhase::InAir;
            if (mJediwindJumpPhase == JediwindJumpPhase::InAir
                && mAnimation->getJediAcademySequence() != mJediwindJump.mInAir)
                play(mJediwindJump.mInAir, true);
            return true;
        }
        if (mJediwindJumpPhase == JediwindJumpPhase::TakeOff || mJediwindJumpPhase == JediwindJumpPhase::InAir)
        {
            mJediwindAiLeapAttack = false;
            // Still in the air (the controller drops its jump state for a frame
            // when a wall move lets go): keep the air hold.
            if (!MWBase::Environment::get().getWorld()->isOnGround(mPtr) && !MWBase::Environment::get().getWorld()->isFlying(mPtr))
                return true;
            // Touched down: land standing, or run straight on.
            // The long jump slides to a stop whatever is held.
            const bool slides = mJediwindJump.mLand == sLongJumpLandSequence;
            if ((standing || slides) && mUpperBodyState == UpperBodyState::WeaponEquipped)
            {
                play(mJediwindJump.mLand, false);
                mJediwindJumpPhase = JediwindJumpPhase::Landing;
                return true;
            }
            mJediwindJumpPhase = JediwindJumpPhase::None;
            return false;
        }
        if (mJediwindJumpPhase == JediwindJumpPhase::Landing)
        {
            const bool slides = mAnimation->getJediAcademySequence() == sLongJumpLandSequence;
            if ((standing || slides) && mUpperBodyState == UpperBodyState::WeaponEquipped && !finished)
                return true;
            mJediwindJumpPhase = JediwindJumpPhase::None;
            playJediwindStep(mJediwindChain->ready());
        }
        return false;
    }

    bool CharacterController::jediwindJumpGivesWay(bool swinging)
    {
        if ((mUpperBodyState != UpperBodyState::WeaponEquipped && !swinging) || mJediwindAiLeapAttack)
            return false; // an attack in the air comes first
        switch (mJediwindJumpPhase)
        {
            case JediwindJumpPhase::None:
            {
                // Taking off with the guard up: a plain jump goes on under it, and under a swing
                // any jump is a plain one.
                const Jediwind::Combat::Direction direction
                    = Jediwind::Combat::inputDirection(mJediwindMoveInput.x(), mJediwindMoveInput.y());
                if (mJumpState != JumpState_InAir
                    || (!swinging && Jediwind::Combat::jumpFlips(direction, jediwindAcrobatics())))
                    return false;
                mJediwindJump = Jediwind::Combat::jumpSequences(direction, false);
                mJediwindJumpFlips = false;
                break;
            }
            case JediwindJumpPhase::TakeOff:
                // A flip turns the whole body over: it is seen through.
                if (mJediwindJumpFlips && mAnimation->getJediAcademySequence() == mJediwindJump.mStart
                    && !mAnimation->isJediAcademyFinished())
                    return false;
                break;
            case JediwindJumpPhase::InAir:
            case JediwindJumpPhase::Landing:
                break;
        }
        // Still in the air, the air hold follows the guard; on the ground the jump is over.
        const MWBase::World& world = *MWBase::Environment::get().getWorld();
        const bool airborne = mJumpState == JumpState_InAir || (!world.isOnGround(mPtr) && !world.isFlying(mPtr));
        mJediwindJumpPhase = airborne ? JediwindJumpPhase::InAir : JediwindJumpPhase::None;
        return true;
    }

    osg::Vec2f CharacterController::jediwindLocalDirection(Jediwind::Combat::Direction direction)
    {
        using Jediwind::Combat::Direction;
        switch (direction)
        {
            case Direction::Up:
                break;
            case Direction::Forward:
                return { 0.f, 1.f };
            case Direction::Back:
                return { 0.f, -1.f };
            case Direction::Left:
                return { -1.f, 0.f };
            case Direction::Right:
                return { 1.f, 0.f };
        }
        return {};
    }

    osg::Vec3f CharacterController::jediwindKickAim() const
    {
        using Jediwind::Combat::Direction;
        const float yaw = mPtr.getRefData().getPosition().rot[2];
        const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
        const osg::Vec3f right(std::cos(yaw), -std::sin(yaw), 0.f);
        switch (mJediwindKickDirection)
        {
            case Direction::Back:
                return -forward;
            case Direction::Left:
                return -right;
            case Direction::Right:
                return right;
            case Direction::Up:
            case Direction::Forward:
                break;
        }
        return forward;
    }

    bool CharacterController::jediwindTargetAhead(float reach) const
    {
        MWWorld::Ptr target;
        if (!mPtr.getClass().getCreatureStats(mPtr).getAiSequence().getCombatTarget(target) || target.isEmpty())
            return false;
        osg::Vec3f toTarget = target.getRefData().getPosition().asVec3() - mPtr.getRefData().getPosition().asVec3();
        toTarget.z() = 0.f;
        const float distance = toTarget.normalize();
        const float yaw = mPtr.getRefData().getPosition().rot[2];
        return distance <= reach && osg::Vec3f(std::sin(yaw), std::cos(yaw), 0.f) * toTarget > 0.3f;
    }

    std::pair<MWWorld::Ptr, float> CharacterController::findJediwindKickTarget(
        const osg::Vec3f& aim, float maxDistance, std::vector<MWWorld::Ptr>* all) const
    {
        const osg::Vec3f position = mPtr.getRefData().getPosition().asVec3();
        const bool isPlayer = mPtr == getPlayer();
        const CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        std::vector<MWWorld::Ptr> nearby;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(position, maxDistance + 50.f, nearby);
        std::pair<MWWorld::Ptr, float> best{ MWWorld::Ptr(), std::numeric_limits<float>::max() };
        for (const MWWorld::Ptr& other : nearby)
        {
            if (other == mPtr || !other.getClass().isActor())
                continue;
            const CreatureStats& otherStats = other.getClass().getCreatureStats(other);
            if (otherStats.isDead() || otherStats.getKnockedDown())
                continue;
            // NPCs kick only those they fight; the player kicks anyone.
            if (!isPlayer && !stats.getAiSequence().isInCombat(other))
                continue;
            osg::Vec3f toOther = other.getRefData().getPosition().asVec3() - position;
            if (std::abs(toOther.z()) > 120.f)
                continue;
            toOther.z() = 0.f;
            const float distance = toOther.normalize();
            if (distance > maxDistance || aim * toOther <= 0.5f)
                continue;
            if (all != nullptr)
                all->push_back(other);
            if (distance < best.second)
                best = { other, distance };
        }
        return best;
    }

    void CharacterController::landJediwindKick()
    {
        using namespace Jediwind::Combat;
        const std::string who = mPtr.getCellRef().getRefId().toDebugString();
        const MWWorld::Ptr victim = findJediwindKickTarget(jediwindKickAim(), sKickReach).first;
        if (victim.isEmpty())
        {
            // Nobody alive there: a dead body at its feet is kicked away.
            const osg::Vec3f position = mPtr.getRefData().getPosition().asVec3();
            std::vector<MWWorld::Ptr> near;
            MWBase::Environment::get().getMechanicsManager()->getActorsInRange(position, sKickReach + 60.f, near);
            for (const MWWorld::Ptr& body : near)
            {
                if (body == mPtr || !jediwindIsLooseBody(body))
                    continue;
                const osg::Vec3f at = jediwindBodyPosition(body);
                osg::Vec3f to = at - position;
                if (std::abs(to.z()) > 80.f)
                    continue;
                to.z() = 0.f;
                const float distance = to.normalize();
                if (distance > sKickReach + 20.f || (distance > 25.f && jediwindKickAim() * to < 0.4f))
                    continue;
                osg::Vec3f away = jediwindKickAim() * 230.f;
                away.z() = 110.f;
                jediwindStrikeBody(body, at, away, true);
                MWBase::Environment::get().getSoundManager()->playSound3D(
                    body, ESM::RefId::stringRefId("Hand To Hand Hit"), 1.f, 1.f);
                Log(Debug::Verbose) << "Jediwind: kick of " << who << " moves the body of "
                                    << body.getCellRef().getRefId().toDebugString();
                return;
            }
            Log(Debug::Verbose) << "Jediwind: kick of " << who << " misses";
            return;
        }
        landJediwindKickOn(victim, false);
    }

    void CharacterController::sweepJediwindFoot(bool knocksDown)
    {
        using namespace Jediwind::Combat;
        const osg::Vec3f position = mPtr.getRefData().getPosition().asVec3();
        // A foot under the body hits nobody.
        constexpr float leastReach = 22.f;
        for (const std::string_view bone : { "Bip01 R Foot", "Bip01 L Foot" })
        {
            const osg::Node* node = mAnimation->getNode(bone);
            if (node == nullptr)
                continue;
            const osg::NodePathList paths = node->getParentalNodePaths();
            if (paths.empty())
                continue;
            osg::Vec3f aim = osg::Vec3f() * osg::computeLocalToWorld(paths[0]) - position;
            aim.z() = 0.f;
            if (aim.normalize() < leastReach)
                continue;
            std::vector<MWWorld::Ptr> met;
            findJediwindKickTarget(aim, sKickReach, &met);
            for (const MWWorld::Ptr& victim : met)
                if (std::find(mJediwindKickHits.begin(), mJediwindKickHits.end(), victim) == mJediwindKickHits.end())
                {
                    mJediwindKickHits.push_back(victim);
                    landJediwindKickOn(victim, knocksDown);
                }
        }
    }

    void CharacterController::landJediwindKickOn(const MWWorld::Ptr& victim, bool knocksDown)
    {
        using namespace Jediwind::Combat;
        const CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        const std::string who = mPtr.getCellRef().getRefId().toDebugString();
        CreatureStats& victimStats = victim.getClass().getCreatureStats(victim);
        const KickEffect effect = kickEffect(stats.getAttribute(ESM::Attribute::Strength).getModified(),
            victimStats.getAttribute(ESM::Attribute::Agility).getModified(), mJediwindKickInAir);
        std::map<std::string, float> damages{ { "health", effect.mHealth }, { "fatigue", effect.mFatigue } };
        {
            osg::Vec3f away = victim.getRefData().getPosition().asVec3() - mPtr.getRefData().getPosition().asVec3();
            away.z() = 0.f;
            away.normalize();
            jediwindStrikeBody(victim, jediwindMiddleOf(victim), away * 260.f + osg::Vec3f(0.f, 0.f, 60.f));
        }
        victim.getClass().onHit(victim, damages, ESM::RefId(), mPtr, true, DamageSourceType::Melee);
        MWBase::Environment::get().getSoundManager()->playSound3D(
            victim, ESM::RefId::stringRefId("Hand To Hand Hit"), 1.f, 1.f);
        const bool godmode = victim == getPlayer() && MWBase::Environment::get().getWorld()->getGodModeState();
        const bool knockedDown = !godmode && !victimStats.isDead()
            && (knocksDown
                || Misc::Rng::rollProbability(MWBase::Environment::get().getWorld()->getPrng())
                    < effect.mKnockdownChance);
        if (knockedDown)
            victimStats.setKnockedDown(true);
        if (victimStats.getKnockedDown())
        {
            // Which way the victim falls: away from the kicker.
            const float victimYaw = victim.getRefData().getPosition().rot[2];
            const osg::Vec3f victimForward(std::sin(victimYaw), std::cos(victimYaw), 0.f);
            const osg::Vec3f toKicker
                = mPtr.getRefData().getPosition().asVec3() - victim.getRefData().getPosition().asVec3();
            victimStats.getJediwindCombat().mKnockedFromBehind = victimForward * toKicker < 0.f;
        }
        Log(Debug::Verbose) << "Jediwind: kick of " << who << " hits " << victim.getCellRef().getRefId().toDebugString()
                            << (victimStats.getKnockedDown() ? " and knocks it down" : "");
        trainJediwindMove(TrainedMove::KickHit);
    }

    void CharacterController::trainJediwindMove(Jediwind::Combat::TrainedMove move)
    {
        using namespace Jediwind::Combat;
        if (mPtr != getPlayer())
            return;
        switch (trainedSkill(move))
        {
            case TrainedSkill::Acrobatics:
                mPtr.getClass().skillUsageSucceeded(
                    mPtr, ESM::Skill::Acrobatics, ESM::Skill::Acrobatics_Jump, trainingFactor(move));
                break;
            case TrainedSkill::HandToHand:
                mPtr.getClass().skillUsageSucceeded(
                    mPtr, ESM::Skill::HandToHand, ESM::Skill::Weapon_SuccessfulHit, trainingFactor(move));
                break;
            case TrainedSkill::Mysticism:
                mPtr.getClass().skillUsageSucceeded(
                    mPtr, ESM::Skill::Mysticism, ESM::Skill::Spellcast_Success, trainingFactor(move));
                break;
        }
    }

    float CharacterController::getJediwindSwingSpeed() const
    {
        if (mWeapon.isEmpty() || mWeapon.getType() != ESM::Weapon::sRecordId)
            return 1.f;
        if (jediwindDuelApplies(mPtr))
            return Jediwind::Combat::sDuelSwingSpeed;
        const MWWorld::Class& cls = mPtr.getClass();
        return Jediwind::Combat::swingSpeed(mWeapon.get<ESM::Weapon>()->mBase->mData.mSpeed,
            cls.getSkill(mPtr, mWeapon.getClass().getEquipmentSkill(mWeapon)),
            cls.getCreatureStats(mPtr).getFatigueTerm());
    }

    bool CharacterController::updateJediwindKnockdown(float duration)
    {
        using namespace Jediwind::Combat;
        const bool downed = mHitState == CharState_KnockDown && !isDead();
        if (!downed)
        {
            if (mJediwindDownPhase != JediwindDownPhase::None)
            {
                mJediwindDownPhase = JediwindDownPhase::None;
                mJediwindKnockdown.clear();
                mAnimation->setJediAcademyRootAtRest(false);
                if (mJediwindChain)
                    playJediwindStep(mJediwindChain->ready());
            }
            return false;
        }
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        const bool finished = mAnimation->getJediAcademySequence().empty() || mAnimation->isJediAcademyFinished();
        const bool isPlayer = mPtr == getPlayer();
        const int jumpLevel = jediwindJumpLevel();
        const auto anyVariant = [] {
            return static_cast<unsigned>(Misc::Rng::rollDice(6, MWBase::Environment::get().getWorld()->getPrng()));
        };
        const auto playersGetUp = [&] {
            return choosePlayerGetUp(mJediwindKnockdown, mJediwindMoveInput.x(), mJediwindMoveInput.y(),
                combat.mHoldsJump || mJediwindJumpInput, jumpLevel, anyVariant());
        };
        switch (mJediwindDownPhase)
        {
            case JediwindDownPhase::None:
            {
                // Only saber wielders whose Jedi Academy animation runs.
                const bool saber = mJediwindChain && !mJediwindUnsupported
                    && ((mJediwindChain->getStyle() != SaberStyle::None && Settings::jediwind().mMeleeAsSabers)
                        || (Settings::jediwind().mJediAcademyReactions && mPtr.getClass().isNpc()
                            && !mAnimation->isJediwindFirstPerson()));
                const bool fromBehind = std::exchange(combat.mKnockedFromBehind, false);
                if (!saber)
                    return false;
                const std::string knockdown = knockdownSequence(fromBehind, mJediwindKnockdownCount++);
                if (!mAnimation->playJediAcademy(knockdown, 1.f, false, true))
                    return false;
                mAnimation->setJediAcademyUpperBodyOnly(false);
                mAnimation->setJediAcademyRootAtRest(true);
                mJediwindSequence = knockdown;
                mJediwindKnockdown = knockdown;
                mJediwindDownPhase = JediwindDownPhase::Falling;
                mJediwindDownTime = 0.f;
                mJediwindGetUp = {};
                setJediwindFlight(false);
                mJediwindWall = WallMove::None;
                mJediwindFacing.reset();
                Jediwind::Combat::countClash(); // diagnostics: JEDIWIND_SCREENSHOT_ON_CLASH shoots knockdowns too
                mJediwindSpecial = SpecialMove::None;
                mJediwindSpecialAttack = false;
                mJediwindBladeSwing = false;
                mJediwindJumpPhase = JediwindJumpPhase::None;
                mJediwindChain->ready();
                Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                    << " is knocked down: " << knockdown;
                return true;
            }
            case JediwindDownPhase::Falling:
                mJediwindDownTime += duration;
                // The player is up the sooner the better they know the Force jump.
                if (isPlayer
                    && mAnimation->getJediAcademyDuration(mJediwindKnockdown) - mJediwindDownTime
                        <= knockdownRiseLead(jumpLevel)
                    && startJediwindGetUp(playersGetUp()))
                    return true;
                if (finished)
                {
                    mJediwindDownPhase = JediwindDownPhase::Lying;
                    mJediwindDownTime = 0.f;
                }
                return true;
            case JediwindDownPhase::Lying:
                mJediwindDownTime += duration;
                // The player lies there until they choose (or for long enough).
                if (isPlayer && startJediwindGetUp(playersGetUp()))
                    return true;
                if (mJediwindDownTime >= (isPlayer ? sPlayerKnockdownLieTime : sKnockdownLieTime))
                {
                    // NPCs roll back away from their enemy now and then (a Force user's feet
                    // catch whoever is there), and one who knows the Force jump springs up.
                    GetUp getUp{ getUpSequence(mJediwindKnockdown) };
                    if (!isPlayer)
                    {
                        const bool jumps
                            = jumpLevel > 0 && mJediwindChain && jediwindNpcUsesForce(mJediwindChain->getStyle());
                        if (Misc::Rng::rollProbability(MWBase::Environment::get().getWorld()->getPrng()) < 0.3f)
                            getUp = { getUpRollSequence(mJediwindKnockdown, Direction::Back), Direction::Back, jumps };
                        else if (jumps)
                            getUp = { springUpSequence(mJediwindKnockdown, anyVariant()), Direction::Up, false, true };
                    }
                    if (!startJediwindGetUp(getUp) && !startJediwindGetUp({ getUpSequence(mJediwindKnockdown) }))
                        mJediwindDownPhase = JediwindDownPhase::Done;
                }
                return true;
            case JediwindDownPhase::GettingUp:
            {
                mJediwindDownTime += duration;
                const float length = mAnimation->getJediAcademyDuration(mJediwindGetUp.mSequence);
                if (mJediwindGetUp.mKicks)
                    if (const FootSweep sweep = getUpSweep(length);
                        mJediwindDownTime >= sweep.mFrom && mJediwindDownTime <= sweep.mUntil)
                        sweepJediwindFoot(true);
                // Sprung to the feet, the player is free again as soon as they have landed.
                const bool acts = isPlayer && mJediwindGetUp.mSprings && mJediwindDownTime >= length * sSpringUpFree
                    && (combat.mDownAttack || mJediwindMoveInput.length2() > 0.25f);
                if (finished || acts)
                    mJediwindDownPhase = JediwindDownPhase::Done;
                return true;
            }
            case JediwindDownPhase::Done:
                return true;
        }
        return true;
    }

    bool CharacterController::startJediwindGetUp(const Jediwind::Combat::GetUp& getUp)
    {
        if (getUp.mSequence.empty() || !mAnimation->hasJediAcademySequence(getUp.mSequence)
            || !mAnimation->playJediAcademy(getUp.mSequence, 1.f, false, true))
            return false;
        mJediwindSequence = getUp.mSequence;
        mJediwindGetUp = getUp;
        mJediwindKickHits.clear();
        mJediwindDownTime = 0.f;
        mJediwindDownPhase = JediwindDownPhase::GettingUp;
        if (getUp.mKicks || getUp.mSprings)
            playJediwindForceSound(Jediwind::Combat::forcePowerSound(Jediwind::Combat::ForcePower::Jump));
        Jediwind::Combat::countClash(); // diagnostics: JEDIWIND_SCREENSHOT_ON_CLASH shoots acrobatics too
        Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                            << " gets up: " << getUp.mSequence;
        return true;
    }

    bool CharacterController::updateJediwindReaction()
    {
        using namespace Jediwind::Combat;
        const bool able = Settings::jediwind().mJediAcademyReactions && mPtr.getClass().isNpc() && !mJediwindUnsupported
            && !mAnimation->isJediwindFirstPerson();
        JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        const HitSide side = static_cast<HitSide>(combat.mHitFrom);
        const auto start = [&](std::string_view sequence, JediwindReaction reaction) {
            if (!mAnimation->playJediAcademy(sequence, 1.f, false, true))
                return false;
            mAnimation->setJediAcademyUpperBodyOnly(false);
            mAnimation->setJediAcademyRootAtRest(true);
            mJediwindSequence = sequence;
            mJediwindReaction = reaction;
            mJediwindSpecial = SpecialMove::None;
            mJediwindSpecialAttack = false;
            mJediwindBladeSwing = false;
            mJediwindJumpPhase = JediwindJumpPhase::None;
            if (mJediwindChain)
                mJediwindChain->ready();
            Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                << (reaction == JediwindReaction::Death ? " dies: " : " flinches: ") << sequence;
            return true;
        };
        const auto end = [&] {
            mJediwindReaction = JediwindReaction::None;
            mAnimation->setJediAcademyRagdoll(false);
            mAnimation->setJediAcademyRootAtRest(false);
            mAnimation->stopJediAcademy();
            mJediwindSequence.clear();
        };
        if (!able)
        {
            if (mJediwindReaction != JediwindReaction::None)
                end();
            return false;
        }
        Misc::Rng::Generator& prng = MWBase::Environment::get().getWorld()->getPrng();
        if (isDead())
        {
            // Something stopped its animation, or its model was made anew: the body is laid
            // down again, or Morrowind's own death would show.
            const bool lost = mJediwindReaction == JediwindReaction::Death
                && (mAnimation->getJediAcademySequence().empty()
                    || (Settings::jediwind().mRagdollDeaths && !mAnimation->isJediAcademyRagdoll()));
            if (mJediwindReaction != JediwindReaction::Death || lost)
            {
                // A body that was already dead when it came into view lies as it fell.
                const bool alreadyDown = !mJediwindSeenAlive || lost;
                std::string death = alreadyDown ? combat.mDeathSequence : std::string();
                if (death.empty() || !mAnimation->hasJediAcademySequence(death))
                {
                    death = deathSequence(side, Misc::Rng::rollDice(64, prng));
                    combat.mBodyAtRest.clear();
                }
                if (!start(death, JediwindReaction::Death))
                    return false;
                combat.mDeathSequence = death;
                if (alreadyDown)
                {
                    mAnimation->setJediAcademyProgress(1.f);
                    mAnimation->skipJediAcademyFade();
                }
                if (Settings::jediwind().mRagdollDeaths)
                {
                    // The body is shoved away from the blow that killed it (+Y is its front).
                    constexpr float shove = 70.f;
                    osg::Vec3f push;
                    const std::optional<JediwindBlow> blow
                        = alreadyDown ? std::nullopt : jediwindTakeLastBlow(mPtr);
                    const bool shoved = !alreadyDown && combat.mShoveTime > 0.f;
                    if (!alreadyDown && !blow && !shoved)
                        switch (side)
                        {
                            case HitSide::Front:
                                push.y() = -shove;
                                break;
                            case HitSide::Back:
                                push.y() = shove;
                                break;
                            case HitSide::Left:
                                push.x() = shove;
                                break;
                            case HitSide::Right:
                                push.x() = -shove;
                                break;
                        }
                    if (lost)
                        mAnimation->setJediAcademyRagdoll(false);
                    mAnimation->setJediAcademyRagdoll(true, push);
                    if (alreadyDown)
                        mAnimation->layJediAcademyRagdoll(combat.mBodyAtRest);
                    if (blow)
                        mAnimation->strikeJediAcademyRagdoll(blow->mAt, blow->mVelocity, blow->mWhole);
                    if (shoved)
                    {
                        // Killed while a Force push or pull carries it: it flies on.
                        mAnimation->strikeJediAcademyRagdoll(
                            jediwindMiddleOf(mPtr), osg::Vec3f(combat.mShoveX, combat.mShoveY, 90.f), true);
                        combat.mShoveTime = 0.f;
                    }
                    Log(Debug::Verbose) << "Jediwind: the body of " << mPtr.getCellRef().getRefId().toDebugString()
                                        << (alreadyDown ? " lies as it fell"
                                                : shoved     ? " is thrown by the Force"
                                                : blow ? " takes its killing blow along"
                                                       : " falls from the side it was hit")
                                        << (blow ? " at " + std::to_string(blow->mVelocity.length()) : std::string());
                }
            }
            else if (mAnimation->isJediAcademyRagdollAtRest())
                combat.mBodyAtRest = mAnimation->getJediAcademyRagdollPoints();
            else if (mAnimation->isJediAcademyRagdollAlone())
                combat.mBodyAtRest.clear(); // on the move
            return true;
        }
        mJediwindSeenAlive = true;
        combat.mDeathSequence.clear();
        combat.mBodyAtRest.clear();
        if (mJediwindReaction == JediwindReaction::Death) // brought back to life
            end();
        if (mHitState == CharState_Hit || mHitState == CharState_SwimHit)
        {
            if (mJediwindReaction != JediwindReaction::Pain
                && !start(painSequence(side, Misc::Rng::rollDice(64, prng)), JediwindReaction::Pain))
                return false;
            return true;
        }
        if (mJediwindReaction == JediwindReaction::Pain)
        {
            mJediwindReaction = JediwindReaction::None;
            mAnimation->setJediAcademyRootAtRest(false);
            if (mJediwindChain && mJediwindChain->getStyle() != SaberStyle::None)
                playJediwindStep(mJediwindChain->ready());
            else
            {
                mAnimation->stopJediAcademy();
                mJediwindSequence.clear();
            }
        }
        return false;
    }

    void CharacterController::setJediwindFlight(bool flight)
    {
        if (!mPtr.getClass().isActor())
            return;
        JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        combat.mAcrobaticFlight = flight;
        combat.mFlightMomentum = false;
        if (flight)
            mJediwindSafeFall = true;
    }

    bool CharacterController::updateJediwindRoll(float duration, Jediwind::Combat::SaberStyle style)
    {
        using namespace Jediwind::Combat;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        const bool sneaking = stats.getStance(CreatureStats::Stance_Sneak);
        const bool crouchPressed = sneaking && !mJediwindSneakBefore;
        mJediwindSneakBefore = sneaking;
        JediwindCombatState& combat = stats.getJediwindCombat();
        int dodgeRequest = std::exchange(combat.mDodgeRequest, -1);
        const bool hopRequest = dodgeRequest >= JediwindCombatState::sDodgeHop;
        if (hopRequest)
            dodgeRequest -= JediwindCombatState::sDodgeHop;
        const bool attackHeld = stats.getAttackingOrSpell();
        const bool attackPressed = attackHeld && !mJediwindRollAttackBefore;
        mJediwindRollAttackBefore = attackHeld;
        if (mJediwindRoll != Direction::Up)
        {
            // A roll plays to its end unless the actor is hit, knocked down or killed.
            mJediwindRollTime += duration;
            const bool interrupted = isDead() || isKnockedDown() || isKnockedOut() || mHitState != CharState_None;
            // Once it has carried the actor clear, moving on or attacking ends a roll or a hop
            // there instead of waiting out the rest of the sequence: the stance, the stride
            // or the swing blends in from where the body is.
            const bool moving = mJediwindMoveInput.length2() > 0.25f;
            const bool leave = mJediwindHop ? mJediwindRollTime >= sHopCancelTime && (moving || attackHeld)
                                            : mJediwindRollTime >= sRollMoveTime && moving;
            if (!interrupted && leave)
            {
                mJediwindRoll = Direction::Up;
                mJediwindHop = false;
                mJediwindRollStabPlanned = false;
                if (mJediwindChain)
                    playJediwindStep(mJediwindChain->ready());
                return false;
            }
            // An attack pressed during the roll ends it in a rising stab (Jedi Academy's roll stab).
            constexpr float rollStabFrom = 0.1f;
            // An NPC that planned the stab strikes once its target is close and in front.
            constexpr float sAiRollStabFrom = 0.2f;
            const bool aiStabNow = mJediwindRollStabPlanned && mJediwindRollTime >= sAiRollStabFrom
                && jediwindTargetAhead(sAiRollStabReach);
            if (aiStabNow)
                mJediwindRollStabPlanned = false;
            if (!interrupted && !mJediwindHop && (attackPressed || aiStabNow) && mJediwindRollTime >= rollStabFrom
                && style != SaberStyle::None)
            {
                const Direction rolled = mJediwindRoll;
                mJediwindRoll = Direction::Up;
                if (startJediwindSpecial(false, SpecialMove::RollStab))
                    return true;
                mJediwindRoll = rolled; // not affordable: the roll goes on
            }
            if (!interrupted && !mAnimation->getJediAcademySequence().empty() && !mAnimation->isJediAcademyFinished())
                return true;
            mJediwindRoll = Direction::Up;
            mJediwindHop = false;
            if (mJediwindChain && !interrupted)
                playJediwindStep(mJediwindChain->ready());
            return false;
        }
        // Jedi Academy: crouch pressed while moving rolls that way, on the ground with a saber ready.
        // The duel AI asks for its rolls directly (requestJediwindRoll).
        // A Lua script's dodge (double-tapped direction or the dodge key) is asked the same way.
        Direction aiRoll = std::exchange(mJediwindAiRoll, Direction::Up);
        const bool aiHop = std::exchange(mJediwindAiHop, false) && aiRoll != Direction::Up;
        const bool aiStab = std::exchange(mJediwindAiRollStab, false) && aiRoll != Direction::Up;
        if (dodgeRequest > static_cast<int>(Direction::Up) && dodgeRequest <= static_cast<int>(Direction::Right))
            aiRoll = static_cast<Direction>(dodgeRequest);
        const Direction direction
            = aiRoll != Direction::Up ? aiRoll : inputDirection(mJediwindMoveInput.x(), mJediwindMoveInput.y());
        if ((!crouchPressed && aiRoll == Direction::Up) || direction == Direction::Up || style == SaberStyle::None || !mJediwindChain || mJumpState != JumpState_None || isDead()
            || isKnockedDown() || isKnockedOut() || mHitState != CharState_None || mJediwindUnsupported
            || mJediwindSpecial != SpecialMove::None // a special move plays out first
            || mUpperBodyState != UpperBodyState::WeaponEquipped)
        {
            if (aiRoll != Direction::Up)
                Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                    << " cannot dodge now (style " << static_cast<int>(style) << ", jump "
                                    << static_cast<int>(mJumpState) << ", hit " << static_cast<int>(mHitState)
                                    << ", upper body " << static_cast<int>(mUpperBodyState) << ")";
            return false;
        }
        // A hop (a Lua script's double tap) where the library has it, else the roll.
        const bool hop = (hopRequest || aiHop) && aiRoll != Direction::Up
            && mAnimation->hasJediAcademySequence(hopSequence(direction));
        const float cost = jediwindAcrobaticCost(mPtr, hop ? sHopFatigue : sRollFatigue);
        if (stats.getFatigue().getCurrent() < cost)
            return false;
        const std::string sequence = hop ? hopSequence(direction) : rollSequence(direction, jediwindAcrobatics());
        if (sequence.empty() || !mAnimation->playJediAcademy(sequence, 1.f, false, true))
            return false;
        mAnimation->setJediAcademyUpperBodyOnly(false);
        mJediwindSequence = sequence;
        mJediwindRoll = direction;
        mJediwindHop = hop;
        mJediwindRollStabPlanned = aiStab && !hop;
        mJediwindRollTime = 0.f;
        mJediwindChain->ready();
        DynamicStat<float> fatigue = stats.getFatigue();
        fatigue.setCurrent(fatigue.getCurrent() - cost);
        stats.setFatigue(fatigue);
        Jediwind::Combat::countClash(); // diagnostics: JEDIWIND_SCREENSHOT_ON_CLASH shoots acrobatics too
        Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                            << (hop ? " hops " : " rolls ") << sequence;
        if (!hop)
            trainJediwindMove(TrainedMove::Roll);
        return true;
    }

    bool CharacterController::startJediwindWallMove()
    {
        using namespace Jediwind::Combat;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        const float cost = jediwindAcrobaticCost(mPtr, sWallMoveFatigue);
        if (mJediwindWall != WallMove::None || stats.getFatigue().getCurrent() < cost)
            return false;
        const MWPhysics::RayCastingInterface* rayCasting = MWBase::Environment::get().getWorld()->getRayCasting();
        const osg::Vec3f halfExtents = MWBase::Environment::get().getWorld()->getHalfExtents(mPtr);
        const osg::Vec3f chest = mPtr.getRefData().getPosition().asVec3() + osg::Vec3f(0.f, 0.f, halfExtents.z());
        const float yaw = mPtr.getRefData().getPosition().rot[2];
        const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
        const osg::Vec3f right(std::cos(yaw), -std::sin(yaw), 0.f);
        const int mask = MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door;
        // Jedi Academy: one who has mastered the Force jump takes hold of a wall the keys point at
        // (forward and to a side together is a run along it).
        const MWMechanics::JediwindCombatState& combat = stats.getJediwindCombat();
        const bool alongWall = mJediwindMoveInput.y() > 0.5f && std::abs(mJediwindMoveInput.x()) > 0.3f;
        if (const WallMove grab = wallGrabToward(mJediwindMoveInput.x(), mJediwindMoveInput.y());
            grab != WallMove::None && !alongWall && mPtr == getPlayer()
            && jediwindJumpLevel() >= sWallGrabJumpLevel
            && combat.mForce >= sWallGrabForce && (mJediwindAirTime >= sWallGrabAirTime || mJediwindSafeFall)
            && mPtr.getRefData().getPosition().pos[2] - mJediwindGroundHeight <= sWallGrabHeight)
        {
            const osg::Vec3f toward = grab == WallMove::GrabAhead ? forward
                : grab == WallMove::GrabBack                      ? -forward
                : grab == WallMove::GrabLeft                      ? -right
                                                                  : right;
            const MWPhysics::RayCastingResult wall
                = rayCasting->castRay(chest, chest + toward * sWallReach, { mPtr }, {}, mask);
            if (wall.mHit && std::abs(wall.mHitNormal.z()) <= sWallSlope && toward * wall.mHitNormal < -0.7f
                && startJediwindLeap(grab, wall.mHitNormal))
                return true;
        }
        const auto wallAt = [&](const osg::Vec3f& direction) {
            return rayCasting->castRay(chest, chest + direction * sWallReach, { mPtr }, {}, mask).mHit;
        };
        const WallMove move = chooseWallMove(wallAt(-right), wallAt(right), wallAt(forward), mJediwindMoveInput.y());
        const std::string sequence = wallMoveSequence(move);
        if (sequence.empty() || !mAnimation->playJediAcademy(sequence, 1.f, false, true))
            return false;
        mAnimation->setJediAcademyUpperBodyOnly(false);
        mJediwindSequence = sequence;
        mJediwindWall = move;
        mJediwindWallTime = 0.f;
        setJediwindFlight(true);
        DynamicStat<float> fatigue = stats.getFatigue();
        fatigue.setCurrent(fatigue.getCurrent() - cost);
        stats.setFatigue(fatigue);
        Jediwind::Combat::countClash(); // diagnostics: JEDIWIND_SCREENSHOT_ON_CLASH shoots acrobatics too
        Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString() << " wall move "
                            << sequence;
        trainJediwindMove(TrainedMove::WallMove);
        return true;
    }

    bool CharacterController::startJediwindLeap(Jediwind::Combat::WallMove move, const osg::Vec3f& wallNormal)
    {
        using namespace Jediwind::Combat;
        const std::string sequence = wallMoveSequence(move);
        if (sequence.empty() || !mAnimation->playJediAcademy(sequence, 1.f, false, true))
            return false;
        mAnimation->setJediAcademyUpperBodyOnly(false);
        mJediwindSequence = sequence;
        mJediwindWall = move;
        mJediwindWallTime = 0.f;
        mJediwindWallStuck = 0.f;
        mJediwindWallAt = mPtr.getRefData().getPosition().asVec3();
        mJediwindChain->ready();
        if (mJediwindForcePower == ForcePower::Jump)
            mJediwindForcePower = ForcePower::None;
        setJediwindFlight(true);
        // The side that the move has toward the wall is turned square to it.
        mJediwindFacing.reset();
        if (move == WallMove::LongJump)
            mJediwindFacing = mPtr.getRefData().getPosition().rot[2];
        else if (wallMoveFixesFacing(move))
        {
            float facing = std::atan2(-wallNormal.x(), -wallNormal.y());
            if (move == WallMove::GrabBack)
                facing += osg::PIf;
            else if (move == WallMove::GrabLeft)
                facing += osg::PI_2f;
            else if (move == WallMove::GrabRight)
                facing -= osg::PI_2f;
            mJediwindFacing = static_cast<float>(Misc::normalizeAngle(facing));
        }
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        if (const float force = move == WallMove::LongJump ? sLongJumpForce : isWallGrab(move) ? sWallGrabForce : 0.f;
            force > 0.f)
        {
            combat.mForce = std::max(0.f, combat.mForce - force);
            combat.mForceRegenDelay = sForceRegenDelay;
        }
        if (!isWallGrab(move)) // which sounds as it lets go
            playJediwindForceSound(forcePowerSound(ForcePower::Jump));
        Jediwind::Combat::countClash(); // diagnostics: JEDIWIND_SCREENSHOT_ON_CLASH shoots acrobatics too
        Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString() << " wall move "
                            << sequence;
        trainJediwindMove(TrainedMove::WallMove);
        return true;
    }

    bool CharacterController::startJediwindGroundLeap()
    {
        using namespace Jediwind::Combat;
        const MWBase::World& world = *MWBase::Environment::get().getWorld();
        if (mPtr != getPlayer() || !mJediwindJumpInput || mJediwindJumpInputBefore || !mJediwindChain
            || mJediwindWall != WallMove::None || mJediwindForcePower != ForcePower::None
            || !(jediwindHandsFree()
                || (mJediwindChain->getStyle() != SaberStyle::None
                    && mUpperBodyState == UpperBodyState::WeaponEquipped))
            || mHitState != CharState_None || isDead() || isKnockedDown() || isKnockedOut() || !world.isOnGround(mPtr)
            || world.isFlying(mPtr) || world.isSwimming(mPtr))
            return false;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        if (stats.getStance(CreatureStats::Stance_Sneak))
            return false;
        const MWMechanics::JediwindCombatState& combat = stats.getJediwindCombat();
        const int level = jediwindJumpLevel();
        const float yaw = mPtr.getRefData().getPosition().rot[2];
        const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
        const osg::Vec3f right(std::cos(yaw), -std::sin(yaw), 0.f);
        const osg::Vec2f input = mJediwindMoveInput;
        if (level >= sWallGrabJumpLevel && mJediwindSinceSpeed <= sLongJumpWindow && input.y() > 0.5f
            && std::abs(input.x()) < 0.3f && combat.mForce >= sLongJumpForce)
            return startJediwindLeap(WallMove::LongJump, osg::Vec3f());
        // Along a wall beside, or (running at a wall one jumps a little before it) up one ahead.
        if (startJediwindWallRun(level, sWallReach + 25.f))
            return true;
        mJediwindSinceGroundJump = 0.f;

        const osg::Vec3f chest
            = mPtr.getRefData().getPosition().asVec3() + osg::Vec3f(0.f, 0.f, world.getHalfExtents(mPtr).z());
        const auto wallAt = [&](const osg::Vec3f& direction, float reach) {
            const MWPhysics::RayCastingResult wall = world.getRayCasting()->castRay(chest, chest + direction * reach,
                { mPtr }, {}, MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door);
            const bool good = wall.mHit && std::abs(wall.mHitNormal.z()) <= sWallSlope
                && direction * wall.mHitNormal < -0.7f;
            return good ? std::optional<osg::Vec3f>(wall.mHitNormal) : std::nullopt;
        };
        const WallMove move = chooseGroundWallMove(wallAt(-right, sWallReach).has_value(),
            wallAt(right, sWallReach).has_value(), false, input.x(), input.y(), level);
        const float cost = jediwindAcrobaticCost(mPtr, sWallMoveFatigue);
        if (move == WallMove::None || stats.getFatigue().getCurrent() < cost || !startJediwindLeap(move, osg::Vec3f()))
            return false;
        DynamicStat<float> fatigue = stats.getFatigue();
        fatigue.setCurrent(fatigue.getCurrent() - cost);
        stats.setFatigue(fatigue);
        return true;
    }

    bool CharacterController::startJediwindWallRun(int level, float reachAhead)
    {
        using namespace Jediwind::Combat;
        const osg::Vec2f input = mJediwindMoveInput;
        if (level < sWallFlipJumpLevel || input.y() <= 0.5f)
            return false;
        const MWBase::World& world = *MWBase::Environment::get().getWorld();
        const osg::Vec3f chest
            = mPtr.getRefData().getPosition().asVec3() + osg::Vec3f(0.f, 0.f, world.getHalfExtents(mPtr).z());
        const float yaw = mPtr.getRefData().getPosition().rot[2];
        const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
        const auto cast = [&](const osg::Vec3f& direction, float reach) {
            return world.getRayCasting()->castRay(chest, chest + direction * reach, { mPtr }, {},
                MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door);
        };
        if (std::abs(input.x()) > 0.3f)
        {
            const osg::Vec3f side = osg::Vec3f(std::cos(yaw), -std::sin(yaw), 0.f) * (input.x() > 0.f ? 1.f : -1.f);
            return cast(side, sWallReach).mHit && startJediwindWallMove();
        }
        const MWPhysics::RayCastingResult wall = cast(forward, reachAhead);
        if (!wall.mHit || std::abs(wall.mHitNormal.z()) > sWallSlope || forward * wall.mHitNormal >= -0.7f)
            return false;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        const float cost = jediwindAcrobaticCost(mPtr, sWallMoveFatigue);
        if (stats.getFatigue().getCurrent() < cost
            || !startJediwindLeap(chooseGroundWallMove(false, false, true, 0.f, input.y(), level), wall.mHitNormal))
            return false;
        DynamicStat<float> fatigue = stats.getFatigue();
        fatigue.setCurrent(fatigue.getCurrent() - cost);
        stats.setFatigue(fatigue);
        return true;
    }

    bool CharacterController::startJediwindLateWallRun()
    {
        using namespace Jediwind::Combat;
        if (mPtr != getPlayer() || mJediwindSinceGroundJump <= 0.f || mJediwindSinceGroundJump > sLateWallRun
            || !mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat().mHoldsJump || !mJediwindChain
            || mJediwindWall != WallMove::None || mHitState != CharState_None || isDead() || isKnockedDown()
            || isKnockedOut() || MWBase::Environment::get().getWorld()->isOnGround(mPtr)
            || MWBase::Environment::get().getWorld()->isSwimming(mPtr)
            || !(jediwindHandsFree()
                || (mJediwindChain->getStyle() != SaberStyle::None
                    && mUpperBodyState == UpperBodyState::WeaponEquipped)))
            return false;
        return startJediwindWallRun(jediwindJumpLevel(), sWallReach);
    }

    std::optional<bool> CharacterController::updateJediwindLeap(float duration, bool interrupted, bool pressed)
    {
        using namespace Jediwind::Combat;
        const WallMove move = mJediwindWall;
        if (!wallMoveFixesFacing(move))
            return std::nullopt;
        MWBase::World* world = MWBase::Environment::get().getWorld();
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        const std::string who = mPtr.getCellRef().getRefId().toDebugString();
        const osg::Vec3f position = mPtr.getRefData().getPosition().asVec3();
        const osg::Vec3f half = world->getHalfExtents(mPtr);
        const osg::Vec3f chest = position + osg::Vec3f(0.f, 0.f, half.z());
        const float yaw = mJediwindFacing.value_or(mPtr.getRefData().getPosition().rot[2]);
        const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
        const auto cast = [&](const osg::Vec3f& from, const osg::Vec3f& to) {
            return world->getRayCasting()->castRay(
                from, to, { mPtr }, {}, MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door);
        };
        // Something in the way: hardly getting on for a while.
        const WallVelocity wanted = wallMoveVelocity(move, mJediwindWallTime);
        const bool flat = move == WallMove::LongJump;
        const float way = flat ? (position - mJediwindWallAt) * forward : position.z() - mJediwindWallAt.z();
        const float speed = flat ? wanted.mForward : wanted.mUp;
        mJediwindWallAt = position;
        mJediwindWallStuck = way < 0.25f * speed * duration ? mJediwindWallStuck + duration : 0.f;
        constexpr float stuckTime = 0.15f;
        const bool stuck = mJediwindWallStuck > stuckTime;
        // The pose the jump goes on with, and the way it comes down.
        const auto fall = [&](const std::string& sequence, Direction direction) {
            mJediwindJump = forceJumpSequences(direction);
            mJediwindJump.mStart = sequence;
            mJediwindJumpFlips = true;
            mJediwindWall = WallMove::None;
            mJediwindFacing.reset();
            setJediwindFlight(false);
            mJediwindJumpPhase = JediwindJumpPhase::TakeOff;
        };

        combat.mFlightMomentum = wallMoveKeepsSpeed(move, mJediwindWallTime);
        if (interrupted)
        {
            fall(mJediwindSequence, Direction::Forward);
            return false;
        }
        if (move == WallMove::RunUp)
        {
            WallMove next = WallMove::None;
            const bool wall = cast(chest, chest + forward * (sWallReach + 40.f)).mHit;
            const osg::Vec3f top = position + osg::Vec3f(0.f, 0.f, half.z() * 2.f - 10.f);
            if (!wall)
                next = WallMove::RunUpOver;
            else if ((pressed && mJediwindWallTime >= sRunUpFlipFrom) || mJediwindMoveInput.y() < 0.3f || stuck
                || mJediwindWallTime >= wallMoveTime(move) || cast(top, top + osg::Vec3f(0.f, 0.f, 40.f)).mHit)
                next = WallMove::RunUpFlip;
            if (next == WallMove::None)
                return true;
            mJediwindWall = next;
            mJediwindWallTime = 0.f;
            mJediwindSequence = wallMoveSequence(next);
            mAnimation->playJediAcademy(mJediwindSequence, 1.f, false, true);
            combat.mFlightMomentum = true;
            playJediwindForceSound(forcePowerSound(ForcePower::Jump));
            Log(Debug::Verbose) << "Jediwind: " << who << " wall move " << mJediwindSequence << " after "
                                << position.z() - mJediwindGroundHeight << " units up";
            return true;
        }
        if (move == WallMove::LongJump)
        {
            // Square into a wall: taken hold of.
            if (const MWPhysics::RayCastingResult wall = cast(chest, chest + forward * (half.x() + 45.f));
                wall.mHit && std::abs(wall.mHitNormal.z()) <= sWallSlope
                && forward * wall.mHitNormal < -sLongJumpGrabFacing)
            {
                mJediwindSpecial = SpecialMove::None;
                if (startJediwindLeap(WallMove::GrabAhead, wall.mHitNormal))
                    return true;
            }
            const float length = wallMoveTime(move);
            if (mJediwindSpecial != SpecialMove::None)
                mJediwindSpecialTime += duration;
            else if (mJediwindAttackHeld && !mJediwindSpecialAttack && mJediwindChain->getStyle() != SaberStyle::None
                && mAnimation->playJediAcademy(sLongJumpAttackSequence, 1.f, false, true))
            {
                // The blade comes down in mid-leap, and the leap ends with that.
                mJediwindSequence = sLongJumpAttackSequence;
                mJediwindSpecial = SpecialMove::JumpAttack;
                mJediwindSpecialSequence = mJediwindSequence;
                mJediwindSpecialTime = 0.f;
                mJediwindSpecialAttack = true;
                mJediwindEndNativeAttack = true;
                mJediwindSwingOwed = false;
                mJediwindSpecialHits.clear();
                mJediwindWallTime = std::max(
                    mJediwindWallTime, length + 0.15f - mAnimation->getJediAcademyDuration(mJediwindSequence));
                Log(Debug::Verbose) << "Jediwind: " << who << " starts special move " << mJediwindSequence;
            }
            // The ground comes up to meet it.
            constexpr float offGroundTime = 0.4f;
            const bool ground = mJediwindWallTime > offGroundTime
                && cast(position + osg::Vec3f(0.f, 0.f, 30.f), position - osg::Vec3f(0.f, 0.f, 12.f)).mHit;
            if (!stuck && !ground && mJediwindWallTime < length)
                return true;
            fall(mJediwindSequence, Direction::Forward);
            mJediwindJump.mLand = sLongJumpLandSequence;
            return false;
        }
        if (isWallGrab(move) && mJediwindWallTime >= sWallGrabHold && mJediwindWallTime - duration < sWallGrabHold)
            playJediwindForceSound(forcePowerSound(ForcePower::Jump));
        if (mJediwindWallTime < wallMoveTime(move))
            return true;
        Direction away = Direction::Back;
        if (move == WallMove::GrabBack || move == WallMove::RunUpOver)
            away = Direction::Forward;
        else if (move == WallMove::GrabLeft)
            away = Direction::Right;
        else if (move == WallMove::GrabRight)
            away = Direction::Left;
        fall(wallMoveSequence(move), away);
        if (isWallGrab(move))
            mJediwindNoControl = sWallGrabNoControl;
        return false;
    }

    bool CharacterController::updateJediwindWallMove(float duration)
    {
        using namespace Jediwind::Combat;
        if (mJediwindWall == WallMove::None)
            return false;
        mJediwindWallTime += duration;
        const bool interrupted = isDead() || isKnockedDown() || isKnockedOut() || mHitState != CharState_None;
        // Jump again during a run: leap off the wall.
        const bool pressed = mJediwindJumpInput && !mJediwindJumpInputBefore;
        if (const std::optional<bool> leaping = updateJediwindLeap(duration, interrupted, pressed))
            return *leaping;
        const WallMove flipOff = wallRunFlipOff(mJediwindWall);
        if (!interrupted && pressed && flipOff != WallMove::None && mJediwindWallTime > 0.2f
            && mAnimation->playJediAcademy(wallMoveSequence(flipOff), 1.f, false, true))
        {
            mJediwindSequence = wallMoveSequence(flipOff);
            mJediwindWall = flipOff;
            mJediwindWallTime = 0.f;
            Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString() << " wall move "
                                << mJediwindSequence;
            return true;
        }
        // A run ends early where the wall does.
        bool wallGone = false;
        if (mJediwindWall == WallMove::RunLeft || mJediwindWall == WallMove::RunRight)
        {
            const osg::Vec3f halfExtents = MWBase::Environment::get().getWorld()->getHalfExtents(mPtr);
            const osg::Vec3f chest = mPtr.getRefData().getPosition().asVec3() + osg::Vec3f(0.f, 0.f, halfExtents.z());
            const float yaw = mPtr.getRefData().getPosition().rot[2];
            const osg::Vec3f side = osg::Vec3f(std::cos(yaw), -std::sin(yaw), 0.f)
                * (mJediwindWall == WallMove::RunLeft ? -1.f : 1.f);
            wallGone = !MWBase::Environment::get()
                            .getWorld()
                            ->getRayCasting()
                            ->castRay(chest, chest + side * (sWallReach + 20.f), { mPtr }, {},
                                MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door)
                            .mHit;
        }
        if (!interrupted && !wallGone && mJediwindWallTime < wallMoveTime(mJediwindWall))
            return true;
        // Free fall from here: a flip turns on to its end, then the jump's air hold and its landing.
        const bool flips = !interrupted && mJediwindWall != WallMove::RunLeft && mJediwindWall != WallMove::RunRight;
        if (flips)
        {
            mJediwindJump = jumpSequences(Direction::Back, false);
            mJediwindJump.mStart = mJediwindSequence;
            mJediwindJumpFlips = true;
        }
        mJediwindWall = WallMove::None;
        setJediwindFlight(false);
        mJediwindJumpPhase = flips ? JediwindJumpPhase::TakeOff : JediwindJumpPhase::InAir;
        return false;
    }

    namespace
    {
        struct JediwindForceVictim
        {
            MWWorld::Ptr mActor;
            float mDistance = 0.f;
            osg::Vec3f mDirection; ///< caster to victim, flat, unit length
        };

        osg::Vec3f jediwindChest(const MWWorld::Ptr& actor)
        {
            return actor.getRefData().getPosition().asVec3()
                + osg::Vec3f(0.f, 0.f, MWBase::Environment::get().getWorld()->getHalfExtents(actor).z());
        }

        /// World position of a bone of the actor's skeleton, if it has one.
        std::optional<osg::Vec3f> jediwindBoneWorld(const MWRender::Animation* animation, std::string_view bone)
        {
            if (animation == nullptr)
                return std::nullopt;
            const osg::Node* node = animation->getNode(bone);
            if (node == nullptr)
                return std::nullopt;
            const osg::NodePathList paths = node->getParentalNodePaths();
            if (paths.empty())
                return std::nullopt;
            return osg::Vec3f() * osg::computeLocalToWorld(paths[0]);
        }

        std::string jediwindName(const MWWorld::Ptr& actor)
        {
            return actor.getCellRef().getRefId().toDebugString();
        }

        bool jediwindGodMode(const MWWorld::Ptr& actor)
        {
            return actor == getPlayer() && MWBase::Environment::get().getWorld()->getGodModeState();
        }

        /// Nothing solid stands between two actors, chest to chest or head to head (over a low rock).
        bool jediwindInSight(const MWWorld::Ptr& from, const MWWorld::Ptr& to)
        {
            MWBase::World* world = MWBase::Environment::get().getWorld();
            const auto clear = [&](float height) {
                const auto point = [&](const MWWorld::Ptr& actor) {
                    return actor.getRefData().getPosition().asVec3()
                        + osg::Vec3f(0.f, 0.f, height * 2.f * world->getHalfExtents(actor).z());
                };
                return !world->getRayCasting()
                            ->castRay(point(from), point(to), { from, to }, {},
                                MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door)
                            .mHit;
            };
            return clear(0.5f) || clear(0.9f);
        }

        /// The player's powers take whoever is in the way; an NPC's only those it is fighting.
        bool jediwindForceMayTake(const MWWorld::Ptr& caster, const MWWorld::Ptr& victim)
        {
            return caster == getPlayer()
                || caster.getClass().getCreatureStats(caster).getAiSequence().isInCombat(victim)
                || victim.getClass().getCreatureStats(victim).getAiSequence().isInCombat(caster);
        }

        /// Living actors within `reach` and `coneCos` of the caster's facing, in sight, nearest first.
        std::vector<JediwindForceVictim> jediwindForceVictims(const MWWorld::Ptr& caster, float reach, float coneCos)
        {
            std::vector<JediwindForceVictim> victims;
            const osg::Vec3f position = caster.getRefData().getPosition().asVec3();
            const float yaw = caster.getRefData().getPosition().rot[2];
            const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
            std::vector<MWWorld::Ptr> nearby;
            MWBase::Environment::get().getMechanicsManager()->getActorsInRange(position, reach + 50.f, nearby);
            for (const MWWorld::Ptr& actor : nearby)
            {
                if (actor == caster || !actor.getClass().isActor()
                    || actor.getClass().getCreatureStats(actor).isDead())
                    continue;
                osg::Vec3f to = actor.getRefData().getPosition().asVec3() - position;
                if (std::abs(to.z()) > 200.f)
                    continue;
                to.z() = 0.f;
                const float distance = to.normalize();
                if (distance > reach || forward * to < coneCos)
                    continue;
                if (!jediwindForceMayTake(caster, actor) || !jediwindInSight(caster, actor))
                    continue;
                victims.push_back({ actor, distance, to });
            }
            // Nearest first; an NPC's own target before anyone else.
            MWWorld::Ptr target;
            if (caster != getPlayer())
                caster.getClass().getCreatureStats(caster).getAiSequence().getCombatTarget(target);
            std::sort(victims.begin(), victims.end(),
                [&](const JediwindForceVictim& a, const JediwindForceVictim& b) {
                    const bool aTarget = !target.isEmpty() && a.mActor == target;
                    const bool bTarget = !target.isEmpty() && b.mActor == target;
                    return aTarget != bTarget ? aTarget : a.mDistance < b.mDistance;
                });
            return victims;
        }

        /// Dead bodies that move by themselves, within `reach` and `coneCos` of the
        /// caster's facing, in sight, nearest first.
        std::vector<JediwindForceVictim> jediwindLooseBodies(const MWWorld::Ptr& caster, float reach, float coneCos)
        {
            std::vector<JediwindForceVictim> bodies;
            const osg::Vec3f position = caster.getRefData().getPosition().asVec3();
            const float yaw = caster.getRefData().getPosition().rot[2];
            const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
            std::vector<MWWorld::Ptr> nearby;
            MWBase::Environment::get().getMechanicsManager()->getActorsInRange(position, reach + 100.f, nearby);
            for (const MWWorld::Ptr& actor : nearby)
            {
                if (actor == caster || !jediwindIsLooseBody(actor))
                    continue;
                osg::Vec3f to = jediwindBodyPosition(actor) - position;
                if (std::abs(to.z()) > 200.f)
                    continue;
                to.z() = 0.f;
                const float distance = to.normalize();
                if (distance > reach || (distance > 30.f && forward * to < coneCos) || !jediwindInSight(caster, actor))
                    continue;
                bodies.push_back({ actor, distance, distance > 1.f ? to : forward });
            }
            std::sort(bodies.begin(), bodies.end(),
                [](const JediwindForceVictim& a, const JediwindForceVictim& b) { return a.mDistance < b.mDistance; });
            return bodies;
        }

        /// The actor holds a lit saber (a melee weapon drawn while melee weapons are sabers).
        bool jediwindHoldsSaber(const MWWorld::Ptr& actor)
        {
            if (!Settings::jediwind().mMeleeAsSabers || !actor.getClass().hasInventoryStore(actor)
                || actor.getClass().getCreatureStats(actor).getDrawState() != DrawState::Weapon)
                return false;
            int type = ESM::Weapon::None;
            getActiveWeapon(actor, &type);
            return Jediwind::Combat::styleForWeaponType(type) != Jediwind::Combat::SaberStyle::None;
        }

        const ESM::RefId& jediwindAbsorbId()
        {
            static const ESM::RefId id = ESM::RefId::stringRefId("jediwind_force_absorb");
            return id;
        }

        /// The level of the actor's Force absorb, 0 without one.
        int jediwindAbsorbLevel(const MWWorld::Ptr& actor)
        {
            int level = 0;
            for (const auto& spell : actor.getClass().getCreatureStats(actor).getActiveSpells())
                if (spell.getSourceSpellId() == jediwindAbsorbId())
                    for (const auto& effect : spell.getEffects())
                        if (effect.mEffectId == ESM::MagicEffect::SpellAbsorption)
                            level = std::max(level, Jediwind::Combat::absorbLevelFromMagnitude(effect.mMagnitude));
            return level;
        }

        std::string jediwindForceDisplayName(Jediwind::Combat::ForcePower power)
        {
            using Jediwind::Combat::ForcePower;
            switch (power)
            {
                case ForcePower::Speed:
                    return "Force Speed";
                case ForcePower::Sense:
                    return "Force Sense";
                case ForcePower::MindTrick:
                    return "Mind Trick";
                case ForcePower::Protect:
                    return "Force Protect";
                case ForcePower::Absorb:
                    return "Force Absorb";
                case ForcePower::Rage:
                    return "Force Rage";
                default:
                    return "Force";
            }
        }

        /// A Force effect's Morrowind magic effect and its attribute argument.
        std::pair<ESM::RefId, ESM::RefId> jediwindMagicEffect(
            Jediwind::Combat::ForceMagicEffect effect, const MWWorld::Ptr& target)
        {
            using E = Jediwind::Combat::ForceMagicEffect;
            switch (effect)
            {
                case E::FortifySpeed:
                    return { ESM::MagicEffect::FortifyAttribute, ESM::Attribute::Speed };
                case E::FortifyStrength:
                    return { ESM::MagicEffect::FortifyAttribute, ESM::Attribute::Strength };
                case E::FortifyAttack:
                    return { ESM::MagicEffect::FortifyAttack, {} };
                case E::NightEye:
                    return { ESM::MagicEffect::NightEye, {} };
                case E::DetectAnimal:
                    return { ESM::MagicEffect::DetectAnimal, {} };
                case E::Shield:
                    return { ESM::MagicEffect::Shield, {} };
                case E::ResistShock:
                    return { ESM::MagicEffect::ResistShock, {} };
                case E::SpellAbsorption:
                    return { ESM::MagicEffect::SpellAbsorption, {} };
                case E::Calm:
                    return { target.getClass().isNpc() ? ESM::MagicEffect::CalmHumanoid
                                                       : ESM::MagicEffect::CalmCreature,
                        {} };
            }
            return {};
        }

        /// Puts a power's timed effect on `target` as an active spell (shown
        /// with the other magic effects, kept in the save). Using it again
        /// renews it.
        void addJediwindForceEffect(const MWWorld::Ptr& target, const MWWorld::Ptr& caster,
            Jediwind::Combat::ForcePower power, int level)
        {
            using namespace Jediwind::Combat;
            const ForceEffect effect = forceEffect(power, level);
            if (effect.mParts.empty())
                return;
            const ESM::RefId id = ESM::RefId::stringRefId("jediwind_force_" + std::string(forcePowerName(power)));
            ActiveSpells::ActiveSpellParams params(caster, id, jediwindForceDisplayName(power), ESM::RefNum());
            params.setFlag(ESM::ActiveSpells::Flag_Temporary);
            int index = 0;
            for (const ForceEffectPart& part : effect.mParts)
            {
                const auto [effectId, arg] = jediwindMagicEffect(part.mEffect, target);
                ActiveSpells::ActiveEffect active;
                active.mEffectId = effectId;
                if (!arg.empty())
                    active.mArg = arg;
                active.mMagnitude = part.mMagnitude;
                active.mMinMagnitude = part.mMagnitude;
                active.mMaxMagnitude = part.mMagnitude;
                active.mDuration = effect.mDuration;
                active.mTimeLeft = effect.mDuration;
                active.mEffectIndex = index++;
                active.mFlags = ESM::ActiveEffect::Flag_Ignore_Reflect | ESM::ActiveEffect::Flag_Ignore_SpellAbsorption
                    | ESM::ActiveEffect::Flag_Ignore_Resistances;
                params.getEffects().push_back(active);
            }
            target.getClass().getCreatureStats(target).getActiveSpells().addSpell(params);
        }

        /// Health taken by a held power (no hit reaction; god mode protects the player).
        void jediwindTakeHealth(const MWWorld::Ptr& victim, float amount)
        {
            if (amount <= 0.f || jediwindGodMode(victim))
                return;
            CreatureStats& stats = victim.getClass().getCreatureStats(victim);
            DynamicStat<float> health = stats.getHealth();
            health.setCurrent(health.getCurrent() - amount);
            stats.setHealth(health);
        }

        /// A hostile power lands: the victim takes it as an attack (a little fatigue, Morrowind's hit).
        void jediwindProvoke(const MWWorld::Ptr& victim, const MWWorld::Ptr& caster, float fatigue)
        {
            std::map<std::string, float> damages{ { "fatigue", fatigue } };
            victim.getClass().onHit(victim, damages, ESM::RefId(), caster, true, DamageSourceType::Melee);
        }

        const Jediwind::Effects::EffectFile& jediwindLightningEffect()
        {
            static const Jediwind::Effects::EffectFile effect = Jediwind::Effects::builtinLightningEffect();
            return effect;
        }

        /// A Force effect from the user's Jedi Academy; nothing if it is not there.
        const Jediwind::Effects::EffectFile* jediwindForceEffectFile(std::string_view path)
        {
            static std::map<std::string, std::optional<Jediwind::Effects::EffectFile>, std::less<>> effects;
            auto found = effects.find(path);
            if (found == effects.end())
            {
                std::optional<Jediwind::Effects::EffectFile> effect = Jediwind::Effects::loadEffectFile(
                    *MWBase::Environment::get().getResourceSystem()->getVFS(), path);
                if (effect)
                    Jediwind::Effects::resolveForceShaders(*effect);
                else
                    Log(Debug::Info) << "Jediwind: effect " << path << " not found, left out";
                found = effects.emplace(std::string(path), std::move(effect)).first;
            }
            return found->second ? &*found->second : nullptr;
        }

        void playJediwindForceEffect(
            std::string_view path, const osg::Vec3f& where, const osg::Vec3f& axis = osg::Vec3f(0.f, 0.f, 1.f))
        {
            if (const Jediwind::Effects::EffectFile* effect = jediwindForceEffectFile(path))
                MWBase::Environment::get().getWorld()->spawnJediwindForceEffect(*effect, where, axis);
        }

        /// Whether a clock that just moved on by `duration` to `time` passed a multiple of `interval`.
        bool jediwindBeat(float time, float duration, float interval)
        {
            return static_cast<int>(time / interval) != static_cast<int>((time - duration) / interval);
        }

        /// The Force powers whose timed effect is on the actor (forcePowerBit each).
        unsigned jediwindForceEffectsOn(const MWWorld::Ptr& actor)
        {
            using Jediwind::Combat::ForcePower;
            static const std::vector<std::pair<ESM::RefId, unsigned>> ids = [] {
                std::vector<std::pair<ESM::RefId, unsigned>> result;
                for (const ForcePower power : { ForcePower::Speed, ForcePower::Sense, ForcePower::MindTrick,
                         ForcePower::Protect, ForcePower::Absorb, ForcePower::Rage })
                    result.emplace_back(ESM::RefId::stringRefId(
                                            "jediwind_force_" + std::string(Jediwind::Combat::forcePowerName(power))),
                        Jediwind::Combat::forcePowerBit(power));
                return result;
            }();
            unsigned on = 0;
            for (const auto& spell : actor.getClass().getCreatureStats(actor).getActiveSpells())
                for (const auto& [id, bit] : ids)
                    if (spell.getSourceSpellId() == id)
                        on |= bit;
            return on;
        }
    }

    void CharacterController::playJediwindForceSound(std::string_view path)
    {
        playJediwindForceSoundOn(mPtr, path);
    }

    void CharacterController::playJediwindForceSoundOn(const MWWorld::Ptr& actor, std::string_view path)
    {
        const std::string sound = Jediwind::Saber::findJediAcademyFile(
            *MWBase::Environment::get().getResourceSystem()->getVFS(), path, { ".wav", ".mp3" });
        if (!sound.empty())
            MWBase::Environment::get().getSoundManager()->playSound3D(actor, VFS::Path::Normalized(sound), 1.f, 1.f);
    }

    void CharacterController::finishJediwindForceGesture(bool interrupted)
    {
        mJediwindForcePower = Jediwind::Combat::ForcePower::None;
        mJediwindForceTarget = MWWorld::Ptr();
        if (std::exchange(mJediwindForceNoSaber, false))
        {
            // Made with nothing drawn: Morrowind's own animation takes over again.
            if (!isKnockedDown())
                mAnimation->stopJediAcademy();
            return;
        }
        if (mJediwindChain && !interrupted)
            playJediwindStep(mJediwindChain->ready());
    }

    bool CharacterController::updateJediwindForceVictim(float duration)
    {
        using namespace Jediwind::Combat;
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        if (combat.mGripTime > 0.f && !isDead() && !isKnockedDown() && !isKnockedOut())
        {
            combat.mGripTime = std::max(0.f, combat.mGripTime - duration);
            if (mJediwindGripped && tryJediwindGripBreak())
            {
                combat.mGripTime = 0.f;
                combat.mGripBroken = true;
            }
            else if (!mJediwindGripped)
            {
                mJediwindGripBreakTime = 0.f;
                combat.mForceRequest = 0; // asked for before the grip took hold
                if (mPtr == getPlayer() && !std::exchange(mJediwindGripHinted, true))
                    MWBase::Environment::get().getWindowManager()->messageBox("#{Jediwind:gripHint}");
                // Held: Jedi Academy's choke, whole body, until the grip lets go.
                mJediwindGripped = true;
                mJediwindResisting = false;
                if (mAnimation->playJediAcademy(sGrippedSequence, 1.f, true))
                    mAnimation->setJediAcademyUpperBodyOnly(false);
                Log(Debug::Verbose) << "Jediwind: " << jediwindName(mPtr) << " is gripped";
            }
            mJediwindGripBreakTime += duration;
            if (!combat.mGripBroken)
                return true;
        }
        combat.mGripTime = 0.f;
        if (mJediwindGripped)
        {
            mJediwindGripped = false;
            Log(Debug::Verbose) << "Jediwind: " << jediwindName(mPtr) << " is let go";
            if (!isDead() && !isKnockedDown())
            {
                if (mJediwindChain)
                    playJediwindStep(mJediwindChain->ready());
                else
                    mAnimation->stopJediAcademy();
            }
        }
        if (std::exchange(combat.mResistPush, false) && mJediwindChain && !mJediwindResisting
            && mJediwindForcePower == ForcePower::None && !mJediwindLocked && mJediwindSpecial == SpecialMove::None
            && mJediwindRoll == Direction::Up && mJediwindWall == WallMove::None
            && mJediwindJumpPhase == JediwindJumpPhase::None && !isDead() && !isKnockedDown()
            && mAnimation->playJediAcademy(sResistPushSequence, 1.f, false, true))
        {
            mJediwindResisting = true;
            mJediwindSequence = std::string(sResistPushSequence);
            mAnimation->setJediAcademyUpperBodyOnly(false);
            mJediwindChain->ready();
        }
        if (mJediwindResisting)
        {
            if (!isDead() && !isKnockedDown() && !mAnimation->isJediAcademyFinished())
                return true;
            mJediwindResisting = false;
            if (mJediwindChain && !isDead() && !isKnockedDown())
                playJediwindStep(mJediwindChain->ready());
        }
        return false;
    }

    bool CharacterController::jediwindNpcUsesForce(Jediwind::Combat::SaberStyle style) const
    {
        using namespace Jediwind::Combat;
        const MWWorld::Class& cls = mPtr.getClass();
        const bool melee = style != SaberStyle::None;
        if (Settings::jediwind().mNpcForcePowers <= 0.f || (!melee && (!cls.isNpc() || cls.getNpcStats(mPtr).isWerewolf())))
            return false;
        // An everyday saber (one that stands in for a Morrowind weapon) makes nobody a Jedi.
        const bool everyday = !mWeapon.isEmpty() && mWeapon.getType() == ESM::Weapon::sRecordId
            && Jediwind::Saber::isEverydaySaberModel(mWeapon.get<ESM::Weapon>()->mBase->mModel);
        return aiUsesForce(cls.getSkill(mPtr, ESM::Skill::Mysticism),
            cls.getCreatureStats(mPtr).getJediwindCombat().mAligned, !everyday && hasJediwindLitBlade(mPtr), melee);
    }

    bool CharacterController::tryJediwindGripBreak()
    {
        // A gripped Force user throws the grip off with a push: the player by the push
        // key, an NPC by itself now and then.
        using namespace Jediwind::Combat;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        JediwindCombatState& combat = stats.getJediwindCombat();
        const bool isPlayer = mPtr == getPlayer();
        Misc::Rng::Generator& prng = MWBase::Environment::get().getWorld()->getPrng();
        const float mysticism = mPtr.getClass().getSkill(mPtr, ESM::Skill::Mysticism);
        bool wanted = static_cast<ForcePower>(std::exchange(combat.mForceRequest, 0)) == ForcePower::Push;
        if (!isPlayer && !wanted && mJediwindGripBreakTime >= sAiGripBreakInterval)
        {
            mJediwindGripBreakTime = 0.f;
            wanted = jediwindNpcUsesForce(Settings::jediwind().mMeleeAsSabers ? jediwindStyle() : SaberStyle::None)
                && Misc::Rng::rollProbability(prng) < aiGripBreakChance(mysticism);
        }
        if (!wanted)
            return false;
        const int level = combat.forcePowerLevel(ForcePower::Push, mysticism);
        const float cost = combat.forceCost(ForcePower::Push);
        if (level <= 0 || combat.mForce < cost)
        {
            if (isPlayer)
                playJediwindForceSound(sNoForceSound);
            return false;
        }
        combat.mForce -= cost;
        combat.mForceRegenDelay = sForceRegenDelay;
        const bool free = Misc::Rng::rollProbability(prng) < gripBreakChance(level, combat.mGripLevel);
        playJediwindForceSound(free ? forcePowerSound(ForcePower::Push) : std::string(sNoForceSound));
        Log(Debug::Verbose) << "Jediwind: " << jediwindName(mPtr) << (free ? " breaks free of" : " strains against")
                            << " a level " << combat.mGripLevel << " grip, " << combat.mForce << " Force left";
        return free;
    }

    Jediwind::Combat::ForcePower CharacterController::considerJediwindForce(
        float duration, Jediwind::Combat::SaberStyle style)
    {
        // NPCs who use the Force consider a power about once a second in a fight, and at
        // once when their target turns one on them.
        using namespace Jediwind::Combat;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        const JediwindCombatState& combat = stats.getJediwindCombat();
        MWWorld::Ptr target;
        if (!stats.getAiSequence().isInCombat() || stats.isParalyzed() || !jediwindNpcUsesForce(style)
            || !stats.getAiSequence().getCombatTarget(target) || target.isEmpty())
            return ForcePower::None;
        const CreatureStats& targetStats = target.getClass().getCreatureStats(target);
        const JediwindCombatState& targetCombat = targetStats.getJediwindCombat();

        osg::Vec3f toTarget = target.getRefData().getPosition().asVec3() - mPtr.getRefData().getPosition().asVec3();
        toTarget.z() = 0.f;
        AiForceInput input;
        input.mDistance = toTarget.normalize();
        if (Settings::jediwind().mJediAcademyDuelAi && hasJediwindLitBlade(mPtr) && !mWeapon.isEmpty())
            input.mRank = jediRank(mPtr.getClass().getSkill(mPtr, mWeapon.getClass().getEquipmentSkill(mWeapon)));
        const auto facing = [](const MWWorld::Ptr& actor, const osg::Vec3f& way) {
            const float yaw = actor.getRefData().getPosition().rot[2];
            return osg::Vec3f(std::sin(yaw), std::cos(yaw), 0.f) * way >= sForceConeCos;
        };
        const ForcePower theirs = static_cast<ForcePower>(targetCombat.mForceInUse);
        input.mTargetCasting = isHostileForcePower(theirs) && facing(target, -toTarget)
            && input.mDistance <= forceReach(target.getClass().getSkill(target, ESM::Skill::Mysticism));
        mJediwindAiForceTime += duration;
        const bool answer = input.mTargetCasting && !mJediwindAiForceAnswered;
        mJediwindAiForceAnswered = input.mTargetCasting;
        if (!answer && mJediwindAiForceTime < sAiForceInterval)
            return ForcePower::None;
        // Mid-swing or in a roll there is nothing to choose: the moment waits until it is free.
        if (isJediwindBusyForForce(style != SaberStyle::None && mJediwindChain, ForcePower::Push))
            return ForcePower::None;
        mJediwindAiForceTime = 0.f;

        input.mFacing = facing(mPtr, toTarget) && jediwindInSight(mPtr, target);
        input.mMysticism = mPtr.getClass().getSkill(mPtr, ESM::Skill::Mysticism);
        const ForceSide leaning = combat.mAligned
            ? ForceSide::Neutral // their rating already decides what they know
            : npcForceLeaning(stats.getAiSetting(AiSetting::Fight).getBase(), stats.getAiSetting(AiSetting::Alarm).getBase());
        for (const ForcePower power : allForcePowers())
        {
            const auto i = static_cast<std::size_t>(power);
            input.mLevels[i] = leaningAllows(leaning, power) ? combat.forcePowerLevel(power, input.mMysticism) : 0;
            input.mCosts[i] = combat.forceCost(power);
            if (isForceBuff(power)
                && stats.getActiveSpells().isSpellActive(
                    ESM::RefId::stringRefId("jediwind_force_" + std::string(forcePowerName(power)))))
                input.mActive |= forcePowerBit(power);
        }
        const DynamicStat<float>& health = stats.getHealth();
        input.mHealthFraction = health.getModified() > 0.f ? health.getCurrent() / health.getModified() : 1.f;
        input.mForce = combat.mForce;
        input.mSaberDrawn = style != SaberStyle::None;
        std::vector<MWWorld::Ptr> nearby;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(
            mPtr.getRefData().getPosition().asVec3(), forceReach(input.mMysticism), nearby);
        input.mEnemies = static_cast<int>(std::count_if(nearby.begin(), nearby.end(), [&](const MWWorld::Ptr& actor) {
            return actor != mPtr && actor.getClass().isActor()
                && !actor.getClass().getCreatureStats(actor).isDead() && jediwindForceMayTake(mPtr, actor);
        }));
        input.mTargetPlayer = target == getPlayer();
        input.mTargetSaber = jediwindHoldsSaber(target);
        if (targetStats.getDrawState() == DrawState::Spell)
            input.mTargetRanged = true;
        else if (targetStats.getDrawState() == DrawState::Weapon && target.getClass().hasInventoryStore(target))
        {
            int type = ESM::Weapon::None;
            getActiveWeapon(target, &type);
            input.mTargetRanged = type >= 0 && getWeaponType(type)->mWeaponClass != ESM::WeaponType::Melee;
        }
        input.mTargetSwinging = targetCombat.mSwingFrom >= 0;
        input.mTargetDown = targetStats.getKnockedDown();
        input.mTargetAbsorb = jediwindAbsorbLevel(target);
        input.mTargetSinceHostile = targetCombat.mSinceHostileForce;
        const char* override = std::getenv("JEDIWIND_AI_FORCE_ROLL");
        input.mRoll = override != nullptr ? static_cast<float>(std::atof(override))
                                          : Misc::Rng::rollProbability(MWBase::Environment::get().getWorld()->getPrng());
        if (const char* only = std::getenv("JEDIWIND_AI_FORCE_POWER"))
        {
            // Diagnostics: this power, each time it is one the NPC might use.
            for (const AiForceOption& option : aiForceOptions(input, Settings::jediwind().mNpcForcePowers))
                if (option.mPower == forcePowerFromName(only))
                    return option.mPower;
            return ForcePower::None;
        }
        const ForcePower chosen = chooseAiForcePower(input, Settings::jediwind().mNpcForcePowers);
        if (chosen != ForcePower::None)
            Log(Debug::Verbose) << "Jediwind: " << jediwindName(mPtr) << " chooses Force " << forcePowerName(chosen)
                                << (answer ? " in answer" : "") << " (" << input.mDistance << " units, health "
                                << input.mHealthFraction << ", " << input.mEnemies << " enemies near)";
        return chosen;
    }

    bool CharacterController::updateJediwindForce(float duration, Jediwind::Combat::SaberStyle style, bool standing)
    {
        using namespace Jediwind::Combat;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        MWMechanics::JediwindCombatState& combat = stats.getJediwindCombat();
        const ForcePower requested = static_cast<ForcePower>(std::exchange(combat.mForceRequest, 0));
        const bool interrupted = isDead() || isKnockedDown() || isKnockedOut() || mHitState != CharState_None;

        if (mJediwindThrow.mActive)
        {
            // The saber is away: the thrower waits for it, arm out.
            updateJediwindSaberThrow(duration, interrupted);
            if (mJediwindThrow.mActive)
                return true;
        }
        if (mJediwindForcePower == ForcePower::Jump)
        {
            // The flight up; then the jump's own air hold and landing take over.
            mJediwindForceTime += duration;
            // Jump pressed again on the way up: a wall there is taken hold of.
            if (!interrupted
                && ((mPtr == getPlayer() && mJediwindJumpInput && !mJediwindJumpInputBefore && startJediwindWallMove())
                    || startJediwindLateWallRun()))
            {
                mJediwindForcePower = ForcePower::None;
                mJediwindForceNoSaber = false;
                return true;
            }
            if (!interrupted && mJediwindForceTime < sForceJumpTime)
                return true;
            mJediwindForcePower = ForcePower::None;
            setJediwindFlight(false);
            if (std::exchange(mJediwindForceNoSaber, false))
            {
                // Release the held Force pose so ordinary falling and landing can resume.
                mJediwindJumpPhase = JediwindJumpPhase::None;
                if (!isKnockedDown())
                    mAnimation->stopJediAcademy();
                return false;
            }
            mJediwindJumpPhase = interrupted ? JediwindJumpPhase::None : JediwindJumpPhase::TakeOff;
            return false;
        }
        if (isChannelledForcePower(mJediwindForcePower))
        {
            if (requested == mJediwindForcePower)
                mJediwindChannelLetGo = true; // pressed again: let go
            return updateJediwindChannel(duration, interrupted);
        }
        if (mJediwindForcePower != ForcePower::None)
        {
            // A gesture plays to its end unless the actor is hit, knocked down or killed,
            // or something else (a flinch, a knockdown, a grip, a roll) took over the
            // animation while this update was skipped: then it is cut short, unreleased.
            mJediwindForceTime += duration;
            // (Once released, a gesture that gave way to something else, such as a
            // saber throw's catch, simply ends.)
            const bool ownGesture = mAnimation->getJediAcademySequence() == mJediwindForceSequence;
            const bool cutOff = interrupted || (!ownGesture && !mJediwindForceReleased);
            if (!cutOff && !mJediwindForceReleased && mJediwindForceTime >= forcePowerReleaseTime(mJediwindForcePower))
            {
                mJediwindForceReleased = true;
                releaseJediwindForcePower(mJediwindForcePower);
                if (mJediwindThrow.mActive)
                    return true;
            }
            // Jedi Academy's pull attack: attack while the Force has hold of someone, with a single
            // saber and Pull mastered, and they are run through, or cut, as they come.
            if (!cutOff && mJediwindPullTook && mPtr == getPlayer() && stats.getAttackingOrSpell())
            {
                mJediwindPullTook = false;
                if (combat.forcePowerLevel(ForcePower::Pull, mPtr.getClass().getSkill(mPtr, ESM::Skill::Mysticism)) >= 3
                    && startJediwindSpecial(false, SpecialMove::PullAttack))
                {
                    finishJediwindForceGesture(true);
                    return false; // the special move goes on from here
                }
            }
            if (!cutOff && ownGesture && !mAnimation->isJediAcademyFinished())
                return true;
            if (cutOff && !interrupted)
                Log(Debug::Verbose) << "Jediwind: " << jediwindName(mPtr) << "'s Force "
                                    << forcePowerName(mJediwindForcePower) << " gesture was cut off";
            finishJediwindForceGesture(cutOff);
            return false;
        }

        ForcePower wanted = requested;
        if (wanted == ForcePower::None && !interrupted && mPtr != getPlayer())
            wanted = considerJediwindForce(duration, style);
        if (wanted == ForcePower::None)
            return false;
        return startJediwindForcePower(wanted, style, standing);
    }

    bool CharacterController::isJediwindBusyForForce(bool saber, Jediwind::Combat::ForcePower power) const
    {
        // In a swing, special move, roll, wall move, lock or the air; with no saber, also anything drawn.
        using namespace Jediwind::Combat;
        const bool midJump = power == ForcePower::Jump && mJumpState == JumpState_InAir
            && mJediwindWall == WallMove::None && mJediwindForcePower == ForcePower::None;
        if (mJediwindLocked || mJediwindBreaking || mJediwindSpecial != SpecialMove::None || mJediwindSpecialAttack
            || mJediwindRoll != Direction::Up || mJediwindWall != WallMove::None
            || (!midJump && (mJumpState != JumpState_None || mJediwindJumpPhase != JediwindJumpPhase::None))
            || mJediwindGripped || mJediwindResisting)
            return true;
        if (saber)
            return mJediwindUnsupported || mUpperBodyState != UpperBodyState::WeaponEquipped;
        if (!mPtr.getClass().isNpc())
            return true;
        // An NPC frees its hands: fists, a bow, a blaster or a spell ready, but not in use.
        return mUpperBodyState != UpperBodyState::None
            && (mPtr == getPlayer() || mUpperBodyState != UpperBodyState::WeaponEquipped);
    }

    bool CharacterController::startJediwindForcePower(
        Jediwind::Combat::ForcePower power, Jediwind::Combat::SaberStyle style, bool standing)
    {
        using namespace Jediwind::Combat;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        MWMechanics::JediwindCombatState& combat = stats.getJediwindCombat();
        const std::string who = jediwindName(mPtr);
        const bool isPlayer = mPtr == getPlayer();
        const float mysticism = mPtr.getClass().getSkill(mPtr, ESM::Skill::Mysticism);
        const int level = combat.forcePowerLevel(power, mysticism);
        const float vaultDistance = std::exchange(combat.mVaultDistance, 0.f);
        if (level <= 0)
        {
            if (isPlayer)
                playJediwindForceSound(sNoForceSound);
            Log(Debug::Verbose) << "Jediwind: " << who << " does not know Force " << forcePowerName(power)
                                << " yet (Mysticism " << mysticism << ")";
            return false;
        }
        const bool saber = style != SaberStyle::None && static_cast<bool>(mJediwindChain);
        if (needsSaber(power) && !saber)
        {
            Log(Debug::Verbose) << "Jediwind: " << who << " cannot use Force " << forcePowerName(power)
                                << " without a drawn saber";
            return false;
        }
        const bool down = isDead() || isKnockedDown() || isKnockedOut() || mHitState != CharState_None;
        // Jedi Academy: holding jump turns the jump into a Force jump (scripts/jediwind/controls.lua).
        const bool midJump = power == ForcePower::Jump && mJumpState == JumpState_InAir
            && mJediwindWall == WallMove::None && mJediwindForcePower == ForcePower::None;
        const std::string sequence = forcePowerSequence(power, Direction::Up, level);
        // Speed and sense need no gesture: only being down stops them.
        const bool gesture = !sequence.empty();
        if (down || (gesture && isJediwindBusyForForce(saber, power)))
        {
            Log(Debug::Verbose) << "Jediwind: " << who << " is too busy for Force " << forcePowerName(power);
            return false;
        }
        if (combat.mForce < combat.forceCost(power))
        {
            if (isPlayer)
                playJediwindForceSound(sNoForceSound);
            Log(Debug::Verbose) << "Jediwind: " << who << " has too little Force for " << forcePowerName(power) << " ("
                                << combat.mForce << ")";
            return false;
        }
        Direction direction = Direction::Up;
        if (power == ForcePower::Jump)
        {
            if (!midJump && !MWBase::Environment::get().getWorld()->isOnGround(mPtr))
                return false;
            direction = vaultDistance > 0.f ? Direction::Forward
                                            : inputDirection(mJediwindMoveInput.x(), mJediwindMoveInput.y());
            mJediwindJumpPhase = JediwindJumpPhase::None; // the Force jump takes over a jump in progress
        }
        const std::string played = power == ForcePower::Jump ? forcePowerSequence(power, direction) : sequence;
        if (gesture)
        {
            // Held gestures stay on their last frame until the power moves on.
            if (!mAnimation->playJediAcademy(played, 1.f, false, true))
                return false;
            // A gesture made on the move uses the arms only; a jump is the whole body.
            mAnimation->setJediAcademyUpperBodyOnly(power != ForcePower::Jump && !standing);
            if (saber)
            {
                mJediwindSequence = played;
                mJediwindChain->ready();
            }
            mJediwindForcePower = power;
            mJediwindForceSequence = played;
            mJediwindForceLevel = level;
            mJediwindForceNoSaber = !saber;
            mJediwindForceTime = 0.f;
            mJediwindForceReleased = false;
            mJediwindChannelPhase = JediwindChannelPhase::Start;
            mJediwindChannelTime = 0.f;
            mJediwindChannelLetGo = false;
            mJediwindForceTarget = MWWorld::Ptr();
        }
        combat.mForce -= combat.forceCost(power);
        combat.mForceRegenDelay = sForceRegenDelay;
        if (isPlayer)
            MWBase::Environment::get().getLuaManager()->jediwindForceUsed(forcePowerName(power)); // alignment.lua
        if (power == ForcePower::Jump)
        {
            mJediwindJump = forceJumpSequences(direction);
            mJediwindJumpFlips = true;
            mJediwindForceJumpVelocity
                = vaultDistance > 0.f ? vaultVelocity(vaultDistance) : forceJumpVelocity(direction, mysticism);
            setJediwindFlight(true);
            combat.mFlightMomentum = vaultDistance > 0.f;
        }
        playJediwindForceSound(forcePowerSound(power));
        trainJediwindMove(TrainedMove::ForcePower);
        Jediwind::Combat::countClash(); // diagnostics: JEDIWIND_SCREENSHOT_ON_CLASH shoots Force powers too
        Log(Debug::Verbose) << "Jediwind: " << who << " uses Force " << forcePowerName(power) << " level " << level
                            << " (" << (gesture ? played : std::string("no gesture")) << (saber ? "" : ", no saber")
                            << "), " << combat.mForce << " of " << combat.mForceMax << " Force left";
        if (!gesture)
        {
            releaseJediwindForcePower(power);
            return false;
        }
        return true;
    }

    void CharacterController::releaseJediwindForcePower(Jediwind::Combat::ForcePower power)
    {
        using namespace Jediwind::Combat;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        const std::string who = jediwindName(mPtr);
        const float mysticism = mPtr.getClass().getSkill(mPtr, ESM::Skill::Mysticism);
        const int level = std::max(1, stats.getJediwindCombat().forcePowerLevel(power, mysticism));
        MWBase::World* world = MWBase::Environment::get().getWorld();
        if (power == ForcePower::Heal)
        {
            DynamicStat<float> health = stats.getHealth();
            const float before = health.getCurrent();
            health.setCurrent(std::min(health.getModified(), before + forceHealAmount(mysticism)));
            stats.setHealth(health);
            mJediwindHealMist = Jediwind::Effects::sForceHealMistTime;
            Log(Debug::Verbose) << "Jediwind: " << who << " heals " << (health.getCurrent() - before);
            return;
        }
        if (isForceBuff(power))
        {
            addJediwindForceEffect(mPtr, mPtr, power, level);
            if (power == ForcePower::Speed)
                mJediwindSinceSpeed = 0.f;
            const ForceEffect effect = forceEffect(power, level);
            Log(Debug::Verbose) << "Jediwind: " << who << " is under Force " << forcePowerName(power) << " level "
                                << level << " for " << effect.mDuration << " s";
            return;
        }
        if (power == ForcePower::SaberThrow)
        {
            // The saber leaves the hand, from the hilt, at the enemy (an NPC's
            // combat target, else the nearest actor in the cone within range)
            // or straight ahead.
            const std::optional<Jediwind::Combat::BladeSegment> blade = mAnimation->getJediwindBlade();
            const osg::Vec3f chest = jediwindChest(mPtr);
            osg::Vec3f start = blade ? (blade->mBase + blade->mTip) * 0.5f : chest;
            // Mid-gesture the blade can reach into a rock or a wall: then the
            // saber leaves from the chest instead.
            if (blade
                && world->getRayCasting()
                       ->castRay(chest, start, { mPtr }, {},
                           MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door)
                       .mHit)
                start = chest;
            const float yaw = mPtr.getRefData().getPosition().rot[2];
            osg::Vec3f direction(std::sin(yaw), std::cos(yaw), 0.f);
            MWWorld::Ptr target;
            if (mPtr == getPlayer() || !stats.getAiSequence().getCombatTarget(target) || target.isEmpty())
            {
                const std::vector<JediwindForceVictim> inCone = jediwindForceVictims(
                    mPtr, forcePowerReach(power, mysticism, level), forcePowerConeCos(power, level));
                target = inCone.empty() ? MWWorld::Ptr() : inCone.front().mActor;
            }
            if (!target.isEmpty())
            {
                osg::Vec3f aim = jediwindChest(target) - start;
                if (aim.normalize() > 1.f)
                    direction = aim;
            }
            // Its damage: the saber's best Morrowind attack.
            float weaponDamage = 0.f;
            int weaponType = ESM::Weapon::None;
            const MWWorld::ContainerStoreIterator weapon = getActiveWeapon(mPtr, &weaponType);
            if (mPtr.getClass().hasInventoryStore(mPtr) && weapon != mPtr.getClass().getInventoryStore(mPtr).end()
                && weapon->getType() == ESM::Weapon::sRecordId)
            {
                const ESM::Weapon::WPDTstruct& data = weapon->get<ESM::Weapon>()->mBase->mData;
                weaponDamage = static_cast<float>(std::max({ data.mSlash[1], data.mChop[1], data.mThrust[1] }));
            }
            mJediwindThrow = JediwindThrownSaber();
            mJediwindThrow.mActive = true;
            mJediwindThrow.mPosition = start;
            mJediwindThrow.mDirection = direction;
            mJediwindThrow.mRange = forcePowerReach(power, mysticism, level);
            mJediwindThrow.mDamage = saberThrowDamage(weaponDamage, level);
            mAnimation->setJediwindThrownSaber(&start, 0.f);
            Log(Debug::Verbose) << "Jediwind: " << who << " throws the saber, " << mJediwindThrow.mRange
                                << " units out, " << mJediwindThrow.mDamage << " damage";
            return;
        }

        if (power == ForcePower::Push || power == ForcePower::Pull)
            mJediwindPushBlur = 0.35f;
        else if (power == ForcePower::MindTrick)
        {
            const float facing = mPtr.getRefData().getPosition().rot[2];
            playJediwindForceEffect(Jediwind::Effects::sForceTouchEffect, jediwindForceHand(),
                osg::Vec3f(std::sin(facing), std::cos(facing), 0.f));
        }

        const float reach = forcePowerReach(power, mysticism, level);
        std::vector<JediwindForceVictim> victims = jediwindForceVictims(mPtr, reach, forcePowerConeCos(power, level));
        if (!forcePowerTakesAll(power, level) && victims.size() > 1)
            victims.resize(1);
        int affected = 0;
        for (const JediwindForceVictim& v : victims)
        {
            const MWWorld::Ptr& victim = v.mActor;
            CreatureStats& victimStats = victim.getClass().getCreatureStats(victim);
            const std::string victimName = jediwindName(victim);
            const int absorbLevel = jediwindAbsorbLevel(victim);
            if (absorbs(absorbLevel, level))
            {
                JediwindCombatState& victimCombat = victimStats.getJediwindCombat();
                victimCombat.mForce = std::min(
                    std::max(victimCombat.mForceMax, 0.f), std::max(victimCombat.mForce, 0.f) + absorbedForce(power));
                playJediwindForceSoundOn(victim, sAbsorbHitSound);
                Log(Debug::Verbose) << "Jediwind: " << victimName << " absorbs Force " << forcePowerName(power)
                                    << " of " << who;
                ++affected;
                continue;
            }
            if (power == ForcePower::MindTrick)
            {
                ++affected;
                if (victim == getPlayer())
                    continue; // the player's mind is the player's own
                const float chance = mindTrickChance(
                    mysticism, victimStats.getAttribute(ESM::Attribute::Willpower).getModified());
                if (Misc::Rng::rollProbability(world->getPrng()) < chance)
                {
                    addJediwindForceEffect(victim, mPtr, power, level);
                    Log(Debug::Verbose) << "Jediwind: mind trick of " << who << " calms " << victimName << " for "
                                        << forceEffect(power, level).mDuration << " s";
                }
                else
                    Log(Debug::Verbose) << "Jediwind: " << victimName << " resists the mind trick of " << who;
                continue;
            }
            if (power != ForcePower::Push && power != ForcePower::Pull)
                continue;

            const float distance = v.mDistance;
            const osg::Vec3f toVictim = v.mDirection;
            ++affected;
            // A Force user with a saber drawn and the power at the caster's
            // level or better holds against it.
            const float victimMysticism = victim.getClass().getSkill(victim, ESM::Skill::Mysticism);
            if (jediwindHoldsSaber(victim) && !victimStats.getKnockedDown() && !victimStats.getHitRecovery()
                && resistsPush(forcePowerLevel(power, victimMysticism), level))
            {
                victimStats.getJediwindCombat().mResistPush = true;
                Log(Debug::Verbose) << "Jediwind: " << victimName << " resists the Force " << forcePowerName(power)
                                    << " of " << who;
                continue;
            }
            // Fatigue lost, through Morrowind's hit so the victim takes it as an attack.
            std::map<std::string, float> damages{ { "fatigue", sForceShoveFatigue } };
            victim.getClass().onHit(victim, damages, ESM::RefId(), mPtr, true, DamageSourceType::Melee);
            // A victim already on the ground is dragged along, not knocked down again.
            const bool alreadyDown = victimStats.getKnockedDown();
            const float chance = forceKnockdownChance(
                mysticism, victimStats.getAttribute(ESM::Attribute::Willpower).getModified());
            bool knocked = false;
            if (!jediwindGodMode(victim) && !alreadyDown && !victimStats.isDead()
                && Misc::Rng::rollProbability(world->getPrng()) < chance)
            {
                victimStats.setKnockedDown(true);
                knocked = true;
                // A push throws the victim away from the caster, a pull drags it towards them.
                const float victimYaw = victim.getRefData().getPosition().rot[2];
                const osg::Vec3f victimForward(std::sin(victimYaw), std::cos(victimYaw), 0.f);
                const bool casterBehind = victimForward * -toVictim < 0.f;
                victimStats.getJediwindCombat().mKnockedFromBehind
                    = power == ForcePower::Push ? casterBehind : !casterBehind;
            }
            else if (!alreadyDown)
                victimStats.setHitRecovery(true);
            MWMechanics::JediwindCombatState& victimCombat = victimStats.getJediwindCombat();
            const osg::Vec3f shove = toVictim * (power == ForcePower::Push ? sForceShoveSpeed : -sForceShoveSpeed);
            victimCombat.mShoveX = shove.x();
            victimCombat.mShoveY = shove.y();
            victimCombat.mShoveTime = forceShoveTime(power, distance);
            Log(Debug::Verbose) << "Jediwind: Force " << forcePowerName(power) << " of " << who << " takes "
                                << victimName << " at " << distance << " units"
                                << (knocked ? " and knocks it down" : alreadyDown ? " while it is down" : "");
        }
        mJediwindPullTook = power == ForcePower::Pull && affected > 0 && !mJediwindForceNoSaber;
        if (power == ForcePower::Push || power == ForcePower::Pull)
            for (const JediwindForceVictim& body :
                jediwindLooseBodies(mPtr, forcePowerReach(power, mysticism, level), forcePowerConeCos(power, level)))
            {
                // The dead offer no resistance: they fly as far as the power's level throws them.
                osg::Vec3f velocity;
                if (power == ForcePower::Push)
                    velocity = body.mDirection * (sForceShoveSpeed * (0.8f + 0.2f * level));
                else
                {
                    // Just fast enough to slide to a stop before the caster on level ground
                    // (a body thrown at v units a second goes about v * v / 900 units).
                    const float far = std::max(0.f, body.mDistance - 80.f);
                    velocity = body.mDirection * -std::min(700.f, 30.f * std::sqrt(far));
                }
                velocity.z() = std::min(140.f, 0.35f * velocity.length());
                jediwindStrikeBody(body.mActor, jediwindBodyPosition(body.mActor), velocity, true);
                ++affected;
                Log(Debug::Verbose) << "Jediwind: Force " << forcePowerName(power) << " of " << who
                                    << " throws the body of " << jediwindName(body.mActor) << " at " << body.mDistance
                                    << " units";
                if (!forcePowerTakesAll(power, level))
                    break;
            }
        if (affected == 0)
            Log(Debug::Verbose) << "Jediwind: Force " << forcePowerName(power) << " of " << who << " takes no one";
    }

    osg::Vec3f CharacterController::jediwindForceHand(bool right) const
    {
        const std::optional<osg::Vec3f> wrist = jediwindBoneWorld(mAnimation, right ? "Bip01 R Hand" : "Bip01 L Hand");
        if (!wrist)
        {
            const float yaw = mPtr.getRefData().getPosition().rot[2];
            return jediwindChest(mPtr) + osg::Vec3f(std::sin(yaw), std::cos(yaw), 0.f) * 20.f;
        }
        // Just past the palm, or the hand would hide what is drawn there.
        osg::Vec3f along = *wrist
            - jediwindBoneWorld(mAnimation, right ? "Bip01 R Forearm" : "Bip01 L Forearm").value_or(*wrist);
        along.normalize();
        return *wrist + along * 12.f;
    }

    void CharacterController::spawnJediwindDrainBolts(const osg::Vec3f& victim, int level)
    {
        Jediwind::Effects::BoltShape shape;
        shape.mWidth = 1.6f + 0.4f * static_cast<float>(level);
        shape.mBranches = level;
        MWBase::Environment::get().getWorld()->spawnJediwindLightning(
            victim, jediwindForceHand(), shape, 0.09f, Jediwind::Effects::forceDrainColours());
    }

    void CharacterController::updateJediwindForceLooks(float duration)
    {
        using namespace Jediwind::Combat;
        using namespace Jediwind::Effects;
        if (duration <= 0.f || !mPtr.getClass().isActor())
            return;
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const MWWorld::Ptr player = getPlayer();
        const osg::Vec3f feet = mPtr.getRefData().getPosition().asVec3();
        const bool firstPerson = mAnimation->isJediwindFirstPerson();
        const unsigned on = isDead() ? 0u : jediwindForceEffectsOn(mPtr);
        const auto has = [on](ForcePower power) { return (on & forcePowerBit(power)) != 0; };
        mJediwindLooksTime += duration;

        MWRender::Animation::JediwindForceShells shells;
        shells.mProtect = has(ForcePower::Protect);
        shells.mAbsorb = has(ForcePower::Absorb);
        shells.mRage = has(ForcePower::Rage);
        if (mPtr != player && !isDead() && (jediwindForceEffectsOn(player) & forcePowerBit(ForcePower::Sense)) != 0)
        {
            // The player's sense shows the living, through walls from level 2: red for who fights the
            // player, green for who goes along, blue for the rest.
            const CreatureStats& senser = player.getClass().getCreatureStats(player);
            const int level = senser.getJediwindCombat().forcePowerLevel(
                ForcePower::Sense, player.getClass().getSkill(player, ESM::Skill::Mysticism));
            const float reach = (100.f + 100.f * static_cast<float>(level)) * Constants::UnitsPerFoot;
            if ((feet - player.getRefData().getPosition().asVec3()).length2() < reach * reach)
            {
                const AiSequence& ai = mPtr.getClass().getCreatureStats(mPtr).getAiSequence();
                shells.mSensed = ai.isInCombat(player) ? osg::Vec3f(1.f, 0.15f, 0.1f) : forceShellColour(ForceShellKind::Sense);
                const bool follows = std::any_of(ai.begin(), ai.end(), [&](const auto& package) {
                    return package->getTypeId() == AiPackageTypeId::Follow && package->getTarget() == player;
                });
                if (!ai.isInCombat(player) && follows)
                    shells.mSensed = osg::Vec3f(0.15f, 1.f, 0.2f);
                shells.mSensedThroughWalls = level >= 2;
            }
        }
        mAnimation->updateJediwindForceShells(shells, duration);

        // Rage: red and dark smoke off the body (it would fill a first-person view).
        if (shells.mRage && !firstPerson && jediwindBeat(mJediwindLooksTime, duration, 0.1f))
        {
            // From one part of the body after another: at its middle the body would hide the smoke.
            constexpr std::array<std::string_view, 6> parts{ "Bip01 L Hand", "Bip01 R Foot", "Bip01 Head",
                "Bip01 R Hand", "Bip01 L Foot", "Bip01 Spine1" };
            const std::string_view part = parts[static_cast<std::size_t>(mJediwindLooksTime / 0.1f) % parts.size()];
            playJediwindForceEffect(
                sForceRageEffect, jediwindBoneWorld(mAnimation, part).value_or(jediwindChest(mPtr)));
        }
        // A tricked mind: lights about the head.
        if (has(ForcePower::MindTrick) && jediwindBeat(mJediwindLooksTime, duration, 0.4f))
            playJediwindForceEffect(sForceConfusionEffect,
                jediwindBoneWorld(mAnimation, "Bip01 Head").value_or(jediwindChest(mPtr) + osg::Vec3f(0.f, 0.f, 50.f))
                    + osg::Vec3f(0.f, 0.f, 24.f)); // over a helmet too

        if (mJediwindHealMist > 0.f)
        {
            static const EffectFile mist = forceHealMistEffect();
            mJediwindHealMist -= duration;
            if (!isDead() && jediwindBeat(mJediwindLooksTime, duration, sForceHealMistInterval))
                world->spawnJediwindForceEffect(mist, jediwindChest(mPtr), osg::Vec3f(0.f, 0.f, 1.f));
        }
        if (mJediwindPushBlur > 0.f)
        {
            mJediwindPushBlur -= duration;
            if (jediwindBeat(mJediwindLooksTime, duration, 0.05f))
            {
                // Out from the palm the way the actor faces.
                const float yaw = mPtr.getRefData().getPosition().rot[2];
                const float out = 45.f * std::clamp(1.f - mJediwindPushBlur / 0.35f, 0.f, 1.f);
                playJediwindForceEffect(sForcePushBlurEffect,
                    jediwindForceHand() + osg::Vec3f(std::sin(yaw), std::cos(yaw), 0.f) * out);
            }
        }

        // Speed and True Balance: the runner leaves fading copies behind.
        mJediwindAfterimageTime += duration;
        constexpr float interval = 0.07f;
        constexpr float life = 0.4f;
        constexpr float stride = 12.f;
        if ((has(ForcePower::Speed) || jediwindBalanceOf(mPtr)) && !firstPerson && mJediwindAfterimageTime >= interval
            && (feet - mJediwindAfterimageAt).length2() > stride * stride)
        {
            mJediwindAfterimageTime = 0.f;
            mJediwindAfterimageAt = feet;
            if (osg::ref_ptr<osg::Group> body = mAnimation->copyJediwindBody())
                world->spawnJediwindAfterimage(std::move(body), life);
        }
    }

    void CharacterController::spawnJediwindLightningBolts(
        const std::vector<osg::Vec3f>& targets, int level, float reach, float coneCos)
    {
        // Bolts leave the casting hand (the left; both at level 3, where the gesture is
        // two-handed) for each victim, or crackle out into the air ahead when nobody is in reach.
        MWBase::World* world = MWBase::Environment::get().getWorld();
        Misc::Rng::Generator& prng = world->getPrng();
        const osg::Vec3f chest = jediwindChest(mPtr);
        const float yaw = mPtr.getRefData().getPosition().rot[2];
        const osg::Vec3f forward(std::sin(yaw), std::cos(yaw), 0.f);
        std::vector<osg::Vec3f> hands;
        for (std::string_view bone : { std::string_view("Bip01 L Hand"), std::string_view("Bip01 R Hand") })
        {
            if (bone != "Bip01 L Hand" && level < 3)
                continue;
            hands.push_back(jediwindBoneWorld(mAnimation, bone).value_or(chest + forward * 20.f));
        }

        Jediwind::Effects::BoltShape shape;
        shape.mWidth = 2.f + 0.6f * static_cast<float>(level);
        shape.mBranches = 1 + level;
        constexpr float life = 0.09f;
        auto jitter = [&] {
            return osg::Vec3f(Misc::Rng::rollClosedProbability(prng) - 0.5f,
                       Misc::Rng::rollClosedProbability(prng) - 0.5f, Misc::Rng::rollClosedProbability(prng) - 0.5f)
                * 24.f;
        };
        for (const osg::Vec3f& hand : hands)
        {
            playJediwindForceEffect(Jediwind::Effects::sForceLightningEffect, hand); // its flash
            if (!targets.empty())
            {
                for (const osg::Vec3f& target : targets)
                    world->spawnJediwindLightning(hand, target + jitter(), shape, life, {});
                continue;
            }
            // Nobody in reach: two bolts into the cone ahead, stopped by walls and the ground.
            const float spread = std::acos(std::clamp(coneCos, -1.f, 1.f));
            for (int i = 0; i < 2; ++i)
            {
                const float turn = (Misc::Rng::rollClosedProbability(prng) * 2.f - 1.f) * spread;
                const float rise = (Misc::Rng::rollClosedProbability(prng) * 2.f - 1.f) * 0.25f;
                osg::Vec3f direction(std::sin(yaw + turn), std::cos(yaw + turn), rise);
                direction.normalize();
                osg::Vec3f end
                    = hand + direction * (reach * (0.35f + 0.35f * Misc::Rng::rollClosedProbability(prng)));
                const MWPhysics::RayCastingResult blocked = world->getRayCasting()->castRay(hand, end, { mPtr }, {},
                    MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap
                        | MWPhysics::CollisionType_Door);
                if (blocked.mHit)
                    end = blocked.mHitPos;
                world->spawnJediwindLightning(hand, end, shape, life, {});
            }
        }
    }

    bool CharacterController::updateJediwindChannel(float duration, bool interrupted)
    {
        using namespace Jediwind::Combat;
        CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
        MWMechanics::JediwindCombatState& combat = stats.getJediwindCombat();
        const ForcePower power = mJediwindForcePower;
        const int level = mJediwindForceLevel;
        const std::string who = jediwindName(mPtr);
        const float mysticism = mPtr.getClass().getSkill(mPtr, ESM::Skill::Mysticism);
        const ForceChannelSequences sequences = forceChannelSequences(power, level);
        mJediwindForceTime += duration;
        if (interrupted)
        {
            Log(Debug::Verbose) << "Jediwind: " << who << " loses hold of Force " << forcePowerName(power);
            finishJediwindForceGesture(true);
            return false;
        }
        const auto release = [&](std::string_view why) {
            Log(Debug::Verbose) << "Jediwind: " << who << " lets go of Force " << forcePowerName(power) << " (" << why
                                << ") after " << mJediwindChannelTime << " s";
            mJediwindChannelPhase = JediwindChannelPhase::Release;
            if (!mAnimation->playJediAcademy(sequences.mRelease, 1.f, false, true))
                finishJediwindForceGesture(false);
            else if (!mJediwindForceNoSaber)
                mJediwindSequence = sequences.mRelease;
        };

        switch (mJediwindChannelPhase)
        {
            case JediwindChannelPhase::Start:
            {
                if (mJediwindForceTime < forcePowerReleaseTime(power))
                    return true;
                // Grip and drain hold one victim, chosen now; lightning sweeps.
                if (power != ForcePower::Lightning)
                {
                    const std::vector<JediwindForceVictim> victims = jediwindForceVictims(
                        mPtr, forcePowerReach(power, mysticism, level), forcePowerConeCos(power, level));
                    mJediwindBodyDistance = 0.f;
                    mJediwindBodyWait = 0.f;
                    // With no one alive there, the player's grip picks up a body.
                    std::vector<JediwindForceVictim> bodies;
                    if (victims.empty() && power == ForcePower::Grip && mPtr == getPlayer())
                        bodies = jediwindLooseBodies(
                            mPtr, forcePowerReach(power, mysticism, level), forcePowerConeCos(power, level));
                    if (victims.empty() && bodies.empty())
                    {
                        Log(Debug::Verbose) << "Jediwind: Force " << forcePowerName(power) << " of " << who
                                            << " takes no one";
                        release("no one in reach");
                        return mJediwindForcePower != ForcePower::None;
                    }
                    const MWWorld::Ptr victim = victims.empty() ? bodies.front().mActor : victims.front().mActor;
                    if (victims.empty())
                        Log(Debug::Verbose) << "Jediwind: Force grip of " << who << " picks up the body of "
                                            << jediwindName(victim) << " at " << bodies.front().mDistance << " units";
                    else if (absorbs(jediwindAbsorbLevel(victim), level))
                    {
                        JediwindCombatState& victimCombat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
                        victimCombat.mForce = std::min(std::max(victimCombat.mForceMax, 0.f),
                            std::max(victimCombat.mForce, 0.f) + absorbedForce(power));
                        playJediwindForceSoundOn(victim, sAbsorbHitSound);
                        Log(Debug::Verbose) << "Jediwind: " << jediwindName(victim) << " absorbs Force "
                                            << forcePowerName(power) << " of " << who;
                        release("absorbed");
                        return mJediwindForcePower != ForcePower::None;
                    }
                    mJediwindForceTarget = victim;
                    if (!victims.empty())
                    {
                        victim.getClass().getCreatureStats(victim).getJediwindCombat().mGripBroken = false;
                        jediwindProvoke(victim, mPtr, 2.f);
                        Log(Debug::Verbose) << "Jediwind: Force " << forcePowerName(power) << " of " << who << " takes "
                                            << jediwindName(victim) << " at " << victims.front().mDistance << " units";
                    }
                }
                if (!mAnimation->playJediAcademy(sequences.mHold, 1.f, true))
                {
                    finishJediwindForceGesture(false);
                    return false;
                }
                if (!mJediwindForceNoSaber)
                    mJediwindSequence = sequences.mHold;
                mJediwindChannelPhase = JediwindChannelPhase::Hold;
                mJediwindChannelTime = 0.f;
                mJediwindChannelTick = sLightningStaggerInterval; // the first touch shows at once
                return true;
            }
            case JediwindChannelPhase::Hold:
            {
                mJediwindChannelTime += duration;
                mJediwindChannelTick += duration;
                const float cost = combat.forceChannelCost(power) * duration;
                if (mJediwindChannelLetGo)
                {
                    release("let go");
                    return mJediwindForcePower != ForcePower::None;
                }
                if (mJediwindChannelTime >= forceChannelTime(power, level))
                {
                    release("held to the end");
                    return mJediwindForcePower != ForcePower::None;
                }
                if (combat.mForce < cost)
                {
                    release("out of Force");
                    return mJediwindForcePower != ForcePower::None;
                }
                combat.mForce -= cost;
                combat.mForceRegenDelay = sForceRegenDelay;
                const bool tick = mJediwindChannelTick >= sLightningStaggerInterval;
                if (tick)
                    mJediwindChannelTick = 0.f;
                MWBase::World* world = MWBase::Environment::get().getWorld();

                if (power == ForcePower::Lightning)
                {
                    std::vector<JediwindForceVictim> victims = jediwindForceVictims(
                        mPtr, forcePowerReach(power, mysticism, level), forcePowerConeCos(power, level));
                    if (!forcePowerTakesAll(power, level) && victims.size() > 1)
                        victims.resize(1);
                    for (const JediwindForceVictim& v : victims)
                    {
                        const MWWorld::Ptr& victim = v.mActor;
                        CreatureStats& victimStats = victim.getClass().getCreatureStats(victim);
                        if (absorbs(jediwindAbsorbLevel(victim), level))
                        {
                            if (tick)
                            {
                                JediwindCombatState& victimCombat = victimStats.getJediwindCombat();
                                victimCombat.mForce = std::min(std::max(victimCombat.mForceMax, 0.f),
                                    std::max(victimCombat.mForce, 0.f) + absorbedForce(power));
                                playJediwindForceSoundOn(victim, sAbsorbHitSound);
                                Log(Debug::Verbose) << "Jediwind: " << jediwindName(victim)
                                                    << " absorbs Force lightning of " << jediwindName(mPtr);
                            }
                            continue;
                        }
                        const float resist
                            = victimStats.getMagicEffects().getOrDefault(ESM::MagicEffect::ResistShock).getMagnitude()
                            - victimStats.getMagicEffects().getOrDefault(ESM::MagicEffect::WeaknessToShock).getMagnitude();
                        const float damage = afterShockResistance(forceLightningDamage(level) * duration, resist);
                        jediwindTakeHealth(victim, damage);
                        if (tick)
                        {
                            // Each touch staggers and crackles.
                            jediwindProvoke(victim, mPtr, 2.f);
                            if (!jediwindGodMode(victim) && !victimStats.getKnockedDown())
                                victimStats.setHitRecovery(true);
                            playJediwindForceSoundOn(
                                victim, lightningHitSound(Misc::Rng::rollDice(3, world->getPrng())));
                            Log(Debug::Verbose) << "Jediwind: Force lightning of " << who << " strikes "
                                                << jediwindName(victim) << " at " << v.mDistance << " units ("
                                                << forceLightningDamage(level) << " health a second, resist "
                                                << resist << ")";
                        }
                        if (static_cast<int>(mJediwindChannelTime / 0.08f)
                            != static_cast<int>((mJediwindChannelTime - duration) / 0.08f))
                            world->spawnJediwindEffect(jediwindLightningEffect(), jediwindChest(victim), osg::Vec3f(0, 0, 1));
                    }
                    constexpr float boltInterval = 0.05f;
                    if (static_cast<int>(mJediwindChannelTime / boltInterval)
                        != static_cast<int>((mJediwindChannelTime - duration) / boltInterval))
                    {
                        std::vector<osg::Vec3f> targets;
                        for (const JediwindForceVictim& v : victims)
                            targets.push_back(jediwindChest(v.mActor));
                        spawnJediwindLightningBolts(targets, level, forcePowerReach(power, mysticism, level),
                            forcePowerConeCos(power, level));
                    }
                    return true;
                }

                // Grip and drain: the one victim, while alive and in reach.
                const MWWorld::Ptr victim = mJediwindForceTarget;
                // A grip keeps hold of the body of whoever dies in it.
                if (power == ForcePower::Grip
                    && holdJediwindBody(victim, forcePowerReach(power, mysticism, level), duration))
                    return true;
                if (victim.isEmpty() || victim.getClass().getCreatureStats(victim).isDead())
                {
                    release("victim gone");
                    return mJediwindForcePower != ForcePower::None;
                }
                const float distance
                    = (victim.getRefData().getPosition().asVec3() - mPtr.getRefData().getPosition().asVec3()).length();
                if (distance > 1.2f * forcePowerReach(power, mysticism, level) + 50.f)
                {
                    release("out of reach");
                    return mJediwindForcePower != ForcePower::None;
                }
                CreatureStats& victimStats = victim.getClass().getCreatureStats(victim);
                if (power == ForcePower::Grip)
                {
                    if (std::exchange(victimStats.getJediwindCombat().mGripBroken, false))
                    {
                        // Thrown off: the gripper reels.
                        release("the victim broke free");
                        stats.setHitRecovery(true);
                        return mJediwindForcePower != ForcePower::None;
                    }
                    if (!jediwindGodMode(victim))
                    {
                        victimStats.getJediwindCombat().mGripTime = 0.25f;
                        victimStats.getJediwindCombat().mGripLevel = level;
                    }
                    jediwindTakeHealth(victim, forceGripDamage(level) * duration);
                }
                else
                {
                    // Drain: the victim's health becomes the caster's.
                    const float before = victimStats.getHealth().getCurrent();
                    jediwindTakeHealth(victim, forceDrainAmount(level) * duration);
                    const float taken = before - victimStats.getHealth().getCurrent();
                    DynamicStat<float> health = stats.getHealth();
                    health.setCurrent(std::min(health.getModified(), health.getCurrent() + taken));
                    stats.setHealth(health);
                    if (tick)
                        playJediwindForceSoundOn(victim, sDrainedSound);
                }
                if (power == ForcePower::Drain)
                {
                    const osg::Vec3f from = jediwindChest(victim);
                    if (jediwindBeat(mJediwindChannelTime, duration, 0.05f))
                        spawnJediwindDrainBolts(from, level);
                    if (jediwindBeat(mJediwindChannelTime, duration, 0.2f))
                        playJediwindForceEffect(Jediwind::Effects::sForceDrainHitEffect, from);
                    if (jediwindBeat(mJediwindChannelTime, duration, 0.3f))
                        playJediwindForceEffect(Jediwind::Effects::sForceDrainHandEffect, jediwindForceHand());
                }
                else if (jediwindBeat(mJediwindChannelTime, duration, 0.05f))
                    // A grip: the air shivers about the hand that makes it.
                    playJediwindForceEffect(Jediwind::Effects::sForcePushBlurEffect, jediwindForceHand());
                if (tick)
                    Log(Debug::Verbose) << "Jediwind: Force " << forcePowerName(power) << " of " << who << " holds "
                                        << jediwindName(victim) << ", health "
                                        << victimStats.getHealth().getCurrent();
                return true;
            }
            case JediwindChannelPhase::Release:
                if (!mAnimation->getJediAcademySequence().empty() && !mAnimation->isJediAcademyFinished())
                    return true;
                finishJediwindForceGesture(false);
                return false;
        }
        return false;
    }

    bool CharacterController::holdJediwindBody(const MWWorld::Ptr& body, float reach, float duration)
    {
        if (mPtr != getPlayer() || body.isEmpty() || !body.getClass().getCreatureStats(body).isDead())
            return false;
        if (!jediwindIsLooseBody(body))
        {
            // It has only just died.
            mJediwindBodyWait += duration;
            return mJediwindBodyWait < 0.3f;
        }
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const osg::Vec3f eye = mPtr.getRefData().getPosition().asVec3()
            + osg::Vec3f(0.f, 0.f, 1.8f * world->getHalfExtents(mPtr).z());
        const osg::Vec3f at = jediwindBodyPosition(body);
        const float distance = (at - eye).length();
        if (mJediwindBodyDistance <= 0.f)
            mJediwindBodyDistance = std::clamp(distance, 130.f, std::max(reach, 130.f));
        if (distance > 1.5f * reach + 150.f)
            return false;
        // It hangs where the player looks, and swings round with the look.
        const float pitch = mPtr.getRefData().getPosition().rot[0];
        const float yaw = mPtr.getRefData().getPosition().rot[2];
        const osg::Vec3f look(std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), -std::sin(pitch));
        osg::Vec3f target = eye + look * mJediwindBodyDistance + osg::Vec3f(0.f, 0.f, 20.f);
        const MWPhysics::RayCastingResult wall = world->getRayCasting()->castRay(eye, target, { mPtr, body }, {},
            MWPhysics::CollisionType_World | MWPhysics::CollisionType_HeightMap | MWPhysics::CollisionType_Door);
        if (wall.mHit)
            target = wall.mHitPos - look * 25.f + osg::Vec3f(0.f, 0.f, 20.f);
        world->getAnimation(body)->holdJediAcademyRagdoll(target, 0.1f);
        if (jediwindBeat(mJediwindChannelTime, duration, 0.05f))
            playJediwindForceEffect(Jediwind::Effects::sForcePushBlurEffect, jediwindForceHand());
        if (jediwindBeat(mJediwindChannelTime, duration, 0.5f))
            Log(Debug::Verbose) << "Jediwind: Force grip of " << jediwindName(mPtr) << " holds the body of "
                                << jediwindName(body) << ", " << (at - target).length() << " from where it should be";
        return true;
    }

    bool CharacterController::updateJediwindSaberThrow(float duration, bool interrupted)
    {
        using namespace Jediwind::Combat;
        JediwindThrownSaber& saber = mJediwindThrow;
        if (isDead() || !mAnimation)
        {
            endJediwindSaberThrow();
            return false;
        }
        MWBase::World* world = MWBase::Environment::get().getWorld();
        const std::string who = jediwindName(mPtr);
        saber.mTime += duration;
        saber.mSpin += sSaberThrowSpin * duration;
        const osg::Vec3f from = saber.mPosition;
        osg::Vec3f to = from;
        bool caught = false;
        if (!saber.mReturning)
        {
            const float step = std::min(sSaberThrowSpeed * duration, saber.mRange - saber.mTravelled);
            to = from + saber.mDirection * step;
            saber.mTravelled += step;
            const MWPhysics::RayCastingResult wall = world->getRayCasting()->castRay(
                from, to, { mPtr }, {}, MWPhysics::CollisionType_World | MWPhysics::CollisionType_Door);
            if (wall.mHit)
            {
                to = wall.mHitPos - saber.mDirection * 5.f;
                Log(Debug::Verbose) << "Jediwind: saber of " << who << " hits a wall after "
                                    << saber.mTravelled << " units";
            }
            if (wall.mHit || saber.mTravelled >= saber.mRange)
            {
                saber.mReturning = true;
                saber.mHit.clear(); // anyone may be hit again on the way back
            }
        }
        else
        {
            osg::Vec3f back = jediwindChest(mPtr) - from;
            const float distance = back.normalize();
            const float step = sSaberThrowSpeed * duration;
            if (distance <= sSaberThrowCatch + step || saber.mTime >= sSaberThrowMaxTime)
                caught = true;
            else
                to = from + back * step;
        }

        // Anyone the saber passes through on this way, once.
        std::vector<MWWorld::Ptr> nearby;
        MWBase::Environment::get().getMechanicsManager()->getActorsInRange(to, 200.f, nearby);
        for (const MWWorld::Ptr& actor : nearby)
        {
            if (!caught && actor != mPtr && std::find(saber.mHit.begin(), saber.mHit.end(), actor) == saber.mHit.end()
                && jediwindThrowThroughBody(actor, from, to))
            {
                saber.mHit.push_back(actor);
                Log(Debug::Verbose) << "Jediwind: thrown saber of " << who << " strikes the body of "
                                    << jediwindName(actor);
                continue;
            }
            if (caught || actor == mPtr || !actor.getClass().isActor()
                || actor.getClass().getCreatureStats(actor).isDead() || !jediwindForceMayTake(mPtr, actor)
                || std::find(saber.mHit.begin(), saber.mHit.end(), actor) != saber.mHit.end())
                continue;
            const osg::Vec3f feet = actor.getRefData().getPosition().asVec3();
            const osg::Vec3f half = world->getHalfExtents(actor);
            const osg::Vec2f a(from.x(), from.y());
            const osg::Vec2f ab = osg::Vec2f(to.x(), to.y()) - a;
            const osg::Vec2f c(feet.x(), feet.y());
            const float length2 = ab.length2();
            const float t = length2 > 0.f ? std::clamp(((c - a) * ab) / length2, 0.f, 1.f) : 0.f;
            const float across = (c - (a + ab * t)).length();
            const float z = from.z() + (to.z() - from.z()) * t;
            if (across > std::max(half.x(), half.y()) + sSaberThrowHitRadius || z < feet.z() - 10.f
                || z > feet.z() + 2.f * half.z() + 10.f)
                continue;
            saber.mHit.push_back(actor);
            if (jediwindBlockThrownSaber(mPtr, actor, from))
            {
                // Batted away (Duel Mode): it turns back to its owner.
                Log(Debug::Verbose) << "Jediwind: " << jediwindName(actor) << " blocks the thrown saber of " << who;
                saber.mReturning = true;
                break;
            }
            const float cut = jediwindDuelApplies(mPtr)
                ? jediwindDuelDamage(mPtr, actor, actor.getClass().getCreatureStats(actor).getKnockedDown(), true)
                : saber.mDamage;
            std::map<std::string, float> damages{ { "health", cut }, { "fatigue", sSaberThrowFatigue } };
            const osg::Vec2f at = a + ab * t;
            const osg::Vec3f cutAt(at.x(), at.y(), std::clamp(z, feet.z(), feet.z() + 2.f * half.z()));
            jediwindThrownSaberImpact(actor, cutAt, to - from);
            osg::Vec3f flight = to - from;
            flight.normalize();
            jediwindStrikeBody(actor, cutAt, flight * 240.f);
            actor.getClass().onHit(actor, damages, ESM::RefId(), mPtr, true, DamageSourceType::Melee);
            Log(Debug::Verbose) << "Jediwind: thrown saber of " << who << " hits " << jediwindName(actor) << " for "
                                << cut << (saber.mReturning ? " on the way back" : "");
        }

        if (!caught)
        {
            saber.mPosition = to;
            mAnimation->setJediwindThrownSaber(&saber.mPosition, saber.mSpin);
            return true;
        }
        endJediwindSaberThrow();
        Log(Debug::Verbose) << "Jediwind: " << who << " catches the saber after " << saber.mTime << " s";
        if (mJediwindForcePower == ForcePower::SaberThrow && !interrupted
            && mAnimation->playJediAcademy(sSaberCatchSequence, 1.f, false, true))
        {
            // The catch plays as the rest of the power's gesture.
            mJediwindSequence = std::string(sSaberCatchSequence);
            mJediwindForceReleased = true;
        }
        else if (mJediwindForcePower == ForcePower::SaberThrow)
            finishJediwindForceGesture(interrupted);
        return false;
    }

    void CharacterController::endJediwindSaberThrow()
    {
        mJediwindThrow.mActive = false;
        mJediwindThrow.mHit.clear();
        if (mAnimation)
            mAnimation->setJediwindThrownSaber(nullptr, 0.f);
    }

    namespace
    {
        // Jedi Academy's saber draw and its reverse; times into each (Jediwind's, by eye).
        constexpr std::string_view sJediwindDrawSequence = "BOTH_STAND1TO2";
        constexpr std::string_view sJediwindSheathSequence = "BOTH_STAND2TO1";
        constexpr float sJediwindDrawShowAt = 0.25f;
        constexpr float sJediwindDrawIgniteAt = 0.55f; // as the hilt swings up from the hip
        constexpr float sJediwindSheathRetractAt = 0.05f; // gone before the blade sweeps down past the floor
        constexpr float sJediwindSheathHideAt = 0.75f;
    }

    bool CharacterController::jediwindDrawPlays(bool drawing) const
    {
        if (!Settings::jediwind().mMeleeAsSabers || mJediwindUnsupported || !mPtr.getClass().isNpc())
            return false;
        if (mWeapon.isEmpty() || mWeapon.getType() != ESM::Weapon::sRecordId
            || !Jediwind::Saber::isSaberModel(mWeapon.get<ESM::Weapon>()->mBase->mModel))
            return false;
        if (isDead() || isKnockedDown() || isKnockedOut() || mHitState != CharState_None
            || mJumpState != JumpState_None)
            return false;
        return mAnimation->hasJediAcademySequence(drawing ? sJediwindDrawSequence : sJediwindSheathSequence);
    }

    bool CharacterController::updateJediwindDraw(float duration, bool standing)
    {
        if (mJediwindDraw == JediwindDraw::None)
            return false;
        const bool drawing = mJediwindDraw == JediwindDraw::Drawing;
        const std::string_view sequence = drawing ? sJediwindDrawSequence : sJediwindSheathSequence;
        if (mJediwindDrawTime == 0.f)
        {
            mAnimation->setJediwindStaffGrip(
                mJediwindChain && mJediwindChain->getStyle() == Jediwind::Combat::SaberStyle::Staff);
            mAnimation->setJediAcademyUpperBodyOnly(!standing);
            if (!mAnimation->playJediAcademy(sequence, 1.f, false, true))
            {
                // Cannot play after all: Morrowind's way.
                mJediwindDraw = JediwindDraw::None;
                mAnimation->setJediwindSaberLit(true);
                mAnimation->showWeapons(drawing || mUpperBodyState != UpperBodyState::Unequipping);
                return false;
            }
            mJediwindSequence = sequence;
            Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                << (drawing ? " draws its saber" : " puts its saber away");
        }
        mJediwindDrawTime += duration;
        mAnimation->setJediAcademyUpperBodyOnly(!standing);
        const bool ours = mAnimation->getJediAcademySequence() == sequence;
        const bool finished = !ours || mAnimation->isJediAcademyFinished();
        if (drawing)
        {
            // The hand takes the hilt from the belt, then the blade ignites on the way up.
            if (!mJediwindDrawShown && (mJediwindDrawTime >= sJediwindDrawShowAt || finished))
            {
                mJediwindDrawShown = true;
                mAnimation->showWeapons(true);
            }
            if (!mJediwindDrawLit && (mJediwindDrawTime >= sJediwindDrawIgniteAt || finished))
            {
                mJediwindDrawLit = true;
                mAnimation->setJediwindSaberLit(true);
            }
        }
        else
        {
            // The blade goes out first, then the hilt goes back on the belt.
            if (mJediwindDrawLit && (mJediwindDrawTime >= sJediwindSheathRetractAt || finished))
            {
                mJediwindDrawLit = false;
                mAnimation->setJediwindSaberLit(false);
            }
            if (mJediwindDrawShown && (mJediwindDrawTime >= sJediwindSheathHideAt || finished))
            {
                mJediwindDrawShown = false;
                mAnimation->showWeapons(false);
                mAnimation->setJediwindSaberLit(true); // the next saber drawn some other way ignites as before
            }
        }
        if (!finished)
            return true;
        mJediwindDraw = JediwindDraw::None;
        if (!ours)
            return false; // something else took over (a roll, a Force power): it carries on
        if (drawing && mJediwindChain && mJediwindChain->getStyle() != Jediwind::Combat::SaberStyle::None)
            playJediwindStep(mJediwindChain->ready());
        else
        {
            mAnimation->stopJediAcademy();
            mJediwindSequence.clear();
        }
        return true;
    }

    bool CharacterController::wantsJediwindAttack(bool held) const
    {
        using Phase = Jediwind::Combat::SaberChain::Phase;
        if (mJediwindSpecial != Jediwind::Combat::SpecialMove::None)
            return false; // a special move plays out first
        if (!mJediwindChain)
            return held;
        switch (mJediwindChain->getPhase())
        {
            case Phase::Ready:
                return held && mJediwindRest <= 0.f;
            case Phase::WindingUp:
            case Phase::Attacking:
                return mJediwindSwingOwed; // each swing of a chain is an attack of its own
            case Phase::Bouncing:
            case Phase::Returning:
            case Phase::Parrying:
                break;
        }
        return false;
    }

    osg::Vec2f CharacterController::jediwindSwingInput() const
    {
        using namespace Jediwind::Combat;
        if (mPtr == getPlayer())
            return mJediwindMoveInput;
        // An NPC's feet follow its target, which would make every swing the same chop: it picks any
        // direction its blade can go on in.
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        std::vector<osg::Vec2f> open;
        for (int x = -1; x <= 1; ++x)
            for (int y = -1; y <= 1; ++y)
                if (const auto swing = swingForDirection(static_cast<float>(x), static_cast<float>(y));
                    swing && (y >= 0 || x != 0)
                    && mJediwindChain->follows(*swing))
                    open.emplace_back(static_cast<float>(x), static_cast<float>(y));
        if (open.empty())
            return osg::Vec2f();
        return open[Misc::Rng::rollDice(static_cast<int>(open.size()), prng)];
    }

    void CharacterController::rollJediwindSwingVariation()
    {
        using namespace Jediwind::Combat;
        // No two swings quite alike: what this one does differently (third person).
        mJediwindSwingVariation = {};
        if (jediwindSwingMotionApplies() && Settings::jediwind().mSwingVariation > 0.f)
        {
            // JEDIWIND_SWING_ROLL (0..1) replaces every roll for testing: 0.5 is no variation.
            const char* fixed = std::getenv("JEDIWIND_SWING_ROLL");
            auto& prng = MWBase::Environment::get().getWorld()->getPrng();
            std::array<float, 6> rolls;
            for (float& roll : rolls)
                roll = fixed != nullptr ? static_cast<float>(std::atof(fixed)) : Misc::Rng::rollProbability(prng);
            mJediwindSwingVariation = rollSwingVariation(
                mJediwindChain->getStyle(), rolls, Settings::jediwind().mSwingVariation, jediwindFatigueLeft());
            const SwingVariation& v = mJediwindSwingVariation;
            Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                << " swing variation: tilt " << osg::RadiansToDegrees(v.mTilt) << " yaw "
                                << osg::RadiansToDegrees(v.mYaw) << " pitch " << osg::RadiansToDegrees(v.mPitch)
                                << " lean " << osg::RadiansToDegrees(v.mLean) << " twist "
                                << osg::RadiansToDegrees(v.mTwist) << " degrees, speed " << v.mSpeed;
        }
    }

    void CharacterController::advanceJediwindChain(bool attack)
    {
        using namespace Jediwind::Combat;
        using Phase = SaberChain::Phase;
        SaberChain& chain = *mJediwindChain;
        const Phase before = chain.getPhase();
        const osg::Vec2f input = jediwindSwingInput();
        const ChainStep step = chain.next(attack, input.x(), input.y());
        const Phase after = chain.getPhase();
        mJediwindRest = step.mRest;
        const bool swings = after == Phase::Attacking;
        if (swings || after == Phase::WindingUp)
        {
            if (before != Phase::WindingUp)
            {
                rollJediwindSwingVariation();
                mJediwindEndNativeAttack = true; // of the swing before this one
            }
            // Morrowind's attack for this swing, unless it is the one just wound up.
            mJediwindSwingOwed = mUpperBodyState != UpperBodyState::AttackWindUp;
        }
        else
        {
            mJediwindSwingOwed = false;
            mJediwindEndNativeAttack = true;
        }
        if (swings)
            beginJediwindSwing();
        playJediwindStep(step, swings);
        if (mJediwindSequence.empty()) // no start for this swing: the stance until it goes
            playJediwindStep({ std::string(stanceSequence(chain.getStyle())), true });
    }

    void CharacterController::beginJediwindSwing()
    {
        using namespace Jediwind::Combat;
        endJediwindBladeSwing(); // the last one, if it went straight on into this and touched nobody
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        // The defender reads this opening against the last one (guardRead).
        const bool recent = combat.mSwingFrom >= 0 && mJediwindSinceRelease < sGuardMemory;
        combat.mEarlierSwingFrom = recent ? combat.mPreviousSwingFrom : -1;
        combat.mPreviousSwingFrom = recent ? combat.mSwingFrom : -1;
        combat.mSwingFrom = static_cast<int>(mJediwindChain->getSwing().mFrom);
        ++mJediwindSwingCount;
        mJediwindSinceRelease = 0.f;
        mJediwindClashed = false;
        Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString() << " swing "
                            << mJediwindChain->getChainLength() << " of its chain: "
                            << attackSequence(mJediwindChain->getStyle(), mJediwindChain->getSwing());
    }

    void CharacterController::updateJediwindCombatSteps(float duration)
    {
        // Jediwind: melee weapons are animated as lightsabers. The weapon type picks a
        // Jedi Academy saber style (Jediwind::Combat::styleForWeaponType). A ready
        // weapon plays that style's stance. An attack runs Jedi Academy's way, one move
        // after the other, and what follows each is decided when it ends, from the keys
        // held then (Jediwind::Combat::SaberChain); Morrowind's attack goes with it,
        // one for every swing.
        // While walking or running only the upper body swings; jumping, hit
        // reactions, death, ranged weapons, hand-to-hand and spells stay native.
        using namespace Jediwind::Combat;
        // Controllers also run animated objects (no creature stats).
        if (!mPtr.getClass().isActor())
            return;
        MWMechanics::JediwindCombatState& combat = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        combat.mShoveTime = std::max(0.f, combat.mShoveTime - duration);
        combat.mGuardWear = duelWearAfterRest(combat.mGuardWear, duration);
        combat.mForceInUse = static_cast<int>(mJediwindForcePower);
        combat.mSinceHostileForce = isHostileForcePower(mJediwindForcePower)
            ? 0.f
            : std::min(1000.f, combat.mSinceHostileForce + duration);
        {
            // The Force pool refills, after a pause once a power is used.
            CreatureStats& stats = mPtr.getClass().getCreatureStats(mPtr);
            const float willpower = stats.getAttribute(ESM::Attribute::Willpower).getModified();
            const float mysticism = mPtr.getClass().getSkill(mPtr, ESM::Skill::Mysticism);
            // Duel Mode: Intelligence and Willpower give the player ten times as much.
            const bool duel = jediwindDuelRules().mEnabled && mPtr == getPlayer();
            const float intelligence = stats.getAttribute(ESM::Attribute::Intelligence).getModified();
            combat.mForceMax
                = (duel ? duelMaxForce(intelligence, willpower, mysticism) : maxForce(willpower, mysticism))
                + std::max(combat.mForceBonus, 0.f);
            const float regen = duel ? duelForceRegen(intelligence, willpower) : forceRegen(willpower);
            // Starwind's Magicka is the Force: the player has one pool, with the most of both.
            const bool united = Jediwind::Rpg::starwindLoaded() && mPtr == getPlayer();
            combat.mForceShare = united ? combat.mForceMax : 0.f;
            stats.uniteJediwindForce();
            // What stunts Magicka stunts that pool.
            const bool stunted = united
                && stats.getMagicEffects().getOrDefault(ESM::MagicEffect::StuntedMagicka).getMagnitude() > 0;
            if (combat.mForce < 0.f)
                combat.mForce = combat.mForceMax;
            if (combat.mForceRegenDelay > 0.f)
                combat.mForceRegenDelay = std::max(0.f, combat.mForceRegenDelay - duration);
            else if (!isDead() && !stunted)
                combat.mForce = std::min(combat.mForceMax, combat.mForce + regen * duration);
            combat.mForce = std::min(combat.mForce, combat.mForceMax);
            stats.uniteJediwindForce();
        }
        const bool bounced = std::exchange(combat.mBounced, false);
        const bool knockedAway = std::exchange(combat.mKnockedAway, false);
        const int parriedFrom = std::exchange(combat.mParriedFrom, -1);
        const int deflectPoseFrom = std::exchange(combat.mDeflectPoseFrom, -1);
        const float shotGuardHold = std::exchange(combat.mShotGuardHold, 0.f);
        mJediwindPoseWait = std::max(0.f, mJediwindPoseWait - duration);
        const bool knockAway = std::exchange(combat.mKnockAway, false);
        mJediwindSinceRelease += duration;
        mJediwindPoise = std::max(0.f, mJediwindPoise - duration);
        mJediwindFlinchTime = mHitState == CharState_Hit ? mJediwindFlinchTime + duration : 0.f;
        mJediwindLeadInTime += duration;
        mJediwindRest = std::max(0.f, mJediwindRest - duration);
        mJediwindSinceSpeed = std::min(mJediwindSinceSpeed + duration, 100.f);
        mJediwindSinceGroundJump
            = mJediwindWall != WallMove::None ? 100.f : std::min(mJediwindSinceGroundJump + duration, 100.f);
        mJediwindNoControl = std::max(0.f, mJediwindNoControl - duration);
        if (mJediwindWall == WallMove::None && MWBase::Environment::get().getWorld()->isOnGround(mPtr))
        {
            mJediwindGroundHeight = mPtr.getRefData().getPosition().pos[2];
            mJediwindNoControl = 0.f;
            if (mJumpState == JumpState_None && mJediwindForcePower != ForcePower::Jump)
                mJediwindSafeFall = false;
        }
        mJediwindAirTime = mJumpState == JumpState_InAir ? mJediwindAirTime + duration : 0.f;
        const bool kataRequest = std::exchange(combat.mKataRequest, false);
        if (const int request = std::exchange(combat.mSpecialRequest, 0); request != 0)
        {
            mJediwindComboMove = static_cast<SpecialMove>(request);
            mJediwindComboAge = 0.f;
        }
        else if (mJediwindComboMove != SpecialMove::None && (mJediwindComboAge += duration) > 0.6f)
            mJediwindComboMove = SpecialMove::None; // the swing in flight outlasted it
        // Attack presses (rising edges of the attack flag) push a saber lock.
        const bool attackHeld = mPtr.getClass().getCreatureStats(mPtr).getAttackingOrSpell();
        if (attackHeld && !mJediwindAttackHeld)
            ++mJediwindAttackPresses;
        mJediwindAttackHeld = attackHeld;
        // A roll the duel AI asked for that could not start soon after lapses.
        constexpr float sAiRollLapse = 0.25f;
        if (mJediwindAiRoll != Direction::Up && (mJediwindAiRollWait += duration) > sAiRollLapse)
            mJediwindAiRoll = Direction::Up;
        if (mJediwindAiLeap || mJediwindAiLeapAttack)
            mJediwindAiLeapWait += duration;
        if (mJediwindAiLeap && mJediwindAiLeapWait > sAiRollLapse)
            mJediwindAiLeap = false;
        // A thrown saber keeps flying back while its thrower is down.
        if (mJediwindThrow.mActive && (isDead() || isKnockedDown() || isKnockedOut()))
            updateJediwindSaberThrow(duration, true);
        // A power in progress ends when its user goes down.
        if (mJediwindForcePower != ForcePower::None && (isDead() || isKnockedDown() || isKnockedOut()))
        {
            if (mJediwindForcePower == ForcePower::Jump)
            {
                setJediwindFlight(false);
                mJediwindJumpPhase = JediwindJumpPhase::None;
            }
            Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                << " is stopped in Force " << forcePowerName(mJediwindForcePower);
            finishJediwindForceGesture(true);
        }
        if (mJediwindDraw != JediwindDraw::None
            && (isDead() || isKnockedDown() || isKnockedOut() || mHitState != CharState_None || mJediwindUnsupported))
        {
            // Cut short: the saber ends up as Morrowind leaves it.
            const bool drawing = mJediwindDraw == JediwindDraw::Drawing;
            mJediwindDraw = JediwindDraw::None;
            if (drawing)
            {
                mAnimation->setJediwindSaberLit(true);
                mAnimation->showWeapons(true);
            }
            else
            {
                mAnimation->showWeapons(false);
                mAnimation->setJediwindSaberLit(true);
            }
        }
        // A hit or a grip in mid-flight ends the flight at once: its clock stands still while the
        // flinch plays, and the jumper would be carried on up until that is over.
        if (combat.mAcrobaticFlight && (mHitState != CharState_None || combat.mGripTime > 0.f))
        {
            setJediwindFlight(false);
            mJediwindJumpPhase = JediwindJumpPhase::None;
            mJediwindWall = WallMove::None;
            mJediwindFacing.reset();
            if (mJediwindForcePower == ForcePower::Jump)
            {
                mJediwindForcePower = ForcePower::None;
                mJediwindForceNoSaber = false;
            }
        }
        // Jump held on asks for a Force jump (scripts/jediwind/controls.lua). A press that went into a
        // move off a wall or springing up is spent until it is let go: no Force jump cuts in on the flip.
        if (!combat.mHoldsJump && !mJediwindJumpInput)
            mJediwindJumpSpent = false;
        if (mJediwindWall != WallMove::None || (mPtr == getPlayer() && isKnockedDown()))
            mJediwindJumpSpent = true;
        if (mJediwindJumpSpent && mPtr == getPlayer()
            && combat.mForceRequest == static_cast<int>(ForcePower::Jump))
            combat.mForceRequest = 0;
        if (updateJediwindKnockdown(duration))
            return;
        if (updateJediwindReaction())
            return;
        if (updateJediwindForceVictim(duration))
            return;
        if (mJediwindLocked)
            return; // MWMechanics::Actors drives the struggle pose
        if (mJediwindBreaking)
        {
            // Only while that very move plays: a flinch or a fall may have cut it short, and the
            // looping stance that follows would never end (its owner could not attack again).
            mJediwindBreakTime += duration;
            constexpr float longest = 2.5f; // retail's run up to 1.55 s
            if (!isDead() && mAnimation->getJediAcademySequence() == mJediwindBreakSequence
                && !mAnimation->isJediAcademyFinished() && mJediwindBreakTime < longest)
                return;
            mJediwindBreaking = false;
            if (mJediwindChain)
                playJediwindStep(mJediwindChain->ready());
            return;
        }
        if (updateJediwindWallMove(duration))
            return;
        if (updateJediwindRoll(duration,
                Settings::jediwind().mMeleeAsSabers ? jediwindStyle() : SaberStyle::None))
            return;
        if (updateJediwindForce(duration,
                Settings::jediwind().mMeleeAsSabers ? jediwindStyle() : SaberStyle::None,
                mMovementState == CharState_None || mMovementState == CharState_TurnLeft
                    || mMovementState == CharState_TurnRight))
            return;
        if (mJediwindSpecial != Jediwind::Combat::SpecialMove::None)
        {
            // A special move plays to its end unless the actor is hit, knocked down or killed.
            mJediwindSpecialTime += duration;
            const bool interrupted = isDead() || isKnockedDown() || isKnockedOut() || mHitState != CharState_None;
            const SaberStyle fighting = mJediwindChain ? mJediwindChain->getStyle() : SaberStyle::None;
            const auto within = [this](const FootSweep& sweep) {
                return mJediwindSpecialTime >= sweep.mFrom && mJediwindSpecialTime <= sweep.mUntil;
            };
            if (mJediwindSpecial == SpecialMove::Twirl)
            {
                // Only the arms twirl: walking on, the legs keep their stride.
                const bool still = mMovementState == CharState_None || mMovementState == CharState_TurnLeft
                    || mMovementState == CharState_TurnRight;
                mAnimation->setJediAcademyUpperBodyOnly(!still);
            }
            else if (mJediwindSpecial == SpecialMove::Kata && fighting == SaberStyle::Staff && !interrupted)
            {
                if (within(sStaffKataSweep))
                    sweepJediwindFoot(false);
                // Near its end the player may roll out of it.
                const Direction out = inputDirection(mJediwindMoveInput.x(), mJediwindMoveInput.y());
                if (mPtr == getPlayer() && out != Direction::Up && mUpperBodyState == UpperBodyState::WeaponEquipped
                    && specialRollsOut(fighting, mJediwindSpecial,
                        mAnimation->getJediAcademyDuration(mJediwindSpecialSequence) - mJediwindSpecialTime))
                {
                    mJediwindSpecial = SpecialMove::None;
                    mJediwindAiRoll = out;
                    if (updateJediwindRoll(0.f, fighting))
                    {
                        mJediwindSpecialAttack = false;
                        return;
                    }
                    mJediwindSpecial = SpecialMove::Kata;
                }
            }
            if (mJediwindSpecial == SpecialMove::Kick && mJediwindKickKind == KickKind::Spin)
            {
                if (!interrupted && within(sSpinKickSweep))
                    sweepJediwindFoot(false);
                if (mJediwindSpecialTime > sSpinKickSweep.mUntil && !std::exchange(mJediwindKickDone, true)
                    && mJediwindKickHits.empty())
                    Log(Debug::Verbose) << "Jediwind: spin kick of " << jediwindName(mPtr) << " misses";
            }
            else if (mJediwindSpecial == SpecialMove::Kick && !mJediwindKickDone && !interrupted)
            {
                const std::vector<KickStrike> strikes = kickStrikes(mJediwindKickKind, mJediwindKickDirection);
                while (mJediwindKickStrike < strikes.size()
                    && mJediwindSpecialTime >= strikes[mJediwindKickStrike].mTime)
                {
                    const Direction chosen = mJediwindKickDirection;
                    mJediwindKickDirection = strikes[mJediwindKickStrike++].mDirection;
                    landJediwindKick();
                    mJediwindKickDirection = chosen;
                }
                mJediwindKickDone = mJediwindKickStrike >= strikes.size();
            }
            // (Something else playing means it was cut short: a looping stance would never finish.)
            if (!interrupted && mAnimation->getJediAcademySequence() == mJediwindSpecialSequence
                && !mAnimation->isJediAcademyFinished())
                return;
            mJediwindSpecial = Jediwind::Combat::SpecialMove::None;
            if (mJediwindChain)
                playJediwindStep(mJediwindChain->ready());
            return;
        }
        if (mJediwindSpecialAttack)
        {
            // The Morrowind attack that was spent on the special move is still
            // winding down: keep the stance until it ends.
            const bool stillAttacking = mUpperBodyState == UpperBodyState::AttackWindUp
                || mUpperBodyState == UpperBodyState::AttackRelease || mUpperBodyState == UpperBodyState::AttackEnd;
            if (stillAttacking && !isDead())
                return;
            mJediwindSpecialAttack = false;
        }
        if (mJediwindUnsupported)
            return;
        const std::string_view current = mAnimation->getJediAcademySequence();
        const bool owned = !mJediwindSequence.empty();
        if (!owned && !current.empty())
            return; // started by a Lua script: not ours to manage
        if (updateJediwindBlaster(duration, owned))
            return;

        const bool hasMovementLayer = !mAnimation->getJediAcademyMovement().empty();
        // Turning on the spot is standing: the stance holds through a turn. (Mouse
        // turning comes in bursts, so a turn state that dropped the stance swapped
        // the saber between the stance and the turning shuffle every few frames.)
        const bool turning = mMovementState == CharState_TurnLeft || mMovementState == CharState_TurnRight;
        const bool standing = hasMovementLayer
            ? (mMovementState == CharState_None && mIdleState == CharState_Idle) || turning
            : mMovementState == CharState_None || turning;
        const SaberStyle style
            = Settings::jediwind().mMeleeAsSabers ? jediwindStyle() : SaberStyle::None;
        // A change of style waits for the move in flight to end.
        if (!mJediwindChain
            || (mJediwindChain->getStyle() != style
                && (mJediwindChain->getPhase() == SaberChain::Phase::Ready || style == SaberStyle::None)))
            mJediwindChain.emplace(
                style, [this](std::string_view name) { return mAnimation->hasJediAcademySequence(name); },
                [](int low, int high) {
                    return low + Misc::Rng::rollDice(high - low + 1, MWBase::Environment::get().getWorld()->getPrng());
                });
        SaberChain& chain = *mJediwindChain;
        const SaberChain::Phase phase = chain.getPhase();

        const bool attacking = mUpperBodyState == UpperBodyState::AttackWindUp
            || mUpperBodyState == UpperBodyState::AttackRelease || mUpperBodyState == UpperBodyState::AttackEnd;
        // A parry just made is shown on the move too: the arms guard, the legs keep their stride.
        const bool guarding = parriedFrom >= 0 || phase == SaberChain::Phase::Parrying;
        const bool inSwing = phase != SaberChain::Phase::Ready || parriedFrom >= 0;
        if (updateJediwindDraw(duration, standing))
            return;
        const bool wound = mUpperBodyState == UpperBodyState::AttackWindUp && !mJediwindSpecialAttack;
        // Jump pressed on the ground: the long jump, or up or off a wall.
        if (phase == SaberChain::Phase::Ready
            && ((mJumpState == JumpState_None && startJediwindGroundLeap()) || startJediwindLateWallRun()))
            return;
        // An attack in the air: the move Jedi Academy has for it, or a swing like any other.
        if (mJumpState == JumpState_InAir && phase == SaberChain::Phase::Ready && !isDead() && !isKnockedDown()
            && !isKnockedOut() && mHitState == CharState_None)
        {
            const bool kicks = mJediwindComboMove == SpecialMove::Kick;
            if (kicks)
                mJediwindComboMove = SpecialMove::None;
            if ((kicks && startJediwindSpecial(true, SpecialMove::Kick))
                || (wound && mPtr == getPlayer() && startJediwindSpecial(true)))
            {
                if (mJediwindJumpPhase == JediwindJumpPhase::None)
                    mJediwindJump
                        = jumpSequences(inputDirection(mJediwindMoveInput.x(), mJediwindMoveInput.y()), false);
                mJediwindJumpPhase = JediwindJumpPhase::InAir;
                return;
            }
        }
        const bool swinging = wound || (inSwing && !guarding);
        const bool guardsJump = (guarding || swinging)
            && (jediwindJumpGivesWay(swinging) || mJumpState == JumpState_Landing);
        if (!guardsJump && updateJediwindJump(style, standing))
            return;
        const bool active = style != SaberStyle::None && !isDead() && !isKnockedDown() && !isKnockedOut()
            && mHitState == CharState_None && (mJumpState == JumpState_None || guardsJump)
            && (standing || attacking || mJediwindComboMove != SpecialMove::None || (inSwing && mUpperBodyState == UpperBodyState::WeaponEquipped));

        if (!active)
        {
            // AI actors flick through movement and attack states for a frame or
            // two; stopping on each would fade the saber pose in and out.
            constexpr float gracePeriod = 0.25f;
            mJediwindInactiveTime += duration;
            const bool bridging = !hasMovementLayer && owned && mJediwindInactiveTime < gracePeriod && !isDead() && !isKnockedDown()
                && !isKnockedOut() && mHitState == CharState_None && style != SaberStyle::None;
            if (!bridging)
            {
                chain.ready(); // reset the combo; nothing is played
                if (owned)
                {
                    mAnimation->stopJediAcademy();
                    mJediwindSequence.clear();
                }
            }
            return;
        }
        mJediwindInactiveTime = 0.f;
        mAnimation->setJediAcademyUpperBodyOnly(!standing || mJumpState == JumpState_InAir);

        // A parry (Npc::hit -> MWMechanics::jediwindParryMeleeAttack) since the
        // last update: our swing bounces back, or we take the guard pose.
        if (bounced && (phase == SaberChain::Phase::Attacking || phase == SaberChain::Phase::Returning))
        {
            mJediwindClashed = true;
            // Knocked away (the defender read a repeated opening): the blade is thrown
            // back and its owner staggers, open, before the stance comes back.
            const std::string stagger = knockedAway ? brokenParrySequence(style, chain.getSwing().mFrom) : std::string();
            if (!stagger.empty() && mAnimation->hasJediAcademySequence(stagger)
                && mAnimation->playJediAcademy(stagger, sBrokenParrySpeed, false, true, 0.f, false, 0.f))
            {
                mJediwindSequence = stagger;
                mJediwindBreakSequence = stagger;
                mJediwindBreakTime = 0.f;
                mJediwindBreaking = true; // plays to its end, then the stance
                mJediwindBladeSwing = false;
                mReadyToHit = false;
                mJediwindEndNativeAttack = true;
                chain.ready();
                Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                    << " is knocked away and staggers: " << stagger;
                return;
            }
            playJediwindStep(chain.bounce());
            return;
        }
        // The player's own wind-up, or a swing that has landed or met a blade, gives way to the
        // guard, so that every parry is seen; a held attack goes on from the guard a moment later.
        const bool isPlayer = mPtr == getPlayer();
        const bool givesWay = isPlayer
            && (phase == SaberChain::Phase::WindingUp
                || (phase == SaberChain::Phase::Attacking && !isJediwindSwinging()));
        // A shot on its way in (Jedi Academy takes the guard before the bolt lands, and fast): the
        // blade goes to where it will arrive, unless a swing of the fighter's own is wanted or
        // under way. One guard at a time: the next is taken when this one's hold is over.
        const bool free = phase != SaberChain::Phase::WindingUp && phase != SaberChain::Phase::Attacking;
        if (parriedFrom < 0 && deflectPoseFrom >= 0 && shotGuardHold > 0.f && free && !attackHeld
            && !mJediwindKnockAway && mJediwindPoseWait <= 0.f)
        {
            ChainStep guard = chain.parry(static_cast<Quadrant>(deflectPoseFrom), false, false);
            if (!guard.mSequence.empty())
            {
                guard.mBlend = sDeflectPoseBlend;
                mJediwindParryTime = 0.f;
                mJediwindGuardHold = shotGuardHold;
                mJediwindPoseWait = shotGuardHold;
                playJediwindStep(guard);
                return;
            }
        }
        if (parriedFrom >= 0
            && (givesWay || (phase != SaberChain::Phase::WindingUp && phase != SaberChain::Phase::Attacking)))
        {
            ChainStep guard = chain.parry(static_cast<Quadrant>(parriedFrom), knockAway, givesWay);
            if (!guard.mSequence.empty())
            {
                // Against a shot the blade snaps to the guard and is free again at once.
                mJediwindGuardHold = shotGuardHold;
                if (shotGuardHold > 0.f)
                {
                    guard.mBlend = sDeflectPoseBlend;
                    mJediwindPoseWait = shotGuardHold;
                }
                mJediwindParryTime = 0.f;
                mJediwindCancelNativeAttack = true; // the answer is an attack of its own
                mJediwindSwingOwed = false;
                mJediwindKnockAway = knockAway
                    && guard.mSequence == knockAwaySequence(style, parryQuadrant(static_cast<Quadrant>(parriedFrom)));
                if (mJediwindKnockAway)
                    Log(Debug::Verbose) << "Jediwind: " << mPtr.getCellRef().getRefId().toDebugString()
                                        << " knocks the blade away: " << guard.mSequence;
                playJediwindStep(guard);
                return;
            }
        }

        // A move asked for by name (Lua: types.Actor.requestJediwindSpecial) starts
        // once no swing is in flight.
        if (mJediwindComboMove != SpecialMove::None && phase != SaberChain::Phase::Attacking)
        {
            const SpecialMove combo = std::exchange(mJediwindComboMove, SpecialMove::None);
            if (startJediwindSpecial(false, combo))
                return;
        }

        // Jedi Academy's kata: the alternate attack with attack held (Lua asks;
        // types.Actor.requestJediwindKata), from anything but a swing in flight.
        if (kataRequest && phase != SaberChain::Phase::Attacking)
        {
            mJediwindAltAttack = true;
            const bool started = startJediwindSpecial(false);
            mJediwindAltAttack = false;
            if (started)
                return;
        }

        // The current step ended (one-shots hold their last frame), or nothing of
        // ours is playing any more.
        const bool finished = !owned || current.empty() || mAnimation->isJediAcademyFinished();
        if (phase == SaberChain::Phase::Parrying)
            mJediwindParryTime += duration;
        switch (phase)
        {
            case SaberChain::Phase::Ready:
                if (wound)
                {
                    // Jump pressed along with the attack: the attack is made in the air.
                    constexpr float takeOffTime = 0.15f;
                    const MWBase::World& world = *MWBase::Environment::get().getWorld();
                    const bool takesOff = isPlayer && mJediwindJumpInput && mJumpState == JumpState_None
                        && mJediwindLeadInTime < takeOffTime && !world.isSwimming(mPtr) && !world.isFlying(mPtr);
                    if (takesOff || (mJumpState == JumpState_None && startJediwindSpecial()))
                        break;
                    advanceJediwindChain(true);
                }
                else if (!owned || current != stanceSequence(chain.getStyle()))
                    playJediwindStep(chain.ready()); // the style may have changed
                break;
            case SaberChain::Phase::WindingUp:
                if (finished)
                    advanceJediwindChain(true);
                break;
            case SaberChain::Phase::Attacking:
            case SaberChain::Phase::Bouncing:
            case SaberChain::Phase::Returning:
                // The move has ended: what is held now decides the next one.
                if (finished && !(attackHeld && isPlayer && mJumpState == JumpState_None && startJediwindSpecial()))
                    advanceJediwindChain(attackHeld);
                break;
            case SaberChain::Phase::Parrying:
                // Attack held answers from the guard; else it is held a moment, then settles back into
                // the stance. A knock-away plays through instead.
                if (mJediwindKnockAway ? finished
                                       : mJediwindParryTime
                                             >= (mJediwindGuardHold > 0.f ? mJediwindGuardHold
                                                     : attackHeld ? sRiposteTime
                                                                  : sGuardTime))
                {
                    mJediwindKnockAway = false;
                    advanceJediwindChain(attackHeld);
                }
                break;
        }
    }

    void CharacterController::updateHeadTracking(float duration)
    {
        const osg::Node* head = mAnimation->getNode("Bip01 Head");
        if (!head)
            return;

        float zAngleRadians = 0.f;
        float xAngleRadians = 0.f;

        if (!mHeadTrackTarget.isEmpty())
        {
            osg::NodePathList nodepaths = head->getParentalNodePaths();
            if (nodepaths.empty())
                return;
            osg::Matrixf mat = osg::computeLocalToWorld(nodepaths[0]);
            osg::Vec3f headPos = mat.getTrans();

            osg::Vec3f direction;
            if (const MWRender::Animation* anim = MWBase::Environment::get().getWorld()->getAnimation(mHeadTrackTarget))
            {
                const osg::Node* node = anim->getNode("Head");
                if (node == nullptr)
                    node = anim->getNode("Bip01 Head");
                if (node != nullptr)
                {
                    nodepaths = node->getParentalNodePaths();
                    if (!nodepaths.empty())
                        direction = osg::computeLocalToWorld(nodepaths[0]).getTrans() - headPos;
                }
                else
                    // no head node to look at, fall back to look at center of collision box
                    direction = MWBase::Environment::get().getWorld()->aimToTarget(mPtr, mHeadTrackTarget, false);
            }
            direction.normalize();

            if (!mPtr.getRefData().getBaseNode())
                return;
            const osg::Vec3f actorDirection = mPtr.getRefData().getBaseNode()->getAttitude() * osg::Vec3f(0, 1, 0);

            zAngleRadians
                = std::atan2(actorDirection.x(), actorDirection.y()) - std::atan2(direction.x(), direction.y());
            zAngleRadians = static_cast<float>(
                Misc::normalizeAngle(zAngleRadians - mAnimation->getHeadYaw()) + mAnimation->getHeadYaw());
            zAngleRadians *= (1 - direction.z() * direction.z());
            xAngleRadians = std::asin(direction.z());
        }

        const float xLimit = osg::DegreesToRadians(40.f);
        const float zLimit = osg::DegreesToRadians(30.f);
        float zLimitOffset = mAnimation->getUpperBodyYawRadians();
        xAngleRadians = std::clamp(xAngleRadians, -xLimit, xLimit);
        zAngleRadians = std::clamp(zAngleRadians, -zLimit + zLimitOffset, zLimit + zLimitOffset);

        float factor = duration * 5;
        factor = std::min(factor, 1.f);
        xAngleRadians = (1.f - factor) * mAnimation->getHeadPitch() + factor * xAngleRadians;
        zAngleRadians = (1.f - factor) * mAnimation->getHeadYaw() + factor * zAngleRadians;

        mAnimation->setHeadPitch(xAngleRadians);
        mAnimation->setHeadYaw(zAngleRadians);
    }

    MWWorld::MovementDirectionFlags CharacterController::getSupportedMovementDirections() const
    {
        if (!mAnimation)
            return 0;
        using namespace std::string_view_literals;
        // There are fallbacks in the CharacterController::refreshMovementAnims for certain animations. Arrays below
        // represent them.
        constexpr std::array all = { ""sv };
        constexpr std::array walk = { "walk"sv };
        constexpr std::array swimWalk = { "swimwalk"sv, "walk"sv };
        constexpr std::array sneak = { "sneak"sv };
        constexpr std::array run = { "run"sv, "walk"sv };
        constexpr std::array swimRun = { "swimrun"sv, "run"sv, "walk"sv };
        constexpr std::array swim = { "swim"sv };
        switch (mMovementState)
        {
            case CharState_None:
            case CharState_SpecialIdle:
            case CharState_Idle:
            case CharState_IdleSwim:
            case CharState_IdleSneak:
                return mAnimation->getSupportedMovementDirections(all);
            case CharState_WalkForward:
            case CharState_WalkBack:
            case CharState_WalkLeft:
            case CharState_WalkRight:
                return mAnimation->getSupportedMovementDirections(walk);
            case CharState_SwimWalkForward:
            case CharState_SwimWalkBack:
            case CharState_SwimWalkLeft:
            case CharState_SwimWalkRight:
                return mAnimation->getSupportedMovementDirections(swimWalk);
            case CharState_RunForward:
            case CharState_RunBack:
            case CharState_RunLeft:
            case CharState_RunRight:
                return mAnimation->getSupportedMovementDirections(run);
            case CharState_SwimRunForward:
            case CharState_SwimRunBack:
            case CharState_SwimRunLeft:
            case CharState_SwimRunRight:
                return mAnimation->getSupportedMovementDirections(swimRun);
            case CharState_SneakForward:
            case CharState_SneakBack:
            case CharState_SneakLeft:
            case CharState_SneakRight:
                return mAnimation->getSupportedMovementDirections(sneak);
            case CharState_TurnLeft:
            case CharState_TurnRight:
                return mAnimation->getSupportedMovementDirections(all);
            case CharState_SwimTurnLeft:
            case CharState_SwimTurnRight:
                return mAnimation->getSupportedMovementDirections(swim);
            case CharState_Death1:
            case CharState_Death2:
            case CharState_Death3:
            case CharState_Death4:
            case CharState_Death5:
            case CharState_SwimDeath:
            case CharState_SwimDeathKnockDown:
            case CharState_SwimDeathKnockOut:
            case CharState_DeathKnockDown:
            case CharState_DeathKnockOut:
            case CharState_Hit:
            case CharState_SwimHit:
            case CharState_KnockDown:
            case CharState_KnockOut:
            case CharState_SwimKnockDown:
            case CharState_SwimKnockOut:
            case CharState_Block:
                return mAnimation->getSupportedMovementDirections(all);
        }
        return 0;
    }

}
