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
        };

        /// Cuts a polygon to the side of a plane where position[axis] * side <= limit.
        void clip(std::vector<Corner>& polygon, int axis, float side, float limit)
        {
            std::vector<Corner> kept;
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
                        one.mNormal + (next.mNormal - one.mNormal) * t });
                }
            }
            polygon = std::move(kept);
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
        const osg::Vec3f half(length * 0.5f, width * 0.5f, depth);
        const osg::Matrixf toMark = osg::Matrixf::inverse(frame);
        const osg::Vec3f out = osg::Matrixf::transform3x3(osg::Vec3f(0, 0, 1), frame);
        std::map<std::size_t, MarkPatch> patches;
        for (const BodyTriangle& t : triangles)
        {
            osg::Vec3f normal = t.mNormals[0] + t.mNormals[1] + t.mNormals[2];
            if (normal.normalize() == 0.f || normal * out < facing)
                continue;
            std::vector<Corner> polygon(3);
            for (int c = 0; c < 3; ++c)
                polygon[c] = { t.mCorners[c] * toMark, t.mNormals[c] };
            for (int axis = 0; axis < 3 && !polygon.empty(); ++axis)
            {
                clip(polygon, axis, 1.f, half[axis]);
                if (!polygon.empty())
                    clip(polygon, axis, -1.f, half[axis]);
            }
            if (polygon.size() < 3)
                continue;
            MarkPatch& patch = patches[t.mCarrier];
            patch.mCarrier = t.mCarrier;
            for (Corner& corner : polygon)
                if (corner.mNormal.normalize() == 0.f)
                    corner.mNormal = normal;
            for (std::size_t i = 1; i + 1 < polygon.size(); ++i)
                for (const Corner* corner : { &polygon[0], &polygon[i], &polygon[i + 1] })
                {
                    patch.mVertices.push_back(corner->mPosition * frame + corner->mNormal * lift);
                    patch.mNormals.push_back(corner->mNormal);
                    patch.mTexCoords.emplace_back(
                        corner->mPosition.x() / length + 0.5f, corner->mPosition.y() / width + 0.5f);
                }
        }
        std::vector<MarkPatch> result;
        result.reserve(patches.size());
        for (auto& [index, patch] : patches)
            result.push_back(std::move(patch));
        return result;
    }
}
