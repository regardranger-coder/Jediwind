#include "fixtures.hpp"

#include <components/files/conversion.hpp>
#include <components/jediwind/installation.hpp>
#include <components/vfs/filesystemarchive.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pk3archive.hpp>

#include <gtest/gtest.h>

#include <fstream>
#include <iterator>

namespace
{
    using namespace JediwindTest;

    std::unique_ptr<VFS::Pk3Archive> makeArchive(const ZipBuilder& builder, const std::string& name)
    {
        return std::make_unique<VFS::Pk3Archive>(
            std::make_unique<Jediwind::Pk3::ZipFile>(Jediwind::Pk3::makeMemorySource(builder.build(), name)), name);
    }

    std::string readAll(const VFS::Manager& vfs, std::string_view path)
    {
        auto stream = vfs.get(VFS::Path::Normalized(path));
        return std::string(std::istreambuf_iterator<char>(*stream), {});
    }

    struct TempDir
    {
        std::filesystem::path mPath;
        explicit TempDir(const std::string& name)
            : mPath(std::filesystem::temp_directory_path() / name)
        {
            std::filesystem::remove_all(mPath);
            std::filesystem::create_directories(mPath);
        }
        ~TempDir() { std::filesystem::remove_all(mPath); }

        void write(const std::filesystem::path& relative, const std::vector<char>& bytes) const
        {
            std::filesystem::create_directories((mPath / relative).parent_path());
            std::ofstream(mPath / relative, std::ios::binary).write(bytes.data(), bytes.size());
        }
    };

    TEST(JediwindPk3Archive, mountsUnderPrivateNamespace)
    {
        ZipBuilder builder;
        builder.add("Models/Players/_humanoid/animation.cfg", "BOTH_STAND1 0 2 0 20\n");
        VFS::Manager vfs;
        vfs.addArchive(makeArchive(builder, "assets1.pk3"));
        vfs.buildIndex();

        EXPECT_TRUE(vfs.exists(VFS::Path::Normalized("jediacademy/models/players/_humanoid/animation.cfg")));
        EXPECT_FALSE(vfs.exists(VFS::Path::Normalized("models/players/_humanoid/animation.cfg")));
        EXPECT_EQ(readAll(vfs, "JediAcademy\\Models\\Players\\_humanoid\\animation.cfg"), "BOTH_STAND1 0 2 0 20\n");
    }

    TEST(JediwindPk3Archive, cannotShadowMorrowindResources)
    {
        // A PK3 that happens to contain Morrowind-style paths must not replace them.
        TempDir dataDir("jediwind_vfs_collision");
        const std::string original = "morrowind mesh";
        dataDir.write("meshes/base_anim.nif", std::vector<char>(original.begin(), original.end()));

        ZipBuilder builder;
        builder.add("meshes/base_anim.nif", "foreign mesh");
        VFS::Manager vfs;
        vfs.addArchive(makeArchive(builder, "evil.pk3"));
        vfs.addArchive(std::make_unique<VFS::FileSystemArchive>(dataDir.mPath));
        vfs.buildIndex();

        EXPECT_EQ(readAll(vfs, "meshes/base_anim.nif"), original);
        EXPECT_EQ(readAll(vfs, "jediacademy/meshes/base_anim.nif"), "foreign mesh");
    }

    TEST(JediwindPk3Archive, laterArchivesOverrideEarlierOnes)
    {
        ZipBuilder first;
        first.add("shared.txt", "from assets0");
        first.add("only0.txt", "zero");
        ZipBuilder second;
        second.add("shared.txt", "from assets1");
        VFS::Manager vfs;
        vfs.addArchive(makeArchive(first, "assets0.pk3"));
        vfs.addArchive(makeArchive(second, "assets1.pk3"));
        vfs.buildIndex();

        EXPECT_EQ(readAll(vfs, "jediacademy/shared.txt"), "from assets1");
        EXPECT_EQ(readAll(vfs, "jediacademy/only0.txt"), "zero");
    }

    TEST(JediwindPk3Archive, containsAndDirectoriesAreHandled)
    {
        ZipBuilder builder;
        builder.add("models/", "", 0);
        builder.add("models/a.glm", "x");
        auto archive = makeArchive(builder, "a.pk3");
        EXPECT_TRUE(archive->contains(VFS::Path::Normalized("jediacademy/models/a.glm")));
        EXPECT_FALSE(archive->contains(VFS::Path::Normalized("jediacademy/models/")));
        EXPECT_FALSE(archive->contains(VFS::Path::Normalized("models/a.glm")));
    }

    TEST(JediwindInstallation, resolvesRootGameDataOrBase)
    {
        TempDir root("jediwind_install");
        ZipBuilder builder;
        builder.add("a.txt", "a");
        root.write("GameData/base/assets0.pk3", builder.build());
        const auto base = root.mPath / "GameData" / "base";

        EXPECT_EQ(Jediwind::resolveBaseDirectory(root.mPath), base);
        EXPECT_EQ(Jediwind::resolveBaseDirectory(root.mPath / "GameData"), base);
        EXPECT_EQ(Jediwind::resolveBaseDirectory(base), base);
        EXPECT_FALSE(Jediwind::resolveBaseDirectory(root.mPath / "missing"));
        EXPECT_FALSE(Jediwind::resolveBaseDirectory({}));
    }

    TEST(JediwindInstallation, ordersArchivesCaseInsensitivelyAndSkipsCorruptOnes)
    {
        TempDir base("jediwind_order");
        ZipBuilder a;
        a.add("x.txt", "from assets0");
        ZipBuilder b;
        b.add("x.txt", "from Assets1");
        base.write("Assets1.pk3", b.build());
        base.write("assets0.pk3", a.build());
        base.write("broken.pk3", std::vector<char>(64, 'z'));
        base.write("readme.txt", std::vector<char>(4, 'r'));

        const auto list = Jediwind::listPk3Archives(base.mPath);
        ASSERT_EQ(list.size(), 3u);
        EXPECT_EQ(list[0].filename(), "assets0.pk3");
        EXPECT_EQ(list[1].filename(), "Assets1.pk3");

        VFS::Manager vfs;
        EXPECT_EQ(Jediwind::registerJediAcademyArchives(vfs, base.mPath), 2u);
        vfs.buildIndex();
        EXPECT_EQ(readAll(vfs, "jediacademy/x.txt"), "from Assets1");
    }
}
