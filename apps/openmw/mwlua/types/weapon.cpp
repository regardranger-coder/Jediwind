#include "types.hpp"

#include "usertypeutil.hpp"

#include <components/esm3/loadweap.hpp>
#include <components/lua/luastate.hpp>
#include <components/lua/util.hpp>
#include <components/misc/finitevalues.hpp>
#include <components/misc/resourcehelpers.hpp>

namespace sol
{
    template <>
    struct is_automagical<ESM::Weapon> : std::false_type
    {
    };
}

namespace MWLua
{
    namespace
    {
        template <class T>
        void addFlag(sol::usertype<T>& type, std::string_view key, int flag)
        {
            const auto getter = [=](const T& rec) -> bool {
                return (Types::RecordType<T>::asRecord(rec).mData.mFlags & flag) != 0;
            };
            if constexpr (Types::RecordType<T>::isMutable)
                type[key] = sol::property(getter, [=](T& rec, bool value) {
                    ESM::Weapon& weapon = rec.find();
                    if (value)
                        weapon.mData.mFlags |= flag;
                    else
                        weapon.mData.mFlags &= ~flag;
                });
            else
                type[key] = sol::readonly_property(getter);
        }

        template <class T>
        void addDamage(sol::usertype<T>& type, std::string_view key,
            std::array<unsigned char, 2> ESM::Weapon::WPDTstruct::*range, std::size_t end)
        {
            const auto getter = [=](const T& rec) -> int {
                return (Types::RecordType<T>::asRecord(rec).mData.*range)[end];
            };
            if constexpr (Types::RecordType<T>::isMutable)
                type[key] = sol::property(
                    getter, [=](T& rec, unsigned char value) { (rec.find().mData.*range)[end] = value; });
            else
                type[key] = sol::readonly_property(getter);
        }

        template <class T>
        void addUserType(sol::state_view& lua, std::string_view name)
        {
            sol::usertype<T> record = lua.new_usertype<T>(name);

            record[sol::meta_function::to_string]
                = [](const T& rec) -> std::string { return "ESM3_Weapon[" + rec.mId.toDebugString() + "]"; };
            record["id"] = sol::readonly_property([](const T& rec) -> ESM::RefId { return rec.mId; });

            Types::addProperty(record, "name", &ESM::Weapon::mName);
            Types::addModelProperty(record);
            Types::addIconProperty(record);
            Types::addProperty(record, "enchant", &ESM::Weapon::mEnchant);
            Types::addProperty(record, "mwscript", &ESM::Weapon::mScript);
            addFlag(record, "isMagical", ESM::Weapon::Magical);
            addFlag(record, "isSilver", ESM::Weapon::Silver);
            Types::addProperty(record, "weight", &ESM::Weapon::mData, &ESM::Weapon::WPDTstruct::mWeight);
            Types::addProperty(record, "value", &ESM::Weapon::mData, &ESM::Weapon::WPDTstruct::mValue);
            if constexpr (Types::RecordType<T>::isMutable)
                record["type"] = sol::property([](const T& rec) -> int { return rec.find().mData.mType; },
                    [](T& rec, int value) {
                        if (value < 0 || value > ESM::Weapon::Last)
                            throw std::runtime_error("Invalid Weapon Type provided: " + std::to_string(value));
                        rec.find().mData.mType = static_cast<int16_t>(value);
                    });
            else
                record["type"] = sol::readonly_property([](const T& rec) -> int { return rec.mData.mType; });
            Types::addProperty(record, "health", &ESM::Weapon::mData, &ESM::Weapon::WPDTstruct::mHealth);
            Types::addProperty(record, "speed", &ESM::Weapon::mData, &ESM::Weapon::WPDTstruct::mSpeed);
            Types::addProperty(record, "reach", &ESM::Weapon::mData, &ESM::Weapon::WPDTstruct::mReach);
            const auto capacity = [](const T& rec) -> float {
                return Types::RecordType<T>::asRecord(rec).mData.mEnchant * 0.1f;
            };
            if constexpr (Types::RecordType<T>::isMutable)
                record["enchantCapacity"] = sol::property(capacity, [](T& rec, Misc::FiniteFloat value) {
                    rec.find().mData.mEnchant = static_cast<uint16_t>(std::round(static_cast<float>(value) * 10));
                });
            else
                record["enchantCapacity"] = sol::readonly_property(capacity);
            addDamage(record, "chopMinDamage", &ESM::Weapon::WPDTstruct::mChop, 0);
            addDamage(record, "chopMaxDamage", &ESM::Weapon::WPDTstruct::mChop, 1);
            addDamage(record, "slashMinDamage", &ESM::Weapon::WPDTstruct::mSlash, 0);
            addDamage(record, "slashMaxDamage", &ESM::Weapon::WPDTstruct::mSlash, 1);
            addDamage(record, "thrustMinDamage", &ESM::Weapon::WPDTstruct::mThrust, 0);
            addDamage(record, "thrustMaxDamage", &ESM::Weapon::WPDTstruct::mThrust, 1);
        }
    }

