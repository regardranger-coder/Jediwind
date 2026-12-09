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

    DuelMove chooseDuelMove(const DuelInput& in)
    {
        DuelMove move;
        const float dodge = dodgeChance(in.mAcrobatics, in.mSkill);

        if (in.mSaberIncoming && in.mRoll < dodge + 0.15f)
        {
            move.mStep = DuelStep::Dodge;
            move.mRoll = in.mRoll2 < 0.5f ? Direction::Left : Direction::Right;
            return move;
        }

        const bool threatened
            = in.mTargetSwinging && in.mTargetReach > 0.f && in.mDistance <= in.mTargetReach * sThreatMargin;
        if (threatened)
        {
            if (in.mRoll < dodge)
            {
                move.mStep = DuelStep::Dodge;
                if (in.mRoll2 < 0.4f)
                    move.mRoll = Direction::Back;
                else
                    move.mRoll = in.mRoll2 < 0.7f ? Direction::Left : Direction::Right;
                return move;
            }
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

        if (in.mDistance <= in.mReach && in.mRoll < circleChance(in.mSkill))
        {
            int side = in.mCircleSide;
            if (side == 0)
                side = in.mRoll2 < 0.5f ? -1 : 1;
            else if (in.mRoll2 < sCircleSwitchChance)
                side = -side;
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
