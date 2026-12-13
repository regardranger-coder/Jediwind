#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_WORLDSURFACE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_WORLDSURFACE_H

#include <osg/BoundingBox>
#include <osg/Node>
#include <osg/Vec3f>
#include <osgUtil/IntersectionVisitor>

#include <array>
#include <optional>
#include <vector>

namespace Jediwind::Effects
{
    /// One triangle of the world as it is drawn, in the world frame.
    struct WorldTriangle
    {
        osg::Vec3f mCorners[3];
        osg::Vec3f mNormal; ///< out of its front, unit length
        bool mTwoSided = false; ///< drawn from behind too
        bool mBlended = false; ///< drawn see-through, with the transparent things
        bool mMoving = false; ///< belongs to the node given as the one that moves
        osg::Vec3f mSortCentre; ///< of the whole drawable, by which see-through things are sorted
    };

    /// A point of a surface.
    struct SurfaceContact
    {
        osg::Vec3f mPoint;
        osg::Vec3f mNormal;
    };

    /// Gathers the drawn triangles that reach into a box (world frame), with an
    /// osgUtil::IntersectionVisitor, which the terrain and the paged objects answer
    /// too. What only adds light (beams, glows) is left out: it is no surface.
    class SurfaceCollector : public osgUtil::Intersector
    {
    public:
        /// `mover`: a node whose triangles are told apart (WorldTriangle::mMoving), or null.
        SurfaceCollector(const osg::BoundingBox& box, const osg::Node* mover);

        Intersector* clone(osgUtil::IntersectionVisitor& iv) override;
        bool enter(const osg::Node& node) override;
        void leave() override {}
        void intersect(osgUtil::IntersectionVisitor& iv, osg::Drawable* drawable) override;
        void reset() override;
        bool containsIntersections() override { return !mRoot->mTriangles.empty(); }

        std::vector<WorldTriangle> mTriangles;

    private:
        osg::BoundingBox mWorldBox;
        osg::BoundingBox mBox; ///< in the frame of the nodes being visited
        const osg::Node* mMover;
        SurfaceCollector* mRoot; ///< the one the triangles go to
    };

    /// Where the way from `start` to `end` first goes into the front of a surface (or
    /// either side of a two-sided one). The normal is on the side it came from.
    std::optional<SurfaceContact> traceWorldSurface(
        const std::vector<WorldTriangle>& triangles, const osg::Vec3f& start, const osg::Vec3f& end);

    /// A way to look for a surface along.
    struct SurfaceReach
    {
        osg::Vec3f mStart;
        osg::Vec3f mEnd;
    };

    /// Where to look for the drawn surface of a collision shape that a blade met at
    /// `contact`, the likelier first: the two can lie well apart. Along the blade, so
    /// that the mark is where the blade is seen to go in, as far as its slant needs;
    /// then straight through the shape's surface, for when the blade does not get there.
    std::array<SurfaceReach, 2> reachForSurface(
        const osg::Vec3f& base, const osg::Vec3f& tip, const SurfaceContact& contact);
}

#endif
