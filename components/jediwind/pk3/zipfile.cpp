#include "zipfile.hpp"

#include <components/files/conversion.hpp>
#include <components/jediwind/binaryview.hpp>

#include <zlib.h>

#include <algorithm>
#include <fstream>
#include <limits>

namespace Jediwind::Pk3
{
    namespace
    {
        // Signatures and fixed record sizes from the PKWARE APPNOTE.
        constexpr std::uint32_t sEndOfCentralDirSignature = 0x06054b50;
        constexpr std::uint32_t sCentralDirSignature = 0x02014b50;
        constexpr std::uint32_t sLocalHeaderSignature = 0x04034b50;
        constexpr std::size_t sEndOfCentralDirSize = 22;
        constexpr std::size_t sCentralDirHeaderSize = 46;
        constexpr std::size_t sLocalHeaderSize = 30;
        constexpr std::size_t sMaxCommentSize = 0xFFFF;
        constexpr std::uint16_t sFlagEncrypted = 0x0001;

        class FileSource final : public ByteSource
        {
        public:
            explicit FileSource(const std::filesystem::path& path)
                : mPath(path)
            {
                std::error_code ec;
                mSize = std::filesystem::file_size(path, ec);
                if (ec)
                    throw FormatError("Cannot open PK3 '" + Files::pathToUnicodeString(path) + "': " + ec.message());
            }

            std::uint64_t size() const override { return mSize; }

            void read(std::uint64_t offset, char* out, std::size_t count) const override
            {
                if (offset > mSize || count > mSize - offset)
                    throw FormatError("Read past end of '" + describe() + "'");
                std::ifstream stream(mPath, std::ios::binary);
                stream.seekg(static_cast<std::streamoff>(offset));
                stream.read(out, static_cast<std::streamsize>(count));
                if (!stream || static_cast<std::size_t>(stream.gcount()) != count)
                    throw FormatError("I/O error reading '" + describe() + "'");
            }

            std::string describe() const override { return Files::pathToUnicodeString(mPath); }

        private:
            std::filesystem::path mPath;
            std::uint64_t mSize = 0;
        };

        class MemorySource final : public ByteSource
        {
        public:
            MemorySource(std::vector<char> bytes, std::string description)
                : mBytes(std::move(bytes))
                , mDescription(std::move(description))
            {
            }

            std::uint64_t size() const override { return mBytes.size(); }

            void read(std::uint64_t offset, char* out, std::size_t count) const override
            {
                if (offset > mBytes.size() || count > mBytes.size() - offset)
                    throw FormatError("Read past end of '" + mDescription + "'");
                std::copy_n(mBytes.data() + offset, count, out);
            }

            std::string describe() const override { return mDescription; }

        private:
            std::vector<char> mBytes;
            std::string mDescription;
        };

        std::vector<char> readRange(const ByteSource& source, std::uint64_t offset, std::size_t count)
        {
            std::vector<char> buffer(count);
            if (count != 0)
                source.read(offset, buffer.data(), count);
            return buffer;
        }

        std::uint32_t crc32Of(const std::vector<char>& data)
        {
            uLong crc = crc32(0L, Z_NULL, 0);
            std::size_t done = 0;
            while (done < data.size())
            {
                const uInt chunk
                    = static_cast<uInt>(std::min<std::size_t>(data.size() - done, std::numeric_limits<uInt>::max()));
                crc = crc32(crc, reinterpret_cast<const Bytef*>(data.data() + done), chunk);
                done += chunk;
            }
            return static_cast<std::uint32_t>(crc);
        }

        void inflateRaw(const std::vector<char>& input, std::vector<char>& output, const std::string& name)
        {
            z_stream stream{};
            // Negative window bits: raw deflate data, no zlib header (ZIP method 8).
            if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
                throw FormatError("zlib initialisation failed for '" + name + "'");

            stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.data()));
            stream.avail_in = static_cast<uInt>(input.size());
            stream.next_out = reinterpret_cast<Bytef*>(output.data());
            stream.avail_out = static_cast<uInt>(output.size());

            const int result = inflate(&stream, Z_FINISH);
            const uLong produced = stream.total_out;
            inflateEnd(&stream);

