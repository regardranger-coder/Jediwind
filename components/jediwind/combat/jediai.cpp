#include "jediai.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    int jediRank(float weaponSkill)
    {
        return std::clamp(static_cast<int>(std::floor(weaponSkill / 12.5f)), 0, 7);
    }

    bool jediAcrobat(int rank)
    {
        return rank == 1 || rank >= 4;
    }

    bool jediDodges(int rank)
    {
        return rank == 1 || rank >= 3;
    }

    bool jediPushesAttackers(int rank)
    {
        return rank == 2 || rank >= 5;
    }

    bool jediUsesRangedForce(int rank)
    {
        return rank == 2 || rank >= 4;
    }

    bool jediThrowsSaber(int rank)
    {
        return rank >= 3;
    }

    SaberStyle jediStyle(int rank, SaberStyle own)
    {
        if (own != SaberStyle::Fast && own != SaberStyle::Medium && own != SaberStyle::Strong)
            return own;
        if (rank == 0 || rank == 3)
            return SaberStyle::Fast;
        if (rank == 1 || rank == 2)
            return SaberStyle::Medium;
        return own;
    }

    namespace
    {
        int clampAggression(int value)
        {
            return std::clamp(value, sJediAggressionMin, sJediAggressionMax);
        }
    }

    int jediStartAggression(bool enemySaber, bool enemyGun, float distance, float healthFraction)
    {
        const float weapon = enemySaber ? 7.f : enemyGun ? (distance <= sJediNear ? 8.f : 2.f) : 6.f;
        const float health = 10.f * std::clamp(healthFraction, 0.f, 1.f);
        return clampAggression(static_cast<int>(std::lround((3.f + weapon + health) / 3.f)));
    }

    int jediAggressionTick(int aggression, bool enemySaber, bool enemySaberLit, bool enemyAttacking, float distance)
    {
        int more = 0;
        if (enemySaber)
            more = enemySaberLit ? 1 : 2;
        else
            more = (enemyAttacking ? 0 : 1) + (distance < sJediNear ? 1 : 0);
        return clampAggression(aggression + more);
    }

    float jediAggressionInterval(float roll)
    {
        return 2.f + 3.f * std::clamp(roll, 0.f, 1.f);
    }

    int jediAggressionEvent(int aggression, JediEvent event, float roll)
    {
        switch (event)
        {
            case JediEvent::SwingEnded:
            case JediEvent::HurtBySaber:
                return clampAggression(aggression - (roll < 0.5f ? 1 : 0));
            case JediEvent::HurtOtherwise:
                return clampAggression(aggression + 1);
        }
        return clampAggression(aggression);
    }

    JediMove chooseJediMove(const JediInput& in)
    {
        JediMove move;
        const auto strafe = [&](float speed, float time, float sideRoll) {
            move.mStep = DuelStep::Circle;
            move.mRight = sideRoll < 0.5f ? -speed : speed;
            move.mDuration = time;
        };
        const auto dodge = [&](Direction direction, bool hop) {
            move.mStep = DuelStep::Dodge;
            move.mRoll = direction;
            move.mHop = hop;
        };
        const auto back = [&](DuelStep step, float speed, float time) {
            move.mStep = step;
            move.mForward = -speed;
            move.mDuration = time;
        };

        if (in.mSaberIncoming)
        {
            if (jediDodges(in.mRank))
                dodge(in.mRoll2 < 0.5f ? Direction::Left : Direction::Right, false);
            else
                strafe(sStepSpeed, 0.5f, in.mRoll2);
            return move;
        }

        bool carriesOn = false;
        if (in.mTargetSwinging && in.mPast <= sJediThreatRange && in.mRoll < sJediReactChance)
        {
            const float quick = 0.3f + 0.7f * in.mRoll4;
            if (in.mSwinging)
            {
                if (in.mRoll2 >= static_cast<float>(in.mAggression) / 11.f)
                {
                    strafe(sStepSpeed, quick, in.mRoll3);
                    return move;
                }
                carriesOn = true;
            }
            else
            {
                const int from = !in.mFacing ? 5 : in.mPast < sJediThreatClose ? in.mAggression - 12 : 2;
                const int draw = from + std::min(static_cast<int>(in.mRoll2 * static_cast<float>(17 - from)), 16 - from);
                if (draw <= 3)
                {
                    if (jediPushesAttackers(in.mRank))
                    {
                        move.mPush = true;
                        move.mDuration = sJediStandOffTime;
                    }
                    else
                        back(DuelStep::GiveGround, sGiveGroundSpeed, sGiveGroundTime);
                    return move;
                }
                if (draw <= 12)
                {
                    move.mDuration = sHoldTime; // it stands and meets the blade
                    return move;
                }
                if (in.mRoll3 < 1.f / 6.f && jediAcrobat(in.mRank))
                    dodge(in.mRoll4 < 0.5f ? Direction::Left : Direction::Right, true);
                else if (in.mAggression < 4 && in.mRoll3 < 0.5f)
                {
                    if (in.mRoll3 < 1.f / 6.f + 1.f / 9.f && jediPushesAttackers(in.mRank))
                    {
                        move.mPush = true;
                        move.mDuration = sJediStandOffTime;
                    }
                    else if (jediAcrobat(in.mRank))
                        dodge(Direction::Back, true);
                    else
                        strafe(sStepSpeed, quick, in.mRoll4);
                }
                else
                    strafe(sStepSpeed, quick, in.mRoll4);
                return move;
            }
        }

        if (!carriesOn && !in.mSwinging && jediAcrobat(in.mRank))
        {
            if (in.mPast > 0.f && in.mPast <= sLeapRange && in.mAggression > 5 && in.mRoll3 < leapChance(in.mAcrobatics))
            {
                move.mStep = DuelStep::Leap;
                move.mForward = 1.f;
                move.mDuration = sLeapTime;
                return move;
            }
            if (in.mPast <= 0.f && in.mCanVault && in.mRoll4 < vaultChance(in.mAcrobatics))
            {
                move.mStep = DuelStep::Vault;
                move.mDuration = sVaultTime;
                return move;
            }
        }

        bool free = false; // nothing to do but stay: it may strafe
        if (in.mPast <= sJediTooClose)
            back(DuelStep::GiveGround, sGiveGroundSpeed, sGiveGroundTime);
        else if (in.mPast <= 0.f)
        {
            if (in.mAggression < 4 && !in.mSwinging)
                back(DuelStep::StepBack, sStepSpeed, sStepBackTime);
            else
                move.mDuration = sHoldTime;
        }
        else if (in.mPast <= sJediClose)
        {
            if (in.mAggression < 4 && !in.mSwinging)
                back(DuelStep::StepBack, sStepSpeed, sStepBackTime);
            else if (in.mAggression > 5)
            {
                move.mStep = DuelStep::Press;
                move.mForward = sPressSpeed;
                move.mDuration = sPressTime;
            }
            else
            {
                move.mStep = DuelStep::StandOff;
                move.mDuration = sJediStandOffTime;
                free = true;
            }
        }
        else if (in.mPast <= sJediNear)
        {
            if (in.mAggression > 5 && !in.mTargetAirborne)
                move.mDuration = sHoldTime; // it comes on
            else
            {
                move.mStep = DuelStep::StandOff;
                move.mDuration = sJediStandOffTime;
                free = true;
            }
        }
        else
            move.mDuration = sHoldTime;

        if (free && in.mStrafeDue && !in.mSwinging)
        {
            if (in.mRoll < sJediStrafeChance)
            {
                const float time = 1.f + 2.f * in.mRoll2;
                strafe(sJediStrafeSpeed, time, in.mRoll3);
                move.mStrafeWait = time + 4.f * in.mRoll4;
            }
            else
                move.mStrafeWait = 1.f + 2.f * in.mRoll2;
        }
        return move;
    }
}
