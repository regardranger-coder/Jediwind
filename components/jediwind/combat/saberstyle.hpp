#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_SABERSTYLE_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_SABERSTYLE_H

#include <string>
#include <string_view>

namespace Jediwind::Combat
{
    /// Jedi Academy saber style used to animate a Morrowind melee weapon.
    enum class SaberStyle
    {
        None, ///< not animated by Jedi Academy (bows, thrown, hand-to-hand, spells)
        Fast, ///< attack set A1, BOTH_SABERFAST_STANCE
        Medium, ///< attack set A2, BOTH_STAND2
        Strong, ///< attack set A3, BOTH_SABERSLOW_STANCE
        Staff, ///< attack set A7, BOTH_SABERSTAFF_STANCE
    };

    enum class SwingKind
    {
        Chop,
        Thrust,
        Slash,
    };

    /// Style for an ESM::Weapon::Type value (CharacterController's weapon type):
    /// short blades fast; one-handed long blades, blunt and axes medium; two-handed
    /// long blades, two-handed close blunt and two-handed axes strong; staves and
    /// spears staff. Everything else None.
    SaberStyle styleForWeaponType(int weaponType);

    /// Morrowind attack type ("chop", "thrust", anything else is a slash).
    SwingKind swingKindFromAttackType(std::string_view attackType);

    /// Looping stance sequence for the style; empty for None.
    std::string_view stanceSequence(SaberStyle style);

    /// Attack sequence: chop is top to bottom, thrust rises from bottom right,
    /// slashes alternate left-to-right and right-to-left by \a slashIndex.
    /// Empty for None.
    std::string swingSequence(SaberStyle style, SwingKind kind, unsigned slashIndex);
}

#endif
