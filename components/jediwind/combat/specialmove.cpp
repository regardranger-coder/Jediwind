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
        if (name == "twirl")
            return SpecialMove::Twirl;
        if (name == "backstab")
            return SpecialMove::BackAttack;
        if (name == "kick")
            return SpecialMove::Kick;
        return SpecialMove::None;
    }

    SpecialMove chooseSpecialMove(SaberStyle style, const SpecialInput& input)
    {
        if (style == SaberStyle::None)
            return SpecialMove::None;
        if (input.mAltAttack)
            return ifAffordable(SpecialMove::Kata, input);
        // Straight ahead, back or to a side: a diagonal is a swing of its own.
        constexpr float deadZone = 0.3f;
        const bool sideways = std::abs(input.mRight) > deadZone;
        const bool along = std::abs(input.mForward) > deadZone;
        const bool ahead = !sideways && input.mForward > 0.5f;
        if (ahead && input.mSneaking && style == SaberStyle::Fast)
            return ifAffordable(SpecialMove::Lunge, input);
        if (ahead && input.mSneaking && (style == SaberStyle::Dual || style == SaberStyle::Staff))
            return ifAffordable(SpecialMove::Twirl, input);
        if (ahead && input.mDownedEnemyAhead)
            return ifAffordable(SpecialMove::StabDown, input);
        if (style == SaberStyle::Dual && sideways && !along && input.mEnemyLeft && input.mEnemyRight)
            return ifAffordable(SpecialMove::StrikeSides, input);
        if (style == SaberStyle::Dual && !sideways && input.mEnemyAhead && input.mEnemyBehind)
            return ifAffordable(SpecialMove::StrikeFrontBack, input);
        if (!sideways && input.mForward < -0.5f && input.mEnemyBehind)
            return ifAffordable(SpecialMove::BackAttack, input);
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
        if (style == SaberStyle::Fast && lungeRange && roll < 0.25f * factor)
            return ifAffordable(SpecialMove::Lunge, input);
        if ((style == SaberStyle::Medium || style == SaberStyle::Strong) && lungeRange
            && roll < 0.16f * std::max(factor - 1.f, 0.f))
            return ifAffordable(SpecialMove::Lunge, input);
        if (roll < 0.08f * factor)
            return ifAffordable(SpecialMove::Kata, input);
        if ((style == SaberStyle::Dual || style == SaberStyle::Staff) && distanceToTarget <= sTwirlReach
            && roll < 0.16f * factor)
            return ifAffordable(SpecialMove::Twirl, input);
        return SpecialMove::None;
    }

    float aiSkillFactor(float skill)
    {
        return 0.5f + std::clamp(skill, 0.f, 100.f) / 100.f;
    }

    std::string specialSequence(SaberStyle style, SpecialMove move, bool crouched)
    {
        if (style == SaberStyle::None)
            return {};
        switch (move)
        {
            case SpecialMove::None:
                return {};
            case SpecialMove::Lunge:
                // Jedi Academy's lunge is the fast style's; a master of another single blade
                // may use it too (chooseAiSpecialMove). The staff and two sabers twirl instead.
                return style == SaberStyle::Staff || style == SaberStyle::Dual ? "" : "BOTH_LUNGE2_B__T_";
            case SpecialMove::Twirl:
                if (style == SaberStyle::Dual)
                    return "BOTH_SPINATTACK6";
                return style == SaberStyle::Staff ? "BOTH_SPINATTACK7" : "";
            case SpecialMove::BackAttack:
                // A stab past the hip, or the heavier styles' turn and cut.
                if (style == SaberStyle::Fast || style == SaberStyle::Staff)
                    return "BOTH_A2_STABBACK1";
                return crouched ? "BOTH_CROUCHATTACKBACK1" : "BOTH_ATTACK_BACK";
            case SpecialMove::StrikeSides:
                return style == SaberStyle::Dual ? "BOTH_A6_LR" : "";
            case SpecialMove::StrikeFrontBack:
                return style == SaberStyle::Dual ? "BOTH_A6_FB" : "";
            case SpecialMove::PullAttack:
                if (style == SaberStyle::Fast)
                    return "BOTH_PULL_IMPALE_STAB";
                return style == SaberStyle::Medium || style == SaberStyle::Strong ? "BOTH_PULL_IMPALE_SWING" : "";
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
            case SpecialMove::Twirl: // Jedi Academy takes the same for both
                return 15.f;
            case SpecialMove::BackAttack:
                return 10.f;
            case SpecialMove::Kata:
                return 30.f;
            case SpecialMove::StabDown:
            case SpecialMove::StrikeSides:
            case SpecialMove::StrikeFrontBack:
            case SpecialMove::PullAttack:
                return 10.f;
            case SpecialMove::JumpAttack:
                return sJumpAttackFatigue;
            case SpecialMove::Kick:
                return kickFatigueCost(false);
            case SpecialMove::RollStab:
                return 10.f;
        }
        return 0.f;
    }

    bool specialRollsOut(SaberStyle style, SpecialMove move, float left)
    {
        return style == SaberStyle::Staff && move == SpecialMove::Kata && left <= sKataRollFrom
            && left >= sKataRollUntil;
    }

    float specialForwardSpeed(SaberStyle style, SpecialMove move, float elapsed)
    {
        constexpr float kataSpeed = 125.f; // half a run
        constexpr float kataTime = 1.25f;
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
        if (move == SpecialMove::Kata && style == SaberStyle::Staff && elapsed < kataTime)
            return kataSpeed;
        return 0.f;
    }

    float specialRehitDelay(SpecialMove move)
    {
        // The kata strikes more than once, and the twirl's blades come round again and again.
        if (move == SpecialMove::Kata)
            return 0.4f;
        if (move == SpecialMove::Twirl)
            return 0.35f;
        return std::numeric_limits<float>::infinity();
    }

    float specialFirstHitDelay(SpecialMove move)
    {
        if (move == SpecialMove::Kata)
            return 0.25f;
        if (move == SpecialMove::Twirl)
            return 0.15f;
        return 0.f;
    }
}
