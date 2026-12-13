#include "starwind.hpp"

#include <algorithm>

#include <components/misc/strings/algorithm.hpp>

namespace Jediwind::Rpg
{
    namespace
    {
        bool sStarwindLoaded = false;
    }

    bool isStarwind(const std::vector<std::string>& contentFiles)
    {
        return std::any_of(contentFiles.begin(), contentFiles.end(), [](const std::string& file) {
            return Misc::StringUtils::ciStartsWith(file, "StarwindRemastered")
                && Misc::StringUtils::ciEndsWith(file, ".esm");
        });
    }

    bool starwindLoaded()
    {
        return sStarwindLoaded;
    }

    void setStarwindLoaded(bool value)
    {
        sStarwindLoaded = value;
    }

    float unitedForce(float pool, float magicka, float force, float most)
    {
        return std::clamp(pool + (magicka - pool) + (force - pool), 0.f, std::max(most, 0.f));
    }
}
