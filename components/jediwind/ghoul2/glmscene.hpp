#ifndef OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLMSCENE_H
#define OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLMSCENE_H

#include "glmfile.hpp"

#include <osg/Group>
#include <osg/Texture2D>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Ghoul2
{
    /// VFS paths to try for a GLM surface's shader name, in order. Retail hilts
    /// name ".tga" textures that ship as ".jpg" or ".png", so the extension is
    /// replaced by each of ".tga", ".jpg", ".png" (and tried as given first).
    std::vector<std::string> textureCandidates(std::string_view shader, std::string_view mountPrefix);

    /// True when the mesh stores its triangles clockwise relative to its own
    /// vertex normals (decided by majority over every triangle of the LOD).
    bool trianglesAreClockwise(const GlmFile& glm, std::size_t lod);

    using GlmTextureLoader = std::function<osg::ref_ptr<osg::Texture2D>(std::string_view shader)>;

    /// Builds OSG geometry for one LOD of a rigid mesh (no skinning), in the
    /// GLM's own units and axes: one osg::Geometry per drawable surface, named
    /// after the surface. Tags and other flagged surfaces are skipped. Triangles
    /// are emitted counter-clockwise. With `flipV` texture coordinates are flipped
    /// vertically (V = 1 - v), as the saber hilts want; the gun models are mapped
    /// the other way up and take them as stored (seen in game: flipped, their
    /// textures land on the wrong parts of the sheet).
    osg::ref_ptr<osg::Group> buildRigidGlm(const GlmFile& glm, std::size_t lod, const GlmTextureLoader& loadTexture,
        bool flipV = true);
}

#endif
