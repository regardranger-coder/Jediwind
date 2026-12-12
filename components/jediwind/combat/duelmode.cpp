#include "duelmode.hpp"

#include "force.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    std::optional<DuelLethality> duelLethalityFromName(std::string_view name)
    {
        if (name == "one")
            return DuelLethality::OneHit;
        if (name == "style")
            return DuelLethality::ByStyle;
        if (name == "two")
            return DuelLethality::TwoHits;
        return std::nullopt;
    }

    DuelRules clampDuelRules(DuelRules rules)
    {
        rules.mAutoBlock = std::clamp(rules.mAutoBlock, 0, 100);
        rules.mBlockArc = std::clamp(rules.mBlockArc, 30.f, 360.f);
        rules.mGuardWear = std::clamp(rules.mGuardWear, 0, 50);
        rules.mOpponentBlock = std::clamp(rules.mOpponentBlock, 0, 100);
        return rules;
    }

    float duelAgility(float stat)
    {
        return std::max(stat, sDuelAgility);
    }

    namespace
    {
        float duelMind(float intelligence, float willpower)
        {
            return 0.5f * (std::max(intelligence, 0.f) + std::max(willpower, 0.f));
        }
    }

    float duelMaxForce(float intelligence, float willpower, float mysticism)
    {
        return maxForce(0.f, mysticism) + sDuelForceBoost * duelMind(intelligence, willpower);
    }

    float duelForceRegen(float intelligence, float willpower)
    {
        return forceRegen(sDuelForceBoost * duelMind(intelligence, willpower));
    }

    float duelDamage(DuelLethality lethality, SaberStyle style, bool helpless, float health, float fullHealth)
    {
        const bool kills = lethality == DuelLethality::OneHit
            || (lethality == DuelLethality::ByStyle && (helpless || style == SaberStyle::Strong));
        // All that is left and a little more, so that rounding leaves nobody standing.
        if (kills)
            return std::max(health, fullHealth) + 1.f;
        return std::max(1.f, sDuelHitShare * fullHealth);
    }

    int duelGuard(const DuelRules& rules, bool isPlayer, bool holdsBlock, bool shot, float skill)
    {
        if (isPlayer)
        {
            if (holdsBlock)
                return 100;
            return shot && !rules.mBlockShots ? 0 : rules.mAutoBlock;
        }
        if (rules.mOpponentBlock <= 0 || rules.mOpponentBlock >= 100)
            return rules.mOpponentBlock;
        const int bySkill = static_cast<int>(std::lround(std::clamp((skill - 50.f) / 5.f, -10.f, 10.f)));
        return std::clamp(rules.mOpponentBlock + bySkill, 1, 99);
    }

    bool duelArcCovers(const DuelRules& rules, bool isPlayer, float angle)
    {
        return std::abs(angle) <= 0.5f * (isPlayer ? rules.mBlockArc : sDuelOpponentArc);
    }

    int duelBlockChance(int guard, int read, int style, float wear)
    {
        if (guard <= 0)
            return 0;
        const int base = guard >= 100 ? 100 : std::clamp(guard + (read + style) / 2, 1, 99);
        return std::clamp(base - static_cast<int>(std::lround(wear)), 0, 100);
    }

    float duelWearAfterBlock(const DuelRules& rules, float wear)
    {
        return std::clamp(wear + static_cast<float>(rules.mGuardWear), 0.f, sDuelMaxWear);
    }

    float duelWearAfterRest(float wear, float seconds)
    {
        return std::max(0.f, wear - sDuelGuardRecovery * seconds);
    }
}
