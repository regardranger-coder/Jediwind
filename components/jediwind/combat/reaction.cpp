#include "reaction.hpp"

#include <array>
#include <cmath>

namespace Jediwind::Combat
{
    namespace
    {
        // Jedi Academy's own models face -Y: a head moving +Y falls back, +X to
        // the character's left. Sorted by the head's largest move and the pose
        // the body ends in (docs/jediwind/retargeting.md, "Hit reactions").
        constexpr std::array<std::string_view, 5> sPainFront
            = { "BOTH_PAIN12", "BOTH_PAIN13", "BOTH_PAIN1", "BOTH_PAIN5", "BOTH_PAIN15" };
        constexpr std::array<std::string_view, 2> sPainBack = { "BOTH_PAIN3", "BOTH_PAIN6" };
        constexpr std::array<std::string_view, 2> sPainRight = { "BOTH_PAIN2", "BOTH_PAIN7" };
        constexpr std::array<std::string_view, 2> sPainLeft = { "BOTH_PAIN11", "BOTH_PAIN14" };

        constexpr std::array<std::string_view, 7> sDeathFront = { "BOTH_DEATH1", "BOTH_DEATH2", "BOTH_DEATH8",
            "BOTH_DEATH13", "BOTH_DEATH14", "BOTH_DEATH22", "BOTH_DEATH23" };
        constexpr std::array<std::string_view, 8> sDeathBack = { "BOTH_DEATH3", "BOTH_DEATH7", "BOTH_DEATH10",
            "BOTH_DEATH11", "BOTH_DEATH18", "BOTH_DEATH19", "BOTH_DEATH20", "BOTH_DEATH21" };
        constexpr std::array<std::string_view, 2> sDeathLeft = { "BOTH_DEATH24", "BOTH_DEATH4" };
        constexpr std::array<std::string_view, 2> sDeathRight = { "BOTH_DEATH25", "BOTH_DEATH17" };
    }

    HitSide hitSide(float yaw, float toAttackerX, float toAttackerY)
    {
        const float forward = toAttackerX * std::sin(yaw) + toAttackerY * std::cos(yaw);
        const float right = toAttackerX * std::cos(yaw) - toAttackerY * std::sin(yaw);
        if (std::abs(forward) >= std::abs(right))
            return forward < 0.f ? HitSide::Back : HitSide::Front;
        return right > 0.f ? HitSide::Right : HitSide::Left;
    }

    std::span<const std::string_view> painSequences(HitSide side)
    {
        switch (side)
        {
            case HitSide::Front:
                return sPainFront;
            case HitSide::Back:
                return sPainBack;
            case HitSide::Left:
                return sPainLeft;
            case HitSide::Right:
                return sPainRight;
        }
        return sPainFront;
    }

    std::span<const std::string_view> deathSequences(HitSide side)
    {
        switch (side)
        {
            case HitSide::Front:
                return sDeathFront;
            case HitSide::Back:
                return sDeathBack;
            case HitSide::Left:
                return sDeathLeft;
            case HitSide::Right:
                return sDeathRight;
        }
        return sDeathFront;
    }

    std::string_view painSequence(HitSide side, unsigned pick)
    {
        const auto list = painSequences(side);
        return list[pick % list.size()];
    }

    std::string_view deathSequence(HitSide side, unsigned pick)
    {
        const auto list = deathSequences(side);
        return list[pick % list.size()];
    }
}
