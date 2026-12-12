// Blasters: the model paths (components/jediwind/saber/blastermodel.hpp) and the
// rules of files/data/scripts/jediwind/blasterrules.lua, run in a plain Lua
// state (the module uses no game API).

#include <components/jediwind/props/propmodel.hpp>
#include <components/jediwind/saber/blastermodel.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    using namespace Jediwind::Saber;

    TEST(JediwindBlasterModel, pathsNameAGunOrABolt)
    {
        const auto pistol = parseBlasterModelPath("meshes/jediwind/blasters/pistol.jwblaster");
        ASSERT_TRUE(pistol.has_value());
        EXPECT_EQ(pistol->mKind, BlasterModelKind::Pistol);
        EXPECT_TRUE(pistol->mColor.empty());
        const auto bolt = parseBlasterModelPath("meshes/jediwind/blasters/bolt.Green.jwblaster");
        ASSERT_TRUE(bolt.has_value());
        EXPECT_EQ(bolt->mKind, BlasterModelKind::Bolt);
        EXPECT_EQ(bolt->mColor, "green");
        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/blasters/cannon.jwblaster").has_value());
        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/sabers/pistol.jwblaster").has_value());
        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/blasters/pistol.nif").has_value());
        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/blasters/sub/pistol.jwblaster").has_value());
        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/blasters/bolt..jwblaster").has_value());
    }

    TEST(JediwindBlasterModel, aRecordsModelSaysWhetherItIsAGun)
    {
        // As a record stores it: no "meshes/", either slash, any case.
        EXPECT_EQ(blasterModelKind("jediwind\\blasters\\Rifle.jwblaster"), BlasterModelKind::Rifle);
        EXPECT_EQ(blasterModelKind("meshes/jediwind/blasters/pistol.jwblaster"), BlasterModelKind::Pistol);
        EXPECT_TRUE(isBlasterGunModel("jediwind/blasters/pistol.jwblaster"));
        EXPECT_TRUE(isBlasterGunModel("jediwind/blasters/rifle.jwblaster"));
        EXPECT_FALSE(isBlasterGunModel("jediwind/blasters/bolt.jwblaster"));
        EXPECT_FALSE(isBlasterGunModel("w\\w_crossbow.nif"));
        EXPECT_FALSE(isBlasterGunModel("jediwind/sabers/single_1.jwsaber"));
        EXPECT_FALSE(isBlasterGunModel(""));
        // The bolt's own path parses back.
        const auto bolt = parseBlasterModelPath(blasterBoltModelPath());
        ASSERT_TRUE(bolt.has_value());
        EXPECT_EQ(bolt->mKind, BlasterModelKind::Bolt);
        EXPECT_EQ(parseBlasterModelPath(blasterBoltModelPath("Blue"))->mColor, "blue");
        for (BlasterModelKind kind : { BlasterModelKind::Pistol, BlasterModelKind::Rifle })
        {
            EXPECT_FALSE(blasterGunSources(kind).empty());
            EXPECT_FALSE(blasterFireSound(kind).empty());
            EXPECT_EQ(blasterModelKindFromName(blasterModelKindName(kind)), kind);
        }
        EXPECT_TRUE(blasterGunSources(BlasterModelKind::Bolt).empty());
    }

    TEST(JediwindBlasterModel, theBoltAndThePowerCellAreMadeInCode)
    {
        const osg::ref_ptr<osg::Node> bolt = buildBlasterBolt(osg::Vec4f(1.f, 0.2f, 0.1f, 1.f));
        ASSERT_TRUE(bolt);
        // Along +Y about the origin: longer that way than across.
        const osg::BoundingSphere bound = bolt->getBound();
        EXPECT_TRUE(bound.valid());
        EXPECT_NEAR(bound.center().y(), 0.f, 8.f);
        EXPECT_GT(bound.radius(), 15.f);

        const auto cell = Jediwind::Props::parsePropModelPath("meshes/jediwind/props/cell.ff401a.jwprop");
        ASSERT_TRUE(cell.has_value());
        EXPECT_EQ(cell->mKind, Jediwind::Props::PropKind::PowerCell);
        const osg::ref_ptr<osg::Node> model = Jediwind::Props::buildPropModel(*cell);
        ASSERT_TRUE(model);
        EXPECT_TRUE(model->getBound().valid());
        EXPECT_EQ(Jediwind::Props::propKindFromName("cell"), Jediwind::Props::PropKind::PowerCell);
    }

    class JediwindBlasters : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/blasterrules.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["rules"] = mLua.script(text.str(), "blasterrules.lua");
            mLua.script(R"(
                T = rules.TYPE
                function bow(id, name, extra)
                    local r = { id = id, name = name, type = T.bow, model = 'w\\w_bow.nif', enchant = '', mwscript = '',
                        count = 1, chopMinDamage = 1, chopMaxDamage = 25, weight = 8, value = 50, health = 550 }
                    for k, v in pairs(extra or {}) do r[k] = v end
                    return r
                end
                function arrows(id, name, count, extra)
                    local r = { id = id, name = name, type = T.arrow, model = 'w\\w_arrow.nif', enchant = '',
                        mwscript = '', count = count, chopMinDamage = 1, chopMaxDamage = 3, weight = 0.1, value = 1 }
                    for k, v in pairs(extra or {}) do r[k] = v end
                    return r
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

    TEST_F(JediwindBlasters, theModelsAreJediwindsOwn)
    {
        EXPECT_TRUE(isBlasterGunModel(eval<std::string>("rules.pistolModel")));
        EXPECT_TRUE(isBlasterGunModel(eval<std::string>("rules.rifleModel")));
        EXPECT_EQ(blasterModelKind(eval<std::string>("rules.kinds.pistol.model")), BlasterModelKind::Pistol);
        EXPECT_EQ(blasterModelKind(eval<std::string>("rules.kinds.rifle.model")), BlasterModelKind::Rifle);
        const auto cell = Jediwind::Props::parsePropModelPath(eval<std::string>("rules.cellModel"));
        ASSERT_TRUE(cell.has_value());
        EXPECT_EQ(cell->mKind, Jediwind::Props::PropKind::PowerCell);
        EXPECT_TRUE(eval<bool>("rules.isOurs(rules.rifleModel)"));
        EXPECT_TRUE(eval<bool>("rules.isOurs('Jediwind\\\\Props\\\\Cell.FF401A.JWPROP')"));
        EXPECT_FALSE(eval<bool>("rules.isOurs('w\\\\w_crossbow.nif')"));
    }

    TEST_F(JediwindBlasters, questBowsAreNeverExchanged)
    {
        // The bows and arrows that scripts and dialogue of the three games look for.
        for (const char* id : { "ebony_bow_auriel", "ebony_bow_auriel_x", "longbow_shadows_unique",
                 "longbow_shadows_unique_x", "bonebiter_bow_unique", "steel longbow_carnius", "daedric long bow" })
            EXPECT_FALSE(eval<bool>(std::string("rules.replaceable(bow('") + id + "', 'A Bow'), false)")) << id;
        EXPECT_FALSE(eval<bool>("rules.replaceable(bow('EBONY_BOW_AURIEL', \"Auriel's Bow\"), false)")); // any case
        for (const char* id : { "ebony arrow_sadri", "bm_arrow_riekling_uni", "steel arrow_carnius", "silver arrow_thirsk_0",
                 "silver arrow_thirsk_9" })
            EXPECT_FALSE(eval<bool>(std::string("rules.replaceable(arrows('") + id + "', 'Arrow', 5), false)")) << id;
        // Enchanted, scripted, or looked for by a script (what the engine finds in whatever is loaded).
        EXPECT_FALSE(eval<bool>("rules.replaceable(bow('fiend longbow', 'Fiend Longbow', { enchant = 'fiend_longbow_en' }), false)"));
        EXPECT_FALSE(eval<bool>("rules.replaceable(bow('a bow', 'A Bow', { mwscript = 'someScript' }), false)"));
        EXPECT_FALSE(eval<bool>("rules.replaceable(bow('mod quest bow', 'Heirloom Bow'), true)"));
        // Plain ones are.
        EXPECT_TRUE(eval<bool>("rules.replaceable(bow('long bow', 'Long Bow'), false)"));
        EXPECT_TRUE(eval<bool>("rules.replaceable(bow('steel crossbow', 'Steel Crossbow', { type = T.crossbow }), false)"));
        EXPECT_TRUE(eval<bool>("rules.replaceable(arrows('chitin arrow', 'Chitin Arrow', 20), false)"));
        // Never something that is not a bow, crossbow, arrow or bolt, nor a blaster.
        EXPECT_FALSE(eval<bool>("rules.replaceable({ id = 'iron longsword', type = 1, model = 'w\\\\w_longsword.nif' }, false)"));
        EXPECT_FALSE(eval<bool>("rules.replaceable({ id = 'steel throwing star', type = 11, model = 'x.nif' }, false)"));
        EXPECT_FALSE(eval<bool>("rules.replaceable(bow('x', 'Blaster Rifle', { type = T.crossbow, model = rules.rifleModel }), false)"));
    }

    TEST_F(JediwindBlasters, someoneWithAQuestBowKeepsEverything)
    {
        // Ralyn Othravel: Auriel's Bow and plain arrows.
        EXPECT_TRUE(eval<bool>(
            "rules.plan({ bow('ebony_bow_auriel', \"Auriel's Bow\"), arrows('ebony arrow', 'Ebony Arrow', 20) }, {}) == nil"));
        // A plain bow beside a bow that a script looks for: still nothing.
        EXPECT_TRUE(eval<bool>("rules.plan({ bow('long bow', 'Long Bow'), bow('heirloom', 'Heirloom Bow', { scriptsUse = true }) },"
                               " {}) == nil"));
        EXPECT_TRUE(eval<bool>("rules.plan({ bow('long bow', 'Long Bow'), bow('fiend longbow', 'Fiend Longbow',"
                               " { enchant = 'fiend_longbow_en' }) }, {}) == nil"));
        // The player, the dead and weapon sellers; and those with no bow.
        const std::string plain = "{ bow('long bow', 'Long Bow'), arrows('iron arrow', 'Iron Arrow', 30) }";
        EXPECT_TRUE(eval<bool>("rules.plan(" + plain + ", { player = true }) == nil"));
        EXPECT_TRUE(eval<bool>("rules.plan(" + plain + ", { dead = true }) == nil"));
        EXPECT_TRUE(eval<bool>("rules.plan(" + plain + ", { sellsWeapons = true }) == nil"));
        EXPECT_TRUE(eval<bool>("rules.plan({ arrows('iron arrow', 'Iron Arrow', 30) }, {}) == nil"));
        EXPECT_TRUE(eval<bool>("rules.plan({ { id = 'iron longsword', type = 1, model = 'x.nif', count = 1 } }, {}) == nil"));
        EXPECT_TRUE(eval<bool>("rules.plan({}, {}) == nil"));
    }

    TEST_F(JediwindBlasters, anArcherGetsABlasterAndCells)
    {
        mLua.script("p = rules.plan({ bow('long bow', 'Long Bow'), arrows('iron arrow', 'Iron Arrow', 30),"
                    " arrows('arrow of wasting flame', 'Arrow of Wasting Flame', 5, { enchant = 'wasting flame' }),"
                    " { id = 'iron dagger', type = 0, model = 'x.nif', count = 1 } }, {})");
        EXPECT_EQ(eval<int>("#p.launchers"), 1);
        EXPECT_EQ(eval<std::string>("p.launchers[1]"), "long bow");
        EXPECT_EQ(eval<int>("#p.ammunition"), 1); // the enchanted arrows stay
        EXPECT_EQ(eval<std::string>("p.ammunition[1]"), "iron arrow");
        EXPECT_EQ(eval<int>("p.cells"), 0); // 30 shots already
        // With few or no arrows the archer is given cells up to the minimum.
        EXPECT_EQ(eval<int>("rules.plan({ bow('long bow', 'Long Bow'), arrows('iron arrow', 'Iron Arrow', 8) }, {}).cells"),
            eval<int>("rules.minimumCells") - 8);
        EXPECT_EQ(eval<int>("rules.plan({ bow('long bow', 'Long Bow') }, {}).cells"), eval<int>("rules.minimumCells"));
        // Someone who has a blaster already and no bow is left as they are; a bow beside it is still exchanged.
        const std::string blaster = "bow('b', 'Blaster Rifle', { type = T.crossbow, model = rules.rifleModel })";
        EXPECT_TRUE(eval<bool>("rules.plan({ " + blaster + " }, {}) == nil"));
        EXPECT_EQ(eval<int>("#rules.plan({ " + blaster + ", bow('short bow', 'Short Bow') }, {}).launchers"), 1);
    }

    TEST_F(JediwindBlasters, theBlasterIsWorthWhatTheBowWas)
    {
        mLua.script("b = rules.blasterFor(bow('chitin short bow', 'Chitin Short Bow',"
                    " { chopMinDamage = 1, chopMaxDamage = 10, weight = 2, value = 20, health = 400, enchantCapacity = 2 }))");
        EXPECT_EQ(eval<std::string>("b.kind"), "pistol");
        EXPECT_EQ(eval<std::string>("b.name"), "Chitin Blaster Pistol");
        EXPECT_EQ(eval<int>("b.type"), eval<int>("T.crossbow"));
        EXPECT_EQ(eval<int>("b.chopMinDamage"), 7); // a good draw: 1 + 0.7 * 9, rounded
        EXPECT_EQ(eval<int>("b.chopMaxDamage"), 7);
        EXPECT_EQ(eval<int>("b.value"), 20);
        EXPECT_EQ(eval<int>("b.health"), 400);
        EXPECT_TRUE(isBlasterGunModel(eval<std::string>("b.model")));

        mLua.script("c = rules.blasterFor(bow('steel crossbow', 'Steel Crossbow', { type = T.crossbow, chopMinDamage = 20,"
                    " chopMaxDamage = 20, weight = 10, value = 160 }))");
        EXPECT_EQ(eval<std::string>("c.kind"), "rifle");
        EXPECT_EQ(eval<std::string>("c.name"), "Steel Blaster Rifle");
        EXPECT_EQ(eval<int>("c.chopMinDamage"), 20);
        EXPECT_EQ(eval<int>("c.chopMaxDamage"), 20);

        EXPECT_EQ(eval<std::string>("rules.blasterFor(bow('long bow', 'Long Bow')).name"), "Blaster Rifle");
        EXPECT_EQ(eval<std::string>("rules.blasterFor(bow('steel longbow', 'Steel Longbow')).name"), "Steel Blaster Rifle");
        EXPECT_EQ(eval<std::string>("rules.blasterFor(bow('short bow', 'Short Bow')).kind"), "pistol");
        EXPECT_EQ(eval<std::string>("rules.material('Bonemold Long Bow')"), "Bonemold");
        EXPECT_EQ(eval<std::string>("rules.material('Huntsman Crossbow')"), "Huntsman");
        EXPECT_EQ(eval<std::string>("rules.material('Arrow')"), "");

        mLua.script("a = rules.cellFor(arrows('chitin arrow', 'Chitin Arrow', 20, { chopMinDamage = 1, chopMaxDamage = 2 }))");
        EXPECT_EQ(eval<std::string>("a.name"), "Chitin Power Cell");
        EXPECT_EQ(eval<int>("a.type"), eval<int>("T.bolt"));
        EXPECT_EQ(eval<int>("a.chopMaxDamage"), 2);
        EXPECT_EQ(eval<std::string>("rules.cellFor(arrows('steel bolt', 'Steel Bolt', 5)).name"), "Steel Power Cell");
    }
}
