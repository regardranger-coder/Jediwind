#include <components/jediwind/rpg/starwind.hpp>

#include <gtest/gtest.h>
#include <yaml-cpp/yaml.h>

#include <filesystem>
#include <string>

namespace
{
    using namespace Jediwind::Rpg;

    TEST(JediwindStarwind, isToldByItsOwnMasters)
    {
        EXPECT_TRUE(isStarwind({ "builtin.omwscripts", "Morrowind.esm", "StarwindRemasteredV1.15.esm" }));
        EXPECT_TRUE(isStarwind({ "starwindremasteredpatch.ESM" }));
        EXPECT_FALSE(isStarwind({}));
        // Morrowind with Starwind's encounters or its ruins on Vvardenfell stays Morrowind.
        EXPECT_FALSE(isStarwind({ "Morrowind.esm", "Jediwind-Starwind.esp", "StarwindVvardenfell.ESP" }));
    }

    TEST(JediwindStarwind, onePoolOfForce)
    {
        EXPECT_FLOAT_EQ(unitedForce(80.f, 80.f, 80.f, 120.f), 80.f);
        EXPECT_FLOAT_EQ(unitedForce(80.f, 50.f, 80.f, 120.f), 50.f); // an ability of 30
        EXPECT_FLOAT_EQ(unitedForce(80.f, 80.f, 60.f, 120.f), 60.f); // a push of 20
        EXPECT_FLOAT_EQ(unitedForce(80.f, 50.f, 60.f, 120.f), 30.f); // both at once
        EXPECT_FLOAT_EQ(unitedForce(80.f, 100.f, 85.f, 120.f), 105.f); // a potion while it comes back
        EXPECT_FLOAT_EQ(unitedForce(20.f, 0.f, 0.f, 120.f), 0.f);
        EXPECT_FLOAT_EQ(unitedForce(110.f, 120.f, 120.f, 120.f), 120.f);
        EXPECT_FLOAT_EQ(unitedForce(80.f, 80.f, 80.f, -5.f), 0.f);
    }

    TEST(JediwindStarwind, itsTextsReplaceJediwindsAndUseItsNames)
    {
        const std::filesystem::path folder
            = std::filesystem::path{ OPENMW_PROJECT_SOURCE_DIR } / "files" / "data" / "l10n" / "Jediwind";
        const YAML::Node english = YAML::LoadFile((folder / "en.yaml").string());
        const YAML::Node starwind = YAML::LoadFile((folder / "starwind.yaml").string());
        for (const auto& entry : starwind)
            EXPECT_TRUE(english[entry.first.as<std::string>()]) << entry.first.as<std::string>();
        // Every text the player can see with Starwind, hudMagicka aside (it has no such bar).
        for (const auto& entry : english)
        {
            const std::string key = entry.first.as<std::string>();
            if (key == "hudMagicka")
                continue;
            const std::string text = (starwind[key] ? starwind[key] : entry.second).as<std::string>();
            for (const char* name : { "Magicka", "Mysticism", "Willpower", "Agility", "Endurance", "Personality",
                     "Blunt Weapon", "atigue", " gold ", "Gold:", "Morrowind" })
                EXPECT_EQ(text.find(name), std::string::npos) << key << " says " << name;
        }
    }
}
