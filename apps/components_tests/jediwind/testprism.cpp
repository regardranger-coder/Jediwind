// The Prismsaber's colours: files/data/scripts/jediwind/prismrules.lua, run in
// a plain Lua state (the module uses no game API).

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    class JediwindPrism : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/prismrules.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["prism"] = mLua.script(text.str(), "prismrules.lua");
        }

        template <class T>
        T eval(const std::string& expression)
        {
            return mLua.script("return " + expression).get<T>();
        }

        void expectRgb(const std::string& call, float r, float g, float b)
        {
            mLua.script("r, g, b = " + call);
            EXPECT_NEAR(eval<float>("r"), r, 1e-4f) << call;
            EXPECT_NEAR(eval<float>("g"), g, 1e-4f) << call;
            EXPECT_NEAR(eval<float>("b"), b, 1e-4f) << call;
        }

        sol::state mLua;
    };

    TEST_F(JediwindPrism, hueSaturationValue)
    {
        expectRgb("prism.hsv(0, 1, 1)", 1, 0, 0);
        expectRgb("prism.hsv(1 / 3, 1, 1)", 0, 1, 0);
        expectRgb("prism.hsv(2 / 3, 1, 1)", 0, 0, 1);
        expectRgb("prism.hsv(1, 1, 1)", 1, 0, 0); // the hue wraps
        expectRgb("prism.hsv(0.5, 0, 0.5)", 0.5f, 0.5f, 0.5f);
    }

    TEST_F(JediwindPrism, hexAndBack)
    {
        EXPECT_EQ(eval<std::string>("prism.hex(1, 0.5, 0)"), "ff8000");
        EXPECT_EQ(eval<std::string>("prism.hex(0.25, 0.8, 1)"), "40ccff");
        // Too dark to show: brightened to a quarter, the hue kept.
        EXPECT_EQ(eval<std::string>("prism.hex(0, 0, 0)"), "404040");
        EXPECT_EQ(eval<std::string>("prism.hex(0.1, 0, 0.05)"), "400020");
        expectRgb("prism.parse('FF8000')", 1, 128 / 255.f, 0);
        EXPECT_TRUE(eval<bool>("prism.parse('fff') == nil"));
        EXPECT_TRUE(eval<bool>("prism.parse('12345g') == nil"));
        EXPECT_TRUE(eval<bool>("prism.parse(nil) == nil"));
    }

    TEST_F(JediwindPrism, modelPaths)
    {
        EXPECT_EQ(eval<std::string>("prism.model('ABCDEF')"), "meshes/jediwind/sabers/single_4.abcdef.jwsaber");
        EXPECT_EQ(eval<std::string>("prism.colourOfModel('meshes/jediwind/sabers/single_4.40E0D0.jwsaber')"), "40e0d0");
        EXPECT_TRUE(eval<bool>("prism.colourOfModel('meshes/jediwind/sabers/single_1.green.jwsaber') == nil"));
        EXPECT_TRUE(eval<bool>("prism.colourOfModel('meshes/w/w_longsword.nif') == nil"));
    }

    TEST_F(JediwindPrism, voidBladesAndUnstableLightning)
    {
        EXPECT_EQ(eval<std::string>("prism.model('void')"), "meshes/jediwind/sabers/single_4.void.jwsaber");
        EXPECT_EQ(eval<std::string>("prism.model('FF8000', '40E0D0')"),
            "meshes/jediwind/sabers/single_4.ff8000.unstable-40e0d0.jwsaber");
        EXPECT_EQ(eval<std::string>("prism.colourOfModel('meshes/jediwind/sabers/single_4.VOID.jwsaber')"), "void");
        EXPECT_TRUE(eval<bool>("prism.arcOfModel('meshes/jediwind/sabers/single_4.void.jwsaber') == nil"));
        // Blade and lightning, back from a model path.
        mLua.script("b, a = prism.parseModel(prism.model('void', 'ffffff'))");
        EXPECT_EQ(eval<std::string>("b"), "void");
        EXPECT_EQ(eval<std::string>("a"), "ffffff");
        mLua.script("b, a = prism.parseModel(prism.model('ff8000', '40e0d0'))");
        EXPECT_EQ(eval<std::string>("b"), "ff8000");
        EXPECT_EQ(eval<std::string>("a"), "40e0d0");
        // The plain unstable saber (a named colour, red-orange lightning) is no Prismsaber.
        EXPECT_TRUE(eval<bool>("prism.parseModel('meshes/jediwind/sabers/single_1.red.unstable.jwsaber') == nil"));
        EXPECT_TRUE(eval<bool>("prism.parseModel('meshes/jediwind/sabers/single_4.void.unstable-xyz.jwsaber') == nil"));
        EXPECT_TRUE(eval<bool>("prism.parse(prism.defaultArc) ~= nil"));
        EXPECT_TRUE(eval<bool>("prism.parse(prism.defaultColour) ~= nil"));
    }

    TEST_F(JediwindPrism, spectrumFromPaleToDeep)
    {
        expectRgb("prism.paletteColour(1, 1)", 1, 0.75f, 0.75f); // pale red
        expectRgb("prism.paletteColour(1, 4)", 1, 0, 0); // full red in the middle row
        expectRgb("prism.paletteColour(1, 7)", 0.5f, 0, 0); // deep red
        expectRgb("prism.paletteColour(13, 4)", 0, 1, 0); // a third of the way round
        EXPECT_EQ(eval<std::string>("prism.randomColour(function() return 0 end)"), "ff0000");
    }
}
