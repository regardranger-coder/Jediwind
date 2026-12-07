#ifndef OPENMW_TEST_JEDIWIND_FIXTURES_H
#define OPENMW_TEST_JEDIWIND_FIXTURES_H

#include <components/jediwind/ghoul2/transform.hpp>

#include <zlib.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace JediwindTest
{
    inline void put16(std::vector<char>& out, std::uint16_t v)
    {
        out.push_back(static_cast<char>(v & 0xFF));
        out.push_back(static_cast<char>(v >> 8));
    }

    inline void put32(std::vector<char>& out, std::uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            out.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
    }

    inline void putF(std::vector<char>& out, float f)
    {
        std::uint32_t v;
        std::memcpy(&v, &f, 4);
        put32(out, v);
    }

    inline void patch32(std::vector<char>& out, std::size_t at, std::uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            out[at + i] = static_cast<char>((v >> (8 * i)) & 0xFF);
    }

    inline void putFixed(std::vector<char>& out, const std::string& s, std::size_t size)
    {
        for (std::size_t i = 0; i < size; ++i)
            out.push_back(i < s.size() ? s[i] : '\0');
    }

    /// Writes ZIP archives byte by byte so tests control every field.
    struct ZipBuilder
    {
        struct Entry
        {
            std::string mName;
            std::vector<char> mData;
            std::uint16_t mMethod = 8;
            std::uint16_t mFlags = 0;
            std::optional<std::uint32_t> mCrcOverride;
            std::optional<std::uint32_t> mSizeOverride;
        };

        std::vector<Entry> mEntries;
        std::string mComment;

        void add(std::string name, std::string_view content, std::uint16_t method = 8)
        {
            mEntries.push_back({ std::move(name), std::vector<char>(content.begin(), content.end()), method });
        }

        static std::vector<char> rawDeflate(const std::vector<char>& in)
        {
            z_stream s{};
            deflateInit2(&s, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
            std::vector<char> out(deflateBound(&s, static_cast<uLong>(in.size())) + 16);
            s.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(in.data()));
            s.avail_in = static_cast<uInt>(in.size());
            s.next_out = reinterpret_cast<Bytef*>(out.data());
            s.avail_out = static_cast<uInt>(out.size());
            deflate(&s, Z_FINISH);
            out.resize(s.total_out);
            deflateEnd(&s);
            return out;
        }

        std::vector<char> build() const
        {
            std::vector<char> out;
            std::vector<char> central;
            for (const auto& e : mEntries)
            {
                const std::vector<char> payload = e.mMethod == 8 ? rawDeflate(e.mData) : e.mData;
                const std::uint32_t crc = e.mCrcOverride.value_or(static_cast<std::uint32_t>(
                    crc32(0, reinterpret_cast<const Bytef*>(e.mData.data()), static_cast<uInt>(e.mData.size()))));
                const std::uint32_t size = e.mSizeOverride.value_or(static_cast<std::uint32_t>(e.mData.size()));
                const std::uint32_t localOffset = static_cast<std::uint32_t>(out.size());

                put32(out, 0x04034b50);
                put16(out, 20);
                put16(out, e.mFlags);
                put16(out, e.mMethod);
                put32(out, 0);
                put32(out, crc);
                put32(out, static_cast<std::uint32_t>(payload.size()));
                put32(out, size);
                put16(out, static_cast<std::uint16_t>(e.mName.size()));
                put16(out, 0);
                out.insert(out.end(), e.mName.begin(), e.mName.end());
                out.insert(out.end(), payload.begin(), payload.end());

                put32(central, 0x02014b50);
                put16(central, 20);
                put16(central, 20);
                put16(central, e.mFlags);
                put16(central, e.mMethod);
                put32(central, 0);
                put32(central, crc);
                put32(central, static_cast<std::uint32_t>(payload.size()));
                put32(central, size);
                put16(central, static_cast<std::uint16_t>(e.mName.size()));
                put16(central, 0);
                put16(central, 0);
                put16(central, 0);
                put16(central, 0);
                put32(central, 0);
                put32(central, localOffset);
                central.insert(central.end(), e.mName.begin(), e.mName.end());
            }
            const std::uint32_t centralOffset = static_cast<std::uint32_t>(out.size());
            out.insert(out.end(), central.begin(), central.end());
            put32(out, 0x06054b50);
            put16(out, 0);
            put16(out, 0);
            put16(out, static_cast<std::uint16_t>(mEntries.size()));
            put16(out, static_cast<std::uint16_t>(mEntries.size()));
            put32(out, static_cast<std::uint32_t>(central.size()));
            put32(out, centralOffset);
            put16(out, static_cast<std::uint16_t>(mComment.size()));
            out.insert(out.end(), mComment.begin(), mComment.end());
            return out;
        }
    };

    /// Quantises like the retail compressor is observed to (inverse of the decoder).
    inline std::uint16_t quantizeRotation(double v)
    {
        return static_cast<std::uint16_t>(std::lround((v + 2.0) * 16383.0));
    }

    inline std::uint16_t quantizeTranslation(double v)
    {
        return static_cast<std::uint16_t>(std::lround((v + 512.0) * 64.0));
    }

    struct GlaBoneSpec
    {
        std::string mName;
        int mParent;
        osg::Vec3f mBindPosition; ///< Bind pose is a pure translation in these fixtures.
    };

    /// Builds a GLA image that follows the layout observed in retail files:
    /// 100-byte header, bone offset table immediately after it (offsets
    /// relative to the table start), ofsSkel = first bone record, then the
    /// frame table of 24-bit indices, then 14-byte compressed bones.
    struct GlaBuilder
    {
        std::vector<GlaBoneSpec> mBones;
        /// mFrames[frame][bone] = skinning transform.
        std::vector<std::vector<Jediwind::Ghoul2::BoneTransform>> mFrames;
        std::string mName = "models/test/skeleton";

        std::vector<char> build() const
        {
            const std::size_t boneCount = mBones.size();
            std::vector<char> out;
            put32(out, 0x41474C32);
            put32(out, 6);
            putFixed(out, mName, 64);
            putF(out, 0.64f);
            put32(out, static_cast<std::uint32_t>(mFrames.size()));
            const std::size_t ofsFramesAt = out.size();
            put32(out, 0);
            put32(out, static_cast<std::uint32_t>(boneCount));
            const std::size_t ofsPoolAt = out.size();
            put32(out, 0);
            const std::size_t ofsSkelAt = out.size();
            put32(out, 0);
            const std::size_t ofsEndAt = out.size();
            put32(out, 0);

            const std::size_t tableAt = out.size(); // == 100
            for (std::size_t i = 0; i < boneCount; ++i)
                put32(out, 0);
            patch32(out, ofsSkelAt, static_cast<std::uint32_t>(out.size()));

            for (std::size_t i = 0; i < boneCount; ++i)
            {
                patch32(out, tableAt + 4 * i, static_cast<std::uint32_t>(out.size() - tableAt));
                const auto& b = mBones[i];
                putFixed(out, b.mName, 64);
                put32(out, 0);
                put32(out, static_cast<std::uint32_t>(b.mParent));
                const osg::Vec3f p = b.mBindPosition;
                for (float v : { 1.f, 0.f, 0.f, p.x(), 0.f, 1.f, 0.f, p.y(), 0.f, 0.f, 1.f, p.z() })
                    putF(out, v);
                for (float v : { 1.f, 0.f, 0.f, -p.x(), 0.f, 1.f, 0.f, -p.y(), 0.f, 0.f, 1.f, -p.z() })
                    putF(out, v);
                std::vector<int> children;
                for (std::size_t c = 0; c < boneCount; ++c)
                    if (mBones[c].mParent == static_cast<int>(i))
                        children.push_back(static_cast<int>(c));
                put32(out, static_cast<std::uint32_t>(children.size()));
                for (int c : children)
                    put32(out, static_cast<std::uint32_t>(c));
            }

            patch32(out, ofsFramesAt, static_cast<std::uint32_t>(out.size()));
            std::size_t poolIndex = 0;
            for (std::size_t f = 0; f < mFrames.size(); ++f)
                for (std::size_t b = 0; b < boneCount; ++b, ++poolIndex)
                {
                    out.push_back(static_cast<char>(poolIndex & 0xFF));
                    out.push_back(static_cast<char>((poolIndex >> 8) & 0xFF));
                    out.push_back(static_cast<char>((poolIndex >> 16) & 0xFF));
                }
            while (out.size() % 4)
                out.push_back(0);

            patch32(out, ofsPoolAt, static_cast<std::uint32_t>(out.size()));
            for (const auto& frame : mFrames)
                for (const auto& t : frame)
                {
                    put16(out, quantizeRotation(t.mRotation.w()));
                    put16(out, quantizeRotation(t.mRotation.x()));
                    put16(out, quantizeRotation(t.mRotation.y()));
                    put16(out, quantizeRotation(t.mRotation.z()));
                    put16(out, quantizeTranslation(t.mTranslation.x()));
                    put16(out, quantizeTranslation(t.mTranslation.y()));
                    put16(out, quantizeTranslation(t.mTranslation.z()));
                }
            patch32(out, ofsEndAt, static_cast<std::uint32_t>(out.size()));
            return out;
        }
    };

    /// Directory holding retail Jedi Academy PK3s, or empty when not configured.
    inline std::filesystem::path retailBaseDirectory()
    {
        const char* value = std::getenv("JEDIWIND_JA_BASE");
        return value ? std::filesystem::path(value) : std::filesystem::path();
    }
}

#endif
