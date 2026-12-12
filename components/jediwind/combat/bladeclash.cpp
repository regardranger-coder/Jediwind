#include "bladeclash.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace Jediwind::Combat
{
    std::optional<BladeSegment> segmentAlongY(const osg::BoundingBox& box)
    {
        if (!box.valid())
            return std::nullopt;
        const osg::Vec3f center = box.center();
        return BladeSegment{ osg::Vec3f(center.x(), box.yMin(), center.z()),
            osg::Vec3f(center.x(), box.yMax(), center.z()) };
    }

    float segmentDistance(const BladeSegment& a, const BladeSegment& b, osg::Vec3f* onA, osg::Vec3f* onB)
    {
        // Minimise |(a0 + s*da) - (b0 + t*db)| over s, t in [0, 1]: solve the
        // unclamped system, clamp s, recompute t for it, clamp t, and
        // recompute s for the clamped t.
        const osg::Vec3f da = a.mTip - a.mBase;
        const osg::Vec3f db = b.mTip - b.mBase;
        const osg::Vec3f r = a.mBase - b.mBase;
        const float aa = da * da;
        const float bb = db * db;
        const float ab = da * db;
        const float ar = da * r;
        const float br = db * r;
        constexpr float epsilon = 1e-8f;
        float s = 0.f;
        float t = 0.f;
        if (aa <= epsilon && bb <= epsilon)
        {
            // Both are points.
        }
        else if (aa <= epsilon)
            t = std::clamp(br / bb, 0.f, 1.f);
        else if (bb <= epsilon)
            s = std::clamp(-ar / aa, 0.f, 1.f);
        else
        {
            const float denominator = aa * bb - ab * ab;
            s = denominator > epsilon ? std::clamp((ab * br - ar * bb) / denominator, 0.f, 1.f) : 0.f;
            t = (ab * s + br) / bb;
            if (t < 0.f)
            {
                t = 0.f;
                s = std::clamp(-ar / aa, 0.f, 1.f);
            }
            else if (t > 1.f)
            {
                t = 1.f;
                s = std::clamp((ab - ar) / aa, 0.f, 1.f);
            }
        }
        const osg::Vec3f pa = a.mBase + da * s;
        const osg::Vec3f pb = b.mBase + db * t;
        if (onA)
            *onA = pa;
        if (onB)
            *onB = pb;
        return (pa - pb).length();
    }

    float crossingShift(const BladeSegment& a, const BladeSegment& b, const osg::Vec3f& direction, float nearest,
        float furthest)
    {
        // How far from its middle a blade is met, 0 (the middle) to 1 (an end).
        const auto offCentre = [](const BladeSegment& blade, const osg::Vec3f& at) {
            const float length = (blade.mTip - blade.mBase).length();
            return length > 0.f ? std::abs(2.f * (at - blade.mBase).length() / length - 1.f) : 0.f;
        };
        constexpr float step = 2.f;
        constexpr float offCentreCost = 12.f; // world units of gap an end-on crossing is worth avoiding
        float best = std::clamp(0.f, nearest, furthest);
        float lowest = std::numeric_limits<float>::max();
        for (float shift = nearest; shift <= furthest; shift += step)
        {
            const BladeSegment moved{ b.mBase + direction * shift, b.mTip + direction * shift };
            osg::Vec3f onA;
            osg::Vec3f onB;
            const float gap = segmentDistance(a, moved, &onA, &onB);
            const float cost = gap + offCentreCost * (offCentre(a, onA) + offCentre(moved, onB));
            if (cost < lowest)
            {
                lowest = cost;
                best = shift;
            }
        }
        return best;
    }

    namespace
    {
        /// The point of `held` nearest `at` that a lock may hold: 0.3 to 0.9 of the way out from the hand.
        osg::Vec3f keepOffEnds(const HeldBlade& held, const osg::Vec3f& at)
        {
            osg::Vec3f along = held.mBlade.mTip - held.mBlade.mBase;
            if (along.normalize() <= 0.f)
                return at;
            constexpr float nearest = 0.3f;
            constexpr float furthest = 0.9f;
            const float hand = (held.mHand - held.mBlade.mBase) * along;
            const float ahead = (held.mBlade.mTip - held.mBlade.mBase).length() - hand;
            float out = (at - held.mBlade.mBase) * along - hand;
            if (out < 0.f && hand > 0.5f * ahead)
                out = -std::clamp(-out, nearest * hand, furthest * hand);
            else
                out = std::clamp(out, nearest * std::max(ahead, 0.f), furthest * std::max(ahead, 0.f));
            return held.mBlade.mBase + along * (hand + out);
        }
    }

    osg::Vec3f meetingPoint(const HeldBlade& a, const HeldBlade& b)
    {
        osg::Vec3f onA;
        osg::Vec3f onB;
        segmentDistance(a.mBlade, b.mBlade, &onA, &onB);
        return (keepOffEnds(a, onA) + keepOffEnds(b, onB)) * 0.5f;
    }

    osg::Quat turnToward(osg::Vec3f direction, osg::Vec3f toPoint, float maxAngle)
    {
        if (direction.normalize() <= 0.f || toPoint.normalize() <= 0.f)
            return {};
        if (direction * toPoint < 0.f)
            direction = -direction;
        osg::Vec3f axis = direction ^ toPoint;
        const float angle = std::atan2(axis.normalize(), direction * toPoint);
        return angle > 1e-5f ? osg::Quat(std::min(angle, maxAngle), axis) : osg::Quat();
    }

    BladeSegment blend(const BladeSegment& from, const BladeSegment& to, float t)
    {
        return { from.mBase + (to.mBase - from.mBase) * t, from.mTip + (to.mTip - from.mTip) * t };
    }

    std::optional<osg::Vec3f> sweptContact(const BladeSegment& previousA, const BladeSegment& currentA,
        const BladeSegment& previousB, const BladeSegment& currentB, float contactDistance, int steps)
    {
        steps = std::max(1, steps);
        for (int i = 1; i <= steps; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            osg::Vec3f onA;
            osg::Vec3f onB;
            if (segmentDistance(blend(previousA, currentA, t), blend(previousB, currentB, t), &onA, &onB)
                < contactDistance)
                return (onA + onB) * 0.5f;
        }
        return std::nullopt;
    }

    BodyCapsule bodyCapsule(const osg::Vec3f& feet, const osg::Vec3f& halfExtents)
    {
        BodyCapsule body;
        body.mRadius = std::max(0.f, std::min(halfExtents.x(), halfExtents.y()));
        const float height = std::max(0.f, 2.f * halfExtents.z());
        const float inset = std::min(body.mRadius, height * 0.5f);
        body.mBottom = feet + osg::Vec3f(0, 0, inset);
        body.mTop = feet + osg::Vec3f(0, 0, height - inset);
        return body;
    }

    std::optional<osg::Vec3f> sweptBodyContact(
        const BladeSegment& previous, const BladeSegment& current, const BodyCapsule& body, int steps)
    {
        const BladeSegment axis{ body.mBottom, body.mTop };
        steps = std::max(1, steps);
        for (int i = 1; i <= steps; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            osg::Vec3f onBlade;
            if (segmentDistance(blend(previous, current, t), axis, &onBlade, nullptr) < body.mRadius)
                return onBlade;
        }
        return std::nullopt;
    }
}

namespace Jediwind::Combat
{
    namespace
    {
        std::atomic<std::uint64_t> sClashes{ 0 };
    }

    std::uint64_t clashCount()
    {
        return sClashes.load(std::memory_order_relaxed);
    }

    void countClash()
    {
        sClashes.fetch_add(1, std::memory_order_relaxed);
    }
}
