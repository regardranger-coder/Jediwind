// Saber crystals and focusing lenses: files/data/scripts/jediwind/crystalrules.lua,
// run in a plain Lua state (the module uses no game API). Its model paths are
// checked against the engine's reader (components/jediwind/saber/saberloader).

#include <components/jediwind/props/propmodel.hpp>
#include <components/jediwind/saber/saberloader.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    class JediwindCrystals : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/crystalrules.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["c"] = mLua.script(text.str(), "crystalrules.lua");
        }

        template <class T>
        T eval(const std::string& expression)
        {
            return mLua.script("return " + expression).get<T>();
        }

        sol::state mLua;
    };

    TEST_F(JediwindCrystals, everyCrystalAndLensIsListedOnce)
    {
        EXPECT_EQ(eval<int>("#c.crystalOrder"), 9);
        EXPECT_EQ(eval<int>("#c.lensOrder"), 5);
        EXPECT_TRUE(eval<bool>(R"((function()
            local seen = {}
            for _, id in ipairs(c.crystalOrder) do
                if not c.crystals[id] or seen[id] then return false end
                seen[id] = true
            end
            for id in pairs(c.crystals) do if not seen[id] then return false end end
            seen = {}
            for _, id in ipairs(c.lensOrder) do
                if not c.lenses[id] or seen[id] then return false end
                seen[id] = true
            end
            for id in pairs(c.lenses) do if not seen[id] then return false end end
            return true
        end)())"));
        // Blade colours and item colours tell the crystals and lenses apart.
        EXPECT_TRUE(eval<bool>(R"((function()
            local blades, hexes = {}, {}
            for _, crystal in pairs(c.crystals) do
                if blades[crystal.blade] or hexes[crystal.hex] then return false end
                blades[crystal.blade] = true
                hexes[crystal.hex] = true
            end
            hexes = {}
            for _, lens in pairs(c.lenses) do
                if hexes[lens.hex] then return false end
                hexes[lens.hex] = true
            end
            return true
        end)())"));
    }

    TEST_F(JediwindCrystals, modelPathsAreOnesTheEngineReads)
    {
        using namespace Jediwind::Saber;
        EXPECT_EQ(eval<std::string>("c.model({ hilt = 'single_1', crystal = 'blue', lens = 'none' })"),
            "meshes/jediwind/sabers/single_1.blue.jwsaber");
        EXPECT_EQ(eval<std::string>("c.model({ hilt = 'Single_2', crystal = 'white', lens = 'needle' })"),
            "meshes/jediwind/sabers/single_2.ffffff.rapier.jwsaber");
        // A bled crystal's cracked blade is the unstable saber of before: red and orange lightning.
        EXPECT_EQ(eval<std::string>("c.model({ hilt = 'single_1', crystal = 'red', lens = 'cracked' })"),
            "meshes/jediwind/sabers/single_1.red.unstable.jwsaber");
        EXPECT_EQ(eval<std::string>("c.model({ hilt = 'dual_1', crystal = 'green', lens = 'cracked' })"),
            "meshes/jediwind/sabers/dual_1.green.unstable-33ff33.jwsaber");
        EXPECT_TRUE(eval<bool>("c.model({ hilt = 'single_1', crystal = 'pink', lens = 'none' }) == nil"));
        EXPECT_TRUE(eval<bool>("c.model({ hilt = 'single_1', crystal = 'blue', lens = 'prism' }) == nil"));
        EXPECT_TRUE(eval<bool>("c.model({ hilt = 'a/b/', crystal = 'blue', lens = 'none' }) == nil"));

        // Every combination: the engine reads back the colour, the form and the lightning.
        const sol::table crystals = mLua["c"]["crystalOrder"];
        const sol::table lenses = mLua["c"]["lensOrder"];
        for (const auto& [crystalIndex, crystal] : crystals)
            for (const auto& [lensIndex, lens] : lenses)
                for (const char* hilt : { "single_3", "dual_2" })
                {
                    const std::string config = std::string("{ hilt = '") + hilt + "', crystal = '"
                        + crystal.as<std::string>() + "', lens = '" + lens.as<std::string>() + "' }";
                    const std::string path = eval<std::string>("c.model(" + config + ")");
                    const auto name = parseSaberModelPath(path);
                    ASSERT_TRUE(name) << path;
                    EXPECT_EQ(name->mSaber, hilt) << path;
                    EXPECT_EQ(name->mColor, eval<std::string>("c.crystals['" + crystal.as<std::string>() + "'].blade"))
                        << path;
                    const std::string form
                        = eval<std::string>("c.lenses['" + lens.as<std::string>() + "'].form or 'standard'");
                    EXPECT_EQ(bladeFormName(name->mForm), form) << path;
                    EXPECT_EQ(name->mUnstable, eval<bool>("c.lenses['" + lens.as<std::string>() + "'].unstable == true"))
                        << path;
                    // And the rules read their own path back.
                    mLua.script("back = c.parseModel('" + path + "')");
                    EXPECT_EQ(eval<std::string>("back.hilt"), hilt) << path;
                    EXPECT_EQ(eval<std::string>("back.crystal"), crystal.as<std::string>()) << path;
                    EXPECT_EQ(eval<std::string>("back.lens"), lens.as<std::string>()) << path;
                }
    }

    TEST_F(JediwindCrystals, sabersFromBeforeAreRead)
    {
        mLua.script("back, why = c.parseModel('meshes\\\\jediwind\\\\sabers\\\\Single_1.Green.jwsaber')");
        EXPECT_EQ(eval<std::string>("back.crystal"), "green");
        EXPECT_EQ(eval<std::string>("back.lens"), "none");
        // No colour named: the engine's blue.
        EXPECT_EQ(eval<std::string>("c.parseModel('meshes/jediwind/sabers/single_1.jwsaber').crystal"), "blue");
        // The plain unstable saber: a bled crystal behind a cracked lens.
        mLua.script("back = c.parseModel('meshes/jediwind/sabers/single_1.red.unstable.jwsaber')");
        EXPECT_EQ(eval<std::string>("back.crystal"), "red");
        EXPECT_EQ(eval<std::string>("back.lens"), "cracked");
        // A Prismsaber's colour is no crystal's; the Daedric Hatesaber is sealed; a sword is no saber.
        mLua.script("back, why = c.parseModel('meshes/jediwind/sabers/single_4.40e0d0.jwsaber')");
        EXPECT_TRUE(eval<bool>("back == nil"));
        EXPECT_EQ(eval<std::string>("why"), "prism");
        mLua.script("back, why = c.parseModel('meshes/jediwind/sabers/single_4.void.unstable-ffffff.jwsaber')");
        EXPECT_EQ(eval<std::string>("back.crystal"), "void"); // the void crystal behind a cracked lens
        mLua.script("back, why = c.parseModel('meshes/jediwind/sabers/hatesaber.c00808.unstable-dc143c.jwsaber')");
        EXPECT_TRUE(eval<bool>("back == nil"));
        EXPECT_EQ(eval<std::string>("why"), "sealed");
        mLua.script("back, why = c.parseModel('meshes/w/w_longsword.nif')");
        EXPECT_EQ(eval<std::string>("why"), "notSaber");
        mLua.script("back, why = c.parseModel(nil)");
        EXPECT_EQ(eval<std::string>("why"), "notSaber");
    }

    TEST_F(JediwindCrystals, crystalAndLensShapeTheWeapon)
    {
        mLua.script("plain = c.saber({ hilt = 'single_1', crystal = 'blue', lens = 'none' })");
        EXPECT_EQ(eval<std::string>("plain.name"), "Lightsaber (Blue)");
        EXPECT_EQ(eval<std::string>("plain.kind"), "single");
        EXPECT_EQ(eval<int>("plain.chop[1]"), 12);
        EXPECT_EQ(eval<int>("plain.chop[2]"), 34);
        EXPECT_FLOAT_EQ(eval<float>("plain.speed"), 1.5f);
        EXPECT_EQ(eval<std::string>("plain.icon"), "icons/jediwind/sabers/single_blue.png");
        EXPECT_EQ(eval<int>("#plain.effects"), 2);

        // A bled crystal cuts deeper; a cracked lens deeper still.
        mLua.script("bled = c.saber({ hilt = 'single_1', crystal = 'red', lens = 'cracked' })");
        EXPECT_EQ(eval<std::string>("bled.name"), "Unstable Lightsaber (Red)");
        EXPECT_GT(eval<int>("bled.chop[2]"), eval<int>("plain.chop[2]") * 3 / 2);
        EXPECT_GT(eval<int>("bled.value"), eval<int>("plain.value"));

        // An unbonded crystal lights a weak blade and gives nothing.
        mLua.script("pale = c.saber({ hilt = 'single_1', crystal = 'clear', lens = 'none' })");
        EXPECT_LT(eval<int>("pale.chop[2]"), eval<int>("plain.chop[2]"));
        EXPECT_EQ(eval<int>("#pale.effects"), 0);
        EXPECT_EQ(eval<std::string>("pale.name"), "Lightsaber (Unattuned)");

        // Lenses trade reach, speed and damage; a staff stays a staff.
        mLua.script("needle = c.saber({ hilt = 'dual_1', crystal = 'green', lens = 'needle' })");
        EXPECT_EQ(eval<std::string>("needle.name"), "Needle Saberstaff (Green)");
        EXPECT_EQ(eval<std::string>("needle.kind"), "staff");
        EXPECT_GT(eval<float>("needle.reach"), 1.6f);
        EXPECT_GT(eval<float>("needle.speed"), 1.4f);
        mLua.script("great = c.saber({ hilt = 'single_1', crystal = 'blue', lens = 'wide' })");
        EXPECT_LT(eval<float>("great.speed"), eval<float>("plain.speed"));
        EXPECT_GT(eval<int>("great.slash[2]"), eval<int>("plain.slash[2]"));
        mLua.script("shoto = c.saber({ hilt = 'single_1', crystal = 'blue', lens = 'shoto' })");
        EXPECT_LT(eval<float>("shoto.reach"), eval<float>("plain.reach"));
        EXPECT_GT(eval<float>("shoto.speed"), eval<float>("plain.speed"));
        EXPECT_EQ(eval<int>("#shoto.effects"), 3); // the crystal's two and the lens's
        // Damage ranges stay ranges.
        EXPECT_TRUE(eval<bool>(R"((function()
            for _, crystal in ipairs(c.crystalOrder) do
                for _, lens in ipairs(c.lensOrder) do
                    local s = c.saber({ hilt = 'single_1', crystal = crystal, lens = lens })
                    for _, r in ipairs { s.chop, s.slash, s.thrust } do
                        if r[1] < 1 or r[2] <= r[1] then return false end
                    end
                end
            end
            return true
        end)())"));
        EXPECT_EQ(eval<std::string>("c.key({ hilt = 'Single_1', crystal = 'blue' })"), "single_1/blue/none");
        EXPECT_EQ(eval<std::string>("c.effectsKey(plain.effects)"), "FortifyAttack::10,FortifyAttribute:Endurance:10");
        EXPECT_EQ(eval<std::string>("c.effectsKey({})"), "");
    }

    TEST_F(JediwindCrystals, partsAreItemsToldByTheirModels)
    {
        using namespace Jediwind::Props;
        const sol::table crystals = mLua["c"]["crystalOrder"];
        for (const auto& [crystalIndex, id] : crystals)
        {
            const std::string name = id.as<std::string>();
            const std::string model = eval<std::string>("c.part('crystal', '" + name + "').model");
            const auto prop = parsePropModelPath(model);
            ASSERT_TRUE(prop) << model;
            EXPECT_EQ(prop->mKind, PropKind::Crystal);
            mLua.script("kind, id = c.partOfModel('" + model + "')");
            EXPECT_EQ(eval<std::string>("kind"), "crystal");
            EXPECT_EQ(eval<std::string>("id"), name);
            EXPECT_EQ(eval<std::string>("c.part('crystal', '" + name + "').icon"),
                "icons/jediwind/items/crystal_" + name + ".png");
        }
        const sol::table lenses = mLua["c"]["lensOrder"];
        for (const auto& [lensIndex, id] : lenses)
        {
            const std::string name = id.as<std::string>();
            if (name == "none")
            {
                EXPECT_TRUE(eval<bool>("c.part('lens', 'none') == nil")); // the standard emitter is no item
                continue;
            }
            const std::string model = eval<std::string>("c.part('lens', '" + name + "').model");
            const auto prop = parsePropModelPath(model);
            ASSERT_TRUE(prop) << model;
            EXPECT_EQ(prop->mKind, PropKind::Lens);
            mLua.script("kind, id = c.partOfModel('" + model + "')");
            EXPECT_EQ(eval<std::string>("kind"), "lens");
            EXPECT_EQ(eval<std::string>("id"), name);
        }
        EXPECT_TRUE(eval<bool>("c.partOfModel('meshes/m/misc_soulgem_grand.nif') == nil"));
        EXPECT_TRUE(eval<bool>("c.partOfModel('meshes/jediwind/props/crystal.123456.jwprop') == nil"));
        EXPECT_TRUE(eval<bool>("c.partOfModel('meshes/jediwind/props/holocron_cube.5ab4ff.jwprop') == nil"));
        EXPECT_TRUE(eval<bool>("c.part('crystal', 'pink') == nil"));
    }

    TEST_F(JediwindCrystals, aCrystalBondsWithWhoItsWielderIs)
    {
        mLua.script(R"(
            fighter = c.callings({ strength = 70, endurance = 60, willpower = 40, intelligence = 40, agility = 50, speed = 50 },
                { longblade = 60, mysticism = 20, sneak = 15 })
            adept = c.callings({ strength = 40, endurance = 40, willpower = 70, intelligence = 60, agility = 40, speed = 40 },
                { longblade = 20, mysticism = 65, sneak = 15 })
            scout = c.callings({ strength = 40, endurance = 40, willpower = 40, intelligence = 40, agility = 70, speed = 65 },
                { longblade = 20, mysticism = 10, sneak = 60 })
            function bond(who, rating, light, dark)
                who.rating, who.light, who.dark = rating, light, dark
                return c.bond(who)
            end
        )");
        EXPECT_EQ(eval<int>("fighter.guardian"), 190);
        EXPECT_EQ(eval<std::string>("bond(fighter, 0, 0, 0)"), "blue");
        EXPECT_EQ(eval<std::string>("bond(adept, 0, 0, 0)"), "green");
        EXPECT_EQ(eval<std::string>("bond(scout, 0, 0, 0)"), "yellow");
        EXPECT_EQ(eval<std::string>("bond({}, 0, 0, 0)"), "blue"); // nothing told: ties go to blue
        // Far down both sides, and not fallen: purple.
        EXPECT_EQ(eval<std::string>("bond(adept, 10, 60, 50)"), "purple");
        EXPECT_EQ(eval<std::string>("bond(adept, 30, 60, 30)"), "green");
        // The dark side cannot bond: the crystal bleeds, whoever they are.
        EXPECT_EQ(eval<std::string>("bond(fighter, -75, 0, 75)"), "red");
        EXPECT_EQ(eval<std::string>("bond(adept, -100, 60, 160)"), "red");
        EXPECT_EQ(eval<std::string>("bond(scout, -74, 0, 74)"), "yellow");
    }

    TEST_F(JediwindCrystals, ritesFollowTheAlignment)
    {
        mLua.script(R"(
            function rite(crystal, rating, force, action)
                for _, r in ipairs(c.rites(crystal, rating, force)) do
                    if r.action == action then return r.enabled and 'yes' or r.why end
                end
                return 'none'
            end
        )");
        // An unbonded crystal can be attuned, with Force enough.
        EXPECT_EQ(eval<std::string>("rite('clear', 0, 40, 'attune')"), "yes");
        EXPECT_EQ(eval<std::string>("rite('clear', 0, 39, 'attune')"), "force");
        EXPECT_EQ(eval<std::string>("rite('blue', 0, 100, 'attune')"), "none");
        // Bleeding takes a lean to the dark; a bled crystal cannot be bled again.
        EXPECT_EQ(eval<std::string>("rite('blue', -25, 0, 'bleed')"), "yes");
        EXPECT_EQ(eval<std::string>("rite('blue', -24, 0, 'bleed')"), "light");
        EXPECT_EQ(eval<std::string>("rite('clear', -80, 0, 'bleed')"), "yes");
        EXPECT_EQ(eval<std::string>("rite('white', -80, 0, 'bleed')"), "yes");
        EXPECT_EQ(eval<std::string>("rite('red', -80, 0, 'bleed')"), "none");
        // Healing takes a lean to the light, and only a bled crystal has a wound.
        EXPECT_EQ(eval<std::string>("rite('red', 25, 0, 'purify')"), "yes");
        EXPECT_EQ(eval<std::string>("rite('red', 24, 0, 'purify')"), "dark");
        EXPECT_EQ(eval<std::string>("rite('blue', 100, 0, 'purify')"), "none");
        // The void crystal is no kyber: nothing can be done to it.
        EXPECT_EQ(eval<int>("#c.rites('void', -100, 100)"), 0);
        EXPECT_EQ(eval<int>("#c.rites('nonsense', 0, 0)"), 0);
    }

    TEST_F(JediwindCrystals, wordsForTheSaberTab)
    {
        EXPECT_EQ(eval<std::string>("c.effectText(c.crystals.white.effects)"),
            "Fortify Willpower 10, Fortify Personality 10, Resist Magicka 15");
        EXPECT_EQ(eval<std::string>("c.effectText({})"), "");
        EXPECT_EQ(eval<std::string>("c.factorText(c.lenses.wide)"), "Damage +30%, Speed -15%, Reach +5%");
        EXPECT_EQ(eval<std::string>("c.factorText(c.lenses.none)"), "");
        EXPECT_EQ(eval<std::string>("c.partText(c.crystals.red)"), "Damage +20%, Fortify Strength 15, Drain Personality 10");
        EXPECT_EQ(eval<std::string>("c.partText(c.lenses.shoto)"), "Damage -20%, Speed +25%, Reach -30%, Sanctuary 10");
        EXPECT_EQ(eval<std::string>("c.partText(c.crystals.blue)"), "Fortify Attack 10, Fortify Endurance 10");
        // By the names of the game loaded (Starwind's Endurance is Constitution).
        EXPECT_EQ(eval<std::string>("c.partText(c.crystals.blue, function(s) return s == 'Endurance' and 'Constitution' or nil end)"),
            "Fortify Attack 10, Fortify Constitution 10");
        EXPECT_EQ(eval<std::string>("c.effectText(c.crystals.white.effects, function(s) return s == 'ResistMagicka' and "
                                    "'Resist Force Power' or nil end)"),
            "Fortify Willpower 10, Fortify Personality 10, Resist Force Power 15");
        EXPECT_EQ(eval<std::string>("c.colourName('clear')"), "Unattuned");
    }
}
