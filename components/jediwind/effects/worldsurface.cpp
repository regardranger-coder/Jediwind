#include "worldsurface.hpp"

#include <osg/BlendFunc>
#include <osg/Drawable>
#include <osg/StateSet>
#include <osg/TriangleFunctor>

#include <algorithm>
#include <cmath>

namespace Jediwind::Effects
{
    namespace
    {
        struct CollectTriangles
        {
            const osg::BoundingBox* mBox = nullptr;
            std::vector<osg::Vec3f> mCorners;

            void operator()(const osg::Vec3& a, const osg::Vec3& b, const osg::Vec3& c)
            {
                for (int axis = 0; axis < 3; ++axis)
                    if (std::max({ a[axis], b[axis], c[axis] }) < mBox->_min[axis]
                        || std::min({ a[axis], b[axis], c[axis] }) > mBox->_max[axis])
                        return;
                mCorners.insert(mCorners.end(), { a, b, c });
            }
        };

        struct DrawnAs
        {
            bool mCulled = true;
            bool mBlended = false;
            bool mAddsLight = false;

            void apply(const osg::StateSet* state)
            {
                if (state == nullptr)
                    return;
                const auto read = [&](GLenum mode, bool& value) {
                    const osg::StateAttribute::GLModeValue set = state->getMode(mode);
                    if ((set & osg::StateAttribute::INHERIT) == 0)
                        value = (set & osg::StateAttribute::ON) != 0;
                };
                read(GL_CULL_FACE, mCulled);
                read(GL_BLEND, mBlended);
                if (const auto* blend
                    = dynamic_cast<const osg::BlendFunc*>(state->getAttribute(osg::StateAttribute::BLENDFUNC)))
                    mAddsLight = blend->getDestination() == osg::BlendFunc::ONE;
            }
        };
    }

    SurfaceCollector::SurfaceCollector(const osg::BoundingBox& box, const osg::Node* mover)
        : osgUtil::Intersector(MODEL, NO_LIMIT)
        , mWorldBox(box)
        , mBox(box)
        , mMover(mover)
        , mRoot(this)
    {
    }

    osgUtil::Intersector* SurfaceCollector::clone(osgUtil::IntersectionVisitor& iv)
    {
        osg::ref_ptr<SurfaceCollector> result = new SurfaceCollector(mWorldBox, mMover);
        result->mRoot = mRoot;
        if (iv.getModelMatrix() != nullptr)
        {
            const osg::Matrix toLocal = osg::Matrix::inverse(*iv.getModelMatrix());
            result->mBox.init();
            for (unsigned i = 0; i < 8; ++i)
                result->mBox.expandBy(osg::Vec3f(osg::Vec3d(mWorldBox.corner(i)) * toLocal));
        }
        return result.release();
    }

    bool SurfaceCollector::enter(const osg::Node& node)
    {
        if (!node.isCullingActive())
            return true;
        const osg::BoundingSphere& bound = node.getBound();
        if (!bound.valid())
            return false;
        float distance2 = 0.f;
        for (int axis = 0; axis < 3; ++axis)
        {
            const float at = bound.center()[axis];
            const float off = at - std::clamp<float>(at, mBox._min[axis], mBox._max[axis]);
            distance2 += off * off;
        }
        return distance2 <= bound.radius2();
    }

    void SurfaceCollector::reset()
    {
        osgUtil::Intersector::reset();
        mTriangles.clear();
    }

