#ifndef OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLMHEADER_H
#define OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLMHEADER_H

#include <components/jediwind/binaryview.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Jediwind::Ghoul2
{
    /// Header of a Ghoul2 mesh (".glm", version 6). Only the fields needed for
    /// dependency resolution and sanity checks are exposed here.
    struct GlmHeader
    {
        static constexpr std::uint32_t sIdent = 0x4D474C32; ///< "2LGM" read little-endian.
        static constexpr std::int32_t sVersion = 6;
        static constexpr std::size_t sSize = 164;

        std::string mName;
        std::string mAnimName; ///< Skeleton reference, e.g. "models/players/_humanoid/_humanoid" or "*default".
        std::int32_t mAnimIndex = 0;
        std::int32_t mBoneCount = 0;
        std::int32_t mLodCount = 0;
        std::int32_t mSurfaceCount = 0;

        static GlmHeader parse(BinaryView data, std::string_view sourceName);
    };

    /// Resolves the GLA that a GLM's header names, as a VFS path in the given
    /// namespace (e.g. "jediacademy/").
    ///
    /// The reference comes from the header, never from the GLM's own location:
    /// retail character meshes almost all point at the shared
    /// "models/players/_humanoid/_humanoid" in a different directory. Names
    /// beginning with '*' (retail lightsaber hilts use "*default") are
    /// sentinels meaning "no separate animation file" and yield nothing.
    std::optional<std::string> resolveGlaReference(std::string_view animName, std::string_view mountPrefix);
}

#endif
