// Direction combos and double-tap dodges: files/data/scripts/jediwind/comborules.lua,
// run in a plain Lua state (the module uses no game API).

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    class JediwindCombos : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/comborules.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["cr"] = mLua.script(text.str(), "comborules.lua");
            // feed(direction, time): one frame of input; frames in between are neutral.
            mLua.script(R"(
                t = cr.newTracker()
                function tap(direction, time)
                    cr.feed(t, direction, time, 1.0)
                    cr.feed(t, nil, time + 0.05, 1.0)
                end
            )");
        }

        template <class T>
        T eval(const std::string& expression)
        {
            return mLua.script("return " + expression).get<T>();
        }

        sol::state mLua;
    };

    TEST_F(JediwindCombos, directionOfAnInput)
    {
        EXPECT_EQ(eval<std::string>("cr.direction(0, 1)"), "forward");
        EXPECT_EQ(eval<std::string>("cr.direction(0, -1)"), "back");
        EXPECT_EQ(eval<std::string>("cr.direction(-1, 0.3)"), "left");
        EXPECT_EQ(eval<std::string>("cr.direction(0.8, 0.2)"), "right");
        EXPECT_TRUE(eval<bool>("cr.direction(0.2, 0.3) == nil")); // inside the dead zone
    }

    TEST_F(JediwindCombos, holdingADirectionIsOneTap)
    {
        mLua.script("cr.feed(t, 'left', 0, 1) cr.feed(t, 'left', 0.1, 1) cr.feed(t, 'left', 0.2, 1)");
        EXPECT_EQ(eval<int>("#t.taps"), 1);
        // Changing direction without letting go is a new tap (a wiggle).
        mLua.script("cr.feed(t, 'right', 0.3, 1)");
        EXPECT_EQ(eval<int>("#t.taps"), 2);
    }

    TEST_F(JediwindCombos, eachComboMakesItsMove)
    {
        mLua.script("cr.clear(t) tap('forward', 3) tap('forward', 3.2)");
        EXPECT_EQ(eval<std::string>("cr.match(t, 3.3, 0.9, 'fast')"), "lunge");
        EXPECT_TRUE(eval<bool>("cr.match(t, 3.3, 0.9, 'staff') == nil")); // no staff lunge
        mLua.script("cr.clear(t) tap('back', 4) tap('back', 4.2)");
        EXPECT_EQ(eval<std::string>("cr.match(t, 4.3, 0.9, 'medium')"), "backstab");
    }

    TEST_F(JediwindCombos, sideToSideIsPlainSwingsNotAKata)
    {
        mLua.script("tap('left', 0) tap('right', 0.2) tap('left', 0.4)");
        EXPECT_TRUE(eval<bool>("cr.match(t, 0.5, 0.9, 'medium') == nil"));
        mLua.script("cr.clear(t) tap('right', 1) tap('left', 1.2) tap('right', 1.4)");
        EXPECT_TRUE(eval<bool>("cr.match(t, 1.5, 0.9, 'fast') == nil"));
    }

    TEST_F(JediwindCombos, backAndForwardIsPlainSwingsNotASpin)
    {
        mLua.script("tap('back', 0) tap('forward', 0.2)");
        for (const std::string style : { "fast", "medium", "strong", "staff", "dual" })
            EXPECT_TRUE(eval<bool>("cr.match(t, 0.3, 0.9, '" + style + "') == nil")) << style;
    }

    TEST_F(JediwindCombos, tooSlowOrWrongOrderIsNoCombo)
    {
        mLua.script("tap('forward', 0) tap('forward', 1.0)");
        EXPECT_TRUE(eval<bool>("cr.match(t, 1.1, 0.9, 'medium') == nil")); // 1.0 s from first to last
        mLua.script("cr.clear(t) tap('forward', 2) tap('back', 2.2)");
        EXPECT_TRUE(eval<bool>("cr.match(t, 2.3, 0.9, 'medium') == nil"));
        mLua.script("cr.clear(t) tap('left', 3)");
        EXPECT_TRUE(eval<bool>("cr.match(t, 3.1, 0.9, 'medium') == nil"));
    }

    TEST_F(JediwindCombos, doubleTapDodges)
    {
        mLua.script("tap('left', 0) tap('left', 0.2)");
        EXPECT_EQ(eval<std::string>("cr.doubleTap(t, 0.3)"), "left");
        mLua.script("cr.clear(t) tap('back', 1) tap('back', 1.5)");
        EXPECT_TRUE(eval<bool>("cr.doubleTap(t, 0.3) == nil")); // too slow
        mLua.script("cr.clear(t) tap('left', 2) tap('right', 2.1)");
        EXPECT_TRUE(eval<bool>("cr.doubleTap(t, 0.3) == nil")); // two directions
    }

    TEST_F(JediwindCombos, oldTapsAreForgotten)
    {
        mLua.script("tap('left', 0) tap('right', 0.1) cr.feed(t, nil, 5, 1.0)");
        EXPECT_EQ(eval<int>("#t.taps"), 0);
    }
}
