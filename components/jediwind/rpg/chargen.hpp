#ifndef OPENMW_COMPONENTS_JEDIWIND_RPG_CHARGEN_H
#define OPENMW_COMPONENTS_JEDIWIND_RPG_CHARGEN_H

#include <components/esm3/loadbsgn.hpp>
#include <components/esm3/loadclas.hpp>
#include <components/esm3/loadspel.hpp>

#include <string_view>
#include <vector>

namespace Jediwind::Rpg
{
    /// Jediwind's own choices in character creation, added to whatever game is
    /// loaded (MWWorld::ESMStore::setUp) unless it already has records of these ids:
    ///
    /// - two classes built on what Jediwind's combat reads (docs/jediwind/architecture.md,
    ///   "Skills in saber combat", "The Force pool and Force powers"):
    ///   the Force User (the Force first: Mysticism and Willpower set the Force pool and
    ///   the powers' levels) and the Duelist (the blade first: weapon skill, Agility and
    ///   Strength set swing speed, parries and saber locks);
    /// - a birthsign, The Balance: an ability that fortifies Willpower, Agility and
    ///   Mysticism, and deeds that weigh half as much again on the light and the dark
    ///   side (scripts/jediwind/alignment.lua reads the player's sign).
    inline constexpr std::string_view sForceUserClass = "jediwind_force_user";
    inline constexpr std::string_view sDuelistClass = "jediwind_duelist";
    inline constexpr std::string_view sBalanceSign = "jediwind_balance";
    inline constexpr std::string_view sBalanceAbility = "jediwind_balance_ability";

    /// How much more a deed counts for one born under The Balance. The same number is in
    /// scripts/jediwind/alignment.lua (sBalanceBoost).
    inline constexpr float sBalanceDeedFactor = 1.5f;
    /// What the birthsign window says of it, under the sign's abilities (which are all the
    /// window otherwise shows).
    inline constexpr std::string_view sBalanceDeedLine = "Deeds weigh +50% on the light and the dark side";

    std::vector<ESM::Class> classes();
    ESM::BirthSign balanceSign();
    ESM::Spell balanceAbility();
}

#endif