            if (result != Z_STREAM_END)
                throw FormatError("Corrupt deflate stream in '" + name + "' (zlib code " + std::to_string(result) + ")");
            if (produced != output.size())
                throw FormatError("Deflate stream of '" + name + "' produced " + std::to_string(produced)
                    + " bytes, header declares " + std::to_string(output.size()));
        }
    }

    std::unique_ptr<ByteSource> makeFileSource(const std::filesystem::path& path)
    {
        return std::make_unique<FileSource>(path);
    }

    std::unique_ptr<ByteSource> makeMemorySource(std::vector<char> bytes, std::string description)
    {
        return std::make_unique<MemorySource>(std::move(bytes), std::move(description));
    }

    ZipFile::ZipFile(std::unique_ptr<ByteSource> source)
        : mSource(std::move(source))
    {
        readCentralDirectory();
    }

    ZipFile::ZipFile(const std::filesystem::path& path)
        : ZipFile(makeFileSource(path))
    {
    }

    void ZipFile::readCentralDirectory()
    {
        const std::uint64_t fileSize = mSource->size();
        if (fileSize < sEndOfCentralDirSize)
            throw FormatError("'" + describe() + "' is too small to be a ZIP/PK3 archive");

        // The end-of-central-directory record sits in the last 22 + (comment) bytes.
        const std::size_t tailSize
            = static_cast<std::size_t>(std::min<std::uint64_t>(fileSize, sEndOfCentralDirSize + sMaxCommentSize));
        const std::uint64_t tailOffset = fileSize - tailSize;
        const std::vector<char> tail = readRange(*mSource, tailOffset, tailSize);
        const BinaryView tailView(tail.data(), tail.size());

        std::size_t eocd = std::string::npos;
        for (std::size_t pos = tailSize - sEndOfCentralDirSize + 1; pos-- > 0;)
        {
            if (tailView.u32(pos) != sEndOfCentralDirSignature)
                continue;
            // The comment must end exactly at end of file; rejects signatures inside comments.
            if (pos + sEndOfCentralDirSize + tailView.u16(pos + 20) == tailSize)
            {
                eocd = pos;
                break;
            }
        }
        if (eocd == std::string::npos)
            throw FormatError("'" + describe() + "' has no ZIP end-of-central-directory record");

        const std::uint16_t diskNumber = tailView.u16(eocd + 4);
        const std::uint16_t centralDirDisk = tailView.u16(eocd + 6);
        const std::uint16_t entriesOnDisk = tailView.u16(eocd + 8);
        const std::uint16_t totalEntries = tailView.u16(eocd + 10);
        const std::uint32_t centralDirSize = tailView.u32(eocd + 12);
        const std::uint32_t centralDirOffset = tailView.u32(eocd + 16);

        if (diskNumber != 0 || centralDirDisk != 0 || entriesOnDisk != totalEntries)
            throw FormatError("'" + describe() + "' is a multi-disk ZIP archive, which is not supported");
        if (totalEntries == 0xFFFF || centralDirSize == 0xFFFFFFFFu || centralDirOffset == 0xFFFFFFFFu)
            throw FormatError("'" + describe() + "' uses ZIP64, which is not supported");
        if (static_cast<std::uint64_t>(centralDirOffset) + centralDirSize > tailOffset + eocd)
            throw FormatError("'" + describe() + "' central directory overlaps the end record");

        const std::vector<char> directory = readRange(*mSource, centralDirOffset, centralDirSize);
        const BinaryView dir(directory.data(), directory.size());

        mEntries.reserve(totalEntries);
        std::size_t pos = 0;
        for (std::uint32_t i = 0; i < totalEntries; ++i)
        {
            dir.require(pos, sCentralDirHeaderSize, "ZIP central directory header");
            if (dir.u32(pos) != sCentralDirSignature)
                throw FormatError("'" + describe() + "' has a bad central directory signature at entry "
                    + std::to_string(i));

            ZipEntry entry;
            entry.mFlags = dir.u16(pos + 8);
            entry.mMethod = dir.u16(pos + 10);
            entry.mCrc32 = dir.u32(pos + 16);
            entry.mCompressedSize = dir.u32(pos + 20);
            entry.mUncompressedSize = dir.u32(pos + 24);
            const std::uint16_t nameLength = dir.u16(pos + 28);
            const std::uint16_t extraLength = dir.u16(pos + 30);
            const std::uint16_t commentLength = dir.u16(pos + 32);
            entry.mLocalHeaderOffset = dir.u32(pos + 42);

            const std::size_t nameOffset = pos + sCentralDirHeaderSize;
            dir.require(nameOffset, nameLength, "ZIP entry name");
            entry.mName.assign(dir.data() + nameOffset, nameLength);
            std::replace(entry.mName.begin(), entry.mName.end(), '\\', '/');

            pos = nameOffset + nameLength + extraLength + commentLength;
            if (pos > dir.size())
                throw FormatError("'" + describe() + "' central directory entry " + std::to_string(i) + " is truncated");

            if (entry.mName.empty() || entry.mName.find('\0') != std::string::npos)
                throw FormatError("'" + describe() + "' contains an entry with an invalid name");

            mEntries.push_back(std::move(entry));
        }
    }

    std::vector<char> ZipFile::read(const ZipEntry& entry) const
    {
        const std::string name = describe() + ":" + entry.mName;
        if (entry.mFlags & sFlagEncrypted)
            throw FormatError("'" + name + "' is encrypted");
        if (entry.mUncompressedSize > sMaxEntrySize || entry.mCompressedSize > sMaxEntrySize)
            throw FormatError("'" + name + "' exceeds the maximum supported entry size");

        const std::vector<char> local = readRange(*mSource, entry.mLocalHeaderOffset, sLocalHeaderSize);
        const BinaryView header(local.data(), local.size());
        if (header.u32(0) != sLocalHeaderSignature)
            throw FormatError("'" + name + "' has a bad local header signature");

        const std::uint64_t dataOffset = static_cast<std::uint64_t>(entry.mLocalHeaderOffset) + sLocalHeaderSize
            + header.u16(26) + header.u16(28);
        if (dataOffset > mSource->size() || entry.mCompressedSize > mSource->size() - dataOffset)
            throw FormatError("'" + name + "' data extends past end of archive");

        std::vector<char> compressed = readRange(*mSource, dataOffset, entry.mCompressedSize);
        std::vector<char> output;
        switch (entry.mMethod)
        {
            case 0:
                if (entry.mCompressedSize != entry.mUncompressedSize)
                    throw FormatError("'" + name + "' is stored but declares different sizes");
                output = std::move(compressed);
                break;
            case 8:
                output.resize(entry.mUncompressedSize);
                if (!output.empty())
                    inflateRaw(compressed, output, name);
                break;
            default:
                throw FormatError(
                    "'" + name + "' uses unsupported compression method " + std::to_string(entry.mMethod));
        }

        if (crc32Of(output) != entry.mCrc32)
            throw FormatError("'" + name + "' failed its CRC-32 check");
        return output;
    }
}
