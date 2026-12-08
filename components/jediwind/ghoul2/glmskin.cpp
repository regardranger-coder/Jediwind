#include "glmskin.hpp"

#include <osg/StateSet>

#include <components/misc/strings/lower.hpp>

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>

namespace Jediwind::Ghoul2
{
    VertexInfluences decodeInfluences(const GlmVertex& vertex)
    {
        // Packed word: bits 0-19 hold four 5-bit bone slots, bits 20-27 the two
        // high bits of each 10-bit weight, bits 30-31 the influence count - 1.
        // The weight bytes are the low eight bits. The last influence takes
        // what the others leave, so the weights always sum to one.
        VertexInfluences result;
        const std::uint32_t packed = vertex.mPackedBones;
        result.mCount = static_cast<int>(packed >> 30) + 1;
        float used = 0.f;
        for (int i = 0; i < result.mCount; ++i)
        {
            result.mSlots[i] = static_cast<int>((packed >> (5 * i)) & 31u);
            if (i + 1 < result.mCount)
            {
                const std::uint32_t high = (packed >> (20 + 2 * i)) & 3u;
                result.mWeights[i] = static_cast<float>((high << 8) | vertex.mWeights[i]) / 1023.f;
                used += result.mWeights[i];
            }
            else
                result.mWeights[i] = std::max(0.f, 1.f - used);
        }
        return result;
    }

    std::map<std::string, std::string> parseSkin(std::string_view text)
    {
        std::map<std::string, std::string> result;
        const auto trim = [](std::string_view value) {
            while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())))
                value.remove_prefix(1);
            while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())))
                value.remove_suffix(1);
            return value;
        };
        while (!text.empty())
        {
            const std::size_t end = text.find('\n');
            std::string_view line = text.substr(0, end);
            text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
            const std::size_t comma = line.find(',');
            if (comma == std::string_view::npos)
                continue;
            const std::string_view name = trim(line.substr(0, comma));
            const std::string_view texture = trim(line.substr(comma + 1));
            if (name.empty() || texture.empty())
                continue;
            result[Misc::StringUtils::lowerCase(name)] = std::string(texture);
        }
        return result;
    }

    SkinnedGlm::SkinnedGlm(const GlmFile& glm, std::size_t lod, const GlmSurfaceTextureLoader& loadTexture,
        const std::function<bool(const GlmSurfaceInfo&)>& visible)
        : mRoot(new osg::Group)
    {
        mRoot->setName(glm.getHeader().mName);
        const auto& surfaces = glm.getLods().at(lod).mSurfaces;
        for (std::size_t s = 0; s < surfaces.size(); ++s)
        {
            const GlmSurfaceInfo& info = glm.getSurfaceInfo()[s];
            const GlmSurface& source = surfaces[s];
            if (info.mFlags != 0 || source.mTriangles.empty() || (visible && !visible(info)))
                continue;

            Surface surface;
            surface.mPositions = new osg::Vec3Array;
            surface.mNormals = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec2Array> texCoords = new osg::Vec2Array;
            for (const GlmVertex& v : source.mVertices)
            {
                surface.mPositions->push_back(v.mPosition);
                surface.mNormals->push_back(v.mNormal);
                surface.mBindPositions.push_back(v.mPosition);
                surface.mBindNormals.push_back(v.mNormal);
                // As stored: unlike the rigid builder's hilts, character textures show
                // upright without flipping (retail Kyle, compared in game both ways).
                texCoords->push_back(v.mTexCoord);

                const VertexInfluences decoded = decodeInfluences(v);
                std::array<Influence, 4> influences{};
                for (int i = 0; i < decoded.mCount; ++i)
                {
                    const int slot = decoded.mSlots[i];
                    if (slot >= static_cast<int>(source.mBoneReferences.size()))
                        throw std::runtime_error("GLM surface '" + info.mName + "': vertex refers to bone slot "
                            + std::to_string(slot) + " of " + std::to_string(source.mBoneReferences.size()));
                    influences[i] = { source.mBoneReferences[slot], decoded.mWeights[i] };
                    mMaxBone = std::max(mMaxBone, influences[i].mBone);
                }
                surface.mInfluences.push_back(influences);
                surface.mCounts.push_back(decoded.mCount);
            }
            // Each triangle faces the way its vertex normals point: retail characters mix
            // windings even within one surface, and the renderer culls back faces.
            osg::ref_ptr<osg::DrawElementsUInt> elements = new osg::DrawElementsUInt(GL_TRIANGLES);
            for (const auto& t : source.mTriangles)
            {
                const auto& vs = source.mVertices;
                const osg::Vec3f face
                    = (vs[t[1]].mPosition - vs[t[0]].mPosition) ^ (vs[t[2]].mPosition - vs[t[0]].mPosition);
                const bool clockwise = face * (vs[t[0]].mNormal + vs[t[1]].mNormal + vs[t[2]].mNormal) < 0.f;
                elements->push_back(static_cast<unsigned>(t[0]));
                elements->push_back(static_cast<unsigned>(clockwise ? t[2] : t[1]));
                elements->push_back(static_cast<unsigned>(clockwise ? t[1] : t[2]));
            }

            surface.mGeometry = new osg::Geometry;
            surface.mGeometry->setName(info.mName);
            surface.mGeometry->setDataVariance(osg::Object::DYNAMIC);
            surface.mGeometry->setUseDisplayList(false);
            surface.mGeometry->setUseVertexBufferObjects(true);
            surface.mGeometry->setVertexArray(surface.mPositions);
            surface.mGeometry->setNormalArray(surface.mNormals, osg::Array::BIND_PER_VERTEX);
            surface.mGeometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
            surface.mGeometry->addPrimitiveSet(elements);
            if (loadTexture)
                if (osg::ref_ptr<osg::Texture2D> texture = loadTexture(info))
                    surface.mGeometry->getOrCreateStateSet()->setTextureAttributeAndModes(
                        0, texture, osg::StateAttribute::ON);
            mRoot->addChild(surface.mGeometry);
            mSurfaces.push_back(std::move(surface));
        }
    }

    void SkinnedGlm::update(std::span<const Matrix3x4> skinning)
    {
        if (mMaxBone >= static_cast<int>(skinning.size()))
            throw std::runtime_error("skinned GLM: pose has too few bones");
        for (Surface& surface : mSurfaces)
        {
            for (std::size_t v = 0; v < surface.mBindPositions.size(); ++v)
            {
                const osg::Vec3f& p = surface.mBindPositions[v];
                const osg::Vec3f& n = surface.mBindNormals[v];
                osg::Vec3f position, normal;
                for (int i = 0; i < surface.mCounts[v]; ++i)
                {
                    const Influence& influence = surface.mInfluences[v][i];
                    const Matrix3x4& m = skinning[influence.mBone];
                    position += m.transformPoint(p) * influence.mWeight;
                    normal += (m.transformPoint(n) - m.translation()) * influence.mWeight;
                }
                normal.normalize();
                (*surface.mPositions)[v] = position;
                (*surface.mNormals)[v] = normal;
            }
            surface.mPositions->dirty();
            surface.mNormals->dirty();
            surface.mGeometry->dirtyBound();
        }
    }
}
