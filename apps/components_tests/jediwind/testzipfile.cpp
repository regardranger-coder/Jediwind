#include "fixtures.hpp"

#include <components/jediwind/binaryview.hpp>
#include <components/jediwind/pk3/zipfile.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace JediwindTest;
    using Jediwind::FormatError;
    using Jediwind::Pk3::ZipFile;
    using Jediwind::Pk3::makeMemorySource;

    ZipFile open(const std::vector<char>& bytes)
    {
        return ZipFile(makeMemorySource(bytes, "test.pk3"));
    }

    std::string contents(const ZipFile& zip, std::size_t index)
    {
        const auto data = zip.read(zip.getEntries().at(index));
        return std::string(data.begin(), data.end());
    }

    TEST(JediwindZipFile, readsStoredAndDeflatedEntries)
    {
        ZipBuilder builder;
        builder.add("models/a.txt", "stored payload", 0);
        builder.add("models/b.txt", std::string(5000, 'x') + "deflated payload", 8);
        const ZipFile zip = open(builder.build());

        ASSERT_EQ(zip.getEntries().size(), 2u);
        EXPECT_EQ(zip.getEntries()[0].mName, "models/a.txt");
        EXPECT_EQ(contents(zip, 0), "stored payload");
        EXPECT_EQ(contents(zip, 1), std::string(5000, 'x') + "deflated payload");
    }

    TEST(JediwindZipFile, readsEmptyEntry)
    {
        ZipBuilder builder;
        builder.add("empty.cfg", "", 0);
        const ZipFile zip = open(builder.build());
        EXPECT_EQ(contents(zip, 0), "");
    }

    TEST(JediwindZipFile, normalisesBackslashesInNames)
    {
        ZipBuilder builder;
        builder.add("models\\weapons2\\saber_1.glm", "x", 0);
        EXPECT_EQ(open(builder.build()).getEntries()[0].mName, "models/weapons2/saber_1.glm");
    }

    TEST(JediwindZipFile, findsEndRecordAfterCommentContainingFakeSignature)
    {
        ZipBuilder builder;
        builder.add("a.txt", "abc", 0);
        builder.mComment = std::string("PK\x05\x06 decoy", 10);
        EXPECT_EQ(contents(open(builder.build()), 0), "abc");
    }

    TEST(JediwindZipFile, rejectsCrcMismatch)
    {
        ZipBuilder builder;
        builder.add("a.txt", "abc", 0);
        builder.mEntries[0].mCrcOverride = 0x12345678;
        const ZipFile zip = open(builder.build());
        EXPECT_THROW(zip.read(zip.getEntries()[0]), FormatError);
    }

    TEST(JediwindZipFile, rejectsWrongDeclaredSize)
    {
        ZipBuilder builder;
        builder.add("a.txt", "abcdef", 8);
        builder.mEntries[0].mSizeOverride = 3;
        const ZipFile zip = open(builder.build());
        EXPECT_THROW(zip.read(zip.getEntries()[0]), FormatError);
    }

    TEST(JediwindZipFile, rejectsHostileDeclaredSizeBeforeAllocating)
    {
        ZipBuilder builder;
        builder.add("a.txt", "abc", 8);
        builder.mEntries[0].mSizeOverride = 0xF0000000u;
        const ZipFile zip = open(builder.build());
        EXPECT_THROW(zip.read(zip.getEntries()[0]), FormatError);
    }

    TEST(JediwindZipFile, rejectsEncryptedAndUnknownMethods)
    {
        ZipBuilder builder;
        builder.add("enc.txt", "abc", 0);
        builder.mEntries[0].mFlags = 1;
        builder.add("bz.txt", "abc", 0);
        builder.mEntries[1].mMethod = 12;
        const ZipFile zip = open(builder.build());
        EXPECT_THROW(zip.read(zip.getEntries()[0]), FormatError);
        EXPECT_THROW(zip.read(zip.getEntries()[1]), FormatError);
    }

    TEST(JediwindZipFile, rejectsNonZipData)
    {
        EXPECT_THROW(open(std::vector<char>(100, 'A')), FormatError);
        EXPECT_THROW(open(std::vector<char>(5, 'A')), FormatError);
    }

    TEST(JediwindZipFile, rejectsTruncatedCentralDirectory)
    {
        ZipBuilder builder;
        builder.add("a.txt", "abc", 0);
        std::vector<char> bytes = builder.build();
        // Claim a central directory larger than the file.
        const std::size_t eocd = bytes.size() - 22;
        patch32(bytes, eocd + 12, 0x7FFFFFFF);
        EXPECT_THROW(open(bytes), FormatError);
    }

    TEST(JediwindZipFile, rejectsZip64Markers)
    {
        ZipBuilder builder;
        builder.add("a.txt", "abc", 0);
        std::vector<char> bytes = builder.build();
        patch32(bytes, bytes.size() - 22 + 16, 0xFFFFFFFFu);
        EXPECT_THROW(open(bytes), FormatError);
    }

    TEST(JediwindZipFile, rejectsLocalHeaderOutsideArchive)
    {
        ZipBuilder builder;
        builder.add("a.txt", "abc", 0);
        std::vector<char> bytes = builder.build();
        // Local header offset field of the single central directory record.
        const std::size_t centralOffset = static_cast<std::size_t>(
            Jediwind::BinaryView(bytes.data(), bytes.size()).u32(bytes.size() - 22 + 16));
        patch32(bytes, centralOffset + 42, 0x00FFFFFF);
        const ZipFile zip = open(bytes);
        EXPECT_THROW(zip.read(zip.getEntries()[0]), FormatError);
    }
}
