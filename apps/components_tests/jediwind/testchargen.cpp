// Jediwind's classes and birthsign (components/jediwind/rpg/chargen.hpp).

#include <components/esm/attr.hpp>
#include <components/esm3/loadmgef.hpp>
#include <components/esm3/loadskil.hpp>
#include <components/jediwind/rpg/chargen.hpp>

#include <set>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Rpg;

    std::set<int> skillsOf(const ESM::Class& record, bool major)
    {
        std::set<int> skills;
        for (int i = 0; i < 5; ++i)
            skills.insert(record.mData.getSkill(i, major));
        return skills;
    }

    TEST(JediwindChargen, twoPlayableClassesWithTenDifferentSkillsEach)
    {
        const std::vector<ESM::Class> all = classes();
        ASSERT_EQ(all.size(), 2u);
        EXPECT_EQ(all[0].mId, ESM::RefId::stringRefId(sForceUserClass));
        EXPECT_EQ(all[1].mId, ESM::RefId::stringRefId(sDuelistClass));
        for (const ESM::Class& record : all)
        {
            EXPECT_FALSE(record.mName.empty());
            EXPECT_FALSE(record.mDescription.empty());
            EXPECT_EQ(record.mData.mIsPlayable, 1);
            EXPECT_NE(record.mData.mAttribute[0], record.mData.mAttribute[1]);
            for (int a : record.mData.mAttribute)
            {
                EXPECT_GE(a, 0);
                EXPECT_LT(a, ESM::Attribute::Length);
            }
            std::set<int> skills = skillsOf(record, true);
            const std::set<int> minor = skillsOf(record, false);
            EXPECT_EQ(skills.size(), 5u) << record.mName;
            EXPECT_EQ(minor.size(), 5u) << record.mName;
            skills.insert(minor.begin(), minor.end());
            EXPECT_EQ(skills.size(), 10u) << record.mName;
            for (int s : skills)
            {
                EXPECT_GE(s, 0);
                EXPECT_LT(s, ESM::Skill::Length);
            }
        }
    }

    TEST(JediwindChargen, theClassesLeadWithWhatAJediUses)
    {
        const std::vector<ESM::Class> all = classes();
        const int mysticism = ESM::Skill::refIdToIndex(ESM::Skill::Mysticism);
        const int longBlade = ESM::Skill::refIdToIndex(ESM::Skill::LongBlade);
        const int acrobatics = ESM::Skill::refIdToIndex(ESM::Skill::Acrobatics);
        // The Force User: magic, Willpower, Mysticism the first major skill.
        EXPECT_EQ(all[0].mData.mSpecialization, ESM::Class::Magic);
        EXPECT_EQ(all[0].mData.mAttribute[0], ESM::Attribute::refIdToIndex(ESM::Attribute::Willpower));
        EXPECT_EQ(all[0].mData.getSkill(0, true), mysticism);
        // The Duelist: combat, Agility, the saber's skill first; the Force is a minor skill.
        EXPECT_EQ(all[1].mData.mSpecialization, ESM::Class::Combat);
        EXPECT_EQ(all[1].mData.mAttribute[0], ESM::Attribute::refIdToIndex(ESM::Attribute::Agility));
        EXPECT_EQ(all[1].mData.getSkill(0, true), longBlade);
        EXPECT_TRUE(skillsOf(all[1], false).contains(mysticism));
        // Both: the saber and the flips are major skills.
        for (const ESM::Class& record : all)
        {
            EXPECT_TRUE(skillsOf(record, true).contains(longBlade)) << record.mName;
            EXPECT_TRUE(skillsOf(record, true).contains(acrobatics)) << record.mName;
        }
    }

    TEST(JediwindChargen, theBalanceGivesItsAbility)
    {
        const ESM::BirthSign sign = balanceSign();
        EXPECT_EQ(sign.mId, ESM::RefId::stringRefId(sBalanceSign));
        EXPECT_EQ(sign.mName, "The Balance");
        EXPECT_FALSE(sign.mDescription.empty());
        EXPECT_FALSE(sign.mTexture.empty());
        ASSERT_EQ(sign.mPowers.mList.size(), 1u);
        const ESM::Spell ability = balanceAbility();
        EXPECT_EQ(sign.mPowers.mList[0], ability.mId);
        EXPECT_EQ(ability.mData.mType, ESM::Spell::ST_Ability);
        ASSERT_EQ(ability.mEffects.mList.size(), 3u);
        for (std::size_t i = 0; i < ability.mEffects.mList.size(); ++i)
        {
            const ESM::IndexedENAMstruct& effect = ability.mEffects.mList[i];
            EXPECT_EQ(effect.mIndex, i);
            EXPECT_EQ(effect.mData.mRange, 0);
            EXPECT_GT(effect.mData.mMagnMin, 0);
            EXPECT_EQ(effect.mData.mMagnMin, effect.mData.mMagnMax);
            // A fortified attribute names an attribute, a fortified skill a skill.
            const bool attribute = effect.mData.mEffectID == ESM::MagicEffect::FortifyAttribute;
            EXPECT_TRUE(attribute || effect.mData.mEffectID == ESM::MagicEffect::FortifySkill);
            EXPECT_EQ(effect.mData.mAttribute.empty(), !attribute);
            EXPECT_EQ(effect.mData.mSkill.empty(), attribute);
        }
        EXPECT_FLOAT_EQ(sBalanceDeedFactor, 1.5f);
    }
}
