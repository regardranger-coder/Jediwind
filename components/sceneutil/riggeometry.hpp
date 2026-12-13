#ifndef OPENMW_COMPONENTS_NIFOSG_RIGGEOMETRY_H
#define OPENMW_COMPONENTS_NIFOSG_RIGGEOMETRY_H

#include <osg/Geometry>
#include <osg/MatrixTransform>
#include <osg/Matrixf>

#include <string_view>

namespace SceneUtil
{
    class Skeleton;
    class Bone;

    // TODO: This class has a lot of issues.
    // - We require too many workarounds to ensure safety.
    // - mSourceGeometry should be const, but can not be const because of a use case in shadervisitor.cpp.
    // - We create useless mGeometry clones in template RigGeometries.
    // - We do not support compileGLObjects.
    // - We duplicate some code in MorphGeometry.

    /// @brief Mesh skinning implementation.
    /// @note A RigGeometry may be attached directly to a Skeleton, or somewhere below a Skeleton.
    /// Note though that the RigGeometry ignores any transforms below the Skeleton, so the attachment point is not that
    /// important.
    /// @note The internal Geometry used for rendering is double buffered, this allows updates to be done in a thread
    /// safe way while not compromising rendering performance. This is crucial when using osg's default threading model
    /// of DrawThreadPerContext.
    class RigGeometry : public osg::Drawable
    {
    public:
        RigGeometry();
        RigGeometry(const RigGeometry& copy, const osg::CopyOp& copyop);

        META_Object(SceneUtil, RigGeometry)

        // Currently empty as this is difficult to implement. Technically we would need to compile both internal
        // geometries in separate frames but this method is only called once. Alternatively we could compile just the
        // static parts of the model.
        void compileGLObjects(osg::RenderInfo& renderInfo) const override {}

        struct BoneInfo
        {
            std::string mName;
            osg::BoundingSpheref mBoundSphere;
            osg::Matrixf mInvBindMatrix;
        };

        using BoneWeight = std::pair<size_t, float>;
        using BoneWeights = std::vector<BoneWeight>;

        void setBoneInfo(std::vector<BoneInfo>&& bones);
        // Convert influences in bone and weight list per vertex format
        void setInfluences(const std::vector<BoneWeights>& influences);

        /// Initialize this geometry from the source geometry.
        /// @note The source geometry will not be modified.
        void setSourceGeometry(osg::ref_ptr<osg::Geometry> sourceGeom);

        void setTransform(osg::Matrixf&& transform);

        void setRootBone(std::string_view name);

        osg::ref_ptr<osg::Geometry> getSourceGeometry() const;

        /// Jediwind: a still copy of the mesh as it was last drawn (posed by the
        /// skeleton), in this drawable's own frame; the bind pose if it has not been
        /// drawn yet. Its vertices and normals are its own; the rest is shared.
        osg::ref_ptr<osg::Geometry> copyPosedGeometry() const;

        /// Jediwind: the mesh as it was last drawn, in this drawable's own frame, to be read
        /// before the next cull; null if it has not been drawn yet.
        const osg::Geometry* getPosedGeometry() const;
        /// Jediwind: for each vertex the bone with the most weight on it (null for a vertex no
        /// bone moves); empty before the skeleton is known.
        std::vector<osg::MatrixTransform*> getVertexBones() const;

        /// Jediwind: how much one bone moves a vertex: the vertex is where the sum of
        /// mPoint * (the bone's matrix) over its shares puts it. mPoint is its place in
        /// the bone's frame times the bone's weight, and that weight (w).
        struct JediwindShare
        {
            osg::MatrixTransform* mBone = nullptr;
            osg::Vec4f mPoint;
        };
        /// Jediwind: the shares of each of these vertices; none before the skeleton is known.
        std::vector<std::vector<JediwindShare>> getJediwindShares(const std::vector<unsigned>& vertices) const;
        /// Jediwind: a vertex of a mesh cut from this one: one of this mesh's own
        /// (mA == mB) or one on an edge, mT of the way from mA to mB.
        struct JediwindBlend
        {
            unsigned mA = 0;
            unsigned mB = 0;
            float mT = 0.f;
        };
        /// Jediwind: replaces the mesh by `source`, a part of it cut out: vertex i of
        /// `source` is moved by the bones of `from[i]` (a blend of the two ends'
        /// weights for a vertex on an edge). Only this drawable changes; the mesh and
        /// the weights it shared with others like it are left alone. Until it is next
        /// drawn, its posed shape is that of the old mesh's last. False (and nothing
        /// done) if it cannot be: no weights, or too many vertices.
        bool setJediwindCutGeometry(osg::ref_ptr<osg::Geometry> source, const std::vector<JediwindBlend>& from);

        void accept(osg::NodeVisitor& nv) override;
        bool supports(const osg::PrimitiveFunctor&) const override { return true; }
        void accept(osg::PrimitiveFunctor&) const override;

        struct CopyBoundingBoxCallback : osg::Drawable::ComputeBoundingBoxCallback
        {
            osg::BoundingBox boundingBox;

            osg::BoundingBox computeBound(const osg::Drawable&) const override { return boundingBox; }
        };

        struct CopyBoundingSphereCallback : osg::Node::ComputeBoundingSphereCallback
        {
            osg::BoundingSphere boundingSphere;

            osg::BoundingSphere computeBound(const osg::Node&) const override { return boundingSphere; }
        };

    private:
        void cull(osg::NodeVisitor* nv);
        void updateBounds(osg::NodeVisitor* nv);

        osg::ref_ptr<osg::Geometry> mGeometry[2];
        osg::Geometry* getGeometry(unsigned int frame) const;

        osg::ref_ptr<osg::Geometry> mSourceGeometry;
        osg::ref_ptr<const osg::Vec4Array> mSourceTangents;
        Skeleton* mSkeleton{ nullptr };

        osg::ref_ptr<osg::RefMatrix> mSkinToSkelMatrix;

        using VertexList = std::vector<unsigned short>;
        struct InfluenceData : public osg::Referenced
        {
            std::vector<BoneInfo> mBones;
            std::vector<std::pair<BoneWeights, VertexList>> mInfluences;
            osg::Matrixf mTransform;
            std::string mRootBone;
        };
        osg::ref_ptr<InfluenceData> mData;
        std::vector<Bone*> mNodes;

        unsigned int mLastFrameNumber{ 0 };
        bool mBoundsFirstFrame{ true };
        /// Jediwind: where the vertices were when last skinned, and whether the bounds have that yet.
        /// The bones' own spheres do not always hold the mesh (a pose from another skeleton).
        osg::BoundingBox mJediwindSkinnedBox;
        bool mJediwindSkinnedBoxNew{ false };

        bool initFromParentSkeleton(osg::NodeVisitor* nv);

        void updateSkinToSkelMatrix(const osg::NodePath& nodePath);
    };

}

#endif
