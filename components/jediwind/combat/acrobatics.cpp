#include "acrobatics.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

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

    void NearbyEnemies::add(float right, float forward, float distance)
    {
        const Direction side = inputDirection(right, forward, 0.f);
        switch (side)
        {
            case Direction::Up:
                return;
            case Direction::Forward:
                ++mAhead;
                break;
            case Direction::Back:
                ++mBehind;
                break;
            case Direction::Left:
                ++mLeft;
                break;
            case Direction::Right:
                ++mRight;
                break;
        }
        if (mNearest == Direction::Up || distance < mNearestDistance)
        {
            mNearest = side;
            mNearestDistance = distance;
        }
    }

    KickChoice chooseStaffKick(float right, float forward, const NearbyEnemies& enemies, bool inAir)
    {
        constexpr float deadZone = 0.3f;
        if (std::abs(right) > deadZone)
            return { right > 0.f ? Direction::Right : Direction::Left };
        if (std::abs(forward) > deadZone)
            return { forward > 0.f ? Direction::Forward : Direction::Back };
        const int along = enemies.mAhead + enemies.mBehind;
        const int across = enemies.mLeft + enemies.mRight;
        if (!inAir && enemies.mAhead > 0 && enemies.mBehind > 0 && along - across > 1)
            return { Direction::Forward, KickKind::FrontBack };
        if (!inAir && enemies.mLeft > 0 && enemies.mRight > 0 && across - along > 1)
            return { Direction::Right, KickKind::Split };
        if (!inAir && along > 0 && across > 0)
            return { Direction::Forward, KickKind::Spin };
        return { enemies.mNearest == Direction::Up ? Direction::Forward : enemies.mNearest };
    }

    std::vector<KickStrike> kickStrikes(KickKind kind, Direction direction)
    {
        switch (kind)
        {
            case KickKind::Split:
                return { { Direction::Right, sKickHitTime }, { Direction::Left, sKickHitTime } };
            case KickKind::FrontBack:
                return { { Direction::Forward, 0.8f }, { Direction::Back, 1.45f } };
            case KickKind::Spin:
                return {};
            case KickKind::Plain:
            case KickKind::HiltBash:
                break;
        }
        return { { direction, kickHitTime(kind) } };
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

    float knockdownRiseLead(int jumpLevel)
    {
        if (jumpLevel >= 3)
            return 0.4f;
        return jumpLevel > 0 ? 0.1f * jumpLevel : 0.f;
    }

    namespace
    {
        /// Whether a knockdown ends face up; none if it is not one.
        std::optional<bool> fellOnBack(std::string_view knockdown)
        {
            constexpr std::string_view prefix = "BOTH_KNOCKDOWN";
            if (knockdown.size() != prefix.size() + 1 || knockdown.substr(0, prefix.size()) != prefix)
                return std::nullopt;
            switch (knockdown.back())
            {
                case '1':
                case '2':
                case '4':
                    return true;
                case '3':
                case '5':
                    return false;
                default:
                    return std::nullopt;
            }
        }
    }

    std::string springUpSequence(std::string_view knockdown, unsigned variant)
    {
        const std::optional<bool> onBack = fellOnBack(knockdown);
        if (!onBack)
            return {};
        return *onBack ? "BOTH_FORCE_GETUP_B" + std::to_string(variant % 6 + 1)
                       : "BOTH_FORCE_GETUP_F" + std::to_string(variant % 2 + 1);
    }

    GetUp choosePlayerGetUp(
        std::string_view knockdown, float right, float forward, bool jump, int jumpLevel, unsigned variant)
    {
        constexpr float deadZone = 0.3f;
        const bool along = std::abs(forward) > deadZone && jumpLevel > 0;
        if (along || std::abs(right) > deadZone)
        {
            const Direction roll = along ? (forward > 0.f ? Direction::Forward : Direction::Back)
                                         : (right > 0.f ? Direction::Right : Direction::Left);
            return { getUpRollSequence(knockdown, roll), roll, along };
        }
        if (!jump)
            return {};
        if (jumpLevel > 0)
            return { springUpSequence(knockdown, variant), Direction::Up, false, true };
        return { getUpSequence(knockdown) };
    }

    FootSweep getUpSweep(float duration)
    {
        return { 0.25f, std::max(0.25f, duration - 0.25f) };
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

    KickKind chooseAiKickKind(SaberStyle style, float roll, float chance)
    {
        return style == SaberStyle::Staff && roll < chance / 3.f ? KickKind::HiltBash : KickKind::Plain;
    }

    std::string kickKindSequence(KickKind kind)
    {
        switch (kind)
        {
            case KickKind::HiltBash:
                return "BOTH_A7_HILT";
            case KickKind::Split:
                return "BOTH_A7_KICK_RL";
            case KickKind::FrontBack:
                return "BOTH_A7_KICK_BF";
            case KickKind::Spin:
                return "BOTH_A7_KICK_S";
            case KickKind::Plain:
                break;
        }
        return {};
    }

    float kickHitTime(KickKind kind)
    {
        switch (kind)
        {
            case KickKind::HiltBash:
                return 0.55f;
            case KickKind::Spin:
                return sSpinKickSweep.mFrom;
            case KickKind::Split:
            case KickKind::FrontBack: // each strike has its own (kickStrikes)
            case KickKind::Plain:
                break;
        }
        return sKickHitTime;
    }

    float kickKindFatigueCost(KickKind kind, bool inAir)
    {
        switch (kind)
        {
            case KickKind::HiltBash:
                return 10.f;
            case KickKind::Spin:
                return 12.f;
            case KickKind::Split:
            case KickKind::FrontBack:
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
        const std::optional<bool> onBack = fellOnBack(knockdown);
        if (!onBack)
            return {};
        const char* side = *onBack ? "BOTH_GETUP_BROLL_" : "BOTH_GETUP_FROLL_";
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

    WallMove chooseGroundWallMove(
        bool wallLeft, bool wallRight, bool wallAhead, float right, float forward, int jumpLevel)
    {
        constexpr float deadZone = 0.3f;
        if (jumpLevel < sWallFlipJumpLevel)
            return WallMove::None;
        if (std::abs(right) <= deadZone)
        {
            if (!wallAhead || forward < 0.5f)
                return WallMove::None;
            return jumpLevel >= sWallGrabJumpLevel ? WallMove::RunUp : WallMove::FlipBack;
        }
        if (std::abs(forward) > deadZone)
            return WallMove::None;
        if (right < 0.f)
            return wallLeft ? WallMove::FlipAsideLeft : WallMove::None;
        return wallRight ? WallMove::FlipAsideRight : WallMove::None;
    }

    WallMove wallGrabToward(float right, float forward)
    {
        constexpr float deadZone = 0.3f;
        if (std::abs(right) > deadZone)
            return right > 0.f ? WallMove::GrabRight : WallMove::GrabLeft;
        if (std::abs(forward) > deadZone)
            return forward > 0.f ? WallMove::GrabAhead : WallMove::GrabBack;
        return WallMove::None;
    }

    bool isWallGrab(WallMove move)
    {
        return move == WallMove::GrabAhead || move == WallMove::GrabBack || move == WallMove::GrabLeft
            || move == WallMove::GrabRight;
    }

    bool wallMoveFixesFacing(WallMove move)
    {
        return isWallGrab(move) || move == WallMove::RunUp || move == WallMove::RunUpFlip
            || move == WallMove::RunUpOver || move == WallMove::LongJump;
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
            case WallMove::FlipAsideLeft:
                return "BOTH_WALL_FLIP_LEFT";
            case WallMove::FlipAsideRight:
                return "BOTH_WALL_FLIP_RIGHT";
            case WallMove::RunUp:
                return "BOTH_FORCEWALLRUNFLIP_START";
            case WallMove::RunUpFlip:
                return "BOTH_FORCEWALLRUNFLIP_END";
            case WallMove::RunUpOver:
                return "BOTH_FORCEWALLRUNFLIP_ALT";
            case WallMove::GrabAhead:
                return "BOTH_FORCEWALLREBOUND_FORWARD";
            case WallMove::GrabBack:
                return "BOTH_FORCEWALLREBOUND_BACK";
            case WallMove::GrabLeft:
                return "BOTH_FORCEWALLREBOUND_LEFT";
            case WallMove::GrabRight:
                return "BOTH_FORCEWALLREBOUND_RIGHT";
            case WallMove::LongJump:
                return "BOTH_FORCELONGLEAP_START";
        }
        return {};
    }

    WallVelocity wallMoveVelocity(WallMove move, float elapsed)
    {
        if (elapsed < 0.f || elapsed >= wallMoveTime(move))
            return {};
        // What a grab clings with, and what it springs off at (then it falls freely).
        constexpr float cling = 30.f;
        constexpr float springOff = 250.f;
        constexpr float springUp = 410.f;
        const auto grab = [&](float right, float forward) {
            if (elapsed < sWallGrabHold)
                return WallVelocity{ right * cling, forward * cling, 0.f };
            return WallVelocity{ -right * springOff, -forward * springOff, springUp };
        };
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
            case WallMove::FlipAsideLeft:
                return { 220.f, 0.f, 280.f };
            case WallMove::FlipAsideRight:
                return { -220.f, 0.f, 280.f };
            case WallMove::RunUp:
                return { 0.f, 40.f, 550.f };
            case WallMove::RunUpFlip:
                return { 0.f, -200.f, 400.f };
            case WallMove::RunUpOver:
                return { 0.f, 190.f, 400.f };
            case WallMove::GrabAhead:
                return grab(0.f, 1.f);
            case WallMove::GrabBack:
                return grab(0.f, -1.f);
            case WallMove::GrabLeft:
                return grab(-1.f, 0.f);
            case WallMove::GrabRight:
                return grab(1.f, 0.f);
            case WallMove::LongJump:
            {
                // Up at first, then level.
                constexpr float rise = 600.f;
                constexpr float riseTime = 0.4f;
                return { 0.f, 850.f, rise * std::max(0.f, 1.f - elapsed / riseTime) };
            }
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
            case WallMove::FlipAsideLeft:
            case WallMove::FlipAsideRight:
                return 0.4f;
            case WallMove::RunUp:
                return 1.35f;
            case WallMove::RunUpFlip:
            case WallMove::RunUpOver:
                return 0.15f;
            case WallMove::GrabAhead:
            case WallMove::GrabBack:
            case WallMove::GrabLeft:
            case WallMove::GrabRight:
                return sWallGrabHold + 0.1f;
            case WallMove::LongJump:
                return 2.5f;
        }
        return 0.f;
    }

    bool wallMoveKeepsSpeed(WallMove move, float elapsed)
    {
        if (isWallGrab(move))
            return elapsed >= sWallGrabHold;
        return move == WallMove::RunUpFlip || move == WallMove::RunUpOver || move == WallMove::LongJump;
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

    std::string airAttackSequence(SaberStyle style, float right, float forward)
    {
        constexpr float deadZone = 0.3f;
        if (style == SaberStyle::None)
            return {};
        const bool staff = style == SaberStyle::Staff;
        if (std::abs(right) > deadZone)
        {
            const Direction side = right > 0.f ? Direction::Right : Direction::Left;
            return staff ? butterflySequence(side) : aerialSequence(side);
        }
        if (forward > deadZone)
        {
            if (style == SaberStyle::Fast)
                return {};
            return staff ? "BOTH_BUTTERFLY_FR1" : jumpAttackSequence(style);
        }
        if (forward < -deadZone && staff)
            return jumpAttackSequence(style);
        return {};
    }
}
