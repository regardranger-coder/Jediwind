#include "duel.hpp"

#include <algorithm>

namespace Jediwind::Combat
{
    float dodgeChance(float acrobatics, float skill)
    {
        const float mean = std::clamp((acrobatics + skill) * 0.5f, 0.f, 100.f);
        return 0.1f + 0.4f * mean / 100.f;
    }

    float circleChance(float skill)
    {
        return 0.25f + 0.35f * std::clamp(skill, 0.f, 100.f) / 100.f;
    }

    float hopChance(float agility)
    {
        return 0.2f + 0.4f * std::clamp(agility, 0.f, 100.f) / 100.f;
    }

    float sideHopChance(float agility)
    {
        return 0.05f + 0.15f * std::clamp(agility, 0.f, 100.f) / 100.f;
    }

    float rollStabChance(float skill)
    {
        return 0.1f + 0.3f * std::clamp(skill, 0.f, 100.f) / 100.f;
    }

    float leapChance(float acrobatics)
    {
        return 0.04f + 0.16f * std::clamp(acrobatics, 0.f, 100.f) / 100.f;
    }

    float vaultChance(float acrobatics)
    {
        return 0.03f + 0.12f * std::clamp(acrobatics, 0.f, 100.f) / 100.f;
    }

    unsigned comboLength(float skill, unsigned limit, float roll)
    {
        if (limit <= 1)
            return limit;
        // Up to a third of the limit for a novice (two swings at least), all of it for a master.
        const float most = std::max(
            2.f, static_cast<float>(limit) * (0.35f + 0.65f * std::clamp(skill, 0.f, 100.f) / 100.f));
        const auto length = 1 + static_cast<unsigned>(std::clamp(roll, 0.f, 0.999f) * most);
        return std::min(length, limit);
    }

    float attackPauseScale(float skill)
    {
        return 0.8f - 0.45f * std::clamp(skill, 0.f, 100.f) / 100.f;
    }

    DuelMove chooseDuelMove(const DuelInput& in)
    {
        DuelMove move;
        const float dodge = dodgeChance(in.mAcrobatics, in.mSkill);
        // A dodge: a hop for the agile, else a roll; a roll to a side may end in a stab.
        const auto dodgeTo = [&](Direction direction) {
            move.mStep = DuelStep::Dodge;
            move.mRoll = direction;
            move.mHop = in.mRoll3 < hopChance(in.mAgility);
            move.mRollStab
                = !move.mHop && direction != Direction::Back && in.mRoll4 < rollStabChance(in.mSkill);
            return move;
        };

        if (in.mSaberIncoming && in.mRoll < dodge + 0.15f)
            return dodgeTo(in.mRoll2 < 0.5f ? Direction::Left : Direction::Right);

        const auto sideFrom = [&in](float roll) {
            if (in.mCircleSide == 0)
                return roll < 0.5f ? -1 : 1;
            return roll < sCircleSwitchChance ? -in.mCircleSide : in.mCircleSide;
        };
        const auto giveGround = [&] {
            move.mStep = DuelStep::GiveGround;
            move.mForward = -sGiveGroundSpeed;
            move.mRight = 0.5f * sCircleSpeed * static_cast<float>(sideFrom(in.mRoll2));
            move.mDuration = sGiveGroundTime;
            return move;
        };
        const auto circle = [&] {
            move.mStep = DuelStep::Circle;
            move.mRight = sCircleSpeed * static_cast<float>(sideFrom(in.mRoll2));
            move.mDuration = sCircleMinTime + sCircleExtraTime * in.mRoll2;
            return move;
        };

        if (in.mHurt && in.mRoll < dodge + sGetClearChance)
        {
            if (in.mRoll3 < hopChance(in.mAgility))
                return dodgeTo(in.mRoll2 < 0.5f ? Direction::Back
                        : in.mRoll2 < 0.75f     ? Direction::Left
                                                : Direction::Right);
            move.mStep = DuelStep::StepBack;
            move.mForward = -sStepSpeed;
            move.mDuration = sGetClearTime;
            return move;
        }

        if (in.mAttacking)
        {
            if (in.mDistance < sCrowdedDistance)
                return giveGround();
            if (in.mDistance > sPressDistance)
            {
                move.mStep = DuelStep::Press;
                move.mForward = sPressSpeed;
                move.mDuration = sPressTime;
                return move;
            }
            return circle();
        }

        const bool threatened
            = in.mTargetSwinging && in.mTargetReach > 0.f && in.mDistance <= in.mTargetReach * sThreatMargin;
        if (threatened)
        {
            if (in.mRoll < dodge)
                return dodgeTo(in.mRoll2 < 0.4f       ? Direction::Back
                        : in.mRoll2 < 0.7f            ? Direction::Left
                                                      : Direction::Right);
            if (in.mRoll < dodge + 0.25f)
            {
                move.mStep = DuelStep::StepBack;
                move.mForward = -sStepSpeed;
                move.mDuration = sStepBackTime;
                return move;
            }
        }

        if (in.mFatigueFraction < sDuelTiredFraction)
        {
            move.mStep = DuelStep::BackOff;
            move.mForward = -sBackOffSpeed;
            move.mDuration = sBackOffTime;
            return move;
        }

        if (in.mJustAttacked && in.mRoll < sStepBackAfterAttack)
        {
            move.mStep = DuelStep::StepBack;
            move.mForward = -sStepSpeed;
            move.mDuration = sStepBackAfterAttackTime;
            return move;
        }

        if (in.mDistance > in.mReach && in.mDistance <= in.mReach + sLeapRange
            && in.mFatigueFraction > sLeapFatigueFraction && in.mRoll3 < leapChance(in.mAcrobatics))
        {
            move.mStep = DuelStep::Leap;
            move.mForward = 1.f;
            move.mDuration = sLeapTime;
            return move;
        }

        if (in.mCanVault && in.mDistance <= in.mReach && in.mFatigueFraction > sLeapFatigueFraction
            && in.mRoll4 < vaultChance(in.mAcrobatics))
        {
            move.mStep = DuelStep::Vault;
            move.mForward = 1.f;
            move.mDuration = sVaultTime;
            return move;
        }

        if (in.mDistance < sCrowdedDistance)
            return giveGround();

        if (in.mDistance <= in.mReach && in.mRoll < circleChance(in.mSkill))
        {
            const int side = sideFrom(in.mRoll2);
            if (in.mRoll3 < sideHopChance(in.mAgility))
            {
                move.mStep = DuelStep::Dodge;
                move.mRoll = side < 0 ? Direction::Left : Direction::Right;
                move.mHop = true;
                return move;
            }
            return circle();
        }

        move.mDuration = sHoldTime;
        return move;
    }

    bool movesAway(DuelStep step)
    {
        return step == DuelStep::StepBack || step == DuelStep::BackOff || step == DuelStep::GiveGround
            || step == DuelStep::Vault || step == DuelStep::StandOff;
    }
}
