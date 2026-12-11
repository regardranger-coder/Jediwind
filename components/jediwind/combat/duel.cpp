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

        if (in.mDistance <= in.mReach && in.mRoll < circleChance(in.mSkill))
        {
            int side = in.mCircleSide;
            if (side == 0)
                side = in.mRoll2 < 0.5f ? -1 : 1;
            else if (in.mRoll2 < sCircleSwitchChance)
                side = -side;
            if (in.mRoll3 < sideHopChance(in.mAgility))
            {
                move.mStep = DuelStep::Dodge;
                move.mRoll = side < 0 ? Direction::Left : Direction::Right;
                move.mHop = true;
                return move;
            }
            move.mStep = DuelStep::Circle;
            move.mRight = sCircleSpeed * static_cast<float>(side);
            move.mDuration = sCircleMinTime + sCircleExtraTime * in.mRoll2;
            return move;
        }

        move.mDuration = sHoldTime;
        return move;
    }

    bool movesAway(DuelStep step)
    {
        return step == DuelStep::StepBack || step == DuelStep::BackOff;
    }
}
