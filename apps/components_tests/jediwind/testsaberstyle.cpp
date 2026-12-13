#include <components/esm3/loadweap.hpp>
#include <components/jediwind/combat/saberstyle.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Combat;

    TEST(JediwindSaberStyle, everyMeleeWeaponTypeHasAStyle)
    {
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::ShortBladeOneHand), SaberStyle::Fast);
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::LongBladeOneHand), SaberStyle::Medium);
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::BluntOneHand), SaberStyle::Medium);
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::AxeOneHand), SaberStyle::Medium);
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::LongBladeTwoHand), SaberStyle::Strong);
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::BluntTwoClose), SaberStyle::Strong);
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::AxeTwoHand), SaberStyle::Strong);
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::BluntTwoWide), SaberStyle::Staff);
        EXPECT_EQ(styleForWeaponType(ESM::Weapon::SpearTwoWide), SaberStyle::Staff);
    }

    TEST(JediwindSaberStyle, nonMeleeStaysNative)
    {
        for (int type : { int(ESM::Weapon::PickProbe), int(ESM::Weapon::HandToHand), int(ESM::Weapon::Spell),
                 int(ESM::Weapon::None), int(ESM::Weapon::MarksmanBow), int(ESM::Weapon::MarksmanCrossbow),
                 int(ESM::Weapon::MarksmanThrown), int(ESM::Weapon::Arrow), int(ESM::Weapon::Bolt) })
        {
            EXPECT_EQ(styleForWeaponType(type), SaberStyle::None) << type;
            EXPECT_TRUE(stanceSequence(styleForWeaponType(type)).empty());
            EXPECT_TRUE(swingSequence(styleForWeaponType(type), SwingKind::Chop, 0).empty());
        }
    }

    TEST(JediwindSaberStyle, swingsFollowAttackTypeAndAlternateSlashes)
    {
        EXPECT_EQ(swingKindFromAttackType("chop"), SwingKind::Chop);
        EXPECT_EQ(swingKindFromAttackType("thrust"), SwingKind::Thrust);
        EXPECT_EQ(swingKindFromAttackType("slash"), SwingKind::Slash);
        EXPECT_EQ(swingKindFromAttackType(""), SwingKind::Slash);

        EXPECT_EQ(swingSequence(SaberStyle::Fast, SwingKind::Chop, 0), "BOTH_A1_T__B_");
        EXPECT_EQ(swingSequence(SaberStyle::Medium, SwingKind::Thrust, 0), "BOTH_A2_BR_TL");
        EXPECT_EQ(swingSequence(SaberStyle::Strong, SwingKind::Slash, 0), "BOTH_A3__L__R");
        EXPECT_EQ(swingSequence(SaberStyle::Strong, SwingKind::Slash, 1), "BOTH_A3__R__L");
        EXPECT_EQ(swingSequence(SaberStyle::Staff, SwingKind::Slash, 2), "BOTH_A7__L__R");
        EXPECT_EQ(stanceSequence(SaberStyle::Medium), "BOTH_STAND2");
    }

    TEST(JediwindSaberStyle, onlyStaffSequencesUseCenterGrip)
    {
        EXPECT_EQ(stanceSequence(SaberStyle::Staff), "BOTH_SABERSTAFF_STANCE");
        EXPECT_TRUE(usesCenterGrip(stanceSequence(SaberStyle::Staff)));
        EXPECT_TRUE(usesCenterGrip(swingSequence(SaberStyle::Staff, SwingKind::Thrust, 0)));
        EXPECT_TRUE(usesCenterGrip(swingSequence(SaberStyle::Staff, SwingKind::Slash, 1)));
        for (const char* staffStep : { "BOTH_S7_S7_TL", "BOTH_R7_BR_S7", "BOTH_T7__L_TR" })
            EXPECT_TRUE(usesCenterGrip(staffStep)) << staffStep;
        EXPECT_FALSE(usesCenterGrip("BOTH_S1_S1_TL"));
        EXPECT_FALSE(usesCenterGrip(stanceSequence(SaberStyle::Strong)));
        EXPECT_FALSE(usesCenterGrip(swingSequence(SaberStyle::Medium, SwingKind::Chop, 0)));
        EXPECT_FALSE(usesCenterGrip(""));
    }

    TEST(JediwindSaberStyle, centerGripMovesMidpointOntoHandAlongLongestAxis)
    {
        // A spear held near its butt: shaft from -20 to 130 along y, thin across.
        const osg::BoundingBox spear(-2.f, -20.f, -3.f, 4.f, 130.f, 1.f);
        const osg::Vec3f offset = centerGripOffset(spear);
        EXPECT_FLOAT_EQ(offset.x(), 0.f);
        EXPECT_FLOAT_EQ(offset.y(), -55.f);
        EXPECT_FLOAT_EQ(offset.z(), 0.f);
        EXPECT_FLOAT_EQ(spear.center().y() + offset.y(), 0.f);

        EXPECT_EQ(centerGripOffset(osg::BoundingBox()), osg::Vec3f());
    }

    TEST(JediwindSaberStyleTest, aChosenStyleAppliesToSingleBladesOnly)
    {
        using Jediwind::Combat::SaberStyle;
        using Jediwind::Combat::chosenSaberStyle;
        EXPECT_EQ(chosenSaberStyle(SaberStyle::Medium, SaberStyle::Fast), SaberStyle::Fast);
        EXPECT_EQ(chosenSaberStyle(SaberStyle::Fast, SaberStyle::Strong), SaberStyle::Strong);
        EXPECT_EQ(chosenSaberStyle(SaberStyle::Medium, SaberStyle::None), SaberStyle::Medium);
        EXPECT_EQ(chosenSaberStyle(SaberStyle::Staff, SaberStyle::Fast), SaberStyle::Staff);
        EXPECT_EQ(chosenSaberStyle(SaberStyle::None, SaberStyle::Strong), SaberStyle::None);
        EXPECT_EQ(chosenSaberStyle(SaberStyle::Medium, SaberStyle::Staff), SaberStyle::Medium);
    }

    TEST(JediwindSaberStyleTest, theStyleKeyCyclesFastMediumStrong)
    {
        using Jediwind::Combat::SaberStyle;
        using Jediwind::Combat::nextSaberStyle;
        EXPECT_EQ(nextSaberStyle(SaberStyle::Fast), SaberStyle::Medium);
        EXPECT_EQ(nextSaberStyle(SaberStyle::Medium), SaberStyle::Strong);
        EXPECT_EQ(nextSaberStyle(SaberStyle::Strong), SaberStyle::Fast);
        EXPECT_EQ(nextSaberStyle(SaberStyle::Staff), SaberStyle::Medium);
    }

    TEST(JediwindSaberStyleTest, styleNamesRoundTrip)
    {
        using namespace Jediwind::Combat;
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            EXPECT_EQ(saberStyleFromName(saberStyleName(style)), style);
        EXPECT_EQ(saberStyleFromName("purple"), SaberStyle::None);
        EXPECT_EQ(saberStyleName(SaberStyle::None), "none");
    }

    TEST(JediwindSaberStyle, npcsPickAStyleFromTheirStats)
    {
        using Jediwind::Combat::aiSaberStyle;
        using Jediwind::Combat::SaberStyle;
        EXPECT_EQ(aiSaberStyle(SaberStyle::Medium, 70.f, 50.f), SaberStyle::Strong);
        EXPECT_EQ(aiSaberStyle(SaberStyle::Medium, 40.f, 60.f), SaberStyle::Fast);
        EXPECT_EQ(aiSaberStyle(SaberStyle::Fast, 50.f, 55.f), SaberStyle::Fast); // no clear lead: the weapon's
        EXPECT_EQ(aiSaberStyle(SaberStyle::Strong, 40.f, 40.f), SaberStyle::Strong);
        EXPECT_EQ(aiSaberStyle(SaberStyle::Staff, 90.f, 20.f), SaberStyle::Staff);
        EXPECT_EQ(aiSaberStyle(SaberStyle::None, 90.f, 20.f), SaberStyle::None);
    }
}
