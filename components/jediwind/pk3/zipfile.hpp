#ifndef OPENMW_COMPONENTS_JEDIWIND_PK3_ZIPFILE_H
#define OPENMW_COMPONENTS_JEDIWIND_PK3_ZIPFILE_H

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Jediwind::Pk3
{
    /// Random-access byte source. Implementations must be safe to call from
    /// several threads at once (resource loading is multithreaded in OpenMW).
    class ByteSource
    {
    public:
        virtual ~ByteSource() = default;
        virtual std::uint64_t size() const = 0;
        /// Reads exactly `count` bytes at `offset` or throws.
        virtual void read(std::uint64_t offset, char* out, std::size_t count) const = 0;
        virtual std::string describe() const = 0;
    };

    /// Opens a fresh stream per read, so concurrent reads never share state.
    std::unique_ptr<ByteSource> makeFileSource(const std::filesystem::path& path);
    std::unique_ptr<ByteSource> makeMemorySource(std::vector<char> bytes, std::string description);

    struct ZipEntry
    {
        std::string mName; ///< As stored in the archive ('/' separated, original case).
        std::uint16_t mMethod = 0; ///< 0 = stored, 8 = deflate. Others are rejected at read time.
        std::uint16_t mFlags = 0;
        std::uint32_t mCrc32 = 0;
        std::uint32_t mCompressedSize = 0;
        std::uint32_t mUncompressedSize = 0;
        std::uint32_t mLocalHeaderOffset = 0;

        bool isDirectory() const { return !mName.empty() && mName.back() == '/'; }
    };

    /// Minimal read-only ZIP reader for Quake-family PK3 archives.
    ///
    /// Implemented from the public PKWARE APPNOTE (central directory, local
    /// headers, methods 0 and 8). Decompression uses zlib, which OpenMW already
    /// links. ZIP64, encryption, multi-disk archives and other methods are
    /// rejected with a diagnostic rather than mis-read.
    class ZipFile
    {
    public:
        /// Upper bound for one uncompressed entry; protects against hostile sizes.
        static constexpr std::uint32_t sMaxEntrySize = 512u * 1024u * 1024u;

        explicit ZipFile(std::unique_ptr<ByteSource> source);
        explicit ZipFile(const std::filesystem::path& path);

        const std::vector<ZipEntry>& getEntries() const { return mEntries; }

        /// Reads, decompresses and CRC-checks an entry. Thread-safe.
        std::vector<char> read(const ZipEntry& entry) const;

        std::string describe() const { return mSource->describe(); }

    private:
        void readCentralDirectory();

        std::unique_ptr<ByteSource> mSource;
        std::vector<ZipEntry> mEntries;
    };
}

#endif
