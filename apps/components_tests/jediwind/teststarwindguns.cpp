// Starwind's blasters fired as Jediwind's guns: the rules
// (files/data/scripts/jediwind/starwindguns.lua, run in a plain Lua state, as the
// module uses no game API), their model paths, and how a mesh made for
// Morrowind's hands is turned into a gun's own axes.

#include <components/jediwind/saber/blastermodel.hpp>
#include <components/misc/strings/lower.hpp>

#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <sol/sol.hpp>

namespace
{
    using namespace Jediwind::Saber;

    class JediwindStarwindGuns : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            mLua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
            const std::filesystem::path path
                = std::filesystem::path(OPENMW_PROJECT_SOURCE_DIR) / "files/data/scripts/jediwind/starwindguns.lua";
            std::ifstream file(path, std::ios::binary);
            ASSERT_TRUE(file.good()) << path;
            std::stringstream text;
            text << file.rdbuf();
            mLua["s"] = mLua.script(text.str(), "starwindguns.lua");
        }

        template <class T>
        T eval(const std::string& expression)
        {
            return mLua.script("return " + expression).get<T>();
        }

        sol::state mLua;
    };

    TEST_F(JediwindStarwindGuns, everyGunFiresAsOneOfOursAndKeepsItsLook)
    {
        mLua.script("source = { model = 'Ig\\\\Weapons\\\\BlasterRifle.nif', type = 10, chopMinDamage = 1, chopMaxDamage = 15 }");
        std::set<std::string> used;
        for (const auto& [key, value] : mLua["s"]["guns"].get<sol::table>())
        {
            const std::string id = key.as<std::string>();
            const std::string kind = value.as<std::string>();
            EXPECT_EQ(id, Misc::StringUtils::lowerCase(id));
            EXPECT_FALSE(mLua["s"]["kept"][id].valid()) << id;
            const sol::table fields = mLua["s"]["gunFields"](kind, mLua["source"]);
            const std::string model = fields["model"].get<std::string>();
            ASSERT_TRUE(blasterGun(model).has_value()) << id << " " << model;
            EXPECT_EQ(blasterGun(model), Jediwind::Weapons::gunFromName(kind)) << id;
            EXPECT_EQ(parseBlasterModelPath(model)->mMesh, "meshes/ig/weapons/blasterrifle.nif");
            EXPECT_EQ(fields["type"].get<int>(), 10) << id; // the engine's trigger is for crossbows
            for (const char* own : { "name", "icon", "enchant", "mwscript" })
                EXPECT_FALSE(fields[own].valid()) << id << " " << own;
            used.insert(kind);
        }
        EXPECT_EQ(used, (std::set<std::string>{ "pistol", "dl44", "rifle", "tusken", "disruptor", "bowcaster",
                            "repeater", "flechette", "demp2" }));
    }

    TEST_F(JediwindStarwindGuns, aGunOfManyBoltsHitsSofterWithEach)
    {
        mLua.script(R"(
            local source = { model = 'a.nif', type = 10, chopMinDamage = 1, chopMaxDamage = 20 }
            rifle = s.gunFields('rifle', source)
            repeater = s.gunFields('repeater', source)
            none = s.gunFields('repeater', { model = 'a.nif', type = 10, chopMinDamage = 0, chopMaxDamage = 0 }))");
        EXPECT_EQ(eval<int>("rifle.chopMaxDamage"), 20);
        EXPECT_EQ(eval<int>("repeater.chopMaxDamage"), 8);
        EXPECT_EQ(eval<int>("repeater.chopMinDamage"), 1); // never rounded away
        EXPECT_EQ(eval<int>("none.chopMaxDamage"), 0);
        EXPECT_TRUE(eval<bool>("s.gunFields('rifle', { model = 'jediwind/blasters/rifle.jwblaster', type = 10 }) == nil"));
    }

    TEST_F(JediwindStarwindGuns, theModelPathSaysHowTheMeshIsHeld)
    {
        const auto pistol = parseBlasterModelPath(eval<std::string>("s.model('dl44', 'meshes/vd/dl44pistol.nif', 9)"));
        ASSERT_TRUE(pistol.has_value());
        EXPECT_EQ(pistol->mHold, GunMeshHold::Bow);
        EXPECT_EQ(pistol->mKind, BlasterModelKind::Pistol);
        EXPECT_EQ(pistol->mMesh, "meshes/vd/dl44pistol.nif");
        EXPECT_FALSE(pistol->mView);
        EXPECT_EQ(parseBlasterModelPath(eval<std::string>("s.model('dl44', 'Ig\\\\Weapons\\\\DisruptorPistol.nif', 10)"))->mHold,
            GunMeshHold::Flipped);

        // As a record has it, without "meshes/"; a name with a point and a space in it.
        const std::string view = blasterViewModelPath("jediwind/blasters/rifle.crossbow/jw/w/gr 1.5 round.jwblaster");
        const auto name = parseBlasterModelPath(view);
        ASSERT_TRUE(name.has_value()) << view;
        EXPECT_TRUE(name->mView);
        EXPECT_EQ(name->mMesh, "meshes/jw/w/gr 1.5 round.nif");
        EXPECT_FALSE(blasterGun(view).has_value()); // a view is nobody's weapon
        EXPECT_EQ(blasterViewModelPath("jediwind/blasters/rifle.jwblaster"), blasterViewModelPath(Jediwind::Weapons::Gun::Blaster));
        EXPECT_TRUE(blasterViewModelPath("w/w_crossbow.nif").empty());

        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/blasters/rifle/a.jwblaster").has_value());
        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/blasters/rifle.sling/a.jwblaster").has_value());
        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/blasters/crossbow.bow/a.jwblaster").has_value());
        EXPECT_FALSE(parseBlasterModelPath("meshes/jediwind/blasters/rifle.bow/.jwblaster").has_value());
    }

    /// A long flat bar from the hand to `length` ahead, as triangles, put into a file's space by `place`.
    std::vector<osg::Vec3f> bar(const osg::Matrixf& place)
    {
        std::vector<osg::Vec3f> result;
        // Two strips of unlike height, so that only the level edges agree and not the diagonals.
        for (const float top : { 8.f, 14.f })
            for (const osg::Vec3f& corner : { osg::Vec3f(-10, 0, 4), osg::Vec3f(50, 0, 4), osg::Vec3f(50, 0, top),
                     osg::Vec3f(-10, 0, 4), osg::Vec3f(50, 0, top), osg::Vec3f(-10, 0, top) })
                result.push_back(corner * place);
        return result;
    }

    TEST(JediwindGunMesh, isTurnedWithItsBarrelLevelAheadAndItsTopUp)
    {
        // The turn each kind of file needs, undone, with the barrel tipped 22 degrees down and 4 aside.
        const osg::Matrixf tipped = osg::Matrixf::rotate(osg::DegreesToRadians(4.f), osg::Vec3f(0, 0, 1))
            * osg::Matrixf::rotate(osg::DegreesToRadians(22.f), osg::Vec3f(0, 1, 0));
        for (const GunMeshHold hold : { GunMeshHold::Crossbow, GunMeshHold::Bow, GunMeshHold::Flipped })
        {
            const osg::Matrixf file = tipped * osg::Matrixf::inverse(gunMeshFrame({}, hold));
            const std::vector<osg::Vec3f> mesh = bar(file);
            const osg::Matrixf frame = gunMeshFrame(mesh, hold);
            const osg::Vec3f ahead = osg::Matrixf::transform3x3(osg::Vec3f(1, 0, 0), file * frame);
            const osg::Vec3f top = osg::Matrixf::transform3x3(osg::Vec3f(0, 0, 1), file * frame);
            EXPECT_GT(ahead.x(), 0.999f) << static_cast<int>(hold);
            EXPECT_GT(top.z(), 0.99f) << static_cast<int>(hold);
            const osg::Vec3f muzzle = gunMeshMuzzle(mesh, frame);
            EXPECT_NEAR(muzzle.x(), 50.f, 0.5f);
            EXPECT_NEAR(muzzle.z(), 9.f, 1.f);
            // The hand stays where it was.
            EXPECT_LT((osg::Vec3f() * frame).length(), 1e-4f);
        }
        // A crossbow's barrel is +Y and its top -X; a bow's, held in the left hand, +X and +Y.
        EXPECT_GT((osg::Vec3f(0, 1, 0) * gunMeshFrame({}, GunMeshHold::Crossbow)).x(), 0.999f);
        EXPECT_GT((osg::Vec3f(-1, 0, 0) * gunMeshFrame({}, GunMeshHold::Crossbow)).z(), 0.999f);
        EXPECT_GT((osg::Vec3f(1, 0, 0) * gunMeshFrame({}, GunMeshHold::Bow)).x(), 0.999f);
        EXPECT_GT((osg::Vec3f(0, 1, 0) * gunMeshFrame({}, GunMeshHold::Bow)).z(), 0.999f);
    }
}
