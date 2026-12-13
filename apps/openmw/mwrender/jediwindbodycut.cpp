#include "jediwindbodycut.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/effects/bodysurface.hpp>
#include <components/jediwind/effects/gore.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/sceneutil/morphgeometry.hpp>
#include <components/sceneutil/riggeometry.hpp>

#include <osg/BoundingBox>
#include <osg/Geometry>
#include <osg/NodeVisitor>
#include <osg/Transform>
#include <osg/TriangleIndexFunctor>
#include <osg/ValueObject>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <unordered_map>

namespace MWRender
{
    namespace
    {
        using namespace ::Jediwind::Effects;

        /// On the node a mesh hangs under (the body's own; the mesh may be shared with
        /// other bodies): how many cuts have been made on the meshes under it.
        const std::string sCutsMade = "jediwindCuts";
        /// The blade passed over a point of the surface if it came this near it.
        constexpr float sBladeMargin = 6.f;
        constexpr float sCoolTime = 6.f;

        class FreezeVisitor : public osg::NodeVisitor
        {
        public:
            FreezeVisitor()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            void apply(osg::Node& node) override
            {
                if (node.asDrawable() == nullptr)
                    node.setUpdateCallback(nullptr);
                traverse(node);
            }

            void apply(osg::Group& group) override
            {
                group.setUpdateCallback(nullptr);
                for (unsigned int i = 0; i < group.getNumChildren();)
                {
                    osg::Node* child = group.getChild(i);
                    const std::string& name = child->getName();
                    if (Misc::StringUtils::ciStartsWith(name, "Jediwind Blade")
                        || Misc::StringUtils::ciStartsWith(name, "Jediwind Body Mark")
                        || Misc::StringUtils::ciStartsWith(name, "Jediwind Gore"))
                    {
                        group.removeChild(i);
                        continue;
                    }
                    if (auto* rig = dynamic_cast<SceneUtil::RigGeometry*>(child))
                    {
                        osg::ref_ptr<osg::Geometry> posed = rig->copyPosedGeometry();
                        if (posed == nullptr)
                        {
                            group.removeChild(i);
                            continue;
                        }
                        group.setChild(i, posed);
                    }
                    else if (auto* morph = dynamic_cast<SceneUtil::MorphGeometry*>(child))
                    {
                        osg::ref_ptr<osg::Geometry> source = morph->getSourceGeometry();
                        if (source == nullptr)
                        {
                            group.removeChild(i);
                            continue;
                        }
                        osg::ref_ptr<osg::Geometry> still = new osg::Geometry(*source, osg::CopyOp::SHALLOW_COPY);
                        if (still->getStateSet() == nullptr && morph->getStateSet() != nullptr)
                            still->setStateSet(morph->getStateSet());
                        group.setChild(i, still);
                    }
                    ++i;
                }
                traverse(group);
            }
        };

        struct CollectIndices
        {
            std::vector<unsigned> mIndices;

            void operator()(unsigned a, unsigned b, unsigned c)
            {
                if (a == b || b == c || a == c)
                    return;
                mIndices.insert(mIndices.end(), { a, b, c });
            }
        };

        struct Bone
        {
            osg::MatrixTransform* mNode = nullptr;
            int mParent = -1;
            osg::Matrixf mWorld;
            osg::Matrixf mToBone;
        };

        enum class MeshKind
        {
            Rig,
            Morph,
            Plain,
            Other, ///< not a mesh (particles and the like): it goes with what it hangs under
        };

        struct Mesh
        {
            osg::ref_ptr<osg::Drawable> mDrawable;
            osg::Group* mParent = nullptr;
            MeshKind mKind = MeshKind::Other;
            osg::ref_ptr<const osg::Geometry> mShape; ///< the mesh as it is drawn, in its own frame
            osg::Matrixf mToWorld;
            int mUnder = -1; ///< the bone it hangs under
            std::vector<osg::ref_ptr<osg::StateSet>> mStates; ///< of the nodes above it, outermost first
            int mCuts = 0;
            bool mReady = true;

            bool mPrepared = false;
            std::vector<unsigned> mIndices;
            std::vector<int> mVertexBone;
            std::vector<int> mTriangleSegment;
            std::vector<osg::Vec3f> mWorld;
        };

        struct Gear
        {
            int mBone = -1;
            osg::MatrixTransform* mNode = nullptr;
        };

        class Gather : public osg::NodeVisitor
        {
        public:
            Gather(const osg::Matrixf& rootToWorld, const std::function<bool(const osg::Node&)>& isBone)
                : osg::NodeVisitor(TRAVERSE_ACTIVE_CHILDREN)
                , mRootToWorld(rootToWorld)
                , mIsBone(isBone)
            {
            }

            void apply(osg::Node& node) override
            {
                if (Misc::StringUtils::ciStartsWith(node.getName(), "Jediwind"))
                    return;
                osg::MatrixTransform* transform
                    = node.asTransform() != nullptr ? node.asTransform()->asMatrixTransform() : nullptr;
                if (transform == nullptr || !mIsBone(node))
                {
                    traverse(node);
                    return;
                }
                Bone bone;
                bone.mNode = transform;
                bone.mParent = mStack.empty() ? -1 : mStack.back();
                bone.mWorld = osg::Matrixf(osg::computeLocalToWorld(getNodePath())) * mRootToWorld;
                bone.mToBone = osg::Matrixf::inverse(bone.mWorld);
                const int index = static_cast<int>(mBones.size());
                mBones.push_back(bone);
                // What the body holds is not cut: it goes with the hand, whole.
                if (isHeldGearBone(node.getName()))
                {
                    mGear.push_back(Gear{ index, transform });
                    return;
                }
                mStack.push_back(index);
                traverse(node);
                mStack.pop_back();
            }

            void apply(osg::Drawable& drawable) override
            {
                const osg::NodePath& path = getNodePath();
                if (path.size() < 2)
                    return;
                Mesh mesh;
                mesh.mDrawable = &drawable;
                mesh.mParent = path[path.size() - 2]->asGroup();
                if (mesh.mParent == nullptr)
                    return;
                mesh.mUnder = mStack.empty() ? -1 : mStack.back();
                mesh.mToWorld = osg::Matrixf(osg::computeLocalToWorld(path)) * mRootToWorld;
                for (std::size_t i = 0; i + 1 < path.size(); ++i)
                    if (osg::StateSet* state = path[i]->getStateSet())
                        mesh.mStates.push_back(state);
                mesh.mParent->getUserValue(sCutsMade, mesh.mCuts);
                if (const auto* rig = dynamic_cast<const SceneUtil::RigGeometry*>(&drawable))
                {
                    mesh.mKind = MeshKind::Rig;
                    mesh.mShape = rig->getPosedGeometry();
                    mesh.mReady = mesh.mShape != nullptr && !rig->getVertexBones().empty();
                    if (!mesh.mReady)
                        mesh.mShape = nullptr;
                }
                else if (const auto* morph = dynamic_cast<const SceneUtil::MorphGeometry*>(&drawable))
                {
                    mesh.mKind = MeshKind::Morph;
                    mesh.mShape = morph->getSourceGeometry();
                }
                else if (const osg::Geometry* geometry = drawable.asGeometry())
                {
                    mesh.mKind = MeshKind::Plain;
                    mesh.mShape = geometry;
                }
                mMeshes.push_back(std::move(mesh));
            }

