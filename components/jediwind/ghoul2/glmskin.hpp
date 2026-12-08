#ifndef OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLMSKIN_H
#define OPENMW_COMPONENTS_JEDIWIND_GHOUL2_GLMSKIN_H

#include "glmscene.hpp"
#include "transform.hpp"

#include <osg/Array>
#include <osg/Geometry>
#include <osg/Group>

#include <array>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <span>
#include <vector>

namespace Jediwind::Ghoul2
{
    /// The bone influences of one GLM vertex, decoded from its packed word and
    /// weight bytes (docs/jediwind/formats.md, "Bone weights").
    struct VertexInfluences
    {
        int mCount = 0; ///< 1..4
        std::array<int, 4> mSlots{}; ///< indices into the surface's bone references
        std::array<float, 4> mWeights{}; ///< sum to 1
    };

    VertexInfluences decodeInfluences(const GlmVertex& vertex);

    /// A character skin (".skin"): one "surface,texture" pair a line; the
    /// texture "*off" hides the surface. Surface names are lower-cased.
    std::map<std::string, std::string> parseSkin(std::string_view text);

    /// Texture for a surface (null: untextured).
    using GlmSurfaceTextureLoader = std::function<osg::ref_ptr<osg::Texture2D>(const GlmSurfaceInfo& surface)>;

    /// A character GLM skinned on the CPU by an animation library's pose. Each
    /// drawable surface becomes one osg::Geometry whose positions and normals
    /// are rewritten by update(). Meant for inspection and animation
    /// validation (a reference model), not for drawing many actors.
    class SkinnedGlm
    {
    public:
        /// `visible` picks the surfaces to draw (e.g. to hide the "_off"
        /// variants a skin file would switch off); null draws every one.
        /// Throws if a vertex refers to a bone the surface does not list.
        SkinnedGlm(const GlmFile& glm, std::size_t lod, const GlmSurfaceTextureLoader& loadTexture,
            const std::function<bool(const GlmSurfaceInfo&)>& visible = {});

        osg::Group* getNode() const { return mRoot.get(); }

        /// Poses the mesh. `skinning[b]` maps GLA bone b's bind model space to
        /// the posed output space (posed model frame * base pose inverse,
        /// followed by any placement); there must be one per GLA bone that
        /// the mesh refers to.
        void update(std::span<const Matrix3x4> skinning);

        /// Highest GLA bone index any vertex refers to, or -1.
        int getMaxBone() const { return mMaxBone; }

    private:
        struct Influence
        {
            int mBone; ///< GLA bone
            float mWeight;
        };
        struct Surface
        {
            osg::ref_ptr<osg::Geometry> mGeometry;
            osg::ref_ptr<osg::Vec3Array> mPositions;
            osg::ref_ptr<osg::Vec3Array> mNormals;
            std::vector<osg::Vec3f> mBindPositions;
            std::vector<osg::Vec3f> mBindNormals;
            std::vector<std::array<Influence, 4>> mInfluences;
            std::vector<int> mCounts;
        };
        osg::ref_ptr<osg::Group> mRoot;
        std::vector<Surface> mSurfaces;
        int mMaxBone = -1;
    };
}

#endif
