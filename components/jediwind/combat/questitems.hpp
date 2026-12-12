#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_QUESTITEMS_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_QUESTITEMS_H

#include <string_view>

namespace Jediwind::Combat
{
    /// Jediwind replaces the bows and crossbows of people in the world with
    /// blasters (scripts/jediwind/blasters.lua), but never one that a script
    /// or a conversation may look for: a quest that sends the player after a
    /// bow must still find that bow.
    ///
    /// Whether a line of Morrowind script makes the item `lowerId` (lower
    /// case) matter: it names the item (as a whole name, in quotes or not,
    /// outside a comment) other than only to add it to an inventory. Counting
    /// it, removing it, testing whether it is equipped, enabling or disabling
    /// it or any other use counts; `AddItem` alone does not, since handing
    /// out a copy does not depend on anyone else's.
    bool scriptLineUsesItem(std::string_view line, std::string_view lowerId);

    /// The same for a whole script, line by line.
    bool scriptUsesItem(std::string_view text, std::string_view lowerId);
}

#endif
