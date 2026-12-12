#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_BODYSURFACE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_BODYSURFACE_H

#include <osg/Matrixf>
#include <osg/MatrixTransform>
#include <osg/NodeVisitor>
#include <osg/Vec2f>
#include <osg/Vec3f>

#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace Jediwind::Effects
{
    /// One triangle of a body as it is drawn, in the world frame.
    struct BodyTriangle
    {
        osg::Vec3f mCorners[3];
        osg::Vec3f mNormals[3]; ///< out of the body, unit length
        std::size_t mCarrier = 0; ///< index of the bone that moves it (BodySurface::mCarriers)
        std::size_t mPart = 0; ///< index of the mesh it belongs to (BodySurface::mParts)
    };

    /// A body's drawn surface: skin, clothes and armour, posed as last drawn.
    struct BodySurface
    {
        std::vector<BodyTriangle> mTriangles;
        std::vector<osg::MatrixTransform*> mCarriers;
        std::vector<osg::NodePath> mParts;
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

    /// A part of a mark laid over the surface, all of it carried by one bone.
    struct MarkPatch
    {
        std::size_t mCarrier = 0;
        std::vector<osg::Vec3f> mVertices; ///< world frame, three a triangle
        std::vector<osg::Vec3f> mNormals;
        std::vector<osg::Vec2f> mTexCoords; ///< 0 to 1 along the mark and across it
    };

    /// Lays a mark over the surface like cloth: the triangles inside a box
    /// `length` by `width`, `depth` to either side, in `frame` (see
    /// bodyMarkFrame: X along the mark, Z out of the surface) that face its way
    /// are cut to the box and lifted `lift` off the surface.
    std::vector<MarkPatch> wrapMark(const std::vector<BodyTriangle>& triangles, const osg::Matrixf& frame, float length,
        float width, float depth, float lift);
}

#endif
