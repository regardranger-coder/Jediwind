#include "blaster.hpp"

#include <components/esm3/loadweap.hpp>

namespace Jediwind::Combat
{
    BlasterGrip blasterGripForWeaponType(int weaponType)
    {
        switch (weaponType)
        {
            case ESM::Weapon::MarksmanBow:
                return BlasterGrip::Pistol;
            case ESM::Weapon::MarksmanCrossbow:
                return BlasterGrip::Rifle;
            default:
                return BlasterGrip::None;
        }
    }

    std::string_view blasterPoseSequence(BlasterGrip grip, bool aimed)
    {
        switch (grip)
        {
            case BlasterGrip::Pistol:
                return aimed ? "TORSO_WEAPONREADY2" : "TORSO_WEAPONIDLE2";
            case BlasterGrip::Rifle:
                return aimed ? "TORSO_WEAPONREADY3" : "TORSO_WEAPONIDLE3";
            case BlasterGrip::None:
                break;
        }
        return {};
    }

    bool isBlasterSequence(std::string_view sequence)
    {
        for (const BlasterGrip grip : { BlasterGrip::Pistol, BlasterGrip::Rifle })
            if (sequence == blasterPoseSequence(grip, false) || sequence == blasterPoseSequence(grip, true)
                || sequence == blasterFireSequence(grip))
                return true;
        return false;
    }

    float blasterGripPitch()
    {
        return -1.5707963267948966f;
    }

    std::string_view blasterFireSequence(BlasterGrip grip)
    {
        switch (grip)
        {
            case BlasterGrip::Pistol:
                return "BOTH_ATTACK2";
            case BlasterGrip::Rifle:
                return "BOTH_ATTACK3";
            case BlasterGrip::None:
                break;
        }
        return {};
    }
}
