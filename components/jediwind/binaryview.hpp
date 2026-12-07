#ifndef OPENMW_COMPONENTS_JEDIWIND_BINARYVIEW_H
#define OPENMW_COMPONENTS_JEDIWIND_BINARYVIEW_H

#include <bit>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace Jediwind
{
    /// Thrown for any structurally invalid foreign asset. Messages name the
    /// offending field so retail diagnostics are actionable.
    class FormatError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    /// Read-only, bounds-checked view of little-endian binary data.
    /// Every accessor validates its range with overflow-safe arithmetic.
    class BinaryView
    {
    public:
        BinaryView() = default;
        BinaryView(const char* data, std::size_t size)
            : mData(reinterpret_cast<const unsigned char*>(data))
            , mSize(size)
        {
        }

        std::size_t size() const { return mSize; }

        bool contains(std::size_t offset, std::size_t length) const
        {
            return offset <= mSize && length <= mSize - offset;
        }

        void require(std::size_t offset, std::size_t length, std::string_view what) const
        {
            if (!contains(offset, length))
                throw FormatError(std::string(what) + ": range [" + std::to_string(offset) + ", +"
                    + std::to_string(length) + ") exceeds data size " + std::to_string(mSize));
        }

        std::uint8_t u8(std::size_t offset) const
        {
            require(offset, 1, "u8");
            return mData[offset];
        }

        std::uint16_t u16(std::size_t offset) const
        {
            require(offset, 2, "u16");
            return static_cast<std::uint16_t>(mData[offset] | (mData[offset + 1] << 8));
        }

        std::uint32_t u24(std::size_t offset) const
        {
            require(offset, 3, "u24");
            return static_cast<std::uint32_t>(mData[offset]) | (static_cast<std::uint32_t>(mData[offset + 1]) << 8)
                | (static_cast<std::uint32_t>(mData[offset + 2]) << 16);
        }

        std::uint32_t u32(std::size_t offset) const
        {
            require(offset, 4, "u32");
            return static_cast<std::uint32_t>(mData[offset]) | (static_cast<std::uint32_t>(mData[offset + 1]) << 8)
                | (static_cast<std::uint32_t>(mData[offset + 2]) << 16)
                | (static_cast<std::uint32_t>(mData[offset + 3]) << 24);
        }

        std::int32_t i32(std::size_t offset) const { return static_cast<std::int32_t>(u32(offset)); }

        float f32(std::size_t offset) const { return std::bit_cast<float>(u32(offset)); }

        /// NUL-terminated string stored in a fixed-size field (terminator optional).
        std::string fixedString(std::size_t offset, std::size_t fieldSize) const
        {
            require(offset, fieldSize, "fixed string");
            const char* begin = reinterpret_cast<const char*>(mData + offset);
            std::size_t length = 0;
            while (length < fieldSize && begin[length] != '\0')
                ++length;
            return std::string(begin, length);
        }

        BinaryView subview(std::size_t offset, std::size_t length) const
        {
            require(offset, length, "subview");
            return BinaryView(reinterpret_cast<const char*>(mData + offset), length);
        }

        const char* data() const { return reinterpret_cast<const char*>(mData); }

    private:
        const unsigned char* mData = nullptr;
        std::size_t mSize = 0;
    };

    /// Converts a signed on-disk offset/count to size_t, rejecting negatives.
    inline std::size_t checkedNonNegative(std::int32_t value, std::string_view what)
    {
        if (value < 0)
            throw FormatError(std::string(what) + " is negative (" + std::to_string(value) + ")");
        return static_cast<std::size_t>(value);
    }

    /// a * b with overflow detection.
    inline std::size_t checkedMul(std::size_t a, std::size_t b, std::string_view what)
    {
        if (a != 0 && b > SIZE_MAX / a)
            throw FormatError(std::string(what) + ": size overflow");
        return a * b;
    }
}

#endif
