#include "acrobatics.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    Direction inputDirection(float right, float forward, float deadZone)
    {
        if (std::abs(right) < deadZone && std::abs(forward) < deadZone)
            return Direction::Up;
        if (std::abs(forward) >= std::abs(right))
            return forward > 0.f ? Direction::Forward : Direction::Back;
        return right > 0.f ? Direction::Right : Direction::Left;
    }

    bool jumpFlips(Direction direction, float acrobaticsSkill)
    {
        return direction != Direction::Up && acrobaticsSkill >= sFlipSkill;
    }

    JumpSequences jumpSequences(Direction direction, bool flip)
    {
        switch (direction)
        {
            case Direction::Up:
                break;
            case Direction::Forward:
                return { flip ? "BOTH_FLIP_F" : "BOTH_JUMP1", "BOTH_INAIR1", "BOTH_LAND1" };
            case Direction::Back:
                return { flip ? "BOTH_FLIP_B" : "BOTH_JUMPBACK1", "BOTH_INAIRBACK1", "BOTH_LANDBACK1" };
            case Direction::Left:
                return { flip ? "BOTH_FLIP_L" : "BOTH_JUMPLEFT1", "BOTH_INAIRLEFT1", "BOTH_LANDLEFT1" };
            case Direction::Right:
                return { flip ? "BOTH_FLIP_R" : "BOTH_JUMPRIGHT1", "BOTH_INAIRRIGHT1", "BOTH_LANDRIGHT1" };
        }
        return { "BOTH_JUMP1", "BOTH_INAIR1", "BOTH_LAND1" };
    }

    Direction chooseKick(bool sneaking, bool inAir, float right, float forward, bool enemyBehind)
    {
        if (!sneaking && !inAir)
            return Direction::Up;
        switch (inputDirection(right, forward, 0.5f))
        {
            case Direction::Left:
                return Direction::Left;
            case Direction::Right:
                return Direction::Right;
            case Direction::Back:
                return enemyBehind ? Direction::Back : Direction::Forward;
            case Direction::Up:
            case Direction::Forward:
                break;
        }
        return Direction::Up;
    }

    std::string kickSequence(Direction direction, bool inAir)
    {
        std::string name;
        switch (direction)
        {
            case Direction::Up:
                return {};
            case Direction::Forward:
                name = "BOTH_A7_KICK_F";
                break;
            case Direction::Back:
                name = "BOTH_A7_KICK_B";
                break;
            case Direction::Left:
                name = "BOTH_A7_KICK_L";
                break;
            case Direction::Right:
                name = "BOTH_A7_KICK_R";
                break;
        }
        if (inAir)
            name += "_AIR";
        return name;
    }

    Direction chooseAiKick(float distanceToTarget, float roll)
    {
        return distanceToTarget <= sKickReach + sKickStep && roll < sAiKickChance ? Direction::Forward : Direction::Up;
    }

    float kickStepSpeed(float distanceToTarget)
    {
        const float step = std::clamp(distanceToTarget - 0.8f * sKickReach, 0.f, sKickStep);
        return step / sKickHitTime;
    }

    std::string knockdownSequence(bool fromBehind, unsigned variant)
    {
        const bool second = variant % 2 == 1;
        if (fromBehind)
            return second ? "BOTH_KNOCKDOWN5" : "BOTH_KNOCKDOWN3";
        return second ? "BOTH_KNOCKDOWN4" : "BOTH_KNOCKDOWN2";
    }

    std::string getUpSequence(std::string_view knockdown)
    {
        constexpr std::string_view prefix = "BOTH_KNOCKDOWN";
        if (knockdown.size() <= prefix.size() || knockdown.substr(0, prefix.size()) != prefix)
            return {};
        return "BOTH_GETUP" + std::string(knockdown.substr(prefix.size()));
    }

    KickEffect kickEffect(float attackerStrength, float victimAgility, bool inAir)
    {
        KickEffect effect;
        const float strength = std::max(0.f, attackerStrength);
        effect.mHealth = 1.f + strength / 25.f;
        effect.mFatigue = 10.f + strength / 5.f;
        const float chance = 0.25f + (strength - std::max(0.f, victimAgility)) / 200.f + (inAir ? 0.15f : 0.f);
        effect.mKnockdownChance = std::clamp(chance, 0.05f, 0.75f);
        return effect;
    }

    float kickFatigueCost(bool inAir)
    {
        return inAir ? 10.f : 8.f;
    }

    std::string jumpAttackSequence(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
                return "BOTH_JUMPFLIPSTABDOWN";
            case SaberStyle::Medium:
                return "BOTH_JUMPFLIPSLASHDOWN1";
            case SaberStyle::Strong:
                return "BOTH_FORCELEAP2_T__B_";
            case SaberStyle::Staff:
                return "BOTH_JUMPATTACK7";
            case SaberStyle::None:
                break;
        }
        return {};
    }
}
