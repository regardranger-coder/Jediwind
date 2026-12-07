#include "glmheader.hpp"

#include <components/misc/strings/algorithm.hpp>
#include <components/vfs/pathutil.hpp>

namespace Jediwind::Ghoul2
{
    GlmHeader GlmHeader::parse(BinaryView data, std::string_view sourceName)
    {
        const std::string src = "GLM '" + std::string(sourceName) + "': ";
        data.require(0, sSize, src + "header");
        if (data.u32(0) != sIdent)
            throw FormatError(src + "not a Ghoul2 mesh (bad identifier)");
        if (data.i32(4) != sVersion)
            throw FormatError(src + "unsupported version " + std::to_string(data.i32(4)));

        GlmHeader header;
        header.mName = data.fixedString(8, 64);
        header.mAnimName = data.fixedString(72, 64);
        header.mAnimIndex = data.i32(136);
        header.mBoneCount = data.i32(140);
        header.mLodCount = data.i32(144);
        header.mSurfaceCount = data.i32(152);
        if (header.mBoneCount < 0 || header.mLodCount <= 0 || header.mSurfaceCount < 0)
            throw FormatError(src + "invalid bone, LOD or surface count");
        if (static_cast<std::size_t>(data.i32(160)) > data.size() || data.i32(160) < static_cast<int>(sSize))
            throw FormatError(src + "ofsEnd outside the file");
        return header;
    }

    std::optional<std::string> resolveGlaReference(std::string_view animName, std::string_view mountPrefix)
    {
        if (animName.empty() || animName.front() == '*')
            return std::nullopt;
        std::string path(mountPrefix);
        if (!path.empty() && path.back() != '/')
            path += '/';
        path += animName;
        if (!Misc::StringUtils::ciEndsWith(path, ".gla"))
            path += ".gla";
        return VFS::Path::normalizeFilename(path);
    }
}
