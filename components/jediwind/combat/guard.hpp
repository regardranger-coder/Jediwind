#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_GUARD_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_GUARD_H

#include "saberchain.hpp"
#include "saberstyle.hpp"

#include <optional>

/// Jedi Academy-style saber duelling rules on top of Morrowind's numbers
/// (Jediwind's own design): swings are not charged, and whether a parry
/// works depends less on skill and more on reading the attacker. Repeating
/// an opening gets it parried; switching sides slips past the guard.
namespace Jediwind::Combat
{
    /// Morrowind attack strength (0..1, scales damage between the weapon's
    /// minimum and maximum) of every swing in a style: Jedi Academy swings are
    /// never charged. Fast 0.55, staff 0.7, medium 0.8, strong 1; 1 for None.
    float styleAttackStrength(SaberStyle style);

    /// Which side a quadrant is on, seen from the swinger: -1 left, +1 right, 0 top or bottom.
    int quadrantSide(Quadrant quadrant);

    /// Seconds a defender remembers the opening of the attacker's last swing.
    constexpr float sGuardMemory = 1.5f;

    /// How well the defender reads a swing from the one before it, in
    /// percentage points added to the parry chance: the same opening again
    /// +25 (predictable); from the other side -25 (a mix-up); top to a side or
    /// back -10; nothing to go on 0.
    int guardRead(std::optional<Quadrant> previous, Quadrant now);

    /// The attacker's style against a parry, in percentage points: fast swings
    /// are light and easy to turn (+10), the staff's a little (+5), medium 0,
    /// strong ones heavy and hard to stop (-15).
    int styleParryModifier(SaberStyle attacker);

    /// Parry chance in percent: 30, plus half Morrowind's skill difference
    /// (defender term minus attacker term, as for blocking) but never more than
    /// 20 points either way, plus the read and the style terms, kept within
    /// 5..80. The cap keeps a good mix-up worth something against a master
    /// and a repeated opening punishable by a novice.
    int saberParryChance(float defenderTerm, float attackerTerm, int read, int style);

    constexpr float sParrySkillSpan = 20.f;

    constexpr int sParryMinChance = 5;
    constexpr int sParryMaxChance = 80;
}

#endif
