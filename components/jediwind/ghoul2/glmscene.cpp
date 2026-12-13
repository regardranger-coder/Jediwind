#include "glmscene.hpp"

#include <components/vfs/pathutil.hpp>

#include <osg/Geometry>
#include <osg/StateSet>

namespace Jediwind::Ghoul2
{
    std::vector<std::string> textureCandidates(std::string_view shader, std::string_view mountPrefix)
    {
        std::vector<std::string> result;
        if (shader.empty() || shader.front() == '[')
            return result; // "[NoMaterial]" and similar markers
        std::string base(mountPrefix);
        if (!base.empty() && base.back() != '/')
            base += '/';
        base += shader;
        base = VFS::Path::normalizeFilename(base);
        result.push_back(base);
        const std::size_t slash = base.find_last_of('/');
        const std::size_t dot = base.find_last_of('.');
        const std::string stem = dot != std::string::npos && (slash == std::string::npos || dot > slash)
            ? base.substr(0, dot)
            : base;
        for (const char* extension : { ".tga", ".jpg", ".png" })
        {
            std::string candidate = stem + extension;
            if (candidate != base)
                result.push_back(std::move(candidate));
        }
        return result;
    }

    bool trianglesAreClockwise(const GlmFile& glm, std::size_t lod)
    {
        long long agree = 0;
        const auto& surfaces = glm.getLods().at(lod).mSurfaces;
        for (std::size_t s = 0; s < surfaces.size(); ++s)
        {
            if (glm.getSurfaceInfo()[s].mFlags != 0)
                continue;
            const auto& vertices = surfaces[s].mVertices;
            for (const auto& t : surfaces[s].mTriangles)
            {
                const osg::Vec3f& a = vertices[t[0]].mPosition;
                const osg::Vec3f& b = vertices[t[1]].mPosition;
                const osg::Vec3f& c = vertices[t[2]].mPosition;
                const osg::Vec3f face = (b - a) ^ (c - a); // counter-clockwise front
                const osg::Vec3f normal = vertices[t[0]].mNormal + vertices[t[1]].mNormal + vertices[t[2]].mNormal;
                const float dot = face * normal;
                if (dot > 0.f)
                    ++agree;
                else if (dot < 0.f)
                    --agree;
            }
        }
        return agree < 0;
    }

    osg::ref_ptr<osg::Group> buildRigidGlm(const GlmFile& glm, std::size_t lod, const GlmTextureLoader& loadTexture,
        bool flipV)
    {
        osg::ref_ptr<osg::Group> root = new osg::Group;
        root->setName(glm.getHeader().mName);
        const bool clockwise = trianglesAreClockwise(glm, lod);
        const auto& surfaces = glm.getLods().at(lod).mSurfaces;
        for (std::size_t s = 0; s < surfaces.size(); ++s)
        {
            const GlmSurfaceInfo& info = glm.getSurfaceInfo()[s];
            const GlmSurface& surface = surfaces[s];
            if (info.mFlags != 0 || surface.mTriangles.empty())
                continue;

            osg::ref_ptr<osg::Vec3Array> positions = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec3Array> normals = new osg::Vec3Array;
            osg::ref_ptr<osg::Vec2Array> texCoords = new osg::Vec2Array;
            for (const GlmVertex& v : surface.mVertices)
            {
                positions->push_back(v.mPosition);
                normals->push_back(v.mNormal);
                texCoords->push_back(flipV ? osg::Vec2f(v.mTexCoord.x(), 1.f - v.mTexCoord.y()) : v.mTexCoord);
            }
            osg::ref_ptr<osg::DrawElementsUInt> elements = new osg::DrawElementsUInt(GL_TRIANGLES);
            for (const auto& t : surface.mTriangles)
            {
                elements->push_back(static_cast<unsigned>(t[0]));
                elements->push_back(static_cast<unsigned>(clockwise ? t[2] : t[1]));
                elements->push_back(static_cast<unsigned>(clockwise ? t[1] : t[2]));
            }

            osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setName(info.mName);
            geometry->setVertexArray(positions);
            geometry->setNormalArray(normals, osg::Array::BIND_PER_VERTEX);
            geometry->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);
            geometry->addPrimitiveSet(elements);
            if (loadTexture)
                if (osg::ref_ptr<osg::Texture2D> texture = loadTexture(info.mShader))
                    geometry->getOrCreateStateSet()->setTextureAttributeAndModes(0, texture, osg::StateAttribute::ON);
            root->addChild(geometry);
        }
        return root;
    }
}