    // Populates a weapon struct from a Lua table.
    ESM::Weapon tableToWeapon(const sol::table& rec)
    {
        auto weapon = Types::initFromTemplate<ESM::Weapon>(rec);

        if (rec["name"] != sol::nil)
            weapon.mName = rec["name"];
        if (rec["model"] != sol::nil)
            weapon.mModel = Misc::ResourceHelpers::meshPathForESM3(rec["model"].get<std::string_view>());
        if (rec["icon"] != sol::nil)
            weapon.mIcon = rec["icon"];
        if (rec["enchant"] != sol::nil)
        {
            std::string_view enchantId = rec["enchant"].get<std::string_view>();
            weapon.mEnchant = ESM::RefId::deserializeText(enchantId);
        }
        if (rec["mwscript"] != sol::nil)
        {
            std::string_view scriptId = rec["mwscript"].get<std::string_view>();
            weapon.mScript = ESM::RefId::deserializeText(scriptId);
        }
        if (auto isMagical = rec["isMagical"]; isMagical != sol::nil)
        {
            if (isMagical)
                weapon.mData.mFlags |= ESM::Weapon::Magical;
            else
                weapon.mData.mFlags &= ~ESM::Weapon::Magical;
        }
        if (auto isSilver = rec["isSilver"]; isSilver != sol::nil)
        {
            if (isSilver)
                weapon.mData.mFlags |= ESM::Weapon::Silver;
            else
                weapon.mData.mFlags &= ~ESM::Weapon::Silver;
        }

        if (rec["type"] != sol::nil)
        {
            int weaponType = rec["type"].get<int>();
            if (weaponType >= 0 && weaponType <= ESM::Weapon::Last)
                weapon.mData.mType = static_cast<int16_t>(weaponType);
            else
                throw std::runtime_error("Invalid Weapon Type provided: " + std::to_string(weaponType));
        }
        if (rec["weight"] != sol::nil)
            weapon.mData.mWeight = rec["weight"].get<Misc::FiniteFloat>();
        if (rec["value"] != sol::nil)
            weapon.mData.mValue = rec["value"];
        if (rec["health"] != sol::nil)
            weapon.mData.mHealth = rec["health"];
        if (rec["speed"] != sol::nil)
            weapon.mData.mSpeed = rec["speed"].get<Misc::FiniteFloat>();
        if (rec["reach"] != sol::nil)
            weapon.mData.mReach = rec["reach"].get<Misc::FiniteFloat>();
        if (rec["enchantCapacity"] != sol::nil)
            weapon.mData.mEnchant = static_cast<uint16_t>(std::round(rec["enchantCapacity"].get<float>() * 10));
        if (rec["chopMinDamage"] != sol::nil)
            weapon.mData.mChop[0] = rec["chopMinDamage"];
        if (rec["chopMaxDamage"] != sol::nil)
            weapon.mData.mChop[1] = rec["chopMaxDamage"];
        if (rec["slashMinDamage"] != sol::nil)
            weapon.mData.mSlash[0] = rec["slashMinDamage"];
        if (rec["slashMaxDamage"] != sol::nil)
            weapon.mData.mSlash[1] = rec["slashMaxDamage"];
        if (rec["thrustMinDamage"] != sol::nil)
            weapon.mData.mThrust[0] = rec["thrustMinDamage"];
        if (rec["thrustMaxDamage"] != sol::nil)
            weapon.mData.mThrust[1] = rec["thrustMaxDamage"];

        return weapon;
    }

    void addMutableWeaponType(sol::state_view& lua)
    {
        addUserType<MutableRecord<ESM::Weapon>>(lua, "ESM3_MutableWeapon");
    }

    void addWeaponBindings(sol::table weapon, const Context& context)
    {
        sol::state_view lua = context.sol();
        weapon["TYPE"] = LuaUtil::makeStrictReadOnly(LuaUtil::tableFromPairs<std::string_view, int>(lua,
            {
                { "ShortBladeOneHand", ESM::Weapon::ShortBladeOneHand },
                { "LongBladeOneHand", ESM::Weapon::LongBladeOneHand },
                { "LongBladeTwoHand", ESM::Weapon::LongBladeTwoHand },
                { "BluntOneHand", ESM::Weapon::BluntOneHand },
                { "BluntTwoClose", ESM::Weapon::BluntTwoClose },
                { "BluntTwoWide", ESM::Weapon::BluntTwoWide },
                { "SpearTwoWide", ESM::Weapon::SpearTwoWide },
                { "AxeOneHand", ESM::Weapon::AxeOneHand },
                { "AxeTwoHand", ESM::Weapon::AxeTwoHand },
                { "MarksmanBow", ESM::Weapon::MarksmanBow },
                { "MarksmanCrossbow", ESM::Weapon::MarksmanCrossbow },
                { "MarksmanThrown", ESM::Weapon::MarksmanThrown },
                { "Arrow", ESM::Weapon::Arrow },
                { "Bolt", ESM::Weapon::Bolt },
            }));

        addRecordFunctionBinding<ESM::Weapon>(weapon, context);
        weapon["createRecordDraft"] = tableToWeapon;

        addUserType<ESM::Weapon>(lua, "ESM3_Weapon");
    }
}
