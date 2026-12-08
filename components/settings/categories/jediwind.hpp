#ifndef OPENMW_COMPONENTS_SETTINGS_CATEGORIES_JEDIWIND_H
#define OPENMW_COMPONENTS_SETTINGS_CATEGORIES_JEDIWIND_H

#include <components/settings/sanitizerimpl.hpp>
#include <components/settings/settingvalue.hpp>

namespace Settings
{
    struct JediwindCategory : WithIndex
    {
        using WithIndex::WithIndex;

        /// Melee weapons use Jedi Academy saber animation (stance and swings) in place
        /// of Morrowind's attack animation, with a saber style per weapon type.
        SettingValue<bool> mMeleeAsSabers{ mIndex, "Jediwind", "melee weapons as sabers" };
        /// Fade time between native and Jedi Academy animation, in seconds.
        SettingValue<float> mBlendTime{ mIndex, "Jediwind", "blend time", makeClampSanitizerFloat(0.f, 2.f) };
        /// Time a Jedi Academy sequence takes to blend in from the pose the one before it
        /// left (swing to chain transition, swing to return, return to stance), in seconds.
        SettingValue<float> mSequenceBlendTime{ mIndex, "Jediwind", "sequence blend time",
            makeClampSanitizerFloat(0.f, 1.f) };
        /// Jediwind's own interface look (dark panels, light lines, cut corners, new colours
        /// and main menu) in place of Morrowind's. Takes effect on the next start.
        SettingValue<bool> mInterfaceTheme{ mIndex, "Jediwind", "interface theme" };
    };
}

#endif
