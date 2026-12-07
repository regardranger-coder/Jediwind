#include "glmfile.hpp"

#include <components/misc/strings/algorithm.hpp>

#include <stdexcept>

namespace Jediwind::Ghoul2
{
    namespace
    {
        constexpr std::size_t sHierarchyFixedSize = 144; // name, flags, shader, shader index, parent, child count
        constexpr std::size_t sSurfaceHeaderSize = 40;
        constexpr std::size_t sVertexSize = 32;
        constexpr std::size_t sTexCoordSize = 8;
        constexpr std::size_t sTriangleSize = 12;

        std::size_t checkedCount(std::int32_t value, std::size_t limit, const std::string& what)
        {
            if (value < 0 || static_cast<std::size_t>(value) > limit)
                throw FormatError(what + " count out of range: " + std::to_string(value));
            return static_cast<std::size_t>(value);
        }

        std::size_t checkedOffset(std::size_t base, std::int32_t relative, const BinaryView& data, const std::string& what)
        {
            const long long offset = static_cast<long long>(base) + relative;
            if (offset < 0 || static_cast<std::size_t>(offset) > data.size())
                throw FormatError(what + " offset outside the file");
            return static_cast<std::size_t>(offset);
        }

        osg::Vec3f vec3(const BinaryView& data, std::size_t offset)
        {
            return osg::Vec3f(data.f32(offset), data.f32(offset + 4), data.f32(offset + 8));
        }
    }

