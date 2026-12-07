#ifndef OPENMW_COMPONENTS_SETTINGS_CATEGORIES_JEDIWIND_H
#define OPENMW_COMPONENTS_SETTINGS_CATEGORIES_JEDIWIND_H

#include <components/settings/sanitizerimpl.hpp>
#include <components/settings/settingvalue.hpp>

namespace Settings
{
    struct JediwindCategory : WithIndex
    {
        using WithIndex::WithIndex;

        /// Placeholder until lightsabers exist as a weapon type: actors holding a
        /// one-handed long blade use Jedi Academy saber animation (stance and swings).
        SettingValue<bool> mLongBladesAsSabers{ mIndex, "Jediwind", "long blades as sabers" };
        /// Fade time between native and Jedi Academy animation, in seconds.
        SettingValue<float> mBlendTime{ mIndex, "Jediwind", "blend time", makeClampSanitizerFloat(0.f, 2.f) };
    };
}

#endif
