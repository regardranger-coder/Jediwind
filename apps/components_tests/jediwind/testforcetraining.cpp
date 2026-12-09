// Force training: files/data/scripts/jediwind/forcetrainrules.lua, run in a
// plain Lua state (the module uses no game API).

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    class JediwindForceTraining : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/forcetrainrules.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["ft"] = mLua.script(text.str(), "forcetrainrules.lua");
        }

        template <class T>
        T eval(const std::string& expression)
        {
            return mLua.script("return " + expression).get<T>();
        }

        sol::state mLua;
    };

    TEST_F(JediwindForceTraining, teachesThePowersNotKnownFromTheStart)
    {
        EXPECT_EQ(eval<int>("#ft.powers"), 7);
        for (const char* power : { "mindtrick", "protect", "absorb", "grip", "lightning", "drain", "rage" })
            EXPECT_TRUE(eval<bool>(std::string("ft.find('") + power + "') ~= nil")) << power;
        for (const char* power : { "push", "pull", "jump", "heal", "speed", "sense", "saberthrow" })
            EXPECT_TRUE(eval<bool>(std::string("ft.find('") + power + "') == nil")) << power;
        EXPECT_EQ(eval<std::string>("ft.find('grip').side"), "dark");
        EXPECT_EQ(eval<std::string>("ft.find('absorb').side"), "light");
    }

    TEST_F(JediwindForceTraining, priceGrowsWithTheLevel)
    {
        EXPECT_EQ(eval<int>("ft.price(1)"), 275);
        EXPECT_EQ(eval<int>("ft.price(10)"), 500);
        EXPECT_EQ(eval<int>("ft.price(0)"), 275); // at least level 1
        EXPECT_EQ(eval<int>("ft.price(nil)"), 275);
    }

    TEST_F(JediwindForceTraining, rowStates)
    {
        EXPECT_EQ(eval<std::string>("ft.state('grip', { grip = true }, 1, 0, 300)"), "taught");
        EXPECT_EQ(eval<std::string>("ft.state('grip', {}, 1, 0, 300)"), "known"); // from Mysticism
        EXPECT_EQ(eval<std::string>("ft.state('grip', {}, 0, 299, 300)"), "gold");
        EXPECT_EQ(eval<std::string>("ft.state('grip', {}, 0, 300, 300)"), "learn");
        EXPECT_EQ(eval<std::string>("ft.state('grip', nil, nil, nil, 300)"), "gold");
    }

    TEST_F(JediwindForceTraining, savedSetIsCleaned)
    {
        mLua.script("t = ft.clean({ grip = true, push = true, rage = false, nonsense = true, lightning = 'yes' })");
        EXPECT_TRUE(eval<bool>("t.grip == true"));
        EXPECT_TRUE(eval<bool>("t.push == nil")); // not a trainer's to teach
        EXPECT_TRUE(eval<bool>("t.rage == nil"));
        EXPECT_TRUE(eval<bool>("t.nonsense == nil"));
        EXPECT_TRUE(eval<bool>("t.lightning == nil"));
        EXPECT_TRUE(eval<bool>("next(ft.clean(nil)) == nil"));
        EXPECT_TRUE(eval<bool>("next(ft.clean('x')) == nil"));
    }
}
