#include "specialmove.hpp"

#include "acrobatics.hpp"

#include <algorithm>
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

    SpecialMove specialMoveFromName(std::string_view name)
    {
        if (name == "kata")
            return SpecialMove::Kata;
        if (name == "lunge")
            return SpecialMove::Lunge;
        if (name == "spinslash")
            return SpecialMove::SpinSlash;
        if (name == "backstab")
            return SpecialMove::BackAttack;
        return SpecialMove::None;
    }

    SpecialMove chooseSpecialMove(SaberStyle style, const SpecialInput& input)
    {
        if (style == SaberStyle::None)
            return SpecialMove::None;
        if (input.mAltAttack)
            return ifAffordable(SpecialMove::Kata, input);
        if (input.mDownedEnemyAhead)
            return ifAffordable(SpecialMove::StabDown, input);
        if (input.mForward < -0.5f && input.mEnemyBehind)
            return ifAffordable(SpecialMove::BackAttack, input);
        if (!input.mSneaking)
            return SpecialMove::None;
        if (input.mForward > 0.5f && (style == SaberStyle::Fast || style == SaberStyle::Dual))
            return ifAffordable(SpecialMove::Lunge, input);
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
        const float factor = aiSkillFactor(input.mSkill);
        const bool lungeRange = distanceToTarget >= 100.f && distanceToTarget <= 250.f;
        if ((style == SaberStyle::Fast || style == SaberStyle::Dual) && lungeRange && roll < 0.25f * factor)
            return ifAffordable(SpecialMove::Lunge, input);
        if ((style == SaberStyle::Medium || style == SaberStyle::Strong) && lungeRange
            && roll < 0.16f * std::max(factor - 1.f, 0.f))
            return ifAffordable(SpecialMove::Lunge, input);
        if (distanceToTarget <= 130.f && roll >= 0.12f * factor && roll < 0.15f * factor)
            return ifAffordable(SpecialMove::SpinSlash, input);
        if (roll < 0.08f * factor)
            return ifAffordable(SpecialMove::Kata, input);
        return SpecialMove::None;
    }

    float aiSkillFactor(float skill)
    {
        return 0.5f + std::clamp(skill, 0.f, 100.f) / 100.f;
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
                // Jedi Academy's lunge is the fast style's; a direction combo lets
                // every single blade use it. The staff has none. Two sabers stab ahead and behind at once.
                if (style == SaberStyle::Dual)
                    return "BOTH_A6_FB";
                return style == SaberStyle::Staff ? "" : "BOTH_LUNGE2_B__T_";
            case SpecialMove::BackAttack:
                return style == SaberStyle::Medium ? "BOTH_A2_STABBACK1" : "BOTH_ATTACK_BACK";
            case SpecialMove::SpinSlash:
                if (style == SaberStyle::Dual)
                    return "BOTH_SPINATTACK6";
                return style == SaberStyle::Staff ? "BOTH_SPINATTACK7" : "BOTH_ALORA_SPIN_SLASH";
            case SpecialMove::RollStab:
                return "BOTH_ROLL_STAB";
            case SpecialMove::StabDown:
                if (style == SaberStyle::Dual)
                    return "BOTH_STABDOWN_DUAL";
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
                    case SaberStyle::Dual:
                        // Both blades whirled round the body.
                        return "BOTH_A6_SABERPROTECT";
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
            case SpecialMove::SpinSlash:
                return 25.f;
            case SpecialMove::RollStab:
                return 10.f;
        }
        return 0.f;
    }

    float specialForwardSpeed(SpecialMove move, float elapsed)
    {
        constexpr float lungeSpeed = 260.f;
        constexpr float lungeTime = 0.45f;
        constexpr float rollStabSpeed = 180.f; // the roll carries on into the stab
        constexpr float rollStabTime = 0.4f;
        if (elapsed < 0.f)
            return 0.f;
        if (move == SpecialMove::Lunge && elapsed < lungeTime)
            return lungeSpeed;
        if (move == SpecialMove::RollStab && elapsed < rollStabTime)
            return rollStabSpeed;
        return 0.f;
    }

    float specialRehitDelay(SpecialMove move)
    {
        // The kata and the spin slash strike more than once.
        if (move == SpecialMove::Kata)
            return 0.4f;
        if (move == SpecialMove::SpinSlash)
            return 0.35f;
        return std::numeric_limits<float>::infinity();
    }

    float specialFirstHitDelay(SpecialMove move)
    {
        if (move == SpecialMove::Kata)
            return 0.25f;
        if (move == SpecialMove::SpinSlash)
            return 0.15f;
        return 0.f;
    }
}
