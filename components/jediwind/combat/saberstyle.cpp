#include "saberstyle.hpp"

#include <components/esm3/loadweap.hpp>

namespace Jediwind::Combat
{
    SaberStyle styleForWeaponType(int weaponType)
    {
        switch (weaponType)
        {
            case ESM::Weapon::ShortBladeOneHand:
                return SaberStyle::Fast;
            case ESM::Weapon::LongBladeOneHand:
            case ESM::Weapon::BluntOneHand:
            case ESM::Weapon::AxeOneHand:
                return SaberStyle::Medium;
            case ESM::Weapon::LongBladeTwoHand:
            case ESM::Weapon::BluntTwoClose:
            case ESM::Weapon::AxeTwoHand:
                return SaberStyle::Strong;
            case ESM::Weapon::BluntTwoWide:
            case ESM::Weapon::SpearTwoWide:
                return SaberStyle::Staff;
            default:
                return SaberStyle::None;
        }
    }

    SwingKind swingKindFromAttackType(std::string_view attackType)
    {
        if (attackType == "chop")
            return SwingKind::Chop;
        if (attackType == "thrust")
            return SwingKind::Thrust;
        return SwingKind::Slash;
    }

    std::string_view stanceSequence(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
                return "BOTH_SABERFAST_STANCE";
            case SaberStyle::Medium:
                return "BOTH_STAND2";
            case SaberStyle::Strong:
                return "BOTH_SABERSLOW_STANCE";
            case SaberStyle::Staff:
                return "BOTH_SABERSTAFF_STANCE";
            case SaberStyle::None:
                break;
        }
        return {};
    }

    std::string swingSequence(SaberStyle style, SwingKind kind, unsigned slashIndex)
    {
        std::string_view set;
        switch (style)
        {
            case SaberStyle::Fast:
                set = "BOTH_A1";
                break;
            case SaberStyle::Medium:
                set = "BOTH_A2";
                break;
            case SaberStyle::Strong:
                set = "BOTH_A3";
                break;
            case SaberStyle::Staff:
                set = "BOTH_A7";
                break;
            case SaberStyle::None:
                return {};
        }
        std::string_view direction;
        switch (kind)
        {
            case SwingKind::Chop:
                direction = "_T__B_";
                break;
            case SwingKind::Thrust:
                direction = "_BR_TL";
                break;
            case SwingKind::Slash:
                direction = (slashIndex % 2) ? "__R__L" : "__L__R";
                break;
        }
        std::string name(set);
        name += direction;
        return name;
    }
}
