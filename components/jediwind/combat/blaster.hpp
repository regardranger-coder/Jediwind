#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_BLASTER_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_BLASTER_H

#include <string_view>

namespace Jediwind::Combat
{
    /// How Jedi Academy holds a ranged weapon when ranged weapons are animated as
    /// blasters ([Jediwind] ranged weapons as blasters).
    enum class BlasterGrip
    {
        None, ///< not a blaster: thrown weapons and everything that is not ranged
        Pistol, ///< one hand: TORSO_WEAPONIDLE2 / TORSO_WEAPONREADY2, fires BOTH_ATTACK2
        Rifle, ///< two hands: TORSO_WEAPONIDLE3 / TORSO_WEAPONREADY3, fires BOTH_ATTACK3
    };

    /// Grip for an ESM::Weapon::Type value: bows are pistols and crossbows are
    /// rifles (as in Starwind, where blasters are bows and crossbows); every
    /// other type, thrown weapons included, None.
    BlasterGrip blasterGripForWeaponType(int weaponType);

    /// The upper-body pose for a drawn blaster: lowered (idle) or aimed (ready).
    std::string_view blasterPoseSequence(BlasterGrip grip, bool aimed);

    /// The upper-body sequence played once for each shot.
    std::string_view blasterFireSequence(BlasterGrip grip);

    /// Whether a Jedi Academy sequence is one of the blaster poses or shots above.
    bool isBlasterSequence(std::string_view sequence);

    /// A quarter turn (radians, about the weapon's own X axis) that turns a
    /// ranged weapon from where the Jedi Academy pose points a saber blade
    /// (along the fist, up a pistol grip) to where it points a blaster's barrel.
    float blasterGripPitch();

    /// Seconds a blaster stays aimed after its last shot, as in Jedi Academy,
    /// where a weapon fired recently is held ready before it is lowered.
    constexpr float blasterAimHold = 1.5f;
}

#endif
