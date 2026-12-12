#include "guard.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    float styleAttackStrength(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
                return 0.55f;
            case SaberStyle::Staff:
            case SaberStyle::Dual:
                return 0.7f;
            case SaberStyle::Medium:
                return 0.8f;
            case SaberStyle::Strong:
            case SaberStyle::None:
                break;
        }
        return 1.f;
    }

    int quadrantSide(Quadrant quadrant)
    {
        switch (quadrant)
        {
            case Quadrant::TopLeft:
            case Quadrant::Left:
            case Quadrant::BottomLeft:
                return -1;
            case Quadrant::TopRight:
            case Quadrant::Right:
            case Quadrant::BottomRight:
                return 1;
            case Quadrant::Top:
            case Quadrant::Bottom:
                break;
        }
        return 0;
    }

    int guardRead(std::optional<Quadrant> previous, Quadrant now, std::optional<Quadrant> beforePrevious)
    {
        if (!previous)
            return 0;
        if (*previous == now)
            return 25;
        if (beforePrevious == now)
            return 10;
        const int before = quadrantSide(*previous);
        const int after = quadrantSide(now);
        if (before != 0 && after != 0 && before != after)
            return -20;
        return -10;
    }

    int styleParryModifier(SaberStyle attacker)
    {
        switch (attacker)
        {
            case SaberStyle::Fast:
                return 10;
            case SaberStyle::Staff:
            case SaberStyle::Dual:
                return 5;
            case SaberStyle::Strong:
                return -15;
            case SaberStyle::Medium:
            case SaberStyle::None:
                break;
        }
        return 0;
    }

    int saberParryChance(float defenderTerm, float attackerTerm, int read, int style)
    {
        const float skill = std::clamp(0.5f * (defenderTerm - attackerTerm), -sParrySkillSpan, sParrySkillSpan);
        const float chance = 50.f + skill + static_cast<float>(read + style);
        return std::clamp(static_cast<int>(std::lround(chance)), sParryMinChance, sParryMaxChance);
    }
}
