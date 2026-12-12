#include "alignment.hpp"

#include <algorithm>

namespace Jediwind::Combat
{
    ForceSide forcePowerSide(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Heal:
            case ForcePower::Protect:
            case ForcePower::Absorb:
            case ForcePower::MindTrick:
                return ForceSide::Light;
            case ForcePower::Grip:
            case ForcePower::Lightning:
            case ForcePower::Drain:
            case ForcePower::Rage:
                return ForceSide::Dark;
            default:
                return ForceSide::Neutral;
        }
    }

    ForceSide alignmentSide(float rating)
    {
        if (rating >= sSideThreshold)
            return ForceSide::Light;
        if (rating <= -sSideThreshold)
            return ForceSide::Dark;
        return ForceSide::Neutral;
    }

    float alignedForceCost(float cost, ForcePower power, float rating)
    {
        const float lean = std::clamp(rating / sAlignmentRange, -1.f, 1.f); // +1 light .. -1 dark
        switch (forcePowerSide(power))
        {
            case ForceSide::Light:
                return cost * (1.f - 0.25f * lean);
            case ForceSide::Dark:
                return cost * (1.f + 0.25f * lean);
            case ForceSide::Neutral:
                break;
        }
        return cost;
    }

    int alignedForcePowerLevel(int level, ForcePower power, float rating)
    {
        const ForceSide side = forcePowerSide(power);
        if (side == ForceSide::Neutral || alignmentSide(rating) == side)
            return level;
        return std::min(level, 2);
    }

    int sideOnlyForcePowerLevel(int level, ForcePower power, float rating)
    {
        const ForceSide own = alignmentSide(rating);
        const ForceSide side = forcePowerSide(power);
        if (own == ForceSide::Neutral || side == ForceSide::Neutral || side == own)
            return level;
        return 0;
    }

    ForceSide npcForceLeaning(int fight, int alarm)
    {
        if (fight >= 80)
            return ForceSide::Dark;
        return alarm >= 50 ? ForceSide::Light : ForceSide::Neutral;
    }

    bool leaningAllows(ForceSide leaning, ForcePower power)
    {
        const ForceSide side = forcePowerSide(power);
        return isBasicForcePower(power) || leaning == ForceSide::Neutral || side == ForceSide::Neutral
            || side == leaning;
    }

    float darkSideCorruption(float rating)
    {
        return std::clamp((-rating - 50.f) / 100.f, 0.f, 1.f);
    }
}
