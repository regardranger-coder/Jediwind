// Holocrons and finds: files/data/scripts/jediwind/holocronrules.lua, run in a
// plain Lua state (the module uses no game API).

#include <components/jediwind/props/propmodel.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    class JediwindHolocrons : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/holocronrules.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["h"] = mLua.script(text.str(), "holocronrules.lua");
            // Rolls in turn from a list, then 0.5 for ever.
            mLua.script(R"(
                function rolls(list)
                    local i = 0
                    return function()
                        i = i + 1
                        return list[i] or 0.5
                    end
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

    TEST_F(JediwindHolocrons, theTwoHolocrons)
    {
        using namespace Jediwind::Props;
        const auto jedi = parsePropModelPath(eval<std::string>("h.holocrons.jedi.model"));
        ASSERT_TRUE(jedi);
        EXPECT_EQ(jedi->mKind, PropKind::HolocronCube);
        const auto sith = parsePropModelPath(eval<std::string>("h.holocrons.sith.model"));
        ASSERT_TRUE(sith);
        EXPECT_EQ(sith->mKind, PropKind::HolocronPyramid);
        EXPECT_GT(sith->mColor.r(), sith->mColor.b()); // red
        EXPECT_GT(jedi->mColor.b(), jedi->mColor.r()); // blue

        EXPECT_EQ(eval<std::string>("h.kindOfModel(h.holocrons.jedi.model)"), "jedi");
        EXPECT_EQ(eval<std::string>("h.kindOfModel(h.holocrons.sith.model)"), "sith");
        EXPECT_EQ(eval<std::string>("h.kindOfModel('Meshes\\\\Jediwind\\\\Props\\\\Holocron_Cube.jwprop')"), "jedi");
        EXPECT_TRUE(eval<bool>("h.kindOfModel('meshes/jediwind/props/crystal.aab6c4.jwprop') == nil"));
        EXPECT_TRUE(eval<bool>("h.kindOfModel('meshes/m/misc_dwrv_artifact60.nif') == nil"));
        EXPECT_TRUE(eval<bool>("h.kindOfModel(nil) == nil"));
        EXPECT_EQ(eval<std::string>("h.holocrons.jedi.side"), "light");
        EXPECT_EQ(eval<std::string>("h.holocrons.sith.side"), "dark");
    }

    TEST_F(JediwindHolocrons, aHolocronTeachesOneOfThreeThings)
    {
        mLua.script("attributes = { strength = 50, willpower = 99, luck = 100 }");
        // Its side's points, and nothing else.
        mLua.script("t = h.teaching('jedi', 'side', attributes)");
        EXPECT_EQ(eval<int>("t.light"), 15);
        EXPECT_EQ(eval<int>("t.dark"), 0);
        EXPECT_TRUE(eval<bool>("t.force == nil and t.attribute == nil"));
        mLua.script("t = h.teaching('sith', 'side', attributes)");
        EXPECT_EQ(eval<int>("t.light"), 0);
        EXPECT_EQ(eval<int>("t.dark"), 15);

        // Force, for good. The Sith's gives more, at a price.
        mLua.script("t = h.teaching('jedi', 'force', attributes)");
        EXPECT_EQ(eval<int>("t.force"), 10);
        EXPECT_EQ(eval<int>("t.dark"), 0);
        mLua.script("t = h.teaching('sith', 'force', attributes)");
        EXPECT_EQ(eval<int>("t.force"), 15);
        EXPECT_EQ(eval<int>("t.dark"), 3);
        EXPECT_EQ(eval<int>("t.light"), 0);

        // An attribute, up to the most it may be.
        mLua.script("t = h.teaching('jedi', 'strength', attributes)");
        EXPECT_EQ(eval<std::string>("t.attribute"), "strength");
        EXPECT_EQ(eval<int>("t.amount"), 2);
        mLua.script("t = h.teaching('sith', 'strength', attributes)");
        EXPECT_EQ(eval<int>("t.amount"), 3);
        EXPECT_EQ(eval<int>("t.dark"), 3);
        mLua.script("t = h.teaching('sith', 'willpower', attributes)");
        EXPECT_EQ(eval<int>("t.amount"), 1); // 99 to 100
        EXPECT_TRUE(eval<bool>("h.teaching('jedi', 'luck', attributes) == nil")); // as high as it goes
        mLua.script("t = h.teaching('jedi', 'speed', attributes)");
        EXPECT_EQ(eval<int>("t.amount"), 2); // not told: counts from nothing

        EXPECT_TRUE(eval<bool>("h.teaching('jedi', 'cooking', attributes) == nil"));
        EXPECT_TRUE(eval<bool>("h.teaching('grey', 'side', attributes) == nil"));
        EXPECT_EQ(eval<int>("#h.attributes"), 8);
    }

    TEST_F(JediwindHolocrons, findsLieInDungeonsContainers)
    {
        // Dungeons: interiors where resting is legal.
        EXPECT_TRUE(eval<bool>("h.isDungeon({ interior = true, noSleep = false, name = 'Andrano Ancestral Tomb' })"));
        EXPECT_FALSE(eval<bool>("h.isDungeon({ interior = true, noSleep = true, name = 'Balmora, Guild of Mages' })"));
        EXPECT_FALSE(eval<bool>("h.isDungeon({ interior = false, noSleep = false, name = 'Bitter Coast Region' })"));
        EXPECT_FALSE(eval<bool>("h.isDungeon({ interior = true, noSleep = false, name = '' })"));
        EXPECT_FALSE(eval<bool>("h.isDungeon(nil)"));
        // Containers: nobody's, not plants, with room.
        EXPECT_TRUE(eval<bool>("h.eligible({ owned = false, organic = false, capacity = 100, name = 'Chest' })"));
        EXPECT_FALSE(eval<bool>("h.eligible({ owned = true, organic = false, capacity = 100, name = 'Chest' })"));
        EXPECT_FALSE(eval<bool>("h.eligible({ owned = false, organic = true, capacity = 100, name = 'Kwama Egg Sac' })"));
        EXPECT_FALSE(eval<bool>("h.eligible({ owned = false, organic = false, capacity = 0, name = 'Chest' })"));

        // Chests most of all; a lair doubles it.
        EXPECT_FLOAT_EQ(eval<float>("h.chance('Small Chest')"), 0.10f);
        EXPECT_FLOAT_EQ(eval<float>("h.chance('Urn')"), 0.04f);
        EXPECT_FLOAT_EQ(eval<float>("h.chance('Crate')"), 0.015f);
        EXPECT_FLOAT_EQ(eval<float>("h.chance('Heap of rubble')"), 0.02f);
        EXPECT_FLOAT_EQ(eval<float>("h.chance(nil)"), 0.02f);
        EXPECT_FLOAT_EQ(eval<float>("h.chance('Chest', 'dark')"), 0.20f);
        EXPECT_TRUE(eval<bool>("h.roll('Chest', nil, rolls { 0.10 }) == nil")); // the roll must be under the chance
        EXPECT_TRUE(eval<bool>("h.roll('Chest', nil, rolls { 0.099 }) ~= nil"));
        EXPECT_TRUE(eval<bool>("h.roll('Chest', 'light', rolls { 0.199 }) ~= nil"));
    }

    TEST_F(JediwindHolocrons, whatAFindIs)
    {
        // Weights 30, 40, 30: a holocron, a crystal, a lens.
        mLua.script("f = h.find(nil, rolls { 0.0, 0.4 })");
        EXPECT_EQ(eval<std::string>("f.kind"), "holocron");
        EXPECT_EQ(eval<std::string>("f.id"), "jedi");
        mLua.script("f = h.find(nil, rolls { 0.29, 0.6 })");
        EXPECT_EQ(eval<std::string>("f.kind"), "holocron");
        EXPECT_EQ(eval<std::string>("f.id"), "sith");
        mLua.script("f = h.find(nil, rolls { 0.31, 0.0 })");
        EXPECT_EQ(eval<std::string>("f.kind"), "crystal");
        EXPECT_EQ(eval<std::string>("f.id"), "clear"); // mostly colourless kyber
        mLua.script("f = h.find(nil, rolls { 0.71, 0.0 })");
        EXPECT_EQ(eval<std::string>("f.kind"), "lens");
        EXPECT_EQ(eval<std::string>("f.id"), "cracked");
        mLua.script("f = h.find(nil, rolls { 0.99, 0.99 })");
        EXPECT_EQ(eval<std::string>("f.kind"), "lens");
        EXPECT_EQ(eval<std::string>("f.id"), "shoto");

        // A lair's holocrons are mostly its own side's.
        EXPECT_EQ(eval<std::string>("h.find('dark', rolls { 0.0, 0.84 }).id"), "sith");
        EXPECT_EQ(eval<std::string>("h.find('dark', rolls { 0.0, 0.86 }).id"), "jedi");
        EXPECT_EQ(eval<std::string>("h.find('light', rolls { 0.0, 0.84 }).id"), "jedi");
        EXPECT_EQ(eval<std::string>("h.find('light', rolls { 0.0, 0.86 }).id"), "sith");
        // The Sith's lairs hold bled crystals, and never a healed one.
        EXPECT_EQ(eval<std::string>("h.find('dark', rolls { 0.5, 0.5 }).id"), "red");
        EXPECT_TRUE(eval<bool>(R"((function()
            for _, w in ipairs(h.darkCrystalWeights) do
                if w[1] == 'white' then return false end
            end
            return true
        end)())"));

        // A lair's leader carries a holocron of their side about a third of the time.
        EXPECT_EQ(eval<std::string>("h.leaderHolocron('dark', rolls { 0.34 })"), "sith");
        EXPECT_EQ(eval<std::string>("h.leaderHolocron('light', rolls { 0.0 })"), "jedi");
        EXPECT_TRUE(eval<bool>("h.leaderHolocron('dark', rolls { 0.35 }) == nil"));
    }

    TEST_F(JediwindHolocrons, everyFindIsARealThing)
    {
        // Crystal and lens ids are the ones crystalrules.lua knows.
        const std::filesystem::path path
            = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/crystalrules.lua";
        std::ifstream file(path, std::ios::binary);
        ASSERT_TRUE(file.good()) << path;
        std::stringstream text;
        text << file.rdbuf();
        mLua["c"] = mLua.script(text.str(), "crystalrules.lua");
        EXPECT_TRUE(eval<bool>(R"((function()
            for _, list in ipairs { h.crystalWeights, h.darkCrystalWeights } do
                for _, w in ipairs(list) do
                    if not c.part('crystal', w[1]) or w[2] <= 0 then return false end
                end
            end
            for _, w in ipairs(h.lensWeights) do
                if not c.part('lens', w[1]) or w[2] <= 0 then return false end
            end
            return true
        end)())"));
        // A thousand finds: all three kinds turn up, each one an item.
        mLua.script(R"(
            local seed = 12345
            local function random()
                seed = (seed * 1103515245 + 12345) % 2147483648
                return seed / 2147483648
            end
            counts = { holocron = 0, crystal = 0, lens = 0 }
            bad = 0
            for i = 1, 1000 do
                local f = h.find(i % 3 == 0 and 'dark' or (i % 3 == 1 and 'light' or nil), random)
                counts[f.kind] = counts[f.kind] + 1
                if f.kind == 'holocron' then
                    if not h.holocrons[f.id] then bad = bad + 1 end
                elseif not c.part(f.kind, f.id) then
                    bad = bad + 1
                end
            end
        )");
        EXPECT_EQ(eval<int>("bad"), 0);
        EXPECT_GT(eval<int>("counts.holocron"), 200);
        EXPECT_GT(eval<int>("counts.crystal"), 300);
        EXPECT_GT(eval<int>("counts.lens"), 200);
    }
}
