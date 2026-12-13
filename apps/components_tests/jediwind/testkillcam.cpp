// The kill cam's shot: files/data/scripts/jediwind/killcamrules.lua, run in a
// plain Lua state (the module uses no game API).

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    constexpr float sPi = 3.14159265f;

    class JediwindKillCam : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/killcamrules.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["kc"] = mLua.script(text.str(), "killcamrules.lua");
            mLua.script(R"(
                function settings(changes)
                    local s = {}
                    for k, v in pairs(kc.defaults) do s[k] = v end
                    for k, v in pairs(changes or {}) do s[k] = v end
                    return s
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

    TEST_F(JediwindKillCam, playsOnTheLastKillUnlessToldOtherwise)
    {
        EXPECT_TRUE(eval<bool>("kc.shouldPlay({ last = true }, settings(), 0.99)"));
        EXPECT_FALSE(eval<bool>("kc.shouldPlay({ last = false }, settings(), 0)"));
        EXPECT_TRUE(eval<bool>("kc.shouldPlay({ last = false }, settings({ onlyLast = false }), 0)"));
        EXPECT_FALSE(eval<bool>("kc.shouldPlay({ last = true }, settings({ enabled = false }), 0)"));
        // How often: a roll under the chance plays.
        EXPECT_TRUE(eval<bool>("kc.shouldPlay({ last = true }, settings({ chance = 50 }), 0.49)"));
        EXPECT_FALSE(eval<bool>("kc.shouldPlay({ last = true }, settings({ chance = 50 }), 0.5)"));
        EXPECT_FALSE(eval<bool>("kc.shouldPlay({ last = true }, settings({ chance = 0 }), 0)"));
    }

    TEST_F(JediwindKillCam, lookAnglesFollowOpenMWsCamera)
    {
        mLua.script("yaw, pitch = kc.lookAngles(0, 1, 0)");
        EXPECT_NEAR(eval<float>("yaw"), 0.f, 1e-5f); // north
        EXPECT_NEAR(eval<float>("pitch"), 0.f, 1e-5f);
        mLua.script("yaw, pitch = kc.lookAngles(1, 0, -1)");
        EXPECT_NEAR(eval<float>("yaw"), sPi / 2, 1e-5f); // east
        EXPECT_NEAR(eval<float>("pitch"), sPi / 4, 1e-5f); // looking down is positive
        mLua.script("yaw, pitch = kc.lookAngles(0, 0, 0)");
        EXPECT_NEAR(eval<float>("yaw"), 0.f, 1e-5f);
    }

    TEST_F(JediwindKillCam, panStartsWhereTheCameraIsAndEndsOnTheRing)
    {
        mLua.script(R"(
            focus = kc.focus({ x = 0, y = 0, z = 0 }, { x = 100, y = 0, z = 20 })
            plan = kc.plan({ x = 50, y = -300, z = 190 }, focus, settings({ direction = 'left' }), 0)
        )");
        EXPECT_NEAR(eval<float>("focus.x"), 50.f, 1e-4f);
        EXPECT_NEAR(eval<float>("focus.z"), 90.f, 1e-4f); // between the feet, raised 80

        mLua.script("p, yaw, pitch = kc.shot(plan, 0)");
        EXPECT_NEAR(eval<float>("p.x"), 50.f, 1e-3f);
        EXPECT_NEAR(eval<float>("p.y"), -300.f, 1e-3f);
        EXPECT_NEAR(eval<float>("p.z"), 190.f, 1e-3f);
        EXPECT_NEAR(eval<float>("yaw"), 0.f, 1e-4f); // looking north, at the focus
        EXPECT_GT(eval<float>("pitch"), 0.f); // and down

        // At the end of the pan: on the ring, same side, at its height.
        mLua.script("p = kc.shot(plan, plan.pan)");
        EXPECT_NEAR(eval<float>("p.x"), 50.f, 1e-3f);
        EXPECT_NEAR(eval<float>("p.y"), -160.f, 1e-3f);
        EXPECT_NEAR(eval<float>("p.z"), 120.f, 1e-3f);
    }

    TEST_F(JediwindKillCam, orbitSweepsTheWayChosen)
    {
        mLua.script(R"(
            focus = { x = 0, y = 0, z = 0 }
            left = kc.plan({ x = 160, y = 0, z = 30 }, focus, settings({ direction = 'left', sweep = 90 }), 0)
            right = kc.plan({ x = 160, y = 0, z = 30 }, focus, settings({ direction = 'right', sweep = 90 }), 0)
            a = kc.shot(left, left.duration)
            b = kc.shot(right, right.duration)
            mid = kc.shot(left, (left.pan + left.duration) / 2)
        )");
        EXPECT_NEAR(eval<float>("a.x"), 0.f, 1e-3f);
        EXPECT_NEAR(eval<float>("a.y"), 160.f, 1e-3f); // a quarter round, anticlockwise
        EXPECT_NEAR(eval<float>("b.y"), -160.f, 1e-3f); // and clockwise
        // Halfway through the orbit, halfway round, still on the ring.
        EXPECT_NEAR(eval<float>("math.atan2(mid.y, mid.x)"), sPi / 4, 1e-3f);
        EXPECT_NEAR(eval<float>("math.sqrt(mid.x * mid.x + mid.y * mid.y)"), 160.f, 1e-3f);
        // Random: the roll picks the way.
        EXPECT_GT(eval<float>("kc.plan({ x = 1, y = 0, z = 0 }, focus, settings(), 0.2).sweep"), 0.f);
        EXPECT_LT(eval<float>("kc.plan({ x = 1, y = 0, z = 0 }, focus, settings(), 0.7).sweep"), 0.f);
    }

    TEST_F(JediwindKillCam, inTheOpenTheShotIsAsPlanned)
    {
        mLua.script(R"(
            focus = { x = 0, y = 0, z = 0 }
            open = function() return 1000 end
            plan = kc.plan({ x = 300, y = 0, z = 60 }, focus, settings(), 0.2)
            fitted = kc.fit({ x = 300, y = 0, z = 60 }, focus, settings(), 0.2, open)
            off = 0
            for t = 0, 3, 0.05 do
                local a, b = kc.shot(plan, t), kc.shot(fitted, t)
                off = math.max(off, math.abs(a.x - b.x), math.abs(a.y - b.y), math.abs(a.z - b.z))
            end
        )");
        EXPECT_NEAR(eval<float>("off"), 0.f, 1e-3f);
    }

    TEST_F(JediwindKillCam, cameraStaysInFrontOfWhatIsInItsWay)
    {
        // A wall on the +Y side, 100 units off.
        mLua.script(R"(
            focus = { x = 0, y = 0, z = 0 }
            wall = function(f, p)
                local d = math.sqrt((p.x - f.x) ^ 2 + (p.y - f.y) ^ 2 + (p.z - f.z) ^ 2)
                return p.y > 100 and d * 100 / p.y or d
            end
            function furthest(plan)
                local y, jump, last = -1e9, 0, nil
                for t = 0, plan.duration, 0.02 do
                    local p = kc.shot(plan, t)
                    y = math.max(y, p.y)
                    if last then
                        jump = math.max(jump, math.sqrt((p.x - last.x) ^ 2 + (p.y - last.y) ^ 2 + (p.z - last.z) ^ 2))
                    end
                    last = p
                end
                return y, jump
            end
            from = { x = 160, y = 0, z = 30 }
            left = kc.fit(from, focus, settings({ direction = 'left' }), 0, wall)
            y, jump = furthest(left)
        )");
        // Made to go that way, it is drawn in before the wall, without a jump.
        EXPECT_GT(eval<float>("left.sweep"), 0.f);
        EXPECT_LE(eval<float>("y"), 101.f);
        EXPECT_LT(eval<float>("jump"), 12.f);

        // Free to choose, it goes round the open side, all the way and at full distance.
        mLua.script("free = kc.fit(from, focus, settings(), 0.2, wall); p = kc.shot(free, free.duration)");
        EXPECT_NEAR(eval<float>("free.sweep"), -2.f * sPi / 3.f, 1e-4f);
        EXPECT_NEAR(eval<float>("math.sqrt(p.x * p.x + p.y * p.y)"), 160.f, 1e-2f);
    }

    TEST_F(JediwindKillCam, inATightPlaceItSweepsLess)
    {
        // Open only within 40 degrees of where the camera starts.
        mLua.script(R"(
            focus = { x = 0, y = 0, z = 0 }
            slot = function(f, p) return math.abs(math.atan2(p.y, p.x)) < math.rad(40) and 1000 or 30 end
            plan = kc.fit({ x = 160, y = 0, z = 30 }, focus, settings(), 0.2, slot)
            p = kc.shot(plan, plan.duration)
        )");
        EXPECT_NEAR(eval<float>("math.abs(plan.sweep)"), sPi / 6.f, 1e-4f); // a quarter of 120 degrees
        EXPECT_NEAR(eval<float>("math.sqrt(p.x * p.x + p.y * p.y)"), 160.f, 1e-2f);
    }

    TEST_F(JediwindKillCam, panLongerThanTheShotIsCut)
    {
        mLua.script("plan = kc.plan({ x = 100, y = 0, z = 0 }, { x = 0, y = 0, z = 0 }, settings({ pan = 2, duration = 1 }), 0)");
        EXPECT_NEAR(eval<float>("plan.pan"), 0.9f, 1e-5f);
        EXPECT_NEAR(eval<float>("plan.duration"), 1.f, 1e-5f);
    }

    TEST_F(JediwindKillCam, worldRunsSlowThenComesBackToSpeed)
    {
        EXPECT_NEAR(eval<float>("kc.timeScale(0, 3, 25)"), 0.25f, 1e-5f);
        EXPECT_NEAR(eval<float>("kc.timeScale(2.5, 3, 25)"), 0.25f, 1e-5f);
        EXPECT_NEAR(eval<float>("kc.timeScale(3, 3, 25)"), 1.f, 1e-5f);
        const float halfway = eval<float>("kc.timeScale(3 - kc.recover / 2, 3, 25)");
        EXPECT_NEAR(halfway, 0.625f, 1e-4f);
        EXPECT_NEAR(eval<float>("kc.timeScale(0, 3, 0)"), 0.01f, 1e-5f); // never stopped outright
    }
}
