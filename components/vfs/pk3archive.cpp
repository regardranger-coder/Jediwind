#include "pk3archive.hpp"

#include <components/bsa/memorystream.hpp>
#include <components/files/conversion.hpp>

#include <algorithm>
#include <cstring>

namespace VFS
{
    Files::IStreamPtr Pk3ArchiveFile::open()
    {
        std::vector<char> bytes = mArchive->getZip().read(*mEntry);
        auto stream = std::make_unique<Bsa::MemoryInputStream>(bytes.size());
        if (!bytes.empty())
            std::memcpy(stream->getRawData(), bytes.data(), bytes.size());
        return stream;
    }

    std::filesystem::file_time_type Pk3ArchiveFile::getLastModified() const
    {
        return std::filesystem::last_write_time(mArchive->getPath());
    }

    std::string Pk3ArchiveFile::getStem() const
    {
        std::string_view name = mEntry->mName;
        const auto slash = name.find_last_of('/');
        if (slash != std::string_view::npos)
            name.remove_prefix(slash + 1);
        const auto dot = name.find_last_of('.');
        if (dot != std::string_view::npos && dot != 0)
            name = name.substr(0, dot);
        return std::string(name);
    }

    Pk3Archive::Pk3Archive(const std::filesystem::path& path, std::string_view mountPrefix)
        : Pk3Archive(std::make_unique<Jediwind::Pk3::ZipFile>(path), path, mountPrefix)
    {
    }

    Pk3Archive::Pk3Archive(
        std::unique_ptr<Jediwind::Pk3::ZipFile> zip, std::filesystem::path path, std::string_view mountPrefix)
        : mZip(std::move(zip))
        , mPath(std::move(path))
        , mPrefix(Path::normalizeFilename(mountPrefix))
    {
        if (!mPrefix.empty() && mPrefix.back() != '/')
            mPrefix += '/';
        index();
    }

    void Pk3Archive::index()
    {
        const auto& entries = mZip->getEntries();
        mResources.reserve(entries.size());
        mNames.reserve(entries.size());
        for (const auto& entry : entries)
        {
            if (entry.isDirectory())
                continue;
            mResources.emplace_back(&entry, this);
            mNames.emplace_back(mPrefix + entry.mName);
        }
        mSortedNames = mNames;
        std::sort(mSortedNames.begin(), mSortedNames.end());
    }

    void Pk3Archive::listResources(FileMap& out)
    {
        // Within one archive a duplicated name keeps its last occurrence, matching
        // how later entries in the central directory would be found by id Tech.
        for (std::size_t i = 0; i < mResources.size(); ++i)
            out[mNames[i]] = &mResources[i];
    }

    bool Pk3Archive::contains(Path::NormalizedView file) const
    {
        return std::binary_search(mSortedNames.begin(), mSortedNames.end(), file);
    }

    std::string Pk3Archive::getDescription() const
    {
        return "PK3: " + Files::pathToUnicodeString(mPath);
    }
}
