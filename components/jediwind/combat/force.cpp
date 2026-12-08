#include "force.hpp"

#include <algorithm>

namespace Jediwind::Combat
{
    ForcePower forcePowerFromName(std::string_view name)
    {
        if (name == "push")
            return ForcePower::Push;
        if (name == "pull")
            return ForcePower::Pull;
        if (name == "jump")
            return ForcePower::Jump;
        if (name == "heal")
            return ForcePower::Heal;
        return ForcePower::None;
    }

    std::string_view forcePowerName(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
                return "push";
            case ForcePower::Pull:
                return "pull";
            case ForcePower::Jump:
                return "jump";
            case ForcePower::Heal:
                return "heal";
            case ForcePower::None:
                break;
        }
        return {};
    }

    float maxForce(float willpower, float mysticism)
    {
        return 50.f + 0.5f * std::max(willpower, 0.f) + 0.5f * std::max(mysticism, 0.f);
    }

    float forceRegen(float willpower)
    {
        return 5.f + std::max(willpower, 0.f) / 10.f;
    }

    float forcePowerCost(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
            case ForcePower::Pull:
                return 20.f;
            case ForcePower::Jump:
                return 15.f;
            case ForcePower::Heal:
                return 35.f;
            case ForcePower::None:
                break;
        }
        return 0.f;
    }

    std::string forcePowerSequence(ForcePower power, Direction direction)
    {
        switch (power)
        {
            case ForcePower::Push:
                return "BOTH_FORCEPUSH";
            case ForcePower::Pull:
                return "BOTH_FORCEPULL";
            case ForcePower::Heal:
                return "BOTH_FORCEHEAL_QUICK";
            case ForcePower::Jump:
                return forceJumpSequences(direction).mStart;
            case ForcePower::None:
                break;
        }
        return {};
    }

    JumpSequences forceJumpSequences(Direction direction)
    {
        std::string_view suffix;
        switch (direction)
        {
            case Direction::Back:
                suffix = "BACK";
                break;
            case Direction::Left:
                suffix = "LEFT";
                break;
            case Direction::Right:
                suffix = "RIGHT";
                break;
            case Direction::Up:
            case Direction::Forward:
                break;
        }
        const std::string s(suffix);
        return { "BOTH_FORCEJUMP" + s + "1", "BOTH_FORCEINAIR" + s + "1", "BOTH_FORCELAND" + s + "1" };
    }

    float forcePowerReleaseTime(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
            case ForcePower::Pull:
                return 0.25f;
            case ForcePower::Heal:
                return 0.3f;
            case ForcePower::Jump:
            case ForcePower::None:
                break;
        }
        return 0.f;
    }

    float forceReach(float mysticism)
    {
        return 300.f + 3.f * std::clamp(mysticism, 0.f, 100.f);
    }

    float forceKnockdownChance(float casterMysticism, float victimWillpower)
    {
        return std::clamp(0.5f + (casterMysticism - victimWillpower) / 100.f, 0.1f, 0.9f);
    }

    float forceShoveTime(ForcePower power, float distance)
    {
        if (power == ForcePower::Push)
            return sForceShoveTime;
        if (power == ForcePower::Pull)
            return std::clamp((distance - sForcePullStop) / sForceShoveSpeed, 0.f, sForceShoveTime);
        return 0.f;
    }

    float forceHealAmount(float mysticism)
    {
        return 10.f + 0.4f * std::clamp(mysticism, 0.f, 100.f);
    }

    WallVelocity forceJumpVelocity(Direction direction, float mysticism)
    {
        WallVelocity v;
        v.mUp = 450.f + 2.f * std::clamp(mysticism, 0.f, 100.f);
        constexpr float horizontal = 250.f;
        switch (direction)
        {
            case Direction::Forward:
                v.mForward = horizontal;
                break;
            case Direction::Back:
                v.mForward = -horizontal;
                break;
            case Direction::Left:
                v.mRight = -horizontal;
                break;
            case Direction::Right:
                v.mRight = horizontal;
                break;
            case Direction::Up:
                break;
        }
        return v;
    }

    ForcePower chooseAiForcePower(float distance, float reach, float healthFraction, float force, float roll)
    {
        if (healthFraction < 0.35f && force >= forcePowerCost(ForcePower::Heal) && roll < 0.5f)
            return ForcePower::Heal;
        if (distance <= 0.6f * reach && force >= forcePowerCost(ForcePower::Push) && roll < 0.15f)
            return ForcePower::Push;
        if (distance > 0.6f * reach && distance <= reach && force >= forcePowerCost(ForcePower::Pull) && roll < 0.1f)
            return ForcePower::Pull;
        return ForcePower::None;
    }
}

namespace Jediwind::Combat
{
    std::string forcePowerSound(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
                return "sound/weapons/force/push.mp3";
            case ForcePower::Pull:
                return "sound/weapons/force/pull.mp3";
            case ForcePower::Jump:
                return "sound/weapons/force/jump.mp3";
            case ForcePower::Heal:
                return "sound/weapons/force/heal.wav";
            case ForcePower::None:
                break;
        }
        return {};
    }
}
