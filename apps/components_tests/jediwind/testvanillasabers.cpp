// The sabers that stand in for Morrowind's melee weapons:
// files/data/scripts/jediwind/vanillasabers.lua, run in a plain Lua state (the
// module uses no game API). Its model paths are checked against the engine's
// reader; with JEDIWIND_MW_DATA set, its ids against Morrowind's own weapons.

#include <components/jediwind/saber/saberloader.hpp>
#include <components/misc/strings/lower.hpp>

#include <osg/Node>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    using namespace Jediwind::Saber;

    class JediwindVanillaSabers : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            mLua["v"] = load("vanillasabers.lua");
        }

        sol::object load(const std::string& name)
        {
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind" / name;
            std::ifstream file(path, std::ios::binary);
            EXPECT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            return mLua.script(text.str(), name);
        }

        template <class T>
        T eval(const std::string& expression)
        {
            return mLua.script("return " + expression).get<T>();
        }

        sol::state mLua;
    };

    /// Weapon ids (lower case) and types in a Morrowind content file.
    std::map<std::string, int> readWeapons(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        const auto u32 = [&](std::size_t at) {
            std::uint32_t value = 0;
            std::memcpy(&value, bytes.data() + at, 4);
            return static_cast<std::size_t>(value);
        };
        std::map<std::string, int> result;
        for (std::size_t record = 0; record + 16 <= bytes.size();)
        {
            const std::size_t end = record + 16 + u32(record + 4);
            if (std::memcmp(bytes.data() + record, "WEAP", 4) == 0)
            {
                std::string id;
                int type = -1;
                for (std::size_t sub = record + 16; sub + 8 <= end; sub += 8 + u32(sub + 4))
                {
                    if (std::memcmp(bytes.data() + sub, "NAME", 4) == 0)
                        id = std::string(bytes.data() + sub + 8, u32(sub + 4)).c_str();
                    else if (std::memcmp(bytes.data() + sub, "WPDT", 4) == 0)
                        type = static_cast<unsigned char>(bytes[sub + 8 + 8]);
                }
                result[Misc::StringUtils::lowerCase(id)] = type;
            }
            record = end;
        }
        return result;
    }

    TEST_F(JediwindVanillaSabers, modelPathsAreOnesTheEngineReads)
    {
        int count = 0;
        std::map<std::string, int> classes;
        std::set<std::string> hilts;
        for (const char* list : { "weapons", "standIns" })
            for (const auto& [key, value] : mLua["v"][list].get<sol::table>())
            {
                const std::string id = key.as<std::string>();
                const sol::table entry = value.as<sol::table>();
                const std::string path = mLua["v"]["model"](entry).get<std::string>();
                EXPECT_EQ(id, Misc::StringUtils::lowerCase(id));
                EXPECT_FALSE(entry[1].get<std::string>().empty()) << id;
                const auto name = parseSaberModelPath(path);
                ASSERT_TRUE(name) << path;
                EXPECT_EQ(name->mSaber, entry[2].get<std::string>()) << path;
                EXPECT_EQ(bladeFormName(name->mForm), entry[4].get<std::string>()) << path;
                EXPECT_TRUE(isEverydaySaberModel(path)) << path;
                const std::string icon = mLua["v"]["iconColour"](entry[3]).get<std::string>();
                for (const char* kind : { "single_", "staff_" })
                    EXPECT_TRUE(std::filesystem::exists(std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR)
                        / "files/data/icons/jediwind/sabers" / (kind + icon + ".png")))
                        << path << " " << icon;
                ++classes[entry[4].get<std::string>()];
                hilts.insert(name->mSaber);
                ++count;
            }
        EXPECT_GT(count, 400);
        EXPECT_GT(classes["heavy"], 100);
        EXPECT_GT(classes["light"], 100);
        EXPECT_GT(classes["mixed"], 100);
        EXPECT_GT(hilts.size(), 150u);
    }

    TEST_F(JediwindVanillaSabers, questWeaponsStayAndOnlyTheyHaveStandIns)
    {
        EXPECT_TRUE(eval<bool>(R"((function()
            for id in pairs(v.kept) do if v.weapons[id] then return false end end
            for id in pairs(v.standIns) do if not v.kept[id] then return false end end
            for _, id in pairs(v.copies) do if not v.weapons[id] then return false end end
            return true
        end)())"));
        for (const char* id : { "keening", "sunder", "longsword_umbra_unique", "claymore_chrysamere_unique",
                 "daedric_crescent_unique", "miner\\'s pick", "ebony wizard\\'s staff" })
            EXPECT_TRUE(eval<bool>(std::string("v.kept['") + id + "'] == true and v.weapons['" + id + "'] == nil")) << id;
    }

    TEST_F(JediwindVanillaSabers, bladeClassesShiftTheNumbers)
    {
        mLua.script(R"(
            local source = { type = 1, weight = 20, speed = 1.35, chopMinDamage = 2, chopMaxDamage = 14, slashMinDamage = 1,
                slashMaxDamage = 250, thrustMinDamage = 4, thrustMaxDamage = 16 }
            heavy = v.fields({ 'H', 'saber_x', 'red.unstable', 'heavy' }, source)
            light = v.fields({ 'L', 'saber_x', '2ee68a', 'light' }, source)
            mixed = v.fields({ 'M', 'saber_x', 'void', 'mixed' }, source))");
        EXPECT_GT(eval<int>("heavy.chopMaxDamage"), eval<int>("mixed.chopMaxDamage"));
        EXPECT_GT(eval<int>("mixed.chopMaxDamage"), eval<int>("light.chopMaxDamage"));
        EXPECT_LT(eval<double>("heavy.speed"), eval<double>("mixed.speed"));
        EXPECT_LT(eval<double>("mixed.speed"), eval<double>("light.speed"));
        EXPECT_EQ(eval<int>("heavy.slashMaxDamage"), 255); // a byte in the record
        EXPECT_EQ(eval<std::string>("heavy.model"), "meshes/jediwind/sabers/saber_x.red.heavy.unstable.jwsaber");
        EXPECT_EQ(eval<std::string>("light.icon"), "icons/jediwind/sabers/single_green.png");
        EXPECT_EQ(eval<std::string>("mixed.icon"), "icons/jediwind/sabers/single_void.png");
    }

    TEST_F(JediwindVanillaSabers, theBenchLeavesThemSealed)
    {
        mLua["c"] = load("crystalrules.lua");
        mLua.script("back, why = c.parseModel('meshes/jediwind/sabers/saber_anakin.red.heavy.unstable.jwsaber')");
        EXPECT_TRUE(eval<bool>("back == nil"));
        EXPECT_EQ(eval<std::string>("why"), "sealed");
    }

    TEST_F(JediwindVanillaSabers, everydaySabersAreToldFromAJedis)
    {
        EXPECT_TRUE(isEverydaySaberModel("jediwind\\sabers\\saber_anakin.blue.mixed.jwsaber"));
        EXPECT_FALSE(isEverydaySaberModel("meshes/jediwind/sabers/single_1.blue.jwsaber"));
        EXPECT_FALSE(isEverydaySaberModel("meshes/jediwind/sabers/single_1.blue.broad.jwsaber"));
        EXPECT_FALSE(isEverydaySaberModel("meshes/w/w_longsword_iron.nif"));
    }

    TEST(JediwindBladeClasses, heavyMixedAndLightLookApart)
    {
        const auto build = [](BladeForm form, std::string_view color, bool unstable = false) {
            BladeLook look = bladeLook(color, unstable);
            look.mForm = form;
            return buildBlade(40.f, look);
        };
        EXPECT_GT(bladeFormWidth(BladeForm::Heavy), bladeFormWidth(BladeForm::Light));
        EXPECT_GT(bladeFormWidth(BladeForm::Light), bladeFormWidth(BladeForm::Mixed));
        for (const BladeForm form : { BladeForm::Heavy, BladeForm::Light, BladeForm::Mixed })
        {
            EXPECT_EQ(bladeFormFromName(bladeFormName(form)), form);
            const osg::ref_ptr<osg::Node> blade = build(form, "green");
            // What the engine reads off a blade still holds: its length and its colour.
            EXPECT_NEAR(findBladeLength(*blade), 40.f * bladeFormLength(form), 1.f);
            EXPECT_EQ(findBladeColor(*blade), bladeColor("green"));
        }
        // A ragged edge only where a blade is unstable and the user's mod gives its frames.
        BladeLook look = bladeLook("red", true);
        look.mForm = BladeForm::Mixed;
        const unsigned int plain = buildBlade(40.f, look)->asGroup()->getNumChildren();
        look.mFray = { new osg::Texture2D, new osg::Texture2D };
        EXPECT_EQ(buildBlade(40.f, look)->asGroup()->getNumChildren(), plain + 1);
        look.mUnstable = false;
        EXPECT_EQ(buildBlade(40.f, look)->asGroup()->getNumChildren(), plain - 1);
    }

    TEST_F(JediwindVanillaSabers, everyMeleeWeaponOfMorrowindsIsAccountedFor)
    {
        const char* data = std::getenv("JEDIWIND_MW_DATA");
        if (data == nullptr)
            GTEST_SKIP() << "JEDIWIND_MW_DATA is not set";
        std::map<std::string, int> weapons;
        for (const char* file : { "Morrowind.esm", "Tribunal.esm", "Bloodmoon.esm" })
            weapons.merge(readWeapons(std::filesystem::path(data) / file));
        ASSERT_GT(weapons.size(), 300u);
        const sol::table sabers = mLua["v"]["weapons"];
        const sol::table kept = mLua["v"]["kept"];
        for (const auto& [id, type] : weapons)
        {
            const bool listed = sabers[id].valid() || kept[id].valid();
            EXPECT_EQ(listed, type >= 0 && type <= 8) << id; // bows, thrown weapons and ammunition are not
        }
        if (weapons.size() > 600) // Tribunal and Bloodmoon are there too
            for (const sol::table& table : { sabers, kept })
                for (const auto& [key, value] : table)
                    EXPECT_TRUE(weapons.contains(key.as<std::string>())) << key.as<std::string>();
    }
}