            std::vector<Bone> mBones;
            std::vector<Mesh> mMeshes;
            std::vector<Gear> mGear;

        private:
            osg::Matrixf mRootToWorld;
            const std::function<bool(const osg::Node&)>& mIsBone;
            std::vector<int> mStack;
        };

        template <class ArrayT, class Mix>
        osg::ref_ptr<osg::Array> mixArray(const osg::Array& from, const std::vector<SliceVertex>& used, Mix mix)
        {
            const ArrayT& source = static_cast<const ArrayT&>(from);
            osg::ref_ptr<ArrayT> made = new ArrayT;
            made->reserve(used.size());
            for (const SliceVertex& vertex : used)
                made->push_back(mix(source[vertex.mA], source[vertex.mB], vertex.mT));
            return made;
        }

        /// An array of a cut mesh: each vertex its own old value, or between the two ends of its edge.
        osg::ref_ptr<osg::Array> blendArray(const osg::Array& from, const std::vector<SliceVertex>& used, bool unit)
        {
            osg::ref_ptr<osg::Array> made;
            switch (from.getType())
            {
                case osg::Array::Vec3ArrayType:
                    made = mixArray<osg::Vec3Array>(from, used, [unit](const osg::Vec3f& a, const osg::Vec3f& b, float t) {
                        osg::Vec3f value = a * (1.f - t) + b * t;
                        if (unit && value.normalize() == 0.f)
                            value = a;
                        return value;
                    });
                    break;
                case osg::Array::Vec2ArrayType:
                    made = mixArray<osg::Vec2Array>(from, used,
                        [](const osg::Vec2f& a, const osg::Vec2f& b, float t) { return a * (1.f - t) + b * t; });
                    break;
                case osg::Array::Vec4ArrayType:
                    made = mixArray<osg::Vec4Array>(from, used,
                        [](const osg::Vec4f& a, const osg::Vec4f& b, float t) { return a * (1.f - t) + b * t; });
                    break;
                case osg::Array::FloatArrayType:
                    made = mixArray<osg::FloatArray>(
                        from, used, [](float a, float b, float t) { return a * (1.f - t) + b * t; });
                    break;
                case osg::Array::Vec4ubArrayType:
                    made = mixArray<osg::Vec4ubArray>(from, used, [](const osg::Vec4ub& a, const osg::Vec4ub& b, float t) {
                        osg::Vec4ub value;
                        for (int i = 0; i < 4; ++i)
                            value[i] = static_cast<unsigned char>(
                                std::clamp(std::lround(a[i] * (1.f - t) + b[i] * t), 0l, 255l));
                        return value;
                    });
                    break;
                default:
                    return nullptr;
            }
            made->setBinding(from.getBinding());
            made->setNormalize(from.getNormalize());
            return made;
        }

        /// One array of a mesh for the part cut out of it; null if it cannot be made.
        osg::ref_ptr<osg::Array> cutArray(
            const osg::Array* from, std::size_t count, const std::vector<SliceVertex>& used, bool unit)
        {
            if (from == nullptr)
                return nullptr;
            // One value for the whole mesh stays as it is.
            if (from->getBinding() != osg::Array::BIND_PER_VERTEX || from->getNumElements() != count)
                return from->getBinding() == osg::Array::BIND_PER_VERTEX ? nullptr : const_cast<osg::Array*>(from);
            return blendArray(*from, used, unit);
        }

        /// Verbose log: what is wrong with a mesh as it was left by a cut, if anything.
        void checkCutMesh(const char* kind, const osg::Drawable& drawable, const osg::Geometry* shape)
        {
            static const bool on = std::getenv("JEDIWIND_DEBUG_SLICE") != nullptr;
            if (!on)
                return;
            std::string wrong;
            const osg::BoundingBox& box = drawable.getBoundingBox();
            if (!box.valid() || box._min.isNaN() || box._max.isNaN())
                wrong += " bounds not valid;";
            if (shape == nullptr)
                wrong += " no shape;";
            else
            {
                const auto* vertices = dynamic_cast<const osg::Vec3Array*>(shape->getVertexArray());
                const std::size_t count = vertices != nullptr ? vertices->size() : 0;
                std::size_t bad = 0;
                osg::BoundingBox real;
                for (std::size_t i = 0; i < count; ++i)
                {
                    if ((*vertices)[i].isNaN())
                        ++bad;
                    else
                        real.expandBy((*vertices)[i]);
                }
                if (bad != 0)
                    wrong += " " + std::to_string(bad) + " vertices not numbers;";
                if (box.valid() && real.valid() && (!box.contains(real._min, 1.f) || !box.contains(real._max, 1.f)))
                    wrong += " vertices outside its bounds (" + std::to_string(real.radius()) + " in "
                        + std::to_string(box.radius()) + ", centres "
                        + std::to_string((real.center() - box.center()).length()) + " apart);";
                const auto size = [&](const osg::Array* array, const char* name) {
                    if (array != nullptr && array->getBinding() == osg::Array::BIND_PER_VERTEX
                        && array->getNumElements() != count)
                        wrong += std::string(" ") + name + " " + std::to_string(array->getNumElements()) + " for "
                            + std::to_string(count) + " vertices;";
                };
                size(shape->getNormalArray(), "normals");
                size(shape->getColorArray(), "colours");
                for (unsigned int i = 0; i < shape->getNumTexCoordArrays(); ++i)
                    size(shape->getTexCoordArray(i), "coordinates");
            }
            Log(Debug::Info) << "Jediwind slice:   " << kind << " mesh \"" << drawable.getName() << "\" left"
                             << (wrong.empty() ? std::string(" sound") : wrong);
        }

