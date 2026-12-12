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

    namespace
    {
        bool singleBlade(SaberStyle style)
        {
            return style == SaberStyle::Fast || style == SaberStyle::Medium || style == SaberStyle::Strong;
        }
    }

    SaberStyle chosenSaberStyle(SaberStyle weaponStyle, SaberStyle choice)
    {
        return singleBlade(weaponStyle) && singleBlade(choice) ? choice : weaponStyle;
    }

    SaberStyle withOffhandSaber(SaberStyle style, bool offhand)
    {
        return offhand && singleBlade(style) ? SaberStyle::Dual : style;
    }

    bool isSingleBladeStyle(SaberStyle style)
    {
        return singleBlade(style);
    }

    SaberStyle aiSaberStyle(SaberStyle weaponStyle, float strength, float agility)
    {
        if (!singleBlade(weaponStyle))
            return weaponStyle;
        if (strength >= agility + sStyleStatLead)
            return SaberStyle::Strong;
        if (agility >= strength + sStyleStatLead)
            return SaberStyle::Fast;
        return weaponStyle;
    }

    SaberStyle nextSaberStyle(SaberStyle current)
    {
        switch (current)
        {
            case SaberStyle::Fast:
                return SaberStyle::Medium;
            case SaberStyle::Medium:
                return SaberStyle::Strong;
            case SaberStyle::Strong:
                return SaberStyle::Fast;
            default:
                return SaberStyle::Medium;
        }
    }

    std::string_view saberStyleName(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
                return "fast";
            case SaberStyle::Medium:
                return "medium";
            case SaberStyle::Strong:
                return "strong";
            case SaberStyle::Staff:
                return "staff";
            case SaberStyle::Dual:
                return "dual";
            case SaberStyle::None:
                break;
        }
        return "none";
    }

    SaberStyle saberStyleFromName(std::string_view name)
    {
        for (SaberStyle style :
            { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            if (name == saberStyleName(style))
                return style;
        return SaberStyle::None;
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
                // Held two-handed at the side, one end up and forward, the other near
                // the ground: the medium stance with the staff gripped at its middle.
                // (Jedi Academy's own BOTH_SABERSTAFF_STANCE holds it out on one arm.)
                return "BOTH_STAND2";
            case SaberStyle::Dual:
                return "BOTH_SABERDUAL_STANCE";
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
            case SaberStyle::Dual:
                set = "BOTH_A6";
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

namespace Jediwind::Combat
{
    bool usesCenterGrip(std::string_view sequence)
    {
        for (std::string_view staff : { "BOTH_A7_", "BOTH_S7_", "BOTH_R7_", "BOTH_T7_", "BOTH_SABERSTAFF_" })
            if (sequence.starts_with(staff))
                return true;
        return false;
    }

    osg::Vec3f centerGripOffset(const osg::BoundingBox& bounds)
    {
        if (!bounds.valid())
            return osg::Vec3f();
        const osg::Vec3f extent = bounds._max - bounds._min;
        int axis = 0;
        for (int i = 1; i < 3; ++i)
            if (extent[i] > extent[axis])
                axis = i;
        osg::Vec3f offset;
        offset[axis] = -bounds.center()[axis];
        return offset;
    }
}