    void SurfaceCollector::intersect(osgUtil::IntersectionVisitor& iv, osg::Drawable* drawable)
    {
        if (drawable->isCullingActive() && !drawable->getBoundingBox().intersects(mBox))
            return;

        DrawnAs drawn;
        bool moving = false;
        for (const osg::Node* node : iv.getNodePath())
        {
            drawn.apply(node->getStateSet());
            moving = moving || (mMover != nullptr && node == mMover);
        }
        if (iv.getNodePath().empty() || iv.getNodePath().back() != drawable)
            drawn.apply(drawable->getStateSet());
        if (drawn.mBlended && drawn.mAddsLight)
            return;

        osg::TriangleFunctor<CollectTriangles> collect;
        collect.mBox = &mBox;
        drawable->accept(collect);
        if (collect.mCorners.empty())
            return;

        const osg::Matrix toWorld = iv.getModelMatrix() != nullptr ? *iv.getModelMatrix() : osg::Matrix::identity();
        // A mirrored instance's faces are wound the other way.
        const osg::Vec3d x = osg::Matrix::transform3x3(osg::Vec3d(1, 0, 0), toWorld);
        const osg::Vec3d y = osg::Matrix::transform3x3(osg::Vec3d(0, 1, 0), toWorld);
        const osg::Vec3d z = osg::Matrix::transform3x3(osg::Vec3d(0, 0, 1), toWorld);
        const bool mirrored = (x ^ y) * z < 0.0;
        const osg::Vec3f centre(osg::Vec3d(drawable->getBoundingBox().center()) * toWorld);
        for (std::size_t i = 0; i + 2 < collect.mCorners.size(); i += 3)
        {
            WorldTriangle triangle;
            for (int c = 0; c < 3; ++c)
                triangle.mCorners[c] = osg::Vec3f(osg::Vec3d(collect.mCorners[i + c]) * toWorld);
            triangle.mNormal
                = (triangle.mCorners[1] - triangle.mCorners[0]) ^ (triangle.mCorners[2] - triangle.mCorners[0]);
            if (triangle.mNormal.normalize() == 0.f)
                continue;
            if (mirrored)
                triangle.mNormal = -triangle.mNormal;
            triangle.mTwoSided = !drawn.mCulled;
            triangle.mBlended = drawn.mBlended;
            triangle.mMoving = moving;
            triangle.mSortCentre = centre;
            mRoot->mTriangles.push_back(triangle);
        }
    }

    std::optional<SurfaceContact> traceWorldSurface(
        const std::vector<WorldTriangle>& triangles, const osg::Vec3f& start, const osg::Vec3f& end)
    {
        const osg::Vec3f ray = end - start;
        std::optional<SurfaceContact> best;
        float nearest = 1.f;
        for (const WorldTriangle& t : triangles)
        {
            const bool front = ray * t.mNormal < 0.f;
            if (!front && !t.mTwoSided)
                continue;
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
            const float along = (ac * q) / determinant;
            if (u < 0.f || v < 0.f || u + v > 1.f || along < 0.f || along > nearest)
                continue;
            nearest = along;
            best = SurfaceContact{ start + ray * along, front ? t.mNormal : -t.mNormal };
        }
        return best;
    }

    std::array<SurfaceReach, 2> reachForSurface(
        const osg::Vec3f& base, const osg::Vec3f& tip, const SurfaceContact& contact)
    {
        // How far the drawn surface can lie from the shape, on either side. Cloth hangs some
        // 10 units before the wall it is on; a Hlaalu hall's wall is 20 behind its shape.
        constexpr float apart = 24.f;
        // Along a blade that all but lies on the surface that would be no end of a way.
        constexpr float flattest = 0.25f;

        osg::Vec3f blade = tip - base;
        const float length = blade.normalize();
        const float met = (contact.mPoint - base) * blade;
        const float reach = apart / std::max(std::abs(blade * contact.mNormal), flattest);
        // The base may be through the cloth already, and the tip short of the wall.
        const float start = std::max(met - reach, std::min(met, 0.f) - apart);
        const float end = std::min(met + reach, std::max(met, length) + apart);
        const osg::Vec3f through = contact.mNormal * apart;
        return { SurfaceReach{ base + blade * start, base + blade * end },
            SurfaceReach{ contact.mPoint + through, contact.mPoint - through } };
    }
}
