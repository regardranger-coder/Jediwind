#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_ALIGNMENT_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_ALIGNMENT_H

#include "force.hpp"

namespace Jediwind::Combat
{
    /// Light and dark side alignment (scripts/jediwind/alignment.lua keeps the
    /// points). The rating is light side points less dark side points; at
    /// +sSideThreshold or more the player is of the light side, at
    /// -sSideThreshold or less of the dark side. Jediwind's own design.
    inline constexpr float sSideThreshold = 75.f;
    /// The rating at which the effects below are full.
    inline constexpr float sAlignmentRange = 150.f;

    enum class ForceSide
    {
        Neutral,
        Light,
        Dark,
    };

    /// Heal, protect, absorb and mind trick are light side powers; grip,
    /// lightning, drain and rage dark side ones; the rest belong to neither.
    ForceSide forcePowerSide(ForcePower power);

    /// The side a rating stands on.
    ForceSide alignmentSide(float rating);

    /// A power's Force cost for someone of that rating: a side's powers cost
    /// up to a quarter less for those leaning to it (full at
    /// sAlignmentRange) and up to a quarter more for those leaning away.
    /// Neutral powers cost the same for all.
    float alignedForceCost(float cost, ForcePower power, float rating);

    /// A power's level for someone of that rating: a side's powers are
    /// mastered (level 3) only by those of that side; others stop at 2.
    int alignedForcePowerLevel(int level, ForcePower power, float rating);

    /// A power's level for one of a side's own people (the road encounters'
    /// orders): they never learned the other side's powers (level 0); a
    /// neutral rating leaves every power as it is.
    int sideOnlyForcePowerLevel(int level, ForcePower power, float rating);

    /// The side an ordinary NPC (one with no rating) leans to, from Morrowind's
    /// own settings: those who attack on sight (Fight 80 or more) to the dark,
    /// those who report crimes (Alarm 50 or more) to the light, the rest to
    /// neither. In a fight nobody chooses the other side's advanced powers
    /// (`leaningAllows`); heal and the other basic powers are open to all.
    ForceSide npcForceLeaning(int fight, int alarm);
    bool leaningAllows(ForceSide leaning, ForcePower power);

    /// How far the dark side has marked the body, 0 to 1: nothing above a
    /// rating of -50, full at -150.
    float darkSideCorruption(float rating);
}

#endif
