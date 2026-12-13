// Starwind's lightsabers as Jediwind's: the rules
// (files/data/scripts/jediwind/starwindsabers.lua and crystalrules.lua, run in a
// plain Lua state, as the modules use no game API), their model paths, and how
// the blade drawn into such a mesh is exchanged for Jediwind's own.

#include <components/jediwind/saber/saberloader.hpp>
#include <components/jediwind/saber/sabermodel.hpp>

#include <osg/ComputeBoundsVisitor>
#include <osg/Geometry>
#include <osg/MatrixTransform>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    using namespace Jediwind::Saber;

    class JediwindStarwindSabers : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            load("c", "crystalrules.lua");
            load("s", "starwindsabers.lua");
            mLua.script(R"(
                function weapon(name, model, type, least, most)
                    return { name = name, model = model, type = type, speed = 1.2, reach = 1, weight = 5, health = 1000,
                        value = 1500, chopMinDamage = least, chopMaxDamage = most, slashMinDamage = least,
                        slashMaxDamage = most, thrustMinDamage = least, thrustMaxDamage = most }
                end
                -- The record as the load script leaves it.
                function forged(source)
                    local fields, crystal = s.fields(source, c)
                    for key, value in pairs(source) do
                        if fields[key] == nil then fields[key] = value end
                    end
                    return fields, crystal
                end
            )");
        }

        void load(const std::string& global, const std::string& name)
        {
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind" / name;
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua[global] = mLua.script(text.str(), name);
        }

        template <class T>
        T eval(const std::string& expression)
        {
            return mLua.script("return " + expression).get<T>();
        }

        sol::state mLua;
    };

    TEST_F(JediwindStarwindSabers, areKnownByTheirMeshes)
    {
        EXPECT_EQ(eval<std::string>(R"(s.saberOfModel('lg\\weapon\\l_bl_cl.nif').hilt)"), "lg/weapon/l_bl_cl");
        EXPECT_EQ(eval<std::string>(R"(s.saberOfModel('meshes/lg/weapon/s_ye_sw_b.nif').crystal)"), "yellow");
        EXPECT_EQ(eval<std::string>(R"(s.saberOfModel('meshes/lg/weapon/tw_rd_sp.nif').shape)"), "double");
        EXPECT_EQ(eval<std::string>(R"(s.saberOfModel('Ig\\Weapons\\DarkSaber.nif').crystal)"), "void");
        EXPECT_EQ(eval<std::string>(R"(s.saberOfModel('lg\\weapon\\SpSilver.nif').crystal)"), "white");
        EXPECT_TRUE(eval<bool>(R"(s.saberOfModel('Ig\\Weapons\\ElectroBlade.nif') == nil)"));
        EXPECT_TRUE(eval<bool>(R"(s.saberOfModel('w\\W_spear.nif') == nil)"));
        EXPECT_TRUE(eval<bool>(R"(s.fields(weapon('x', 'lg\\weapon\\l_bl_cl.nif', 11, 1, 2), c) == nil)")); // thrown
    }

    TEST_F(JediwindStarwindSabers, becomeJediwindSabersOnTheirOwnHilts)
    {
        mLua.script(R"(red, crystal = forged(weapon('Red Lightsaber', 'lg\\weapon\\l_rd_cl.nif', 4, 20, 65)))");
        EXPECT_EQ(eval<std::string>("red.model"), "meshes/jediwind/sabers/lg/weapon/l_rd_cl.red.jwsaber");
        EXPECT_EQ(eval<std::string>("crystal"), "red");
        EXPECT_EQ(eval<int>("red.type"), 3); // one hand, the same skill
        EXPECT_EQ(eval<std::string>("red.mwscript"), "");
        EXPECT_EQ(eval<int>("red.chopMaxDamage"), 78); // a bled crystal's
        EXPECT_TRUE(isSaberModel(eval<std::string>("red.model")));
        EXPECT_FALSE(isEverydaySaberModel(eval<std::string>("red.model")));
        const auto name = parseSaberModelPath(eval<std::string>("red.model"));
        ASSERT_TRUE(name);
        EXPECT_EQ(name->mSaber, "lg/weapon/l_rd_cl");
        EXPECT_TRUE(isHiltMesh(name->mSaber));
        EXPECT_EQ(name->mColor, "red");
        EXPECT_FALSE(isHiltMesh("single_1"));

        EXPECT_EQ(eval<int>(R"(s.fields(weapon('', 'Ig\\Weapons\\Lightsabblue.nif', 2, 1, 2), c).type)"), 1);
        EXPECT_EQ(eval<int>(R"(s.fields(weapon('', 'lg\\weapon\\tw_bl_cl.nif', 5, 1, 2), c).type)"), 5);
        EXPECT_EQ(eval<int>(R"(s.fields(weapon('', 'lg\\weapon\\sp_bl_o.nif', 6, 1, 2), c).type)"), 6);

        // The conjured one works, but cannot be opened.
        mLua.script(R"(joke, crystal = forged(weapon('Schwartz Saber', 'Ig\\Weapons\\dildosaber.nif', 1, 15, 60)))");
        EXPECT_TRUE(eval<bool>("crystal == nil and joke.enchant == nil and joke.chopMaxDamage == 60"));
        EXPECT_TRUE(parseSaberModelPath(eval<std::string>("joke.model")));
        EXPECT_TRUE(eval<bool>("c.parseModel(joke.model) == nil"));
    }

    TEST_F(JediwindStarwindSabers, keepTheirHiltNameAndNumbersWhenModified)
    {
        mLua.script(R"(
            red = forged(weapon("Guardian's Red Lightsaber", 'lg\\weapon\\s_rd_sw.nif', 3, 15, 55))
            hilt = c.hiltOfRecord(red)
            parts = c.parseModel(red.model)
            parts.source = 'SW_LightSabGrdRed'
        )");
        EXPECT_EQ(eval<std::string>("hilt.kind"), "single");
        EXPECT_EQ(eval<int>("hilt.chop[1]"), 15);
        EXPECT_EQ(eval<int>("hilt.chop[2]"), 55);
        // As it came.
        EXPECT_EQ(eval<int>("c.saber(parts, hilt).chop[2]"), eval<int>("red.chopMaxDamage"));
        EXPECT_EQ(eval<int>("c.saber(parts, hilt).value"), 1500);
        EXPECT_EQ(eval<std::string>("c.saber(parts, hilt).name"), "Guardian's Red Lightsaber");

        mLua.script("parts.crystal = 'green'; parts.lens = 'needle'; new = c.saber(parts, hilt)");
        EXPECT_EQ(eval<std::string>("new.model"), "meshes/jediwind/sabers/lg/weapon/s_rd_sw.green.rapier.jwsaber");
        EXPECT_EQ(eval<std::string>("new.name"), "Guardian's Needle Green Lightsaber");
        EXPECT_EQ(eval<int>("new.chop[2]"), 47); // 55 and the lens's 0.85
        EXPECT_FLOAT_EQ(eval<float>("new.reach"), 1.2f);
        EXPECT_EQ(eval<std::string>("c.key(parts)"), "sw_lightsabgrdred/green/needle");
        mLua.script("back = c.parseModel(new.model)");
        EXPECT_EQ(eval<std::string>("back.hilt"), "lg/weapon/s_rd_sw");
        EXPECT_EQ(eval<std::string>("back.crystal"), "green");
        EXPECT_EQ(eval<std::string>("back.lens"), "needle");
        const auto name = parseSaberModelPath(eval<std::string>("new.model"));
        ASSERT_TRUE(name);
        EXPECT_EQ(name->mSaber, "lg/weapon/s_rd_sw");
        EXPECT_EQ(name->mForm, BladeForm::Rapier);

        mLua.script(R"(
            function renamed(name, model, crystal, lens)
                local record = forged(weapon(name, model, 5, 10, 75))
                local parts = c.parseModel(record.model)
                parts.crystal, parts.lens = crystal, lens
                return c.saber(parts, c.hiltOfRecord(record)).name
            end
        )");
        EXPECT_EQ(eval<std::string>(R"(renamed("Darksaber", 'Ig\\Weapons\\DarkSaber.nif', 'blue', 'none'))"),
            "Darksaber (Blue)");
        EXPECT_EQ(eval<std::string>(R"(renamed("Jaina'sDouble-Bladed Lightsaber", 'Ig\\Weapons\\LightDblJaina.nif', 'red', 'cracked'))"),
            "Jaina's Unstable Double-Bladed Lightsaber");
        // Without its hilt's numbers there is no such saber.
        EXPECT_TRUE(eval<bool>("c.saber(parts) == nil"));
        EXPECT_TRUE(eval<bool>("c.hiltOfRecord({ model = 'meshes/jediwind/sabers/single_1.blue.jwsaber' }) == nil"));
    }

    TEST_F(JediwindStarwindSabers, iconsAndCrystalsOfTheirOwn)
    {
        EXPECT_EQ(eval<std::string>("s.iconKeys('lg/weapon/l_bl_cl', 'green')[1]"),
            eval<std::string>("s.iconKeys('lg/weapon/l_gr_cl', 'green')[1]"));
        EXPECT_NE(eval<std::string>("s.iconKeys('lg/weapon/l_bl_cl', 'green')[1]"),
            eval<std::string>("s.iconKeys('lg/weapon/l_bl_clb', 'green')[1]"));
        EXPECT_EQ(eval<std::string>("s.iconKeys('lg/weapon/tw_bl_cl', 'orange')[2]"),
            eval<std::string>("s.iconKeys('ig/weapons/lightdbloran', 'orange')[2]"));

        mLua.script(R"(kind, id = c.partOfModel('meshes\\SWE\\CrystalSilver.nif'))");
        EXPECT_EQ(eval<std::string>("kind"), "crystal");
        EXPECT_EQ(eval<std::string>("id"), "white");
        EXPECT_TRUE(eval<bool>(R"(c.partOfModel('SWE\\CrystalMystery.nif') == nil)"));
    }

    osg::ref_ptr<osg::Geometry> box(const osg::Vec3f& low, const osg::Vec3f& high)
    {
        osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array;
        for (int i = 0; i < 8; ++i)
            vertices->push_back(
                osg::Vec3f(i & 1 ? high.x() : low.x(), i & 2 ? high.y() : low.y(), i & 4 ? high.z() : low.z()));
        osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
        geometry->setVertexArray(vertices);
        geometry->addPrimitiveSet(new osg::DrawArrays(GL_POINTS, 0, 8));
        return geometry;
    }

    osg::BoundingBox visibleBounds(osg::Node& node)
    {
        osg::ComputeBoundsVisitor visitor;
        node.accept(visitor);
        return visitor.getBoundingBox();
    }

    // Jediwind's blades end in a rounded tip beyond their length.
    constexpr float sTipCap = 1.5f;

    // Where a blade starts and ends, in the mesh's units.
    std::pair<osg::Vec3f, osg::Vec3f> ends(osg::MatrixTransform& blade)
    {
        const osg::Matrixf frame = blade.getMatrix();
        return { osg::Vec3f() * frame, osg::Vec3f(0, 0, findBladeLength(blade)) * frame };
    }

    TEST(JediwindMeshHilt, aSingleSabersBladeIsExchanged)
    {
        osg::ref_ptr<osg::Group> mesh = new osg::Group; // as lg/weapon/l_bl_cl.nif
        mesh->addChild(box({ -1.6f, -12, -1.6f }, { 1.6f, 11.4f, 1.6f }));
        mesh->addChild(box({ -8.2f, 6.8f, -0.1f }, { 8.2f, 23, -0.1f }));
        mesh->addChild(box({ -2.5f, 11.5f, -2.5f }, { 2.5f, 82.8f, 2.5f }));
        const auto model = buildMeshHiltSaberModel(mesh, bladeLook("blue"));
        const auto blades = findBlades(*model);
        ASSERT_EQ(blades.size(), 1u);
        EXPECT_EQ(blades[0]->getNodeMask(), 0u);
        const auto [base, tip] = ends(*blades[0]);
        EXPECT_NEAR((base - osg::Vec3f(0, 11.5f, 0)).length(), 0.f, 1e-3f);
        EXPECT_NEAR((tip - osg::Vec3f(0, 82.8f, 0)).length(), 0.f, sTipCap);
        EXPECT_NEAR(visibleBounds(*model).yMax(), 11.4f, 1e-3f); // unlit: the hilt only
        EXPECT_NEAR(visibleBounds(*model).xMax(), 1.6f, 1e-3f);
        EXPECT_THROW(buildMeshHiltSaberModel(mesh, bladeLook("blue")), std::runtime_error); // no blade left
        EXPECT_THROW(buildMeshHiltSaberModel(nullptr, bladeLook("blue")), std::runtime_error);
    }

    TEST(JediwindMeshHilt, aDoubleBladedSaberHasTwoBladesAndAPikeOne)
    {
        osg::ref_ptr<osg::Group> mesh = new osg::Group; // as ig/weapons/lightdblblue.nif
        mesh->addChild(box({ -1.2f, -76.2f, -1.2f }, { 1.2f, 75.4f, 1.2f }));
        mesh->addChild(box({ -0.7f, 7.9f, -0.6f }, { 0.7f, 74.8f, 0.6f }));
        mesh->addChild(box({ -0.7f, -75.6f, -0.6f }, { 0.7f, -8.7f, 0.6f }));
        mesh->addChild(box({ -1.5f, -29.4f, -1.5f }, { 1.5f, 28, 1.5f }));
        const auto model = buildMeshHiltSaberModel(mesh, bladeLook("blue"));
        const auto blades = findBlades(*model);
        ASSERT_EQ(blades.size(), 2u);
        EXPECT_NEAR(ends(*blades[0]).first.y(), 27.4f, 1e-3f);
        EXPECT_NEAR(ends(*blades[0]).second.y(), 75.4f, sTipCap);
        EXPECT_NEAR(ends(*blades[1]).first.y(), -28.8f, 1e-3f);
        EXPECT_NEAR(ends(*blades[1]).second.y(), -76.2f, sTipCap);
        EXPECT_NEAR(visibleBounds(*model).yMin(), -29.4f, 1e-3f);
        EXPECT_NEAR(visibleBounds(*model).yMax(), 28.f, 1e-3f);

        osg::ref_ptr<osg::Group> pike = new osg::Group; // as lg/weapon/sp_bl_b.nif
        pike->addChild(box({ -2.5f, 18.5f, -2.6f }, { 2.5f, 74.9f, 2.4f }));
        pike->addChild(box({ -2.6f, -71.5f, -2 }, { 2.6f, 22.4f, 2.9f }));
        const auto pikeModel = buildMeshHiltSaberModel(pike, bladeLook("blue"));
        EXPECT_EQ(findBlades(*pikeModel).size(), 1u);
        EXPECT_NEAR(visibleBounds(*pikeModel).yMin(), -71.5f, 1e-3f);
    }
}
