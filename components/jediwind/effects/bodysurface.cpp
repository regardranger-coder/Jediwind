#include "bodysurface.hpp"

#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/sceneutil/morphgeometry.hpp>
#include <components/sceneutil/riggeometry.hpp>

#include <osg/Geometry>
#include <osg/Transform>
#include <osg/TriangleIndexFunctor>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace Jediwind::Effects
{
    namespace
    {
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

        osg::Vec3f faceNormal(const BodyTriangle& t)
        {
            osg::Vec3f normal = (t.mCorners[1] - t.mCorners[0]) ^ (t.mCorners[2] - t.mCorners[0]);
            normal.normalize();
            return normal;
        }

        osg::Vec3f closestOnTriangle(const osg::Vec3f& p, const BodyTriangle& t)
        {
            const osg::Vec3f& a = t.mCorners[0];
            const osg::Vec3f& b = t.mCorners[1];
            const osg::Vec3f& c = t.mCorners[2];
            const osg::Vec3f normal = faceNormal(t);
            // Straight onto the face, if that is inside it.
            const osg::Vec3f flat = p - normal * ((p - a) * normal);
            const bool inside = ((b - a) ^ (flat - a)) * normal >= 0.f && ((c - b) ^ (flat - b)) * normal >= 0.f
                && ((a - c) ^ (flat - c)) * normal >= 0.f;
            if (inside && normal.length2() > 0.5f)
                return flat;
            // Otherwise the nearest of the edges.
            osg::Vec3f best = a;
            float bestDistance = std::numeric_limits<float>::max();
            for (int i = 0; i < 3; ++i)
            {
                const osg::Vec3f& from = t.mCorners[i];
                const osg::Vec3f edge = t.mCorners[(i + 1) % 3] - from;
                const float length2 = edge.length2();
                const float along = length2 > 0.f ? std::clamp(((p - from) * edge) / length2, 0.f, 1.f) : 0.f;
                const osg::Vec3f on = from + edge * along;
                const float distance = (on - p).length2();
                if (distance < bestDistance)
                {
                    bestDistance = distance;
                    best = on;
                }
            }
            return best;
        }

        struct Corner
        {
            osg::Vec3f mPosition; ///< in the mark's frame
            osg::Vec3f mNormal; ///< in the world frame
            osg::Vec3f mCorners; ///< where in its triangle (MarkPatch::Place)
        };
        using Polygon = std::vector<Corner>;

        /// Cuts a polygon to the side of a plane where position[axis] * side <= limit.
        void clip(Polygon& polygon, int axis, float side, float limit)
        {
            Polygon kept;
            kept.reserve(polygon.size() + 1);
            for (std::size_t i = 0; i < polygon.size(); ++i)
            {
                const Corner& one = polygon[i];
                const Corner& next = polygon[(i + 1) % polygon.size()];
                const float here = limit - one.mPosition[axis] * side;
                const float there = limit - next.mPosition[axis] * side;
                if (here >= 0.f)
                    kept.push_back(one);
                if ((here >= 0.f) != (there >= 0.f))
                {
                    const float t = here / (here - there);
                    kept.push_back({ one.mPosition + (next.mPosition - one.mPosition) * t,
                        one.mNormal + (next.mNormal - one.mNormal) * t,
                        one.mCorners + (next.mCorners - one.mCorners) * t });
                }
            }
            polygon = std::move(kept);
        }

        /// A triangle of the body in the mark's frame, and what the mark's box leaves of it.
        struct Piece
        {
            std::size_t mTriangle = 0;
            osg::Vec3f mCorners[3];
            Polygon mPolygon; ///< empty: outside the box, or facing away
            std::size_t mGroup = 0; ///< the part of the body it is on: the first piece of it
        };

        /// Whether two triangles move as one: on rigid meshes, when one bone has both; on a skinned one,
        /// when they are of the same mesh and share a corner.
        bool moveTogether(const Piece& a, const Piece& b, const std::vector<BodyTriangle>& triangles)
        {
            const BodyTriangle& one = triangles[a.mTriangle];
            const BodyTriangle& two = triangles[b.mTriangle];
            if (one.mSkinned != two.mSkinned)
                return false;
            if (!one.mSkinned)
                return one.mCarrier == two.mCarrier;
            if (one.mPart != two.mPart)
                return false;
            for (const osg::Vec3f& corner : a.mCorners)
                for (const osg::Vec3f& other : b.mCorners)
                    if ((corner - other).length2() < 0.01f)
                        return true;
            return false;
        }

        /// Whether a point of the mark's box lies under a triangle (Z is out of the body).
        bool isUnder(const osg::Vec3f& point, const Piece& cover)
        {
            const osg::Vec3f& a = cover.mCorners[0];
            const osg::Vec3f ab = cover.mCorners[1] - a;
            const osg::Vec3f ac = cover.mCorners[2] - a;
            const float area = ab.x() * ac.y() - ab.y() * ac.x();
            if (std::abs(area) < 1e-6f)
                return false;
            const osg::Vec3f from = point - a;
            const float u = (from.x() * ac.y() - from.y() * ac.x()) / area;
            const float v = (ab.x() * from.y() - ab.y() * from.x()) / area;
            return u >= 0.f && v >= 0.f && u + v <= 1.f && a.z() + ab.z() * u + ac.z() * v > point.z() + 0.05f;
        }
    }

    bool isHeldGearBone(std::string_view name)
    {
        const std::string lower = Misc::StringUtils::lowerCase(name);
        for (std::string_view held : { "weapon", "shield", "arrow" })
            if (lower.find(held) != std::string::npos)
                return true;
        return false;
    }

    BodySurfaceVisitor::BodySurfaceVisitor(
        const osg::Matrixf& parentToWorld, std::function<bool(const osg::Node&)> isBone)
        : osg::NodeVisitor(TRAVERSE_ACTIVE_CHILDREN)
        , mParentToWorld(parentToWorld)
        , mIsBone(std::move(isBone))
    {
    }

    std::size_t BodySurfaceVisitor::carrier(osg::MatrixTransform* bone)
    {
        const auto found = std::find(mSurface.mCarriers.begin(), mSurface.mCarriers.end(), bone);
        if (found != mSurface.mCarriers.end())
            return static_cast<std::size_t>(found - mSurface.mCarriers.begin());
        mSurface.mCarriers.push_back(bone);
        return mSurface.mCarriers.size() - 1;
    }

    void BodySurfaceVisitor::apply(osg::Node& node)
    {
        if (Misc::StringUtils::ciStartsWith(node.getName(), "Jediwind")
            || (mIsBone(node) && isHeldGearBone(node.getName())))
            return;
        traverse(node);
    }

    void BodySurfaceVisitor::apply(osg::Drawable& drawable)
    {
        // The mesh as it is drawn, and for a skinned one the bones that move each vertex.
        const osg::Geometry* mesh = nullptr;
        std::vector<osg::MatrixTransform*> bones;
        if (const auto* rig = dynamic_cast<const SceneUtil::RigGeometry*>(&drawable))
        {
            mesh = rig->getPosedGeometry();
            bones = rig->getVertexBones();
        }
        else if (const auto* morph = dynamic_cast<const SceneUtil::MorphGeometry*>(&drawable))
            mesh = morph->getSourceGeometry().get();
        else
            mesh = drawable.asGeometry();
        if (mesh == nullptr)
            return;
        const auto* vertices = dynamic_cast<const osg::Vec3Array*>(mesh->getVertexArray());
        if (vertices == nullptr || vertices->empty())
            return;
        const auto* normals = dynamic_cast<const osg::Vec3Array*>(mesh->getNormalArray());
        if (normals != nullptr && normals->size() != vertices->size())
            normals = nullptr;

        osg::MatrixTransform* under = nullptr;
        const osg::NodePath& path = getNodePath();
        for (auto it = path.rbegin(); it != path.rend() && under == nullptr; ++it)
            if ((*it)->asTransform() != nullptr && (*it)->asTransform()->asMatrixTransform() != nullptr && mIsBone(**it))
                under = (*it)->asTransform()->asMatrixTransform();

        osg::TriangleIndexFunctor<CollectIndices> collect;
        mesh->accept(collect);
        if (collect.mIndices.empty())
            return;

        const osg::Matrixf toWorld = osg::Matrixf(osg::computeLocalToWorld(path)) * mParentToWorld;
        // Left parts are often the right ones mirrored, which turns their faces inside out.
        const osg::Vec3f axes[3] = { osg::Matrixf::transform3x3(osg::Vec3f(1, 0, 0), toWorld),
            osg::Matrixf::transform3x3(osg::Vec3f(0, 1, 0), toWorld),
            osg::Matrixf::transform3x3(osg::Vec3f(0, 0, 1), toWorld) };
        const bool mirrored = (axes[0] ^ axes[1]) * axes[2] < 0.f;
        const osg::Matrixf inverse = osg::Matrixf::inverse(toWorld);

        const std::size_t part = mSurface.mParts.size();
        mSurface.mParts.push_back(path);
        mSurface.mRigs.push_back(bones.empty() ? nullptr : dynamic_cast<const SceneUtil::RigGeometry*>(&drawable));
        for (std::size_t i = 0; i + 2 < collect.mIndices.size(); i += 3)
        {
            const unsigned corners[3] = { collect.mIndices[i], collect.mIndices[i + 1], collect.mIndices[i + 2] };
            if (std::max({ corners[0], corners[1], corners[2] }) >= vertices->size())
                continue;
            BodyTriangle triangle;
            for (int c = 0; c < 3; ++c)
                triangle.mCorners[c] = (*vertices)[corners[c]] * toWorld;
            osg::Vec3f face = faceNormal(triangle);
            if (face.length2() < 0.5f)
                continue;
            if (mirrored)
                face = -face;
            for (int c = 0; c < 3; ++c)
            {
                triangle.mNormals[c] = face;
                if (normals == nullptr)
                    continue;
                // Normals go by the inverse transpose, so a scaled part's stay square to it.
                osg::Vec3f normal = osg::Matrixf::transform3x3(inverse, (*normals)[corners[c]]);
                if (normal.normalize() > 0.f)
                    triangle.mNormals[c] = normal;
            }
            osg::MatrixTransform* bone = under;
            if (!bones.empty())
            {
                osg::MatrixTransform* const by[3] = { bones[corners[0]], bones[corners[1]], bones[corners[2]] };
                bone = by[1] == by[2] ? by[1] : by[0];
                if (bone == nullptr)
                    bone = by[1] != nullptr ? by[1] : by[2];
            }
            if (bone == nullptr)
                continue;
            triangle.mCarrier = carrier(bone);
            triangle.mPart = part;
            triangle.mSkinned = !bones.empty();
            std::copy(std::begin(corners), std::end(corners), std::begin(triangle.mVertices));
            mSurface.mTriangles.push_back(triangle);
        }
    }

    std::optional<SurfacePoint> traceSurface(
        const std::vector<BodyTriangle>& triangles, const osg::Vec3f& start, const osg::Vec3f& end)
    {
        const osg::Vec3f ray = end - start;
        std::optional<SurfacePoint> best;
        float nearest = 1.f;
        for (std::size_t i = 0; i < triangles.size(); ++i)
        {
            const BodyTriangle& t = triangles[i];
            const osg::Vec3f ab = t.mCorners[1] - t.mCorners[0];
            const osg::Vec3f ac = t.mCorners[2] - t.mCorners[0];
            const osg::Vec3f p = ray ^ ac;
            const float determinant = ab * p;
            if (std::abs(determinant) < 1e-9f)
                continue;
            const osg::Vec3f from = start - t.mCorners[0];
            const float u = (from * p) / determinant;
            const osg::Vec3f q = from ^ ab;
            const float v = (ray * q) / determinant;
            if (u < 0.f || v < 0.f || u + v > 1.f)
                continue;
            const float along = (ac * q) / determinant;
            if (along < 0.f || along > nearest)
                continue;
            nearest = along;
            osg::Vec3f normal = t.mNormals[0] * (1.f - u - v) + t.mNormals[1] * u + t.mNormals[2] * v;
            if (normal.normalize() == 0.f)
                normal = t.mNormals[0];
            best = SurfacePoint{ start + ray * along, normal, i };
        }
        return best;
    }

    std::optional<SurfacePoint> nearestSurface(
        const std::vector<BodyTriangle>& triangles, const osg::Vec3f& point, float reach)
    {
        std::optional<SurfacePoint> best;
        float nearest = reach * reach;
        for (std::size_t i = 0; i < triangles.size(); ++i)
        {
            const osg::Vec3f on = closestOnTriangle(point, triangles[i]);
            const float distance = (on - point).length2();
            if (distance > nearest)
                continue;
            nearest = distance;
            osg::Vec3f normal = triangles[i].mNormals[0] + triangles[i].mNormals[1] + triangles[i].mNormals[2];
            if (normal.normalize() == 0.f)
                normal = triangles[i].mNormals[0];
            best = SurfacePoint{ on, normal, i };
        }
        return best;
    }

    std::vector<MarkPatch> wrapMark(const std::vector<BodyTriangle>& triangles, const osg::Matrixf& frame, float length,
        float width, float depth, float lift)
    {
        // Faces turned further from the mark than this (about 75 degrees) would smear it.
        constexpr float facing = 0.25f;
        // The burn itself lies within this much of the half width; the rest is soot (woundTexel).
        constexpr float core = 0.25f;
        // A part with less of the burn's length than this gets no mark of its own.
        constexpr float least = 0.3f;
        // How far over the mark another part may lie and still hide it.
        constexpr float cover = 12.f;

        const osg::Vec3f half(length * 0.5f, width * 0.5f, depth);
        const osg::Matrixf toMark = osg::Matrixf::inverse(frame);
        const osg::Vec3f out = osg::Matrixf::transform3x3(osg::Vec3f(0, 0, 1), frame);
        std::vector<Piece> pieces;
        for (std::size_t index = 0; index < triangles.size(); ++index)
        {
            const BodyTriangle& t = triangles[index];
            osg::Vec3f normal = t.mNormals[0] + t.mNormals[1] + t.mNormals[2];
            if (normal.normalize() == 0.f || normal * out <= 0.f)
                continue;
            Piece piece;
            piece.mTriangle = index;
            for (int c = 0; c < 3; ++c)
                piece.mCorners[c] = t.mCorners[c] * toMark;
            const auto apart = [&](int axis, float low, float high) {
                const auto [least_, most] = std::minmax({ piece.mCorners[0][axis], piece.mCorners[1][axis],
                    piece.mCorners[2][axis] });
                return most < low || least_ > high;
            };
            if (apart(0, -half.x(), half.x()) || apart(1, -half.y(), half.y()) || apart(2, -depth, cover))
                continue;
            if (normal * out >= facing)
            {
                for (int c = 0; c < 3; ++c)
                {
                    osg::Vec3f at;
                    at[c] = 1.f;
                    piece.mPolygon.push_back({ piece.mCorners[c], t.mNormals[c], at });
                }
                for (int axis = 0; axis < 3 && !piece.mPolygon.empty(); ++axis)
                {
                    clip(piece.mPolygon, axis, 1.f, half[axis]);
                    if (!piece.mPolygon.empty())
                        clip(piece.mPolygon, axis, -1.f, half[axis]);
                }
                if (piece.mPolygon.size() < 3)
                    piece.mPolygon.clear();
                for (Corner& corner : piece.mPolygon)
                    if (corner.mNormal.normalize() == 0.f)
                        corner.mNormal = normal;
            }
            pieces.push_back(std::move(piece));
        }

        // The parts of the body the mark is on.
        for (std::size_t i = 0; i < pieces.size(); ++i)
        {
            pieces[i].mGroup = i;
            for (std::size_t j = 0; j < i; ++j)
            {
                if (pieces[j].mGroup == pieces[i].mGroup || !moveTogether(pieces[i], pieces[j], triangles))
                    continue;
                const auto [into, from] = std::minmax(pieces[i].mGroup, pieces[j].mGroup);
                for (std::size_t k = 0; k <= i; ++k)
                    if (pieces[k].mGroup == from)
                        pieces[k].mGroup = into;
            }
        }

        // What another part hides is left alone: it would come out when the body bends.
        std::vector<char> hidden(pieces.size(), 0);
        for (std::size_t i = 0; i < pieces.size(); ++i)
        {
            const Polygon& polygon = pieces[i].mPolygon;
            if (polygon.empty())
                continue;
            osg::Vec3f middle;
            for (const Corner& corner : polygon)
                middle += corner.mPosition / static_cast<float>(polygon.size());
            const auto covered = [&](const osg::Vec3f& point) {
                return std::any_of(pieces.begin(), pieces.end(), [&](const Piece& other) {
                    return other.mGroup != pieces[i].mGroup && isUnder(point, other);
                });
            };
            hidden[i] = covered(middle) && std::all_of(polygon.begin(), polygon.end(), [&](const Corner& corner) {
                return covered(corner.mPosition * 0.9f + middle * 0.1f);
            });
        }
        for (std::size_t i = 0; i < pieces.size(); ++i)
            if (hidden[i])
                pieces[i].mPolygon.clear();

        // How far along the mark the burn runs on each part.
        struct Stretch
        {
            float mFrom = std::numeric_limits<float>::max();
            float mTo = std::numeric_limits<float>::lowest();
            float length() const { return std::max(0.f, mTo - mFrom); }
        };
        std::map<std::size_t, Stretch> stretches;
        float longest = 0.f;
        for (const Piece& piece : pieces)
        {
            Polygon polygon = piece.mPolygon;
            clip(polygon, 1, 1.f, half.y() * core);
            clip(polygon, 1, -1.f, half.y() * core);
            if (polygon.empty())
                continue;
            Stretch& stretch = stretches[piece.mGroup];
            for (const Corner& corner : polygon)
            {
                stretch.mFrom = std::min(stretch.mFrom, corner.mPosition.x());
                stretch.mTo = std::max(stretch.mTo, corner.mPosition.x());
            }
            longest = std::max(longest, stretch.length());
        }

        std::map<std::pair<std::size_t, std::size_t>, MarkPatch> patches;
        for (const Piece& piece : pieces)
        {
            const auto found = stretches.find(piece.mGroup);
            if (piece.mPolygon.empty() || found == stretches.end())
                continue;
            const Stretch& stretch = found->second;
            if (stretch.length() < std::min(longest, length * least) || stretch.length() <= 0.f)
                continue;
            // A shorter mark is narrower too. (Past its ends and sides the picture is empty.)
            const float along = stretch.length();
            const float across = width * std::sqrt(along / length);
            const BodyTriangle& t = triangles[piece.mTriangle];
            MarkPatch& patch = patches[{ piece.mGroup, t.mCarrier }];
            patch.mCarrier = t.mCarrier;
            patch.mSkinned = t.mSkinned;
            Polygon polygon = piece.mPolygon;
            clip(polygon, 0, 1.f, stretch.mTo);
            clip(polygon, 0, -1.f, -stretch.mFrom);
            clip(polygon, 1, 1.f, across * 0.5f);
            clip(polygon, 1, -1.f, across * 0.5f);
            for (std::size_t i = 1; i + 1 < polygon.size(); ++i)
                for (const Corner* corner : { &polygon[0], &polygon[i], &polygon[i + 1] })
                {
                    patch.mVertices.push_back(corner->mPosition * frame + corner->mNormal * lift);
                    patch.mNormals.push_back(corner->mNormal);
                    patch.mTexCoords.emplace_back(
                        (corner->mPosition.x() - stretch.mFrom) / along, corner->mPosition.y() / across + 0.5f);
                    patch.mPlaces.push_back({ piece.mTriangle, corner->mCorners });
                }
        }
        std::vector<MarkPatch> result;
        result.reserve(patches.size());
        for (auto& [key, patch] : patches)
            if (!patch.mVertices.empty())
                result.push_back(std::move(patch));
        return result;
    }

    void bindMark(BodySurface& surface, MarkPatch& patch, const std::function<osg::Matrixf(const osg::Node&)>& toWorld)
    {
        patch.mShares.clear();
        if (!patch.mSkinned || patch.mPlaces.empty())
            return;
        const SceneUtil::RigGeometry* rig = surface.mRigs[surface.mTriangles[patch.mPlaces.front().mTriangle].mPart];
        if (rig == nullptr)
            return;
        std::vector<unsigned> corners;
        corners.reserve(patch.mPlaces.size() * 3);
        for (const MarkPatch::Place& place : patch.mPlaces)
            for (const unsigned vertex : surface.mTriangles[place.mTriangle].mVertices)
                corners.push_back(vertex);
        const auto shares = rig->getJediwindShares(corners);

        std::map<std::size_t, std::pair<osg::Matrixf, osg::Matrixf>> bones; // to the world and back
        const auto boneOf = [&](osg::MatrixTransform* bone) {
            const auto known = std::find(surface.mCarriers.begin(), surface.mCarriers.end(), bone);
            const std::size_t index = static_cast<std::size_t>(known - surface.mCarriers.begin());
            if (known == surface.mCarriers.end())
                surface.mCarriers.push_back(bone);
            if (!bones.contains(index))
            {
                const osg::Matrixf world = toWorld(*bone);
                bones[index] = { world, osg::Matrixf::inverse(world) };
            }
            return index;
        };
        patch.mShares.resize(patch.mPlaces.size());
        for (std::size_t i = 0; i < patch.mPlaces.size(); ++i)
        {
            // Shares add up over a flat face, as the places of its corners do.
            std::map<std::size_t, osg::Vec4f> sum;
            float weight = 0.f;
            for (int c = 0; c < 3; ++c)
                for (const SceneUtil::RigGeometry::JediwindShare& share : shares[i * 3 + c])
                {
                    const osg::Vec4f part = share.mPoint * patch.mPlaces[i].mCorners[c];
                    sum[boneOf(share.mBone)] += part;
                    weight += part.w();
                }
            if (weight < 0.5f)
            {
                osg::MatrixTransform* own = surface.mCarriers[patch.mCarrier];
                const std::size_t index = boneOf(own);
                patch.mShares[i] = { { index, osg::Vec4f(patch.mVertices[i] * bones[index].second, 1.f) } };
                continue;
            }
            osg::Vec3f at;
            for (auto& [index, point] : sum)
            {
                point /= weight;
                const osg::Vec4f moved = point * bones[index].first;
                at += osg::Vec3f(moved.x(), moved.y(), moved.z());
            }
            // Off the surface by the lift, and wherever else the mesh was drawn a little aside.
            const osg::Vec3f off = patch.mVertices[i] - at;
            for (auto& [index, point] : sum)
            {
                const osg::Vec3f turned = osg::Matrixf::transform3x3(off, bones[index].second) * point.w();
                patch.mShares[i].push_back({ index, point + osg::Vec4f(turned, 0.f) });
            }
        }
    }
}
