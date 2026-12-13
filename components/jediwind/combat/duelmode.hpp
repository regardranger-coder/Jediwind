#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_DUELMODE_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_DUELMODE_H

#include "saberstyle.hpp"

#include <optional>
#include <string_view>

/// Duel Mode: a lethal way to fight with lightsabers, in the manner of Jedi
/// Academy's multiplayer duels, in place of Morrowind's numbers (RPG Mode).
/// A clean hit takes a share of the victim's health, whatever the weapon's
/// damage, skills, armour or difficulty say, and whether a blade is stopped
/// is the defender's guard: the player's as they set it, others' by one
/// setting. Jediwind's own numbers.
namespace Jediwind::Combat
{
    enum class DuelLethality
    {
        OneHit, ///< any clean hit kills
        ByStyle, ///< strong swings and hits on the helpless kill; others take two
        TwoHits, ///< always two
    };

    /// "one", "style" or "two"; nullopt for anything else.
    std::optional<DuelLethality> duelLethalityFromName(std::string_view name);

    /// The player's choices (the Jediwind settings page, scripts/jediwind/duelmode.lua).
    struct DuelRules
    {
        bool mEnabled = false; ///< Duel Mode; off: RPG Mode, and nothing here counts
        DuelLethality mLethality = DuelLethality::ByStyle;
        int mAutoBlock = 80; ///< how well the player's guard works by itself, percent; 0: off
        float mBlockArc = 140.f; ///< the arc in front the player's guard covers, degrees (360: all round)
        int mGuardWear = 10; ///< points a block takes off the next one
        bool mBlockShots = true; ///< the player's auto-block also meets bolts and arrows
        int mOpponentBlock = 60; ///< how well everyone else blocks, percent; 0: never
    };

    /// The same with every number within its range.
    DuelRules clampDuelRules(DuelRules rules);

    /// The arc everyone else's guard covers, degrees.
    constexpr float sDuelOpponentArc = 140.f;

    /// Share of the victim's full health that a hit which does not kill outright takes: two are fatal.
    constexpr float sDuelHitShare = 0.51f;

    /// Points of wear a guard gets back each second.
    constexpr float sDuelGuardRecovery = 12.f;
    constexpr float sDuelMaxWear = 100.f;

    /// How truly a turned bolt flies back, as a skill (`deflectSpread`).
    constexpr int sDuelDeflectSkill = 75;

    // --- A duellist is quick, whatever the character sheet says ---

    /// Speed, Athletics, Acrobatics and Agility count as at least this for anyone with a lit saber
    /// drawn: how fast they run, how high they jump and how far they fall unhurt, and how
    /// readily an NPC hops, rolls, leaps and attacks again.
    constexpr float sDuelAgility = 80.f;
    /// Every lit saber swings this fast, whatever the skill, the weapon's speed or the fatigue
    /// (RPG Mode: `swingSpeed`, 1 for an average fighter).
    constexpr float sDuelSwingSpeed = 1.25f;
    /// The player's pause between attacks (RPG Mode: sPlayerAttackPause).
    constexpr float sDuelAttackPause = 0.05f;
    /// An NPC's pause between combos, times what it is in RPG Mode (attackPauseScale).
    constexpr float sDuelComboPause = 0.4f;
    /// How much faster fatigue comes back than in RPG Mode.
    constexpr float sDuelFatigueRegen = 4.f;
    /// A stat as it counts for a duellist.
    float duelAgility(float stat);

    /// How much more Intelligence and Willpower give the player's Force than Willpower does in RPG Mode.
    constexpr float sDuelForceBoost = 10.f;
    /// The most Force the player holds: 50 + half Mysticism, as in RPG Mode, + ten times the mean of
    /// Intelligence and Willpower (575 for an average character; 100 in RPG Mode).
    float duelMaxForce(float intelligence, float willpower, float mysticism);
    /// Force the player regains per second: 5 + the mean of the two (55 for an average character).
    float duelForceRegen(float intelligence, float willpower);

    /// The health a clean hit takes from someone with `health` left of `fullHealth`. `helpless`: the
    /// victim was down or unaware, or has just lost a saber lock.
    float duelDamage(DuelLethality lethality, SaberStyle style, bool helpless, float health, float fullHealth);

    /// How well a guard holds before the swing and its wear are counted, percent:
    /// 100 with the block key held, else the player's auto-block (0 against a shot
    /// when it does not meet shots). Everyone else's is the setting, up to ten
    /// points either way by weapon skill; 0 and 100 stay as they are.
    int duelGuard(const DuelRules& rules, bool isPlayer, bool holdsBlock, bool shot, float skill);

    /// Whether something coming from `angle` degrees off the way the defender faces meets the guard.
    bool duelArcCovers(const DuelRules& rules, bool isPlayer, float angle);

    /// Chance in percent to stop a blade: the guard, plus half the read of the
    /// swing and the attacker's style (guard.hpp; a full one would make a heavy
    /// mix-up fatal as good as every time), less the wear. A guard of 0 stops
    /// nothing; one of 100 is only worn down.
    int duelBlockChance(int guard, int read, int style, float wear);

    /// The wear after a block, and after `seconds` of rest.
    float duelWearAfterBlock(const DuelRules& rules, float wear);
    float duelWearAfterRest(float wear, float seconds);
}

#endif
