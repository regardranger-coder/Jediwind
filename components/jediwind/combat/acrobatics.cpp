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

    Direction chooseAiKick(float distanceToTarget, float roll, float chance)
    {
        return distanceToTarget <= sKickReach + sKickStep && roll < chance ? Direction::Forward : Direction::Up;
    }

    float aiKickChance(float handToHand)
    {
        return sAiKickChance * (0.5f + std::clamp(handToHand, 0.f, 100.f) / 100.f);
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

    KickKind chooseKickKind(SaberStyle style, bool sneaking, float right, float forward)
    {
        if (!sneaking || style == SaberStyle::None)
            return KickKind::Plain;
        switch (inputDirection(right, forward, 0.5f))
        {
            case Direction::Up:
                return KickKind::Spin;
            case Direction::Forward:
                return style == SaberStyle::Staff ? KickKind::HiltBash : KickKind::Plain;
            case Direction::Back:
            case Direction::Left:
            case Direction::Right:
                break;
        }
        return KickKind::Plain;
    }

    KickKind chooseAiKickKind(SaberStyle style, float roll, float chance)
    {
        if (style == SaberStyle::None || !(roll < chance / 3.f))
            return KickKind::Plain;
        return style == SaberStyle::Staff ? KickKind::HiltBash : KickKind::Spin;
    }

    std::string kickKindSequence(KickKind kind)
    {
        switch (kind)
        {
            case KickKind::Spin:
                return "BOTH_A7_KICK_S";
            case KickKind::HiltBash:
                return "BOTH_A7_HILT";
            case KickKind::Plain:
                break;
        }
        return {};
    }

    float kickHitTime(KickKind kind)
    {
        switch (kind)
        {
            case KickKind::Spin:
                return 0.75f;
            case KickKind::HiltBash:
                return 0.55f;
            case KickKind::Plain:
                break;
        }
        return sKickHitTime;
    }

    float kickKindFatigueCost(KickKind kind, bool inAir)
    {
        switch (kind)
        {
            case KickKind::Spin:
                return 12.f;
            case KickKind::HiltBash:
                return 10.f;
            case KickKind::Plain:
                break;
        }
        return kickFatigueCost(inAir);
    }

    bool jumpAerial(Direction direction, float acrobaticsSkill)
    {
        return (direction == Direction::Left || direction == Direction::Right) && acrobaticsSkill >= sAerialSkill;
    }

    std::string aerialSequence(Direction direction)
    {
        if (direction == Direction::Left)
            return "BOTH_ARIAL_LEFT";
        if (direction == Direction::Right)
            return "BOTH_ARIAL_RIGHT";
        return {};
    }

    std::string rollSequence(Direction direction, float acrobaticsSkill)
    {
        const bool cartwheel = acrobaticsSkill >= sAerialSkill;
        switch (direction)
        {
            case Direction::Up:
                return {};
            case Direction::Forward:
                return "BOTH_ROLL_F";
            case Direction::Back:
                return "BOTH_ROLL_B";
            case Direction::Left:
                return cartwheel ? "BOTH_CARTWHEEL_LEFT" : "BOTH_ROLL_L";
            case Direction::Right:
                return cartwheel ? "BOTH_CARTWHEEL_RIGHT" : "BOTH_ROLL_R";
        }
        return {};
    }

    std::string hopSequence(Direction direction)
    {
        switch (direction)
        {
            case Direction::Up:
                return {};
            case Direction::Forward:
                return "BOTH_HOP_F";
            case Direction::Back:
                return "BOTH_HOP_B";
            case Direction::Left:
                return "BOTH_HOP_L";
            case Direction::Right:
                return "BOTH_HOP_R";
        }
        return {};
    }

    std::string getUpRollSequence(std::string_view knockdown, Direction direction)
    {
        constexpr std::string_view prefix = "BOTH_KNOCKDOWN";
        if (knockdown.size() != prefix.size() + 1 || knockdown.substr(0, prefix.size()) != prefix)
            return {};
        const char n = knockdown.back();
        const char* side = nullptr;
        if (n == '2' || n == '4')
            side = "BOTH_GETUP_BROLL_"; // fell on the back
        else if (n == '3' || n == '5')
            side = "BOTH_GETUP_FROLL_"; // fell on the front
        else
            return {};
        switch (direction)
        {
            case Direction::Up:
                return {};
            case Direction::Forward:
                return std::string(side) + "F";
            case Direction::Back:
                return std::string(side) + "B";
            case Direction::Left:
                return std::string(side) + "L";
            case Direction::Right:
                return std::string(side) + "R";
        }
        return {};
    }

    std::string butterflySequence(Direction direction)
    {
        if (direction == Direction::Left)
            return "BOTH_BUTTERFLY_LEFT";
        if (direction == Direction::Right)
            return "BOTH_BUTTERFLY_RIGHT";
        return {};
    }

    WallMove chooseWallMove(bool wallLeft, bool wallRight, bool wallAhead, float forwardInput)
    {
        if (forwardInput < 0.5f)
            return WallMove::None;
        if (wallAhead)
            return WallMove::FlipBack;
        if (wallLeft)
            return WallMove::RunLeft;
        if (wallRight)
            return WallMove::RunRight;
        return WallMove::None;
    }

    std::string wallMoveSequence(WallMove move)
    {
        switch (move)
        {
            case WallMove::None:
                break;
            case WallMove::RunLeft:
                return "BOTH_WALL_RUN_LEFT";
            case WallMove::RunRight:
                return "BOTH_WALL_RUN_RIGHT";
            case WallMove::FlipBack:
                return "BOTH_WALL_FLIP_BACK1";
            case WallMove::FlipOffLeft:
                return "BOTH_WALL_RUN_LEFT_FLIP";
            case WallMove::FlipOffRight:
                return "BOTH_WALL_RUN_RIGHT_FLIP";
        }
        return {};
    }

    WallVelocity wallMoveVelocity(WallMove move, float elapsed)
    {
        if (elapsed < 0.f || elapsed >= wallMoveTime(move))
            return {};
        switch (move)
        {
            case WallMove::None:
                break;
            case WallMove::RunLeft:
            case WallMove::RunRight:
                // Along the wall, rising at first and then sinking.
                return { 0.f, 300.f, elapsed < 0.6f ? 90.f : -70.f };
            case WallMove::FlipBack:
                return { 0.f, -160.f, 260.f };
            case WallMove::FlipOffLeft:
                return { 220.f, 120.f, 220.f };
            case WallMove::FlipOffRight:
                return { -220.f, 120.f, 220.f };
        }
        return {};
    }

    float wallMoveTime(WallMove move)
    {
        switch (move)
        {
            case WallMove::None:
                break;
            case WallMove::RunLeft:
            case WallMove::RunRight:
                return 1.6f;
            case WallMove::FlipBack:
                return 0.45f;
            case WallMove::FlipOffLeft:
            case WallMove::FlipOffRight:
                return 0.35f;
        }
        return 0.f;
    }

    WallMove wallRunFlipOff(WallMove run)
    {
        if (run == WallMove::RunLeft)
            return WallMove::FlipOffLeft;
        if (run == WallMove::RunRight)
            return WallMove::FlipOffRight;
        return WallMove::None;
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
            case SaberStyle::Dual:
                return "BOTH_JUMPATTACK6";
            case SaberStyle::None:
                break;
        }
        return {};
    }
}