        /// The part of a mesh that `triangles` (indices into `vertices`) make up, with
        /// every array the mesh has. `usedOut` gets where each of its vertices came from.
        osg::ref_ptr<osg::Geometry> buildGeometry(const osg::Geometry& from, const std::vector<SliceVertex>& vertices,
            const std::vector<unsigned>& triangles, std::vector<SliceVertex>* usedOut = nullptr)
        {
            const osg::Array* positions = from.getVertexArray();
            if (positions == nullptr || positions->getType() != osg::Array::Vec3ArrayType || triangles.empty())
                return nullptr;
            const std::size_t count = positions->getNumElements();
            std::vector<int> remap(vertices.size(), -1);
            std::vector<SliceVertex> used;
            std::vector<unsigned> indices;
            indices.reserve(triangles.size());
            for (const unsigned index : triangles)
            {
                if (index >= vertices.size() || vertices[index].mA >= count || vertices[index].mB >= count)
                    return nullptr;
                if (remap[index] < 0)
                {
                    remap[index] = static_cast<int>(used.size());
                    used.push_back(vertices[index]);
                }
                indices.push_back(static_cast<unsigned>(remap[index]));
            }

            osg::ref_ptr<osg::Geometry> made = new osg::Geometry;
            made->setName(from.getName());
            made->setVertexArray(blendArray(*positions, used, false));
            if (osg::ref_ptr<osg::Array> normals = cutArray(from.getNormalArray(), count, used, true))
                made->setNormalArray(normals);
            if (osg::ref_ptr<osg::Array> colors = cutArray(from.getColorArray(), count, used, false))
                made->setColorArray(colors);
            for (unsigned int i = 0; i < from.getNumTexCoordArrays(); ++i)
                if (osg::ref_ptr<osg::Array> coords = cutArray(from.getTexCoordArray(i), count, used, false))
                    made->setTexCoordArray(i, coords);
            for (unsigned int i = 0; i < from.getNumVertexAttribArrays(); ++i)
                if (osg::ref_ptr<osg::Array> values = cutArray(from.getVertexAttribArray(i), count, used, false))
                    made->setVertexAttribArray(i, values);
            if (used.size() <= std::numeric_limits<unsigned short>::max())
                made->addPrimitiveSet(new osg::DrawElementsUShort(GL_TRIANGLES, indices.begin(), indices.end()));
            else
                made->addPrimitiveSet(new osg::DrawElementsUInt(GL_TRIANGLES, indices.begin(), indices.end()));
            made->setStateSet(const_cast<osg::StateSet*>(from.getStateSet()));
            made->setSupportsDisplayList(false);
            made->setUseVertexBufferObjects(true);
            if (usedOut != nullptr)
                *usedOut = std::move(used);
            return made;
        }

        /// One segment's part in a cut, on the body as it is now.
        struct Part
        {
            bool mCut = false;
            int mFront = 0; ///< the piece its part in front of the plane goes to (0: it stays)
            int mBack = 0;
            int mReference = -1; ///< the bone the plane is fixed to
            osg::Vec4f mPlane; ///< in that bone's frame
        };

        osg::Vec3f direction(const osg::Vec3f& v, const osg::Matrixf& matrix)
        {
            osg::Vec3f turned = osg::Matrixf::transform3x3(v, matrix);
            turned.normalize();
            return turned;
        }
    }

    void freezeJediwindCopy(osg::Node& copy)
    {
        FreezeVisitor freeze;
        copy.accept(freeze);
    }

    namespace
    {
        /// What a piece lying in the world is drawn from: its meshes, and what is not
        /// cut but goes whole to one side (burned faces, what a hand held).
        class PieceVisitor : public osg::NodeVisitor
        {
        public:
            struct Part
            {
                osg::ref_ptr<osg::Node> mNode;
                osg::Matrixf mToWorld;
                std::vector<osg::ref_ptr<osg::StateSet>> mStates; ///< of the nodes above it
                bool mMesh = false;
                int mOf = -1; ///< which of the piece's "Severed Part" nodes it is under; -1: none
            };
            std::vector<Part> mParts;

            PieceVisitor()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
                mMatrices.emplace_back();
            }

            void apply(osg::Node& node) override
            {
                if (node.getNodeMask() == 0)
                    return;
                const bool top = mDepth == 0;
                if (!top && (Misc::StringUtils::ciStartsWith(node.getName(), "Jediwind Gore") || node.asGroup() == nullptr))
                {
                    add(node, false);
                    return;
                }
                descend(node);
            }

            void apply(osg::Transform& transform) override
            {
                if (transform.getNodeMask() == 0)
                    return;
                if (mDepth != 0 && Misc::StringUtils::ciStartsWith(transform.getName(), "Jediwind Gore"))
                {
                    add(transform, false);
                    return;
                }
                osg::Matrix matrix = mMatrices.back();
                transform.computeLocalToWorldMatrix(matrix, this);
                mMatrices.emplace_back(matrix);
                const bool part = mDepth == 1 && transform.getName() == "Severed Part";
                if (part)
                    mOf = mNextPart++;
                descend(transform);
                if (part)
                    mOf = -1;
                mMatrices.pop_back();
            }

            void apply(osg::Geometry& geometry) override
            {
                if (geometry.getNodeMask() != 0)
                    add(geometry, dynamic_cast<const osg::Vec3Array*>(geometry.getVertexArray()) != nullptr);
            }

        private:
            void add(osg::Node& node, bool mesh)
            {
                Part part;
                part.mNode = &node;
                part.mToWorld = mMatrices.back();
                part.mStates = mStates;
                part.mMesh = mesh;
                part.mOf = mOf;
                mParts.push_back(std::move(part));
            }

            void descend(osg::Node& node)
            {
                const bool state = node.getStateSet() != nullptr;
                if (state)
                    mStates.emplace_back(node.getStateSet());
                ++mDepth;
                traverse(node);
                --mDepth;
                if (state)
                    mStates.pop_back();
            }

            std::vector<osg::Matrixf> mMatrices;
            std::vector<osg::ref_ptr<osg::StateSet>> mStates;
            int mDepth = 0;
            int mOf = -1;
            int mNextPart = 0;
        };

