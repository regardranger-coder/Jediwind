#ifndef OPENMW_COMPONENTS_VFS_PK3ARCHIVE_H
#define OPENMW_COMPONENTS_VFS_PK3ARCHIVE_H

#include "archive.hpp"
#include "file.hpp"

#include <components/jediwind/pk3/zipfile.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace VFS
{
    class Pk3Archive;

    class Pk3ArchiveFile final : public File
    {
    public:
        Pk3ArchiveFile(const Jediwind::Pk3::ZipEntry* entry, const Pk3Archive* archive)
            : mEntry(entry)
            , mArchive(archive)
        {
        }

        Files::IStreamPtr open() override;
        std::filesystem::file_time_type getLastModified() const override;
        std::string getStem() const override;

    private:
        const Jediwind::Pk3::ZipEntry* mEntry;
        const Pk3Archive* mArchive;
    };

    /// Exposes a Jedi Academy PK3 through the OpenMW VFS under a private
    /// namespace prefix (default "jediacademy/"). Foreign paths such as
    /// "models/players/_humanoid/_humanoid.gla" therefore become
    /// "jediacademy/models/players/_humanoid/_humanoid.gla" and can never
    /// shadow Morrowind's own "meshes/" or "textures/" resources.
    class Pk3Archive final : public Archive
    {
    public:
        static constexpr std::string_view sDefaultMountPrefix = "jediacademy/";

        Pk3Archive(const std::filesystem::path& path, std::string_view mountPrefix = sDefaultMountPrefix);
        Pk3Archive(std::unique_ptr<Jediwind::Pk3::ZipFile> zip, std::filesystem::path path,
            std::string_view mountPrefix = sDefaultMountPrefix);

        void listResources(FileMap& out) override;
        bool contains(Path::NormalizedView file) const override;
        std::string getDescription() const override;

        const Jediwind::Pk3::ZipFile& getZip() const { return *mZip; }
        const std::filesystem::path& getPath() const { return mPath; }

    private:
        void index();

        std::unique_ptr<Jediwind::Pk3::ZipFile> mZip;
        std::filesystem::path mPath;
        std::string mPrefix;
        std::vector<Pk3ArchiveFile> mResources;
        std::vector<Path::Normalized> mNames; // parallel to mResources
        std::vector<Path::Normalized> mSortedNames;
    };
}

#endif
