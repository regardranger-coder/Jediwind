#include "chargen.hpp"

#include <components/esm/attr.hpp>
#include <components/esm3/loadmgef.hpp>
#include <components/esm3/loadskil.hpp>

#include <array>

namespace Jediwind::Rpg
{
    namespace
    {
        int skill(const ESM::RefId& id)
        {
            return ESM::Skill::refIdToIndex(id);
        }

        int attribute(const ESM::RefId& id)
        {
            return ESM::Attribute::refIdToIndex(id);
        }

        ESM::Class makeClass(std::string_view id, std::string_view name, std::string_view description,
            ESM::Class::Specialization specialization, const std::array<ESM::RefId, 2>& attributes,
            const std::array<ESM::RefId, 5>& major, const std::array<ESM::RefId, 5>& minor)
        {
            ESM::Class record;
            record.blank();
            record.mId = ESM::RefId::stringRefId(id);
            record.mName = name;
            record.mDescription = description;
            record.mData.mSpecialization = specialization;
            record.mData.mIsPlayable = 1;
            for (std::size_t i = 0; i < 2; ++i)
                record.mData.mAttribute[i] = attribute(attributes[i]);
            for (int i = 0; i < 5; ++i)
            {
                record.mData.getSkill(i, true) = skill(major[i]);
                record.mData.getSkill(i, false) = skill(minor[i]);
            }
            return record;
        }

        ESM::IndexedENAMstruct fortify(std::uint32_t index, const ESM::RefId& effect, const ESM::RefId& skillId,
            const ESM::RefId& attributeId, int magnitude)
        {
            ESM::IndexedENAMstruct entry;
            entry.mIndex = index;
            entry.mData.mEffectID = effect;
            entry.mData.mSkill = skillId;
            entry.mData.mAttribute = attributeId;
            entry.mData.mRange = 0; // self
            entry.mData.mArea = 0;
            entry.mData.mDuration = 0;
            entry.mData.mMagnMin = magnitude;
            entry.mData.mMagnMax = magnitude;
            return entry;
        }
    }

    std::vector<ESM::Class> classes()
    {
        std::vector<ESM::Class> result;
        // The Force first. Mysticism sets the Force powers' levels and, with Willpower, the
        // Force pool; the saber is a long blade; flips and aerials need Acrobatics.
        result.push_back(makeClass(sForceUserClass, "Force User",
            "Force Users put the Force before the blade. A deep well of it and a sure command of its powers "
            "let them throw enemies down, hold them fast or mend themselves, with a lightsaber in hand for "
            "whoever still stands. They wear no armor, and trust to the Force and their feet instead.",
            ESM::Class::Magic, { ESM::Attribute::Willpower, ESM::Attribute::Agility },
            { ESM::Skill::Mysticism, ESM::Skill::LongBlade, ESM::Skill::Acrobatics, ESM::Skill::Unarmored,
                ESM::Skill::Restoration },
            { ESM::Skill::Athletics, ESM::Skill::Spear, ESM::Skill::Marksman, ESM::Skill::Alteration,
                ESM::Skill::HandToHand }));
        // The blade first. Weapon skill, Agility and Strength set swing speed, parries and
        // saber locks; a saber staff is a spear; kicks are Hand-to-hand.
        result.push_back(makeClass(sDuelistClass, "Duelist",
            "Duelists live by the lightsaber. Quick hands and long practice make their swings fast, their "
            "parries sure and their locks hard to break; they flip, roll and kick their way around an enemy's "
            "guard, and know enough of the Force to push one off its feet.",
            ESM::Class::Combat, { ESM::Attribute::Agility, ESM::Attribute::Strength },
            { ESM::Skill::LongBlade, ESM::Skill::Spear, ESM::Skill::Acrobatics, ESM::Skill::Athletics,
                ESM::Skill::HandToHand },
            { ESM::Skill::Mysticism, ESM::Skill::ShortBlade, ESM::Skill::Block, ESM::Skill::LightArmor,
                ESM::Skill::Marksman }));
        return result;
    }

    ESM::Spell balanceAbility()
    {
        ESM::Spell spell;
        spell.blank();
        spell.mId = ESM::RefId::stringRefId(sBalanceAbility);
        spell.mName = "Poise of the Balance";
        spell.mData.mType = ESM::Spell::ST_Ability;
        spell.mData.mCost = 0;
        spell.mData.mFlags = 0;
        spell.mEffects.mList.push_back(
            fortify(0, ESM::MagicEffect::FortifyAttribute, ESM::RefId(), ESM::Attribute::Willpower, 15));
        spell.mEffects.mList.push_back(
            fortify(1, ESM::MagicEffect::FortifyAttribute, ESM::RefId(), ESM::Attribute::Agility, 10));
        spell.mEffects.mList.push_back(
            fortify(2, ESM::MagicEffect::FortifySkill, ESM::Skill::Mysticism, ESM::RefId(), 10));
        return spell;
    }

    ESM::BirthSign balanceSign()
    {
        ESM::BirthSign sign;
        sign.blank();
        sign.mId = ESM::RefId::stringRefId(sBalanceSign);
        sign.mName = "The Balance";
        sign.mDescription
            = "Those born under the Balance feel the Force keenly, and the Force feels them: their will is "
              "stronger and their hands surer, and every deed of theirs, kind or cruel, weighs half as much "
              "again on the light side or the dark.";
        sign.mTexture = "jediwind\\birthsign_balance.png";
        sign.mPowers.mList.push_back(ESM::RefId::stringRefId(sBalanceAbility));
        return sign;
    }
}
