// Road encounter rules: files/data/scripts/jediwind/encounterrules.lua, run in a
// plain Lua state (the module uses no game API).

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    class JediwindEncounters : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/encounterrules.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["rules"] = mLua.script(text.str(), "encounterrules.lua");
            // seq{a, b, ...}: a random function returning those values in turn, then 0.
            mLua.script(R"(
                function seq(t)
                    local i = 0
                    return function() i = i + 1; return t[i] or 0 end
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

    TEST_F(JediwindEncounters, startOnlyForTravellersInTheWild)
    {
        const std::string base = "{ frequency = 'dangerous', wilderness = true, travelled = 1000, roll = 0.2";
        EXPECT_TRUE(eval<bool>("rules.shouldStart(" + base + " })"));
        EXPECT_FALSE(eval<bool>("rules.shouldStart(" + base + ", wilderness = false })")); // a settlement
        EXPECT_FALSE(eval<bool>("rules.shouldStart(" + base + ", travelled = 100 })")); // standing about
        EXPECT_FALSE(eval<bool>("rules.shouldStart(" + base + ", sinceLast = 30 })")); // just had one
        EXPECT_TRUE(eval<bool>("rules.shouldStart(" + base + ", sinceLast = 120 })"));
        EXPECT_FALSE(eval<bool>("rules.shouldStart(" + base + ", frequency = 'off', roll = 0 })"));
        EXPECT_FALSE(eval<bool>("rules.shouldStart(" + base + ", frequency = 'rare' })")); // 0.2 over 0.08
        EXPECT_FALSE(eval<bool>("rules.shouldStart(" + base + ", frequency = 'nonsense', roll = 0 })"));
    }

    TEST_F(JediwindEncounters, kindsByWeight)
    {
        // 45 ambush, 25 patrol, 20 battle, 10 duelist out of 100.
        EXPECT_EQ(eval<std::string>("rules.chooseKind(10, seq{ 0.1 })"), "ambush");
        EXPECT_EQ(eval<std::string>("rules.chooseKind(10, seq{ 0.5 })"), "patrol");
        EXPECT_EQ(eval<std::string>("rules.chooseKind(10, seq{ 0.8 })"), "battle");
        EXPECT_EQ(eval<std::string>("rules.chooseKind(10, seq{ 0.95 })"), "duelist");
        // No lone duelist below level 6: 90 in all, so 0.95 falls in the battle.
        EXPECT_EQ(eval<std::string>("rules.chooseKind(3, seq{ 0.95 })"), "battle");
    }

    TEST_F(JediwindEncounters, groupsGrowWithLevel)
    {
        EXPECT_EQ(eval<int>("rules.groupSize(1, seq{ 0 })"), 1);
        EXPECT_EQ(eval<int>("rules.groupSize(1, seq{ 0.99 })"), 2);
        EXPECT_EQ(eval<int>("rules.groupSize(8, seq{ 0 })"), 2);
        EXPECT_EQ(eval<int>("rules.groupSize(8, seq{ 0.99 })"), 3);
        EXPECT_EQ(eval<int>("rules.groupSize(20, seq{ 0.99 })"), 4);
        EXPECT_EQ(eval<int>("rules.leaderRank(2)"), 1);
        EXPECT_EQ(eval<int>("rules.leaderRank(8)"), 2);
        EXPECT_EQ(eval<int>("rules.leaderRank(15)"), 3);
    }

    TEST_F(JediwindEncounters, membersOfEachKind)
    {
        mLua.script("ambush = rules.members('ambush', 15, seq{ 0.99, 0.1, 0.9, 0.1 })");
        EXPECT_EQ(eval<int>("#ambush"), 4);
        EXPECT_EQ(eval<std::string>("ambush[1].side"), "dark");
        EXPECT_EQ(eval<int>("ambush[1].rank"), 3); // the leader
        EXPECT_EQ(eval<int>("ambush[2].rank"), 2); // 0.1 < 0.5: a second rank
        EXPECT_EQ(eval<int>("ambush[3].rank"), 1);

        mLua.script("patrol = rules.members('patrol', 2, seq{ 0 })");
        EXPECT_EQ(eval<int>("#patrol"), 1);
        EXPECT_EQ(eval<std::string>("patrol[1].side"), "light");

        // A battle: one side's group and the other's, a smaller pair each.
        mLua.script("battle = rules.members('battle', 8, seq{ 0.99 })");
        EXPECT_EQ(eval<int>("#battle"), 4);
        EXPECT_EQ(eval<std::string>("battle[1].side"), "dark");
        EXPECT_EQ(eval<std::string>("battle[3].side"), "light");
        EXPECT_EQ(eval<int>("battle[3].rank"), 2); // each side has its leader

        mLua.script("duel = rules.members('duelist', 14, seq{})");
        EXPECT_EQ(eval<int>("#duel"), 1);
        EXPECT_EQ(eval<int>("duel[1].rank"), 3);
        EXPECT_EQ(eval<int>("rules.members('duelist', 7, seq{})[1].rank"), 2);
    }

    TEST_F(JediwindEncounters, statsScaleWithRankAndLevel)
    {
        mLua.script("a = rules.memberStats(1, 1); m = rules.memberStats(3, 10); top = rules.memberStats(3, 80)");
        EXPECT_EQ(eval<int>("a.level"), 1); // never below 1
        EXPECT_EQ(eval<int>("a.weaponSkill"), 35);
        EXPECT_LT(eval<int>("a.mysticism"), 25); // basic powers only
        EXPECT_EQ(eval<int>("m.level"), 13);
        EXPECT_EQ(eval<int>("m.weaponSkill"), 80);
        EXPECT_GE(eval<int>("m.mysticism"), 75); // level 3 powers
        EXPECT_EQ(eval<int>("top.weaponSkill"), 90); // the bonus stops at 30 levels
        EXPECT_EQ(eval<int>("top.mysticism"), 95);
        EXPECT_EQ(eval<int>("rules.memberStats(3, 200).acrobatics"), 90);
        EXPECT_GT(eval<int>("m.health"), eval<int>("a.health"));
    }

    TEST_F(JediwindEncounters, sabersBySide)
    {
        mLua.script("s, c = rules.saber('dark', 1, seq{ 0, 0.99 })");
        EXPECT_EQ(eval<std::string>("s"), "single_9");
        EXPECT_EQ(eval<std::string>("c"), "red");
        mLua.script("s, c = rules.saber('dark', 3, seq{ 0, 0.2, 0.99 })");
        EXPECT_EQ(eval<std::string>("s"), "dual_5"); // a lord's staff
        mLua.script("s, c = rules.saber('light', 3, seq{ 0.99, 0.2, 0 })");
        EXPECT_EQ(eval<std::string>("c"), "purple");
        EXPECT_EQ(eval<std::string>("s"), "single_2"); // never a staff for the light side
    }

    TEST_F(JediwindEncounters, someOfTheHigherRanksCarryASecondSaber)
    {
        // Never the lowest rank, never beside a staff.
        EXPECT_TRUE(eval<bool>("rules.offhandSaber('dark', 1, 'single_3', seq{ 0 }) == nil"));
        EXPECT_TRUE(eval<bool>("rules.offhandSaber('dark', 3, 'dual_2', seq{ 0 }) == nil"));
        EXPECT_TRUE(eval<bool>("rules.offhandSaber('light', 3, 'single_3', seq{ 0.5 }) == nil")); // over the chance
        mLua.script("s, c = rules.offhandSaber('dark', 3, 'single_3', seq{ 0.1, 0, 0.99 })");
        EXPECT_EQ(eval<std::string>("s"), "single_9");
        EXPECT_EQ(eval<std::string>("c"), "red");
        mLua.script("s, c = rules.offhandSaber('light', 2, 'single_1', seq{ 0.1, 0.99, 0 })");
        EXPECT_EQ(eval<std::string>("s"), "single_1");
        EXPECT_EQ(eval<std::string>("c"), "purple");
        EXPECT_TRUE(eval<bool>("rules.offhandSaber('light', 2, 'single_1', seq{ 0.2 }) == nil"));
    }

    TEST_F(JediwindEncounters, namesAndHostility)
    {
        EXPECT_EQ(eval<std::string>("rules.name('dark', 3)"), "Sith Lord");
        EXPECT_EQ(eval<std::string>("rules.name('light', 1)"), "Wind Initiate");
        EXPECT_EQ(eval<std::string>("rules.sideOfName('Wind Warden')"), "light");
        EXPECT_EQ(eval<std::string>("rules.sideOfName('Sith Acolyte')"), "dark");
        EXPECT_EQ(eval<std::string>("rules.sideOfName('Ash Lord')"), "dark"); // the Sith's name in older saves
        EXPECT_TRUE(eval<bool>("rules.sideOfName('Fargoth') == nil"));
        EXPECT_TRUE(eval<bool>("rules.hostileToPlayer('dark', 500)"));
        EXPECT_FALSE(eval<bool>("rules.hostileToPlayer('light', 0)"));
        EXPECT_FALSE(eval<bool>("rules.hostileToPlayer('light', -74)"));
        EXPECT_TRUE(eval<bool>("rules.hostileToPlayer('light', -75)"));
    }

    TEST_F(JediwindEncounters, lairsByCell)
    {
        EXPECT_EQ(eval<std::string>("rules.lairFor('Andalen Ancestral Tomb')"), "dark");
        EXPECT_EQ(eval<std::string>("rules.lairFor('Aleft')"), "light");
        EXPECT_EQ(eval<std::string>("rules.lairFor('beshara, inner hall')"), "dark"); // any part of it
        EXPECT_EQ(eval<std::string>("select(2, rules.lairFor('Senim Ancestral Tomb'))"), "senim ancestral tomb");
        EXPECT_TRUE(eval<bool>("rules.lairFor('Balmora, Guild of Fighters') == nil"));
        EXPECT_TRUE(eval<bool>("rules.lairFor('') == nil"));
        EXPECT_TRUE(eval<bool>("rules.lairFor(nil) == nil"));
        mLua.script(R"(
            count, bad = 0, 0
            for _, side in pairs(rules.lairs) do
                count = count + 1
                if side ~= 'dark' and side ~= 'light' then bad = bad + 1 end
            end
        )");
        EXPECT_EQ(eval<int>("count"), 26);
        EXPECT_EQ(eval<int>("bad"), 0);
    }

    TEST_F(JediwindEncounters, lairsHoldFiveToTen)
    {
        EXPECT_EQ(eval<int>("rules.lairSize(1, seq{ 0 })"), 5);
        EXPECT_EQ(eval<int>("rules.lairSize(1, seq{ 0.99 })"), 8);
        EXPECT_EQ(eval<int>("rules.lairSize(15, seq{ 0 })"), 6);
        EXPECT_EQ(eval<int>("rules.lairSize(15, seq{ 0.99 })"), 9);
        EXPECT_EQ(eval<int>("rules.lairSize(25, seq{ 0 })"), 7);
        EXPECT_EQ(eval<int>("rules.lairSize(60, seq{ 0.99 })"), 10);

        // Level 5: five, led by a Reaver carrying a Prismsaber (0.1 under 0.25), the rest Acolytes.
        mLua.script("m = rules.lairMembers('dark', 5, seq{ 0, 0.1, 0.9, 0.9, 0.9, 0.9 })");
        EXPECT_EQ(eval<int>("#m"), 5);
        EXPECT_EQ(eval<int>("m[1].rank"), 2);
        EXPECT_TRUE(eval<bool>("m[1].leader == true and m[1].prism == true"));
        EXPECT_EQ(eval<int>("m[2].rank"), 1);
        EXPECT_EQ(eval<std::string>("m[5].side"), "dark");

        // Level 20: ten, led by a Master without one; half the rest may be Wardens.
        mLua.script("m = rules.lairMembers('light', 20, seq{ 0.99, 0.9, 0.1, 0.6 })");
        EXPECT_EQ(eval<int>("#m"), 10);
        EXPECT_EQ(eval<int>("m[1].rank"), 3);
        EXPECT_FALSE(eval<bool>("m[1].prism"));
        EXPECT_EQ(eval<int>("m[2].rank"), 2);
        EXPECT_EQ(eval<int>("m[3].rank"), 1);
        EXPECT_TRUE(eval<bool>("m[2].leader == nil"));
        EXPECT_FALSE(eval<bool>("m[1].unstable"));
    }

    TEST_F(JediwindEncounters, darkLairLeadersMayCarryAnUnstableSaber)
    {
        // The Prismsaber roll: under 0.25 a Prismsaber, from 0.25 to 0.40 (dark only) an unstable saber.
        mLua.script("m = rules.lairMembers('dark', 5, seq{ 0, 0.3, 0.9, 0.9, 0.9, 0.9 })");
        EXPECT_TRUE(eval<bool>("m[1].unstable == true and m[1].prism == false"));
        mLua.script("m = rules.lairMembers('dark', 5, seq{ 0, 0.1, 0.9, 0.9, 0.9, 0.9 })");
        EXPECT_TRUE(eval<bool>("m[1].unstable == false and m[1].prism == true"));
        mLua.script("m = rules.lairMembers('dark', 5, seq{ 0, 0.45, 0.9, 0.9, 0.9, 0.9 })");
        EXPECT_TRUE(eval<bool>("m[1].unstable == false and m[1].prism == false"));
        mLua.script("m = rules.lairMembers('light', 5, seq{ 0, 0.3, 0.9, 0.9, 0.9, 0.9 })");
        EXPECT_TRUE(eval<bool>("m[1].unstable == false"));
        // Only the leader rolls for it.
        EXPECT_TRUE(eval<bool>("m[2].unstable == nil"));
    }
}
