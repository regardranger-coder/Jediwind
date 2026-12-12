#ifndef OPENMW_COMPONENTS_JEDIWIND_WEAPONS_WEAPONDATA_H
#define OPENMW_COMPONENTS_JEDIWIND_WEAPONS_WEAPONDATA_H

#include "gun.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Weapons
{
    /// One weapon block of Jedi Academy's ext_data/weapons.dat:
    ///
    ///     {
    ///     weapontype       WP_BLASTER
    ///     weaponmodel      models/weapons2/blaster_r/blaster.md3
    ///     firetime         350
    ///     altfiretime      150
    ///     muzzleEffect     blaster/muzzle_flash
    ///     }
    ///
    /// Values are kept as text under lower-case keys; a key given twice keeps
    /// its last value, as the game does. Layout in docs/jediwind/formats.md.
    struct WeaponBlock
    {
        std::string mType; ///< upper case: "WP_BLASTER"
        std::map<std::string, std::string, std::less<>> mValues; ///< lower-case key -> value

        std::string_view get(std::string_view key) const;
        std::optional<float> getFloat(std::string_view key) const;

        /// The model seen in first person (weaponmodel), a Jedi Academy path.
        std::string_view viewModel() const { return get("weaponmodel"); }
        /// How many barrel models the view model has (barrelcount, 0 when not given).
        int barrelCount() const;
        /// Seconds between shots, nullopt when not given or not positive.
        std::optional<float> fireTime(bool alt) const;
        /// "effects/<muzzleEffect>.efx", empty when not given.
        std::string muzzleEffect(bool alt) const;
        /// selectSound without its extension, empty when not given.
        std::string selectSound() const;
    };

    struct WeaponDataIssue
    {
        int mLine = 0;
        std::string mMessage;
    };

    /// Parses every weapon block of a weapons.dat (ammunition blocks are left
    /// out). `//` comments are skipped. A block without a weapontype, or one
    /// never closed, is reported and skipped, never fatal.
    std::vector<WeaponBlock> parseWeaponData(std::string_view text, std::vector<WeaponDataIssue>* issues = nullptr);

    /// The block of that type ("WP_BLASTER", any case), or nullptr.
    const WeaponBlock* findWeaponBlock(const std::vector<WeaponBlock>& blocks, std::string_view type);

    /// The Jedi Academy path of weapons.dat.
    inline constexpr std::string_view sWeaponDataPath = "ext_data/weapons.dat";

    /// A gun as the user's install has it: the rules of gun.hpp with the fire
    /// times, effects, sounds and view model that weapons.dat gives (`block`
    /// may be nullptr: the rules as they stand). The view model, muzzle
    /// effects and select sound are read from here, not from mSpec.
    struct GunData
    {
        GunSpec mSpec; ///< with the install's fire times
        std::string mViewModel; ///< Jedi Academy path of the first-person model
        int mBarrels = 0;
        std::string mPrimaryMuzzleEffect; ///< "effects/....efx"
        std::string mAltMuzzleEffect;
        std::string mSelectSound; ///< without extension

        const FireMode& mode(bool alt) const { return alt ? mSpec.mAlt : mSpec.mPrimary; }
        const std::string& muzzleEffect(bool alt) const { return alt ? mAltMuzzleEffect : mPrimaryMuzzleEffect; }
    };

    GunData applyWeaponData(const GunSpec& spec, const WeaponBlock* block);
}

#endif
