#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SLICE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SLICE_H

#include <osg/Vec2f>
#include <osg/Vec3f>
#include <osg/Vec4f>

#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Jediwind::Effects
{
    /// Dismemberment by the blade's own path, Jediwind's own. A lit blade is
    /// followed through the air; the stretch of its path that is one swing is a
    /// surface, and where that surface went clean through a part of a body, the
    /// body is cut there, along the plane of the swing: skin, clothes and armour
    /// are split triangle by triangle, the open ends are closed with burned
    /// faces, and what is no longer joined to the body by a bone comes away.

    /// Where a blade was at one moment: emitter to tip, world frame.
    struct BladeSample
    {
        osg::Vec3f mBase;
        osg::Vec3f mTip;
        double mTime = 0.0;
    };

    /// The flat cut of a swing: the plane the blade swept, and the part of that
    /// plane the blade passed over.
    class SweptCut
    {
    public:
        osg::Vec3f mPoint; ///< on the plane, about the middle of the sweep
        osg::Vec3f mNormal; ///< unit; its side is "front"
        osg::Vec3f mDirection; ///< the way the blade went, unit, in the plane

        /// How far `point` is in front of the plane (negative behind).
        float distance(const osg::Vec3f& point) const { return (point - mPoint) * mNormal; }
        /// Whether the blade passed within `margin` of `point` (taken onto the plane).
        bool covers(const osg::Vec3f& point, float margin) const;
        /// The area the blade swept, on the plane.
        float area() const { return mArea; }

    private:
        friend std::optional<SweptCut> fitSweptCut(const std::vector<BladeSample>&, const osg::Vec3f&, float);

        osg::Vec2f flat(const osg::Vec3f& point) const;

        osg::Vec3f mAxisU;
        osg::Vec3f mAxisV;
        std::vector<std::array<osg::Vec2f, 3>> mTriangles;
        osg::Vec2f mLow;
        osg::Vec2f mHigh;
        float mArea = 0.f;
    };

    /// The cut of a swing (two samples or more). The plane is that of the blade
    /// where it passed within `focusRadius` of `focus` (the body); the rest of
    /// the swing bends away from it and counts for little. Nothing for a blade
    /// that swept next to no area (a thrust, a blade held still).
    std::optional<SweptCut> fitSweptCut(const std::vector<BladeSample>& swing, const osg::Vec3f& focus,
        float focusRadius);

    /// How near the blade is to a point.
    float bladeDistance(const BladeSample& blade, const osg::Vec3f& point);

    /// Samples mFirst to mLast of a path, both counted.
    struct SweptStretch
    {
        std::size_t mFirst = 0;
        std::size_t mLast = 0;
    };

    /// A blade's path bends: it comes round out of its wind-up before it goes
    /// through the body, and turns back after. The path is divided into
    /// stretches in which the blade kept to one plane and one way round (its
    /// sweep turning less than about 30 degrees from the stretch's own), in
    /// order. A blade that jumped (drawn, put away) ends a stretch.
    std::vector<SweptStretch> sweptStretches(const std::vector<BladeSample>& path);

    /// The cuts a swing may have made: each of its stretches fitted alone, the
    /// one that swept most within `focusRadius` of `focus` first. Stretches
    /// that passed nowhere near it are left out.
    std::vector<SweptCut> sweptCuts(const std::vector<BladeSample>& swing, const osg::Vec3f& focus,
        float focusRadius);

    /// The parts a body comes apart into. The trunk is one (hips, spine, neck
    /// and shoulders: flesh all the way across); the head and each length of
    /// each limb are one each.
    enum class BodySegmentKind
    {
        Trunk,
        Head,
        UpperArm,
        Forearm,
        Hand,
        Thigh,
        Calf,
        Foot,
    };

    struct BodyBone
    {
        std::string_view mName;
        int mParent = -1; ///< index of its parent; parents come before children
    };

    struct BodySegment
    {
        std::size_t mBone = 0; ///< its first bone: the joint it hangs from
        int mParent = -1; ///< the segment it hangs from; -1 for the trunk
        BodySegmentKind mKind = BodySegmentKind::Trunk;
    };

    struct BodySegments
    {
        std::vector<BodySegment> mSegments; ///< the trunk first
        std::vector<int> mOfBone; ///< each bone's segment
    };

    /// The kind of segment a bone of this name begins, if any: Morrowind's
    /// "Bip01 L Forearm", the part bones ("Left Upper Arm") and the like. Fingers,
    /// toes and everything unknown belong to what they hang from.
    std::optional<BodySegmentKind> bodySegmentKind(std::string_view boneName);

    /// A skeleton's segments. A bone begins a segment when its name is of another
    /// kind than the segment its parent is in; otherwise it joins its parent's.
    BodySegments bodySegments(const std::vector<BodyBone>& bones);

    /// How a cut's plane meets one segment's surface.
    struct SegmentCrossing
    {
        float mLength = 0.f; ///< how long the line is where the plane crosses the surface
        float mCovered = 0.f; ///< how much of that line the blade passed over
        float mFront = 0.f; ///< the surface's area in front of the plane
        float mBack = 0.f; ///< and behind it
        osg::Vec3f mCentre; ///< the middle of the line (meaningless if mLength is 0)
        float mJoint = 0.f; ///< how far in front of the plane the segment's joint is
    };

    struct SliceRules
    {
        /// The blade must have passed over this share of a segment's crossing to
        /// have gone clean through it.
        float mCoverShare = 0.65f;
        /// A crossing shorter than this is a graze: the segment is not cut.
        float mLeastLength = 5.f;
        /// A cut that leaves less than this area on one side takes nothing off.
        float mLeastArea = 12.f;
        /// A joint this near the plane is in the cut itself.
        float mJointSlack = 3.f;
    };

    /// What becomes of each segment. Piece 0 is the body; every other piece
    /// comes away.
    struct SlicePlan
    {
        std::vector<bool> mCut; ///< the blade went clean through the segment
        std::vector<int> mFront; ///< the piece its part in front of the plane goes to
        std::vector<int> mBack; ///< and behind (the same piece when not cut)
        int mPieces = 1; ///< how many pieces there are, the body included
    };

    /// Works out what a cut takes off. A segment is cut when the blade passed
    /// over (nearly) all of its crossing; each half of it then stays with what
    /// it is still joined to: its parent, by the side its joint is on, and its
    /// children by theirs. Whatever is left joined to the trunk's own joint is
    /// the body.
    SlicePlan planSlice(const std::vector<BodySegment>& segments, const std::vector<SegmentCrossing>& crossings,
        const SliceRules& rules = {});

    /// A vertex of a cut mesh: one of the mesh's own (mA == mB) or one made on
    /// an edge, mT of the way from mA to mB.
    struct SliceVertex
    {
        unsigned mA = 0;
        unsigned mB = 0;
        float mT = 0.f;
    };

    struct MeshSlice
    {
        /// The mesh's own vertices first, then those made on cut edges.
        std::vector<SliceVertex> mVertices;
        /// By piece: indices into mVertices, three a triangle.
        std::map<int, std::vector<unsigned>> mTriangles;
        /// The cut's rim: for each triangle that was split, the edge the plane
        /// left on it, and the segment that triangle belongs to.
        struct Rim
        {
            unsigned mFrom = 0;
            unsigned mTo = 0;
            int mSegment = 0;
        };
        std::vector<Rim> mRim;
        bool mSplit = false; ///< any triangle was split
    };

    /// Splits a mesh along a plan. `indices` are its triangles (three each),
    /// `triangleSegment` each triangle's segment, and `distance(vertex, segment)`
    /// how far in front of that segment's cut plane a vertex is. Triangles of a
    /// segment that is not cut go whole to its piece.
    MeshSlice sliceMesh(std::size_t vertexCount, const std::vector<unsigned>& indices,
        const std::vector<int>& triangleSegment, const SlicePlan& plan,
        const std::function<float(unsigned vertex, int segment)>& distance);

    /// The flat faces that close a cut.
    struct CutFace
    {
        std::vector<osg::Vec3f> mPoints;
        std::vector<unsigned> mTriangles; ///< three indices each, facing the normal given
        osg::Vec3f mCentre;
        float mRadius = 0.f; ///< the furthest point from the centre
        float mArea = 0.f;
    };

    /// Fills in a cut's rim: its edges (pairs of points, about on the plane
    /// through `point` facing `normal`) are joined end to end into outlines; an
    /// outline inside a larger one (a shirt inside a cuirass) is left out, and
    /// the others are filled with triangles that face `normal`. A mesh that is
    /// open where it is cut gives an outline with a gap, closed straight across.
    CutFace fillCut(const std::vector<std::pair<osg::Vec3f, osg::Vec3f>>& rim, const osg::Vec3f& point,
        const osg::Vec3f& normal);

    /// One segment's part in a cut that was made, as it is kept (in the save
    /// too): fixed to a bone, so it can be made again on the body however it
    /// lies. Points p of the bone's frame with mPlane.xyz * p + mPlane.w >= 0 are in front.
    struct BodyCutPart
    {
        std::string mBone; ///< the segment: the name of its first bone
        std::string mReference; ///< the bone the plane is fixed to; empty: the whole segment is gone
        osg::Vec4f mPlane;
        bool mKeepFront = false;
        bool mKeepBack = false;
    };

    struct BodyCut
    {
        std::vector<BodyCutPart> mParts;
    };
}

#endif