        /// Gives each part of a piece the middle of what it is drawn from as a point, and at
        /// least two points in all; parts with nothing to draw go.
        void finishParts(JediwindSlicedPiece& piece)
        {
            std::erase_if(piece.mParts, [](const JediwindSlicedPiece::Part& part) {
                return part.mNode == nullptr || !part.mNode->getBound().valid();
            });
            for (JediwindSlicedPiece::Part& part : piece.mParts)
            {
                const osg::BoundingSphere bound = part.mNode->getBound();
                const osg::Vec3f centre(bound.center());
                const float size = bound.radius();
                // A joint far outside it is not one of its own.
                std::erase_if(part.mPoints, [&](int point) {
                    return point < 0 || point >= static_cast<int>(piece.mPoints.size())
                        || (piece.mPoints[static_cast<std::size_t>(point)] - centre).length() > size * 1.5f + 4.f;
                });
                const auto add = [&](const osg::Vec3f& point) {
                    part.mPoints.push_back(static_cast<int>(piece.mPoints.size()));
                    piece.mPoints.push_back(point);
                };
                const bool lone = std::none_of(part.mPoints.begin(), part.mPoints.end(), [&](int point) {
                    return (piece.mPoints[static_cast<std::size_t>(point)] - centre).length() > 1.5f;
                });
                add(centre);
                if (lone)
                    add(centre + osg::Vec3f(0.f, 0.f, std::max(2.f, size * 0.5f)));
                part.mRadius = std::clamp(size * 0.25f, 1.5f, 6.f);
            }
        }
    }

    JediwindLimpPiece makeJediwindLimpPiece(const JediwindSlicedPiece& piece)
    {
        JediwindLimpPiece limp;
        if (piece.mParts.empty())
            return limp;
        limp.mPoints = piece.mPoints;
        limp.mRadii.assign(piece.mPoints.size(), 6.f);
        for (const JediwindSlicedPiece::Part& part : piece.mParts)
        {
            limp.mNodes.push_back(part.mNode);
            limp.mParts.push_back(LimpPart{ part.mPoints });
            for (const int point : part.mPoints)
                limp.mRadii[static_cast<std::size_t>(point)]
                    = std::min(limp.mRadii[static_cast<std::size_t>(point)], part.mRadius);
        }
        return limp;
    }

    std::vector<JediwindSlicedPiece> sliceJediwindPiece(osg::Node& piece, const SweptCut& cut, const LimpBody* limp,
        const std::function<void(osg::Node&)>& prepare, unsigned seed)
    {
        PieceVisitor found;
        piece.accept(found);

        std::vector<JediwindSlicedPiece> sides(2);
        std::map<int, std::size_t> partOf[2]; // the piece's part -> the side's
        std::map<int, int> pointOf[2]; // the piece's point -> the side's
        for (JediwindSlicedPiece& side : sides)
        {
            side.mNode = new osg::Group;
            side.mNode->setName("Severed Piece");
        }
        const auto sideOf = [&](const osg::Vec3f& point) { return cut.distance(point) > 0.f ? 1 : 0; };
        const auto partFor = [&](int side, int of) -> JediwindSlicedPiece::Part& {
            JediwindSlicedPiece& made = sides[static_cast<std::size_t>(side)];
            const auto [where, isNew] = partOf[side].emplace(of, made.mParts.size());
            if (isNew)
            {
                JediwindSlicedPiece::Part part;
                part.mNode = new osg::Group;
                made.mNode->addChild(part.mNode);
                // It keeps the points of the part it was cut from that are on its side.
                if (limp != nullptr && of >= 0 && of < static_cast<int>(limp->getParts().size()))
                    for (const int point : limp->getParts()[static_cast<std::size_t>(of)].mPoints)
                    {
                        const osg::Vec3f at = limp->getPoints()[static_cast<std::size_t>(point)];
                        if (sideOf(at) != side)
                            continue;
                        const auto [index, added] = pointOf[side].emplace(point, static_cast<int>(made.mPoints.size()));
                        if (added)
                            made.mPoints.push_back(at);
                        part.mPoints.push_back(index->second);
                    }
                made.mParts.push_back(std::move(part));
            }
            return made.mParts[where->second];
        };
        const auto put = [&](int side, const PieceVisitor::Part& part, osg::Node* node) {
            osg::ref_ptr<osg::Group> top = new osg::MatrixTransform(part.mToWorld);
            osg::Group* under = top;
            for (const osg::ref_ptr<osg::StateSet>& state : part.mStates)
            {
                osg::ref_ptr<osg::Group> group = new osg::Group;
                group->setStateSet(state);
                under->addChild(group);
                under = group;
            }
            under->addChild(node);
            partFor(side, part.mOf).mNode->addChild(top);
        };

        SlicePlan plan;
        plan.mCut = { true };
        plan.mFront = { 1 };
        plan.mBack = { 0 };
        plan.mPieces = 2;
        std::map<int, std::vector<std::pair<osg::Vec3f, osg::Vec3f>>> rims; // by the piece's part
        bool meshes[2] = { false, false };
        for (const PieceVisitor::Part& part : found.mParts)
        {
            if (!part.mMesh)
                continue;
            const osg::Geometry& geometry = static_cast<const osg::Geometry&>(*part.mNode);
            const auto& vertices = static_cast<const osg::Vec3Array&>(*geometry.getVertexArray());
            osg::TriangleIndexFunctor<CollectIndices> collect;
            geometry.accept(collect);
            std::vector<unsigned> indices;
            for (std::size_t i = 0; i + 2 < collect.mIndices.size(); i += 3)
                if (std::max({ collect.mIndices[i], collect.mIndices[i + 1], collect.mIndices[i + 2] }) < vertices.size())
                    indices.insert(indices.end(), { collect.mIndices[i], collect.mIndices[i + 1], collect.mIndices[i + 2] });
            if (indices.empty())
                continue;
            std::vector<osg::Vec3f> world(vertices.size());
            std::vector<float> distances(vertices.size());
            for (std::size_t i = 0; i < vertices.size(); ++i)
            {
                world[i] = vertices[i] * part.mToWorld;
                distances[i] = cut.distance(world[i]);
            }
            const MeshSlice slice = sliceMesh(vertices.size(), indices, std::vector<int>(indices.size() / 3, 0), plan,
                [&](unsigned vertex, int) { return distances[vertex]; });
            for (const auto& [side, triangles] : slice.mTriangles)
            {
                if (side < 0 || side > 1 || triangles.empty())
                    continue;
                if (osg::ref_ptr<osg::Geometry> made = buildGeometry(geometry, slice.mVertices, triangles))
                {
                    made->setNodeMask(geometry.getNodeMask());
                    put(side, part, made);
                    meshes[side] = true;
                }
            }
            for (const MeshSlice::Rim& edge : slice.mRim)
            {
                const auto where = [&](unsigned index) {
                    const SliceVertex& vertex = slice.mVertices[index];
                    return world[vertex.mA] * (1.f - vertex.mT) + world[vertex.mB] * vertex.mT;
                };
                rims[part.mOf].emplace_back(where(edge.mFrom), where(edge.mTo));
            }
        }
        if (!meshes[0] || !meshes[1] || rims.empty())
            return {};

        // The blade went clean through if it passed over most of where the plane meets the piece.
        float length = 0.f;
        float covered = 0.f;
        for (const auto& [of, rim] : rims)
            for (const auto& [from, to] : rim)
            {
                const float edge = (to - from).length();
                length += edge;
                if (cut.covers((from + to) * 0.5f, sBladeMargin))
                    covered += edge;
            }
        if (length <= 0.f || covered < length * SliceRules().mCoverShare)
            return {};

        for (const PieceVisitor::Part& part : found.mParts)
        {
            if (part.mMesh)
                continue;
            const osg::BoundingSphere bound = part.mNode->getBound();
            const osg::Vec3f centre = (bound.valid() ? osg::Vec3f(bound.center()) : osg::Vec3f()) * part.mToWorld;
            put(sideOf(centre), part, part.mNode);
        }
        // What is in front of the plane is open toward the back, and the other way round.
        for (int side = 0; side < 2; ++side)
        {
            const osg::Vec3f facing = side == 1 ? -cut.mNormal : cut.mNormal;
            JediwindSlicedPiece& made = sides[static_cast<std::size_t>(side)];
            made.mOut = -facing;
            for (const auto& [of, rim] : rims)
            {
                const CutFace face = fillCut(rim, cut.mPoint, facing);
                if (face.mTriangles.empty())
                    continue;
                osg::ref_ptr<osg::Group> end = makeGoreCutFace(face.mPoints, face.mTriangles, facing, sCoolTime, false,
                    seed + static_cast<unsigned>(side) + 2u * static_cast<unsigned>(of + 1));
                if (end == nullptr)
                    continue;
                if (prepare)
                    prepare(*end);
                partFor(side, of).mNode->addChild(end);
                if (face.mRadius > made.mCutRadius)
                {
                    made.mCut = face.mCentre;
                    made.mCutRadius = face.mRadius;
                }
            }
            finishParts(made);
        }
        return sides;
    }

    struct JediwindBodyCutter::Impl
    {
        Setup mSetup;
        std::vector<Bone> mBones;
        std::vector<Mesh> mMeshes;
        std::vector<Gear> mGear;
        BodySegments mSegments;
        std::unordered_map<const osg::Node*, int> mBoneIndex;

        struct Applied
        {
            std::map<int, JediwindSlicedPiece> mPieces;
            std::map<std::pair<int, int>, std::size_t> mPartOf; ///< (piece, segment) -> the piece's part
            std::vector<osg::ref_ptr<osg::Node>> mEnds;
            osg::Vec3f mAt;
        };

        void gather()
        {
            mBones.clear();
            mMeshes.clear();
            mGear.clear();
            mBoneIndex.clear();
            mSegments = BodySegments{};
            if (mSetup.mRoot == nullptr)
                return;
            Gather visitor(mSetup.mRootToWorld, mSetup.mIsBone);
            visitor.setTraversalMask(~static_cast<osg::Node::NodeMask>(mSetup.mSkipMask));
            mSetup.mRoot->accept(visitor);
            mBones = std::move(visitor.mBones);
            mMeshes = std::move(visitor.mMeshes);
            mGear = std::move(visitor.mGear);
            std::vector<BodyBone> bones;
            bones.reserve(mBones.size());
            for (std::size_t i = 0; i < mBones.size(); ++i)
            {
                bones.push_back(BodyBone{ mBones[i].mNode->getName(), mBones[i].mParent });
                mBoneIndex.emplace(mBones[i].mNode, static_cast<int>(i));
            }
            mSegments = bodySegments(bones);
        }

        int segmentOf(int bone) const
        {
            return bone < 0 || bone >= static_cast<int>(mSegments.mOfBone.size())
                ? 0
                : mSegments.mOfBone[static_cast<std::size_t>(bone)];
        }

        int findBone(std::string_view name) const
        {
            for (std::size_t i = 0; i < mBones.size(); ++i)
                if (Misc::StringUtils::ciEqual(mBones[i].mNode->getName(), name))
                    return static_cast<int>(i);
            return -1;
        }

        /// A mesh's triangles, where its vertices are and which bones move them.
        bool prepare(Mesh& mesh) const
        {
            if (mesh.mPrepared)
                return !mesh.mIndices.empty();
            mesh.mPrepared = true;
            if (mesh.mShape == nullptr)
                return false;
            const auto* vertices = dynamic_cast<const osg::Vec3Array*>(mesh.mShape->getVertexArray());
            if (vertices == nullptr || vertices->empty())
                return false;
            osg::TriangleIndexFunctor<CollectIndices> collect;
            mesh.mShape->accept(collect);
            mesh.mVertexBone.assign(vertices->size(), mesh.mUnder);
            if (mesh.mKind == MeshKind::Rig)
            {
                const std::vector<osg::MatrixTransform*> bones
                    = static_cast<const SceneUtil::RigGeometry&>(*mesh.mDrawable).getVertexBones();
                for (std::size_t i = 0; i < bones.size() && i < mesh.mVertexBone.size(); ++i)
                {
                    const auto found = mBoneIndex.find(bones[i]);
                    if (found != mBoneIndex.end())
                        mesh.mVertexBone[i] = found->second;
                }
            }
            mesh.mWorld.resize(vertices->size());
            for (std::size_t i = 0; i < vertices->size(); ++i)
                mesh.mWorld[i] = (*vertices)[i] * mesh.mToWorld;
            for (std::size_t i = 0; i + 2 < collect.mIndices.size(); i += 3)
            {
                const unsigned corners[3] = { collect.mIndices[i], collect.mIndices[i + 1], collect.mIndices[i + 2] };
                if (std::max({ corners[0], corners[1], corners[2] }) >= vertices->size())
                    continue;
                mesh.mIndices.insert(mesh.mIndices.end(), { corners[0], corners[1], corners[2] });
                // The bone two of its corners agree on, as the body's surface is gathered elsewhere.
                const int by[3] = { mesh.mVertexBone[corners[0]], mesh.mVertexBone[corners[1]],
                    mesh.mVertexBone[corners[2]] };
                mesh.mTriangleSegment.push_back(segmentOf(by[1] == by[2] ? by[1] : by[0]));
            }
            return !mesh.mIndices.empty();
        }

        JediwindSlicedPiece& pieceOf(Applied& applied, int piece)
        {
            JediwindSlicedPiece& made = applied.mPieces[piece];
            if (made.mNode == nullptr)
            {
                made.mNode = new osg::Group;
                made.mNode->setName("Severed Piece");
            }
            return made;
        }

        /// The node of a piece's part: what is of one segment of the body, stiff, in a piece that falls limp.
        osg::Group& partOf(Applied& applied, int piece, int segment)
        {
            JediwindSlicedPiece& made = pieceOf(applied, piece);
            const auto [where, isNew] = applied.mPartOf.emplace(std::pair(piece, segment), made.mParts.size());
            if (isNew)
            {
                JediwindSlicedPiece::Part part;
                part.mNode = new osg::Group;
                made.mNode->addChild(part.mNode);
                made.mParts.push_back(std::move(part));
            }
            return *made.mParts[where->second].mNode;
        }

        /// A mesh cut for a piece, placed and dressed as the body's was.
        void addToPiece(osg::Group& piece, const Mesh& mesh, osg::ref_ptr<osg::Geometry> geometry)
        {
            osg::ref_ptr<osg::Group> top = new osg::MatrixTransform(mesh.mToWorld);
            osg::Group* under = top;
            const auto wear = [&](osg::StateSet* state) {
                osg::ref_ptr<osg::Group> group = new osg::Group;
                group->setStateSet(state);
                under->addChild(group);
                under = group;
            };
            for (const osg::ref_ptr<osg::StateSet>& state : mesh.mStates)
                wear(state);
            if (mesh.mDrawable->getStateSet() != nullptr && mesh.mDrawable->getStateSet() != geometry->getStateSet())
                wear(mesh.mDrawable->getStateSet());
            under->addChild(geometry);
            piece.addChild(top);
        }

        void markCut(const Mesh& mesh) { mesh.mParent->setUserValue(sCutsMade, mesh.mCuts + 1); }

        /// Makes a cut on the meshes (those that have had `only` cuts made, if given).
        Applied apply(const std::vector<Part>& parts, bool collect, bool hot, std::optional<int> only)
        {
            Applied applied;
            SlicePlan plan;
            plan.mCut.resize(parts.size());
            plan.mFront.resize(parts.size());
            plan.mBack.resize(parts.size());
            for (std::size_t s = 0; s < parts.size(); ++s)
            {
                plan.mCut[s] = parts[s].mCut;
                plan.mFront[s] = parts[s].mFront;
                plan.mBack[s] = parts[s].mBack;
            }
            const auto gone = [&](int segment) {
                const Part& part = parts[static_cast<std::size_t>(segment)];
                return !part.mCut && part.mFront != 0;
            };

            std::map<int, std::vector<std::pair<osg::Vec3f, osg::Vec3f>>> rims;
            for (Mesh& mesh : mMeshes)
            {
                if (only && mesh.mCuts != *only)
                    continue;
                if (mesh.mKind == MeshKind::Rig && !mesh.mReady)
                    continue; // not drawn yet: it is cut once it has been
                if (mesh.mShape == nullptr || !prepare(mesh))
                {
                    if (gone(segmentOf(mesh.mUnder)))
                        mesh.mParent->removeChild(mesh.mDrawable);
                    markCut(mesh);
                    continue;
                }

                std::map<int, std::vector<float>> distances;
                const auto distance = [&](unsigned vertex, int segment) {
                    std::vector<float>& of = distances[segment];
                    if (of.empty())
                    {
                        const Part& part = parts[static_cast<std::size_t>(segment)];
                        const osg::Vec3f normal(part.mPlane.x(), part.mPlane.y(), part.mPlane.z());
                        const osg::Matrixf& toBone = mBones[static_cast<std::size_t>(part.mReference)].mToBone;
                        of.resize(mesh.mWorld.size());
                        for (std::size_t i = 0; i < mesh.mWorld.size(); ++i)
                            of[i] = (mesh.mWorld[i] * toBone) * normal + part.mPlane.w();
                    }
                    return of[vertex];
                };
                const MeshSlice slice
                    = sliceMesh(mesh.mWorld.size(), mesh.mIndices, mesh.mTriangleSegment, plan, distance);
                const auto kept = slice.mTriangles.find(0);
                const bool stays = kept != slice.mTriangles.end() && !kept->second.empty();
                if (stays && !slice.mSplit && slice.mTriangles.size() == 1)
                {
                    if (mesh.mKind == MeshKind::Rig)
                        checkCutMesh("whole skinned", *mesh.mDrawable, mesh.mShape);
                    markCut(mesh);
                    continue;
                }

                if (collect)
                    for (const auto& [piece, triangles] : slice.mTriangles)
                    {
                        if (piece == 0 || triangles.empty())
                            continue;
                        // Each segment's share of it is a part of the piece of its own.
                        const auto inPiece = [&](int segment) {
                            const Part& part = parts[static_cast<std::size_t>(segment)];
                            return part.mFront == piece || part.mBack == piece;
                        };
                        std::map<int, std::vector<unsigned>> bySegment;
                        for (std::size_t i = 0; i + 2 < triangles.size(); i += 3)
                        {
                            int segment = -1;
                            for (std::size_t k = 0; k < 3 && segment < 0; ++k)
                            {
                                const int of = segmentOf(mesh.mVertexBone[slice.mVertices[triangles[i + k]].mA]);
                                if (inPiece(of))
                                    segment = of;
                            }
                            if (segment < 0)
                                segment = segmentOf(mesh.mVertexBone[slice.mVertices[triangles[i]].mA]);
                            bySegment[segment].insert(
                                bySegment[segment].end(), { triangles[i], triangles[i + 1], triangles[i + 2] });
                        }
                        for (const auto& [segment, own] : bySegment)
                            if (osg::ref_ptr<osg::Geometry> geometry = buildGeometry(*mesh.mShape, slice.mVertices, own))
                                addToPiece(partOf(applied, piece, segment), mesh, geometry);
                    }
                for (const MeshSlice::Rim& edge : slice.mRim)
                {
                    const auto where = [&](unsigned index) {
                        const SliceVertex& vertex = slice.mVertices[index];
                        return mesh.mWorld[vertex.mA] * (1.f - vertex.mT) + mesh.mWorld[vertex.mB] * vertex.mT;
                    };
                    rims[edge.mSegment].emplace_back(where(edge.mFrom), where(edge.mTo));
                }

                if (!stays)
                    mesh.mParent->removeChild(mesh.mDrawable);
                else if (mesh.mKind == MeshKind::Rig)
                {
                    auto& rig = static_cast<SceneUtil::RigGeometry&>(*mesh.mDrawable);
                    std::vector<SliceVertex> used;
                    const osg::ref_ptr<osg::Geometry> source = rig.getSourceGeometry();
                    osg::ref_ptr<osg::Geometry> cut
                        = source != nullptr ? buildGeometry(*source, slice.mVertices, kept->second, &used) : nullptr;
                    if (cut != nullptr)
                    {
                        std::vector<SceneUtil::RigGeometry::JediwindBlend> from;
                        from.reserve(used.size());
                        for (const SliceVertex& vertex : used)
                            from.push_back({ vertex.mA, vertex.mB, vertex.mT });
                        rig.setJediwindCutGeometry(cut, from);
                        checkCutMesh("skinned", rig, rig.getPosedGeometry());
                    }
                }
                else if (osg::ref_ptr<osg::Geometry> cut = buildGeometry(*mesh.mShape, slice.mVertices, kept->second))
                {
                    if (cut->getStateSet() == nullptr)
                        cut->setStateSet(mesh.mDrawable->getStateSet());
                    cut->setNodeMask(mesh.mDrawable->getNodeMask());
                    mesh.mParent->replaceChild(mesh.mDrawable, cut);
                    checkCutMesh("still", *cut, cut);
                }
                markCut(mesh);
            }

            // The open ends, burned shut: one face for the body's side, one for each piece's.
            for (const auto& [segment, rim] : rims)
            {
                const Part& part = parts[static_cast<std::size_t>(segment)];
                if (!part.mCut || part.mReference < 0)
                    continue;
                const Bone& bone = mBones[static_cast<std::size_t>(part.mReference)];
                const osg::Vec3f localNormal(part.mPlane.x(), part.mPlane.y(), part.mPlane.z());
                const float length2 = localNormal.length2();
                if (length2 <= 0.f)
                    continue;
                const osg::Vec3f on = (localNormal * (-part.mPlane.w() / length2)) * bone.mWorld;
                const osg::Vec3f normal = direction(localNormal, bone.mWorld);
                // What is in front of the plane is open toward the back, and the other way round.
                for (const auto& [piece, facing] : { std::pair{ part.mFront, -normal }, std::pair{ part.mBack, normal } })
                {
                    if (piece != 0 && !collect)
                        continue;
                    const CutFace face = fillCut(rim, on, facing);
                    if (face.mTriangles.empty())
                        continue;
                    if (piece == 0)
                    {
                        std::vector<osg::Vec3f> local;
                        local.reserve(face.mPoints.size());
                        for (const osg::Vec3f& point : face.mPoints)
                            local.push_back(point * bone.mToBone);
                        osg::ref_ptr<osg::Group> end = makeGoreCutFace(
                            local, face.mTriangles, direction(facing, bone.mToBone), sCoolTime, !hot, ++mSetup.mSeed);
                        if (end == nullptr)
                            continue;
                        end->setNodeMask(mSetup.mEndMask);
                        if (mSetup.mPrepare)
                            mSetup.mPrepare(*end);
                        bone.mNode->addChild(end);
                        applied.mEnds.push_back(end);
                        applied.mAt = face.mCentre;
                        continue;
                    }
                    osg::ref_ptr<osg::Group> end
                        = makeGoreCutFace(face.mPoints, face.mTriangles, facing, sCoolTime, false, ++mSetup.mSeed);
                    if (end == nullptr)
                        continue;
                    if (mSetup.mPrepare)
                        mSetup.mPrepare(*end);
                    JediwindSlicedPiece& made = pieceOf(applied, piece);
                    partOf(applied, piece, segment).addChild(end);
                    if (face.mRadius > made.mCutRadius)
                    {
                        made.mCut = face.mCentre;
                        made.mOut = -facing;
                        made.mCutRadius = face.mRadius;
                    }
                }
            }

            // What the hand holds goes with the hand.
            for (const Gear& gear : mGear)
            {
                const int segment = segmentOf(gear.mBone);
                if (!gone(segment))
                    continue;
                bool any = false;
                osg::ref_ptr<osg::MatrixTransform> place
                    = new osg::MatrixTransform(mBones[static_cast<std::size_t>(gear.mBone)].mWorld);
                for (unsigned int i = 0; i < gear.mNode->getNumChildren(); ++i)
                {
                    osg::Node* child = gear.mNode->getChild(i);
                    if (child->getNodeMask() == 0)
                        continue;
                    if (collect)
                        place->addChild(static_cast<osg::Node*>(child->clone(osg::CopyOp::DEEP_COPY_NODES)));
                    child->setNodeMask(0);
                    any = true;
                }
                if (collect && any)
                {
                    freezeJediwindCopy(*place);
                    const int piece = parts[static_cast<std::size_t>(segment)].mFront;
                    partOf(applied, piece, segment).addChild(place);
                    pieceOf(applied, piece).mTookGear = true;
                }
            }
            if (collect)
                for (std::size_t i = 0; i < mBones.size(); ++i)
                {
                    const int segment = segmentOf(static_cast<int>(i));
                    if (!gone(segment))
                        continue;
                    const auto found = applied.mPieces.find(parts[static_cast<std::size_t>(segment)].mFront);
                    if (found != applied.mPieces.end())
                        found->second.mBones.push_back(mBones[i].mNode);
                }

            // So the pieces fall limp: each part is held at its joints, the one it hangs from and
            // those of what hangs from it, as far as they are on the piece's side of the cut.
            const auto pieceAt = [&](int segment, const osg::Vec3f& world) {
                const Part& part = parts[static_cast<std::size_t>(segment)];
                if (!part.mCut || part.mReference < 0)
                    return part.mFront;
                const osg::Vec3f normal(part.mPlane.x(), part.mPlane.y(), part.mPlane.z());
                const float distance
                    = (world * mBones[static_cast<std::size_t>(part.mReference)].mToBone) * normal + part.mPlane.w();
                return distance > 0.f ? part.mFront : part.mBack;
            };
            std::map<std::pair<int, int>, int> jointOf; // (piece, bone) -> the piece's point
            for (const auto& [key, index] : applied.mPartOf)
            {
                const auto [piece, segment] = key;
                JediwindSlicedPiece& made = applied.mPieces[piece];
                std::vector<int> joints;
                for (std::size_t s = 0; s < mSegments.mSegments.size(); ++s)
                    if (static_cast<int>(s) == segment || mSegments.mSegments[s].mParent == segment)
                        joints.push_back(static_cast<int>(mSegments.mSegments[s].mBone));
                for (const int bone : joints)
                {
                    if (bone < 0 || bone >= static_cast<int>(mBones.size()))
                        continue;
                    const osg::Vec3f at(mBones[static_cast<std::size_t>(bone)].mWorld.getTrans());
                    if (pieceAt(segment, at) != piece)
                        continue;
                    const auto [point, isNew]
                        = jointOf.emplace(std::pair(piece, bone), static_cast<int>(made.mPoints.size()));
                    if (isNew)
                        made.mPoints.push_back(at);
                    made.mParts[index].mPoints.push_back(point->second);
                }
            }
            for (auto& [piece, made] : applied.mPieces)
                finishParts(made);
            return applied;
        }
    };

    JediwindBodyCutter::JediwindBodyCutter(Setup setup)
        : mImpl(std::make_unique<Impl>())
    {
        mImpl->mSetup = std::move(setup);
        mImpl->gather();
    }

    JediwindBodyCutter::~JediwindBodyCutter() = default;

    JediwindBodyCutter::Pose JediwindBodyCutter::getPose() const
    {
        Pose pose;
        for (const Bone& bone : mImpl->mBones)
            pose.emplace(bone.mNode->getName(), bone.mWorld);
        return pose;
    }

    unsigned JediwindBodyCutter::getCutsMade() const
    {
        int least = std::numeric_limits<int>::max();
        for (const Mesh& mesh : mImpl->mMeshes)
            least = std::min(least, mesh.mCuts);
        return static_cast<unsigned>(std::max(least, 0));
    }

    bool JediwindBodyCutter::isReady() const
    {
        return std::all_of(
            mImpl->mMeshes.begin(), mImpl->mMeshes.end(), [](const Mesh& mesh) { return mesh.mReady; });
    }

    std::optional<JediwindSlicedBody> JediwindBodyCutter::slice(
        const SweptCut& cut, const Pose& struck, std::string* why,
        const Jediwind::Effects::SliceRules& rules)
    {
        Impl& impl = *mImpl;
        impl.gather();
        const std::size_t count = impl.mSegments.mSegments.size();
        if (impl.mBones.empty() || impl.mMeshes.empty())
        {
            if (why != nullptr)
                *why = "nothing of it is drawn";
            return std::nullopt;
        }

        // The body as it stood when struck: each bone's own surface taken back to where that bone was.
        std::vector<osg::Matrixf> struckWorld(impl.mBones.size());
        std::vector<osg::Matrixf> toStruck(impl.mBones.size());
        for (std::size_t i = 0; i < impl.mBones.size(); ++i)
        {
            const auto found = struck.find(impl.mBones[i].mNode->getName());
            struckWorld[i] = found != struck.end() ? found->second : impl.mBones[i].mWorld;
            toStruck[i] = impl.mBones[i].mToBone * struckWorld[i];
        }

        std::vector<SegmentCrossing> crossings(count);
        std::vector<osg::Vec3f> centres(count);
        std::vector<osg::Vec3f> at;
        std::vector<float> ahead;
        for (Mesh& mesh : impl.mMeshes)
        {
            if (!mesh.mReady || !impl.prepare(mesh))
                continue;
            at.resize(mesh.mWorld.size());
            ahead.resize(mesh.mWorld.size());
            for (std::size_t i = 0; i < mesh.mWorld.size(); ++i)
            {
                const int bone = mesh.mVertexBone[i];
                at[i] = bone >= 0 ? mesh.mWorld[i] * toStruck[static_cast<std::size_t>(bone)] : mesh.mWorld[i];
                ahead[i] = cut.distance(at[i]);
            }
            for (std::size_t t = 0; t * 3 + 2 < mesh.mIndices.size(); ++t)
            {
                const unsigned corners[3] = { mesh.mIndices[t * 3], mesh.mIndices[t * 3 + 1], mesh.mIndices[t * 3 + 2] };
                SegmentCrossing& crossing = crossings[static_cast<std::size_t>(mesh.mTriangleSegment[t])];
                const float area = ((at[corners[1]] - at[corners[0]]) ^ (at[corners[2]] - at[corners[0]])).length() * 0.5f;
                const float middle = (ahead[corners[0]] + ahead[corners[1]] + ahead[corners[2]]) / 3.f;
                (middle >= 0.f ? crossing.mFront : crossing.mBack) += area;
                osg::Vec3f ends[2];
                int found = 0;
                for (int e = 0; e < 3 && found < 2; ++e)
                {
                    const unsigned a = corners[e];
                    const unsigned b = corners[(e + 1) % 3];
                    if ((ahead[a] >= 0.f) == (ahead[b] >= 0.f))
                        continue;
                    ends[found++] = at[a] + (at[b] - at[a]) * (ahead[a] / (ahead[a] - ahead[b]));
                }
                if (found < 2)
                    continue;
                const float length = (ends[1] - ends[0]).length();
                const osg::Vec3f mid = (ends[0] + ends[1]) * 0.5f;
                crossing.mLength += length;
                if (cut.covers(mid, sBladeMargin))
                    crossing.mCovered += length;
                centres[static_cast<std::size_t>(mesh.mTriangleSegment[t])] += mid * length;
            }
        }
        std::ostringstream met;
        static const bool debug = std::getenv("JEDIWIND_DEBUG_SLICE") != nullptr;
        if (debug)
        {
            osg::BoundingBoxf now;
            osg::BoundingBoxf then;
            std::size_t ready = 0;
            for (Mesh& mesh : impl.mMeshes)
            {
                if (!mesh.mReady)
                    continue;
                ++ready;
                for (std::size_t i = 0; i < mesh.mWorld.size(); ++i)
                {
                    const int bone = mesh.mVertexBone[i];
                    now.expandBy(mesh.mWorld[i]);
                    then.expandBy(bone >= 0 ? mesh.mWorld[i] * toStruck[static_cast<std::size_t>(bone)] : mesh.mWorld[i]);
                }
            }
            Log(Debug::Info) << "Jediwind slice: " << ready << " of " << impl.mMeshes.size() << " meshes, " << count
                             << " segments, now " << now._min.x() << " " << now._min.y() << " " << now._min.z() << " to "
                             << now._max.x() << " " << now._max.y() << " " << now._max.z() << ", struck " << then._min.x()
                             << " " << then._min.y() << " " << then._min.z() << " to " << then._max.x() << " "
                             << then._max.y() << " " << then._max.z() << "; plane at " << cut.mPoint.x() << " "
                             << cut.mPoint.y() << " " << cut.mPoint.z() << " normal " << cut.mNormal.x() << " "
                             << cut.mNormal.y() << " " << cut.mNormal.z() << " going " << cut.mDirection.x() << " "
                             << cut.mDirection.y() << " " << cut.mDirection.z() << " area " << cut.area();
            for (std::size_t s = 0; s < count; ++s)
                Log(Debug::Info) << "Jediwind slice:   " << impl.mBones[impl.mSegments.mSegments[s].mBone].mNode->getName()
                                 << " crossing " << crossings[s].mLength << " covered " << crossings[s].mCovered
                                 << " front " << crossings[s].mFront << " back " << crossings[s].mBack << " joint "
                                 << cut.distance(osg::Vec3f() * struckWorld[impl.mSegments.mSegments[s].mBone]);
        }
        for (std::size_t s = 0; s < count; ++s)
        {
            SegmentCrossing& crossing = crossings[s];
            const std::size_t bone = impl.mSegments.mSegments[s].mBone;
            crossing.mJoint = cut.distance(osg::Vec3f() * struckWorld[bone]);
            if (crossing.mLength <= 0.f)
                continue;
            crossing.mCentre = centres[s] / crossing.mLength;
            met << (met.tellp() > 0 ? ", " : "") << impl.mBones[bone].mNode->getName() << " "
                << std::lround(100.f * crossing.mCovered / crossing.mLength) << "%";
        }

        const SlicePlan plan = planSlice(impl.mSegments.mSegments, crossings, rules);
        if (plan.mPieces <= 1)
        {
            if (why != nullptr)
                *why = met.tellp() > 0 ? "the blade passed over " + met.str() : "the blade's plane met nothing";
            return std::nullopt;
        }

        JediwindSlicedBody result;
        std::vector<Part> parts(count);
        std::ostringstream through;
        for (std::size_t s = 0; s < count; ++s)
        {
            Part& part = parts[s];
            const BodySegment& segment = impl.mSegments.mSegments[s];
            part.mCut = plan.mCut[s];
            part.mFront = plan.mFront[s];
            part.mBack = plan.mBack[s];
            const std::string& name = impl.mBones[segment.mBone].mNode->getName();
            if (!part.mCut)
            {
                if (part.mFront != 0)
                    result.mCut.mParts.push_back(BodyCutPart{ name, {}, {}, false, false });
                continue;
            }
            // The plane is fixed to the segment's own bone; in the trunk, to the bone nearest the cut.
            std::size_t reference = segment.mBone;
            if (segment.mKind == BodySegmentKind::Trunk)
            {
                float nearest = std::numeric_limits<float>::max();
                for (std::size_t b = 0; b < impl.mBones.size(); ++b)
                {
                    if (impl.mSegments.mOfBone[b] != static_cast<int>(s))
                        continue;
                    const float distance = (osg::Vec3f() * struckWorld[b] - crossings[s].mCentre).length2();
                    if (distance < nearest)
                    {
                        nearest = distance;
                        reference = b;
                    }
                }
            }
            const osg::Matrixf toBone = osg::Matrixf::inverse(struckWorld[reference]);
            const osg::Vec3f normal = direction(cut.mNormal, toBone);
            const osg::Vec3f on = cut.mPoint * toBone;
            part.mReference = static_cast<int>(reference);
            part.mPlane = osg::Vec4f(normal, -(normal * on));
            result.mCut.mParts.push_back(BodyCutPart{ name, impl.mBones[reference].mNode->getName(), part.mPlane,
                part.mFront == 0, part.mBack == 0 });
            through << (through.tellp() > 0 ? ", " : "") << name;
        }

        Impl::Applied applied = impl.apply(parts, true, true, std::nullopt);
        for (auto& [piece, made] : applied.mPieces)
            if (made.mNode != nullptr && made.mNode->getNumChildren() > 0)
                result.mPieces.push_back(std::move(made));
        result.mEnds = std::move(applied.mEnds);
        result.mAt = applied.mAt;
        result.mWhat = "through " + through.str() + " (" + met.str() + ")";
        return result;
    }

    std::vector<osg::ref_ptr<osg::Node>> JediwindBodyCutter::restore(const BodyCut& cut, unsigned index)
    {
        Impl& impl = *mImpl;
        impl.gather();
        std::vector<Part> parts(impl.mSegments.mSegments.size());
        for (const BodyCutPart& kept : cut.mParts)
        {
            for (std::size_t s = 0; s < parts.size(); ++s)
            {
                const std::string& name = impl.mBones[impl.mSegments.mSegments[s].mBone].mNode->getName();
                if (!Misc::StringUtils::ciEqual(name, kept.mBone))
                    continue;
                Part& part = parts[s];
                if (kept.mReference.empty())
                {
                    part.mFront = part.mBack = 1;
                    break;
                }
                const int reference = impl.findBone(kept.mReference);
                if (reference < 0)
                    break;
                part.mCut = true;
                part.mReference = reference;
                part.mPlane = kept.mPlane;
                part.mFront = kept.mKeepFront ? 0 : 1;
                part.mBack = kept.mKeepBack ? 0 : 1;
                break;
            }
        }
        if (impl.mBones.empty())
            return {};
        return impl.apply(parts, false, false, static_cast<int>(index)).mEnds;
    }
}
