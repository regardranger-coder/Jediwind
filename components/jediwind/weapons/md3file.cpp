#include "md3file.hpp"

#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>

#include <cmath>

namespace Jediwind::Weapons
{
    namespace
    {
        constexpr std::size_t sHeaderSize = 108;
        constexpr std::size_t sFrameSize = 56;
        constexpr std::size_t sTagSize = 112;
        constexpr std::size_t sSurfaceHeaderSize = 108;
        constexpr std::size_t sShaderSize = 68;
        constexpr std::size_t sNameSize = 64;
        constexpr std::int32_t sVersion = 15;
        // Limits of the format, which also keep a damaged file from asking for the world.
        constexpr std::size_t sMaxFrames = 1024;
        constexpr std::size_t sMaxTags = 16;
        constexpr std::size_t sMaxSurfaces = 32;
        constexpr std::size_t sMaxVertices = 1 << 16;
        constexpr std::size_t sMaxTriangles = 1 << 17;
        constexpr float sPositionScale = 1.f / 64.f;

        std::size_t count(BinaryView data, std::size_t offset, std::size_t most, const std::string& what)
        {
            const std::size_t value = checkedNonNegative(data.i32(offset), what);
            if (value > most)
                throw FormatError(what + " is " + std::to_string(value) + ", more than " + std::to_string(most));
            return value;
        }

        osg::Vec3f vec3(BinaryView data, std::size_t offset)
        {
            return osg::Vec3f(data.f32(offset), data.f32(offset + 4), data.f32(offset + 8));
        }
    }

    osg::Matrixf Md3Tag::matrix() const
    {
        return osg::Matrixf(mAxis[0].x(), mAxis[0].y(), mAxis[0].z(), 0.f, mAxis[1].x(), mAxis[1].y(), mAxis[1].z(),
            0.f, mAxis[2].x(), mAxis[2].y(), mAxis[2].z(), 0.f, mOrigin.x(), mOrigin.y(), mOrigin.z(), 1.f);
    }

    osg::Vec3f decodeMd3Normal(std::uint16_t encoded)
    {
        constexpr float step = 2.f * 3.14159265f / 255.f;
        const float longitude = static_cast<float>(encoded & 0xff) * step;
        const float latitude = static_cast<float>((encoded >> 8) & 0xff) * step;
        return osg::Vec3f(std::cos(latitude) * std::sin(longitude), std::sin(latitude) * std::sin(longitude),
            std::cos(longitude));
    }

