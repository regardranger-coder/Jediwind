#ifndef OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLMFILE_H
#define OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLMFILE_H

#include "glmheader.hpp"

#include <components/jediwind/binaryview.hpp>

#include <osg/Vec2f>
#include <osg/Vec3f>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Ghoul2
{
    /// One node of a GLM's surface hierarchy (shared by every LOD).
    struct GlmSurfaceInfo
    {
        static constexpr std::uint32_t sFlagTag = 1; ///< a tag: one triangle marking a point and frame (`*blade1`)

        std::string mName;
        std::uint32_t mFlags = 0;
        std::string mShader; ///< texture or shader name, "[NoMaterial]" for tags
        int mParent = -1;
        std::vector<int> mChildren;

        bool isTag() const { return (mFlags & sFlagTag) != 0; }
    };

    struct GlmVertex
    {
        osg::Vec3f mNormal;
        osg::Vec3f mPosition;
        osg::Vec2f mTexCoord;
        std::uint32_t mPackedBones = 0; ///< bone slots and weight count, not decoded yet
        std::array<std::uint8_t, 4> mWeights{}; ///< per-slot weights, 255 = full
    };

    struct GlmSurface
    {
        std::vector<GlmVertex> mVertices;
        std::vector<std::array<int, 3>> mTriangles;
        std::vector<int> mBoneReferences; ///< skeleton bones the vertices refer to
    };

    struct GlmLod
    {
        std::vector<GlmSurface> mSurfaces; ///< indexed like GlmFile::getSurfaceInfo()
    };

    /// A frame given by a tag surface's triangle, in model space.
    struct GlmTag
    {
        osg::Vec3f mOrigin; ///< the triangle's first vertex
        osg::Vec3f mAxis; ///< unit direction, first to third vertex (blade direction for `*blade` tags)
    };

    /// Ghoul2 mesh (".glm", version 6): surface hierarchy and per-LOD geometry.
    /// Layout established against retail saber hilts (docs/jediwind/formats.md,
    /// "GLM geometry"). Bone weights are kept raw; rigid meshes ("*default")
    /// need none.
    class GlmFile
    {
    public:
        static GlmFile parse(BinaryView data, std::string_view sourceName);

        const GlmHeader& getHeader() const { return mHeader; }
        const std::vector<GlmSurfaceInfo>& getSurfaceInfo() const { return mSurfaceInfo; }
        const std::vector<GlmLod>& getLods() const { return mLods; }

        /// Index of the surface with this name (case-insensitive), or -1.
        int findSurface(std::string_view name) const;
        /// Frame of a tag surface in the given LOD: origin at the triangle's
        /// first vertex, axis from the first toward the third vertex (the blade
        /// direction for `*blade` tags). Throws if the surface is not a tag.
        GlmTag getTag(int surface, std::size_t lod = 0) const;

    private:
        GlmHeader mHeader;
        std::vector<GlmSurfaceInfo> mSurfaceInfo;
        std::vector<GlmLod> mLods;
    };
}

#endif
