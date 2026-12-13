#ifndef JEDIWIND_RPG_STARWIND_H
#define JEDIWIND_RPG_STARWIND_H

#include <string>
#include <vector>

namespace Jediwind::Rpg
{
    /// Whether the game loaded is the Starwind total conversion: one of its own masters
    /// (StarwindRemastered*.esm) is among the content files. Morrowind with a few Starwind
    /// encounters or weapons added is not.
    bool isStarwind(const std::vector<std::string>& contentFiles);

    /// The same for the running game; the engine sets it once, before any window or script is made.
    bool starwindLoaded();
    void setStarwindLoaded(bool value);

    /// Starwind calls Magicka the Force, so there the player's Magicka and Jediwind's Force are one pool with
    /// two views. `pool` is what both showed when last compared; whatever has been spent from or added to
    /// either since counts. The result is between 0 and `most`.
    float unitedForce(float pool, float magicka, float force, float most);
}

#endif
