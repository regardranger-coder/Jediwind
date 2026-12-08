#include "specialmove.hpp"

#include "acrobatics.hpp"

#include <cmath>
#include <limits>

namespace Jediwind::Combat
{
    namespace
    {
        bool affordable(SpecialMove move, const SpecialInput& input)
        {
            return move != SpecialMove::None && input.mFatigue >= specialFatigueCost(move);
        }

        SpecialMove ifAffordable(SpecialMove move, const SpecialInput& input)
        {
            return affordable(move, input) ? move : SpecialMove::None;
        }
    }

    SpecialMove chooseSpecialMove(SaberStyle style, const SpecialInput& input)
    {
        if (style == SaberStyle::None)
            return SpecialMove::None;
        if (input.mDownedEnemyAhead)
            return ifAffordable(SpecialMove::StabDown, input);
        if (input.mForward < -0.5f && input.mEnemyBehind)
            return ifAffordable(SpecialMove::BackAttack, input);
        if (!input.mSneaking)
            return SpecialMove::None;
        if (input.mForward > 0.5f && style == SaberStyle::Fast)
            return ifAffordable(SpecialMove::Lunge, input);
        if (std::abs(input.mForward) < 0.3f && std::abs(input.mRight) < 0.3f)
            return ifAffordable(SpecialMove::Kata, input);
        return SpecialMove::None;
    }

    SpecialMove chooseAiSpecialMove(SaberStyle style, const SpecialInput& input, float distanceToTarget, float roll)
    {
        if (style == SaberStyle::None)
            return SpecialMove::None;
        if (input.mDownedEnemyAhead)
            return ifAffordable(SpecialMove::StabDown, input);
        if (input.mEnemyBehind)
            return ifAffordable(SpecialMove::BackAttack, input);
        if (style == SaberStyle::Fast && distanceToTarget >= 100.f && distanceToTarget <= 250.f && roll < 0.25f)
            return ifAffordable(SpecialMove::Lunge, input);
        if (roll < 0.08f)
            return ifAffordable(SpecialMove::Kata, input);
        return SpecialMove::None;
    }

    std::string specialSequence(SaberStyle style, SpecialMove move)
    {
        if (style == SaberStyle::None)
            return {};
        switch (move)
        {
            case SpecialMove::None:
                return {};
            case SpecialMove::Lunge:
                return style == SaberStyle::Fast ? "BOTH_LUNGE2_B__T_" : "";
            case SpecialMove::BackAttack:
                return "BOTH_ATTACK_BACK";
            case SpecialMove::StabDown:
                return style == SaberStyle::Staff ? "BOTH_STABDOWN_STAFF" : "BOTH_STABDOWN";
            case SpecialMove::JumpAttack:
                return jumpAttackSequence(style);
            case SpecialMove::Kick:
                return {}; // kickSequence: it depends on the direction
            case SpecialMove::Kata:
                switch (style)
                {
                    case SaberStyle::Fast:
                        return "BOTH_A1_SPECIAL";
                    case SaberStyle::Medium:
                        return "BOTH_A2_SPECIAL";
                    case SaberStyle::Strong:
                        return "BOTH_A3_SPECIAL";
                    case SaberStyle::Staff:
                        return "BOTH_A7_SOULCAL";
                    case SaberStyle::None:
                        break;
                }
                break;
        }
        return {};
    }

    float specialFatigueCost(SpecialMove move)
    {
        switch (move)
        {
            case SpecialMove::None:
                return 0.f;
            case SpecialMove::Lunge:
                return 15.f;
            case SpecialMove::BackAttack:
                return 10.f;
            case SpecialMove::Kata:
                return 30.f;
            case SpecialMove::StabDown:
                return 10.f;
            case SpecialMove::JumpAttack:
                return sJumpAttackFatigue;
            case SpecialMove::Kick:
                return kickFatigueCost(false);
        }
        return 0.f;
    }

    float specialForwardSpeed(SpecialMove move, float elapsed)
    {
        constexpr float lungeSpeed = 260.f;
        constexpr float lungeTime = 0.45f;
        return move == SpecialMove::Lunge && elapsed >= 0.f && elapsed < lungeTime ? lungeSpeed : 0.f;
    }

    float specialRehitDelay(SpecialMove move)
    {
        return move == SpecialMove::Kata ? 0.4f : std::numeric_limits<float>::infinity();
    }

    float specialFirstHitDelay(SpecialMove move)
    {
        return move == SpecialMove::Kata ? 0.25f : 0.f;
    }
}