    Md3File Md3File::parse(BinaryView data, std::string_view name)
    {
        const std::string file(name);
        data.require(0, sHeaderSize, file + ": MD3 header");
        if (data.u8(0) != 'I' || data.u8(1) != 'D' || data.u8(2) != 'P' || data.u8(3) != '3')
            throw FormatError(file + ": not an MD3 model (no IDP3 mark)");
        if (data.i32(4) != sVersion)
            throw FormatError(file + ": MD3 version " + std::to_string(data.i32(4)) + ", expected 15");

        Md3File result;
        result.mFrameCount = count(data, 76, sMaxFrames, file + ": frame count");
        const std::size_t tagCount = count(data, 80, sMaxTags, file + ": tag count");
        const std::size_t surfaceCount = count(data, 84, sMaxSurfaces, file + ": surface count");
        const std::size_t framesOffset = checkedNonNegative(data.i32(92), file + ": frames offset");
        const std::size_t tagsOffset = checkedNonNegative(data.i32(96), file + ": tags offset");
        const std::size_t surfacesOffset = checkedNonNegative(data.i32(100), file + ": surfaces offset");
        if (result.mFrameCount == 0)
            throw FormatError(file + ": no frames");
        data.require(framesOffset, checkedMul(result.mFrameCount, sFrameSize, file + ": frames"), file + ": frames");

        result.mTags.resize(result.mFrameCount);
        data.require(tagsOffset, checkedMul(checkedMul(result.mFrameCount, tagCount, file + ": tags"), sTagSize,
                                     file + ": tags"),
            file + ": tags");
        for (std::size_t frame = 0; frame < result.mFrameCount; ++frame)
        {
            result.mTags[frame].reserve(tagCount);
            for (std::size_t t = 0; t < tagCount; ++t)
            {
                const std::size_t at = tagsOffset + (frame * tagCount + t) * sTagSize;
                Md3Tag tag;
                tag.mName = Misc::StringUtils::lowerCase(data.fixedString(at, sNameSize));
                tag.mOrigin = vec3(data, at + 64);
                for (std::size_t axis = 0; axis < 3; ++axis)
                    tag.mAxis[axis] = vec3(data, at + 76 + axis * 12);
                result.mTags[frame].push_back(std::move(tag));
            }
        }

        std::size_t at = surfacesOffset;
        result.mSurfaces.reserve(surfaceCount);
        for (std::size_t s = 0; s < surfaceCount; ++s)
        {
            const std::string where = file + ": surface " + std::to_string(s);
            data.require(at, sSurfaceHeaderSize, where + " header");
            Md3Surface surface;
            surface.mName = data.fixedString(at + 4, sNameSize);
            const std::size_t frames = count(data, at + 72, sMaxFrames, where + " frame count");
            const std::size_t shaders = count(data, at + 76, 256, where + " shader count");
            const std::size_t vertices = count(data, at + 80, sMaxVertices, where + " vertex count");
            const std::size_t triangles = count(data, at + 84, sMaxTriangles, where + " triangle count");
            const std::size_t trianglesOffset = at + checkedNonNegative(data.i32(at + 88), where + " triangles offset");
            const std::size_t shadersOffset = at + checkedNonNegative(data.i32(at + 92), where + " shaders offset");
            const std::size_t texCoordsOffset = at + checkedNonNegative(data.i32(at + 96), where + " st offset");
            const std::size_t verticesOffset = at + checkedNonNegative(data.i32(at + 100), where + " vertices offset");
            const std::size_t end = checkedNonNegative(data.i32(at + 104), where + " end offset");
            if (frames != result.mFrameCount)
                throw FormatError(where + " has " + std::to_string(frames) + " frames, the model "
                    + std::to_string(result.mFrameCount));
            if (end < sSurfaceHeaderSize)
                throw FormatError(where + " ends inside its own header");
            data.require(at, end, where);

            if (shaders > 0)
            {
                data.require(shadersOffset, checkedMul(shaders, sShaderSize, where + " shaders"), where + " shaders");
                surface.mShader = data.fixedString(shadersOffset, sNameSize);
            }

            data.require(trianglesOffset, checkedMul(triangles, 12, where + " triangles"), where + " triangles");
            surface.mTriangles.reserve(triangles);
            for (std::size_t t = 0; t < triangles; ++t)
            {
                std::array<std::uint32_t, 3> triangle{};
                for (std::size_t corner = 0; corner < 3; ++corner)
                {
                    const std::size_t index
                        = checkedNonNegative(data.i32(trianglesOffset + t * 12 + corner * 4), where + " vertex index");
                    if (index >= vertices)
                        throw FormatError(where + " triangle " + std::to_string(t) + " names vertex "
                            + std::to_string(index) + " of " + std::to_string(vertices));
                    triangle[corner] = static_cast<std::uint32_t>(index);
                }
                surface.mTriangles.push_back(triangle);
            }

            data.require(texCoordsOffset, checkedMul(vertices, 8, where + " st"), where + " st");
            surface.mTexCoords.reserve(vertices);
            for (std::size_t v = 0; v < vertices; ++v)
                surface.mTexCoords.emplace_back(data.f32(texCoordsOffset + v * 8), data.f32(texCoordsOffset + v * 8 + 4));

            data.require(verticesOffset, checkedMul(checkedMul(frames, vertices, where + " vertices"), 8,
                                             where + " vertices"),
                where + " vertices");
            surface.mFrames.resize(frames);
            for (std::size_t frame = 0; frame < frames; ++frame)
            {
                surface.mFrames[frame].reserve(vertices);
                for (std::size_t v = 0; v < vertices; ++v)
                {
                    const std::size_t offset = verticesOffset + (frame * vertices + v) * 8;
                    Md3Vertex vertex;
                    vertex.mPosition = osg::Vec3f(static_cast<float>(static_cast<std::int16_t>(data.u16(offset))),
                                           static_cast<float>(static_cast<std::int16_t>(data.u16(offset + 2))),
                                           static_cast<float>(static_cast<std::int16_t>(data.u16(offset + 4))))
                        * sPositionScale;
                    vertex.mNormal = decodeMd3Normal(data.u16(offset + 6));
                    surface.mFrames[frame].push_back(vertex);
                }
            }
            result.mSurfaces.push_back(std::move(surface));
            at += end;
        }
        return result;
    }

    const Md3Tag* Md3File::findTag(std::string_view name, std::size_t frame) const
    {
        if (frame >= mTags.size())
            return nullptr;
        for (const Md3Tag& tag : mTags[frame])
            if (Misc::StringUtils::ciEqual(tag.mName, name))
                return &tag;
        return nullptr;
    }
}
