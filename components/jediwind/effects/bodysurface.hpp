#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_BODYSURFACE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_BODYSURFACE_H

#include <osg/Matrixf>
#include <osg/MatrixTransform>
#include <osg/NodeVisitor>
#include <osg/Vec2f>
#include <osg/Vec3f>
#include <osg/Vec4f>

#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace SceneUtil
{
    class RigGeometry;
}

namespace Jediwind::Effects
{
    /// One triangle of a body as it is drawn, in the world frame.
    struct BodyTriangle
    {
        osg::Vec3f mCorners[3];
        osg::Vec3f mNormals[3]; ///< out of the body, unit length
        std::size_t mCarrier = 0; ///< index of the bone that moves it (BodySurface::mCarriers)
        std::size_t mPart = 0; ///< index of the mesh it belongs to (BodySurface::mParts)
        bool mSkinned = false; ///< several bones may move it: its mesh bends
        unsigned mVertices[3] = { 0, 0, 0 }; ///< its corners in that mesh
    };

    /// A body's drawn surface: skin, clothes and armour, posed as last drawn.
    struct BodySurface
    {
        std::vector<BodyTriangle> mTriangles;
        std::vector<osg::MatrixTransform*> mCarriers;
        std::vector<osg::NodePath> mParts;
        std::vector<const SceneUtil::RigGeometry*> mRigs; ///< each part's skinned mesh, null for a rigid one
    };

    /// Gathers the surface of everything drawn under a node. `boneOf` tells
    /// whether a node is one of the skeleton's bones. A skinned mesh's
    /// triangles are carried by the bone with the most weight on them, a rigid
    /// part's by the bone it hangs under. What the body holds is left out
    /// (weapons, shields, arrows), and so is everything Jediwind hangs on it.
    class BodySurfaceVisitor : public osg::NodeVisitor
    {
    public:
        BodySurfaceVisitor(const osg::Matrixf& parentToWorld, std::function<bool(const osg::Node&)> isBone);

        void apply(osg::Node& node) override;
        void apply(osg::Drawable& drawable) override;

        BodySurface mSurface;

    private:
        std::size_t carrier(osg::MatrixTransform* bone);

        osg::Matrixf mParentToWorld;
        std::function<bool(const osg::Node&)> mIsBone;
    };

    /// Whether what hangs under a bone of this name is held, not part of the body.
    bool isHeldGearBone(std::string_view name);

    struct SurfacePoint
    {
        osg::Vec3f mPoint;
        osg::Vec3f mNormal;
        std::size_t mTriangle = 0;
    };

    /// Where a ray from `start` to `end` first meets the surface.
    std::optional<SurfacePoint> traceSurface(
        const std::vector<BodyTriangle>& triangles, const osg::Vec3f& start, const osg::Vec3f& end);
    /// The surface's point nearest `point`, no further than `reach` from it.
    std::optional<SurfacePoint> nearestSurface(
        const std::vector<BodyTriangle>& triangles, const osg::Vec3f& point, float reach);

    /// How much one bone moves a point: the point is where the sum of mPoint * (the bone's
    /// matrix) over its shares puts it (mPoint: its place in the bone's frame and 1, times the weight).
    struct MarkShare
    {
        std::size_t mCarrier = 0;
        osg::Vec4f mPoint;
    };

    /// A part of a mark laid over the surface, hung under one bone.
    struct MarkPatch
    {
        /// Where a vertex lies on the surface: in a triangle, by how near it is to each corner (sum 1).
        struct Place
        {
            std::size_t mTriangle = 0;
            osg::Vec3f mCorners;
        };

        std::size_t mCarrier = 0;
        bool mSkinned = false; ///< cut from a mesh that bends
        std::vector<osg::Vec3f> mVertices; ///< world frame, three a triangle
        std::vector<osg::Vec3f> mNormals;
        std::vector<osg::Vec2f> mTexCoords; ///< 0 to 1 along the mark and across it
        std::vector<Place> mPlaces;
        /// The bones that move each vertex (bindMark); empty when its own bone alone moves all of it.
        std::vector<std::vector<MarkShare>> mShares;
    };

    /// Lays a mark over the surface like cloth: the triangles inside a box
    /// `length` by `width`, `depth` to either side, in `frame` (see
    /// bodyMarkFrame: X along the mark, Z out of the surface) that face its way
    /// are cut to the box and lifted `lift` off the surface.
    ///
    /// Parts of the body that touch in one pose (a boot and the knee over it, the belly
    /// and a thigh) come apart in the next, so each part the mark crosses gets a whole mark
    /// of its own, as long as its stretch, tapering at both ends; a part it barely
    /// touches gets none, nor does what lies hidden under another part. Rigid meshes on
    /// one bone are one part; a skinned mesh is one as far as its surface runs on.
    std::vector<MarkPatch> wrapMark(const std::vector<BodyTriangle>& triangles, const osg::Matrixf& frame, float length,
        float width, float depth, float lift);

    /// Finds the bones that move each vertex of a patch cut from a skinned mesh, so that it bends
    /// with the skin (MarkPatch::mShares). `toWorld` gives a bone's matrix as it is now; bones the
    /// surface did not know yet are added to its carriers.
    void bindMark(BodySurface& surface, MarkPatch& patch, const std::function<osg::Matrixf(const osg::Node&)>& toWorld);
}

#endif