    GlmFile GlmFile::parse(BinaryView data, std::string_view sourceName)
    {
        const std::string src = "GLM '" + std::string(sourceName) + "': ";
        GlmFile file;
        file.mHeader = GlmHeader::parse(data, sourceName);
        const std::size_t surfaceCount = checkedCount(file.mHeader.mSurfaceCount, data.size() / 4, src + "surface");
        const std::size_t lodCount = checkedCount(file.mHeader.mLodCount, data.size() / 4, src + "LOD");

        // Surface hierarchy: an offset table right after the header, offsets
        // relative to the table, then one variable-size entry per surface.
        const std::size_t table = GlmHeader::sSize;
        data.require(table, surfaceCount * 4, src + "surface hierarchy table");
        file.mSurfaceInfo.resize(surfaceCount);
        for (std::size_t s = 0; s < surfaceCount; ++s)
        {
            const std::size_t entry = checkedOffset(table, data.i32(table + 4 * s), data, src + "surface hierarchy");
            data.require(entry, sHierarchyFixedSize, src + "surface hierarchy entry");
            GlmSurfaceInfo& info = file.mSurfaceInfo[s];
            info.mName = data.fixedString(entry, 64);
            info.mFlags = data.u32(entry + 64);
            info.mShader = data.fixedString(entry + 68, 64);
            info.mParent = data.i32(entry + 136);
            const std::size_t children = checkedCount(data.i32(entry + 140), surfaceCount, src + "child");
            data.require(entry + sHierarchyFixedSize, children * 4, src + "surface children");
            for (std::size_t c = 0; c < children; ++c)
            {
                const int child = data.i32(entry + sHierarchyFixedSize + 4 * c);
                if (child < 0 || static_cast<std::size_t>(child) >= surfaceCount)
                    throw FormatError(src + "surface child index out of range");
                info.mChildren.push_back(child);
            }
            if (info.mParent < -1 || info.mParent >= static_cast<int>(surfaceCount))
                throw FormatError(src + "surface parent index out of range");
        }

        // LODs: each starts with its own size, then a surface offset table
        // (relative to the table), then the surfaces.
        std::size_t lod = static_cast<std::size_t>(data.i32(148));
        for (std::size_t l = 0; l < lodCount; ++l)
        {
            data.require(lod, 4 + surfaceCount * 4, src + "LOD header");
            const std::size_t lodEnd = checkedOffset(lod, data.i32(lod), data, src + "LOD end");
            if (lodEnd <= lod)
                throw FormatError(src + "LOD has no size");
            GlmLod& out = file.mLods.emplace_back();
            out.mSurfaces.resize(surfaceCount);
            const std::size_t offsets = lod + 4;
            for (std::size_t s = 0; s < surfaceCount; ++s)
            {
                const std::size_t surface = checkedOffset(offsets, data.i32(offsets + 4 * s), data, src + "surface");
                data.require(surface, sSurfaceHeaderSize, src + "surface header");
                if (static_cast<std::size_t>(data.i32(surface + 4)) != s)
                    throw FormatError(src + "surface " + std::to_string(s) + " is stored out of order");
                const std::size_t vertexCount = checkedCount(data.i32(surface + 12), data.size() / sVertexSize, src + "vertex");
                const std::size_t vertices = checkedOffset(surface, data.i32(surface + 16), data, src + "vertex");
                const std::size_t triangleCount
                    = checkedCount(data.i32(surface + 20), data.size() / sTriangleSize, src + "triangle");
                const std::size_t triangles = checkedOffset(surface, data.i32(surface + 24), data, src + "triangle");
                const std::size_t boneCount = checkedCount(data.i32(surface + 28), data.size() / 4, src + "bone reference");
                const std::size_t bones = checkedOffset(surface, data.i32(surface + 32), data, src + "bone reference");
                const std::size_t surfaceEnd = checkedOffset(surface, data.i32(surface + 36), data, src + "surface end");
                if (surfaceEnd > lodEnd)
                    throw FormatError(src + "surface extends past its LOD");

                data.require(vertices, vertexCount * (sVertexSize + sTexCoordSize), src + "vertices");
                data.require(triangles, triangleCount * sTriangleSize, src + "triangles");
                data.require(bones, boneCount * 4, src + "bone references");

                GlmSurface& geometry = out.mSurfaces[s];
                geometry.mVertices.resize(vertexCount);
                const std::size_t texCoords = vertices + vertexCount * sVertexSize;
                for (std::size_t v = 0; v < vertexCount; ++v)
                {
                    const std::size_t at = vertices + v * sVertexSize;
                    GlmVertex& vertex = geometry.mVertices[v];
                    vertex.mNormal = vec3(data, at);
                    vertex.mPosition = vec3(data, at + 12);
                    vertex.mPackedBones = data.u32(at + 24);
                    for (std::size_t w = 0; w < 4; ++w)
                        vertex.mWeights[w] = data.u8(at + 28 + w);
                    vertex.mTexCoord = osg::Vec2f(data.f32(texCoords + v * sTexCoordSize),
                        data.f32(texCoords + v * sTexCoordSize + 4));
                }
                geometry.mTriangles.resize(triangleCount);
                for (std::size_t t = 0; t < triangleCount; ++t)
                    for (std::size_t k = 0; k < 3; ++k)
                    {
                        const int index = data.i32(triangles + t * sTriangleSize + 4 * k);
                        if (index < 0 || static_cast<std::size_t>(index) >= vertexCount)
                            throw FormatError(src + "triangle index out of range");
                        geometry.mTriangles[t][k] = index;
                    }
                for (std::size_t b = 0; b < boneCount; ++b)
                    geometry.mBoneReferences.push_back(data.i32(bones + 4 * b));
            }
            lod = lodEnd;
        }
        return file;
    }

    int GlmFile::findSurface(std::string_view name) const
    {
        for (std::size_t s = 0; s < mSurfaceInfo.size(); ++s)
            if (Misc::StringUtils::ciEqual(mSurfaceInfo[s].mName, name))
                return static_cast<int>(s);
        return -1;
    }

    GlmTag GlmFile::getTag(int surface, std::size_t lod) const
    {
        if (surface < 0 || static_cast<std::size_t>(surface) >= mSurfaceInfo.size() || lod >= mLods.size()
            || !mSurfaceInfo[surface].isTag())
            throw std::invalid_argument("GLM surface is not a tag");
        const GlmSurface& geometry = mLods[lod].mSurfaces[surface];
        if (geometry.mTriangles.empty())
            throw std::invalid_argument("GLM tag surface has no triangle");
        const auto& triangle = geometry.mTriangles.front();
        const osg::Vec3f a = geometry.mVertices[triangle[0]].mPosition;
        const osg::Vec3f b = geometry.mVertices[triangle[1]].mPosition;
        const osg::Vec3f c = geometry.mVertices[triangle[2]].mPosition;
        // Retail tags: first -> third vertex is one unit along the blade (out of
        // the emitter); first -> second is two units sideways plus one along.
        (void)b;
        osg::Vec3f axis = c - a;
        axis.normalize();
        return { a, axis };
    }
}
