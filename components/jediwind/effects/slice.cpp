#include "slice.hpp"

#include <components/misc/strings/lower.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <set>
#include <tuple>

namespace Jediwind::Effects
{
    namespace
    {
        /// A blade moves most where it cuts: well out along it.
        osg::Vec3f bladePoint(const BladeSample& sample)
        {
            return sample.mBase + (sample.mTip - sample.mBase) * 0.6f;
        }

        float pointSegmentDistance(const osg::Vec3f& point, const osg::Vec3f& from, const osg::Vec3f& to)
        {
            const osg::Vec3f along = to - from;
            const float length2 = along.length2();
            const float t = length2 > 0.f ? std::clamp(((point - from) * along) / length2, 0.f, 1.f) : 0.f;
            return (from + along * t - point).length();
        }

        float cross(const osg::Vec2f& a, const osg::Vec2f& b)
        {
            return a.x() * b.y() - a.y() * b.x();
        }

        float pointSegmentDistance(const osg::Vec2f& point, const osg::Vec2f& from, const osg::Vec2f& to)
        {
            const osg::Vec2f along = to - from;
            const float length2 = along.length2();
            const float t = length2 > 0.f ? std::clamp(((point - from) * along) / length2, 0.f, 1.f) : 0.f;
            return (from + along * t - point).length();
        }

        bool insideTriangle(const osg::Vec2f& p, const osg::Vec2f& a, const osg::Vec2f& b, const osg::Vec2f& c)
        {
            const float ab = cross(b - a, p - a);
            const float bc = cross(c - b, p - b);
            const float ca = cross(a - c, p - c);
            return (ab >= 0.f && bc >= 0.f && ca >= 0.f) || (ab <= 0.f && bc <= 0.f && ca <= 0.f);
        }

        bool insidePolygon(const osg::Vec2f& p, const std::vector<osg::Vec2f>& polygon)
        {
            bool inside = false;
            for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
            {
                const osg::Vec2f& a = polygon[i];
                const osg::Vec2f& b = polygon[j];
                if ((a.y() > p.y()) != (b.y() > p.y())
                    && p.x() < (b.x() - a.x()) * (p.y() - a.y()) / (b.y() - a.y()) + a.x())
                    inside = !inside;
            }
            return inside;
        }

        float signedArea(const std::vector<osg::Vec2f>& polygon)
        {
            float twice = 0.f;
            for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
                twice += cross(polygon[j], polygon[i]);
            return twice * 0.5f;
        }

        /// Cuts a simple polygon (counter-clockwise) into triangles, ear by ear.
        void clipEars(const std::vector<osg::Vec2f>& polygon, unsigned first, std::vector<unsigned>& triangles)
        {
            std::vector<unsigned> left(polygon.size());
            std::iota(left.begin(), left.end(), 0u);
            while (left.size() > 3)
            {
                std::size_t ear = left.size();
                float widest = -std::numeric_limits<float>::max();
                std::size_t fallback = 0;
                for (std::size_t i = 0; i < left.size(); ++i)
                {
                    const osg::Vec2f& a = polygon[left[(i + left.size() - 1) % left.size()]];
                    const osg::Vec2f& b = polygon[left[i]];
                    const osg::Vec2f& c = polygon[left[(i + 1) % left.size()]];
                    const float turn = cross(b - a, c - b);
                    if (turn > widest)
                    {
                        widest = turn;
                        fallback = i;
                    }
                    if (turn <= 1e-7f)
                        continue;
                    bool empty = true;
                    for (std::size_t k = 0; k < left.size() && empty; ++k)
                    {
                        const osg::Vec2f& p = polygon[left[k]];
                        if ((p - a).length2() < 1e-8f || (p - b).length2() < 1e-8f || (p - c).length2() < 1e-8f)
                            continue;
                        empty = !insideTriangle(p, a, b, c);
                    }
                    if (empty)
                    {
                        ear = i;
                        break;
                    }
                }
                // An outline that crosses itself has no ear left: take the best corner anyway.
                if (ear == left.size())
                    ear = fallback;
                const unsigned a = left[(ear + left.size() - 1) % left.size()];
                const unsigned b = left[ear];
                const unsigned c = left[(ear + 1) % left.size()];
                triangles.insert(triangles.end(), { first + a, first + b, first + c });
                left.erase(left.begin() + static_cast<std::ptrdiff_t>(ear));
            }
            if (left.size() == 3)
                triangles.insert(triangles.end(), { first + left[0], first + left[1], first + left[2] });
        }

        struct UnionFind
        {
            std::vector<int> mParent;

            explicit UnionFind(std::size_t count)
                : mParent(count)
            {
                std::iota(mParent.begin(), mParent.end(), 0);
            }

            int find(int node)
            {
                while (mParent[node] != node)
                    node = mParent[node] = mParent[mParent[node]];
                return node;
            }

            void unite(int a, int b) { mParent[find(a)] = find(b); }
        };
    }

    osg::Vec2f SweptCut::flat(const osg::Vec3f& point) const
    {
        const osg::Vec3f from = point - mPoint;
        return osg::Vec2f(from * mAxisU, from * mAxisV);
    }

    bool SweptCut::covers(const osg::Vec3f& point, float margin) const
    {
        const osg::Vec2f p = flat(point);
        if (p.x() < mLow.x() - margin || p.y() < mLow.y() - margin || p.x() > mHigh.x() + margin
            || p.y() > mHigh.y() + margin)
            return false;
        for (const auto& triangle : mTriangles)
        {
            if (insideTriangle(p, triangle[0], triangle[1], triangle[2]))
                return true;
            if (margin > 0.f)
                for (int i = 0; i < 3; ++i)
                    if (pointSegmentDistance(p, triangle[i], triangle[(i + 1) % 3]) <= margin)
                        return true;
        }
        return false;
    }

    std::optional<SweptCut> fitSweptCut(const std::vector<BladeSample>& swing, const osg::Vec3f& focus,
        float focusRadius)
    {
        if (swing.size() < 2)
            return std::nullopt;
        // Less than this swept (units squared) is no swing.
        constexpr float leastArea = 60.f;
        // The blade where it was further than this off the plane was not cutting in it.
        constexpr float flatness = 12.f;
        constexpr float elsewhere = 0.04f;

        osg::Vec3f normal;
        osg::Vec3f centre;
        osg::Vec3f direction;
        float weightSum = 0.f;
        float area = 0.f;
        for (std::size_t i = 0; i + 1 < swing.size(); ++i)
        {
            const BladeSample& one = swing[i];
            const BladeSample& next = swing[i + 1];
            // Half the cross product of a quad's diagonals is its area, along its normal.
            const osg::Vec3f quad = ((next.mTip - one.mBase) ^ (next.mBase - one.mTip)) * 0.5f;
            const float size = quad.length();
            if (size <= 0.f)
                continue;
            float weight = 1.f;
            if (focusRadius > 0.f
                && std::min(pointSegmentDistance(focus, one.mBase, one.mTip),
                       pointSegmentDistance(focus, next.mBase, next.mTip))
                    > focusRadius)
                weight = elsewhere;
            normal += quad * weight;
            centre += (one.mBase + one.mTip + next.mBase + next.mTip) * (0.25f * size * weight);
            direction += (bladePoint(next) - bladePoint(one)) * weight;
            weightSum += size * weight;
            area += size;
        }
        if (area < leastArea || weightSum <= 0.f || normal.normalize() < 1e-3f)
            return std::nullopt;

        SweptCut cut;
        cut.mNormal = normal;
        cut.mPoint = centre / weightSum;
        direction -= normal * (direction * normal);
        if (direction.normalize() < 1e-4f)
        {
            direction = normal ^ (std::abs(normal.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0));
            direction.normalize();
        }
        cut.mDirection = direction;
        cut.mAxisU = direction;
        cut.mAxisV = normal ^ direction;
        cut.mLow = osg::Vec2f(std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
        cut.mHigh = -cut.mLow;
        for (std::size_t i = 0; i + 1 < swing.size(); ++i)
        {
            const osg::Vec3f corners[4] = { swing[i].mBase, swing[i].mTip, swing[i + 1].mTip, swing[i + 1].mBase };
            bool inPlane = true;
            osg::Vec2f flat[4];
            for (int c = 0; c < 4; ++c)
            {
                inPlane = inPlane && std::abs(cut.distance(corners[c])) <= flatness;
                flat[c] = cut.flat(corners[c]);
            }
            if (!inPlane)
                continue;
            for (const auto& triangle : { std::array<int, 3>{ 0, 1, 2 }, std::array<int, 3>{ 0, 2, 3 } })
            {
                const std::array<osg::Vec2f, 3> made{ flat[triangle[0]], flat[triangle[1]], flat[triangle[2]] };
                cut.mArea += std::abs(cross(made[1] - made[0], made[2] - made[0])) * 0.5f;
                cut.mTriangles.push_back(made);
            }
            for (const osg::Vec2f& p : flat)
            {
                cut.mLow = osg::Vec2f(std::min(cut.mLow.x(), p.x()), std::min(cut.mLow.y(), p.y()));
                cut.mHigh = osg::Vec2f(std::max(cut.mHigh.x(), p.x()), std::max(cut.mHigh.y(), p.y()));
            }
        }
        if (cut.mTriangles.empty() || cut.mArea < leastArea)
            return std::nullopt;
        return cut;
    }

    float bladeDistance(const BladeSample& blade, const osg::Vec3f& point)
    {
        return pointSegmentDistance(point, blade.mBase, blade.mTip);
    }

    std::vector<SweptStretch> sweptStretches(const std::vector<BladeSample>& path)
    {
        // cos 30 degrees: a strip turned further than this from its stretch begins another.
        constexpr float sameWay = 0.866f;
        // So does a blade that was not swung from one sample to the next (drawn, put away, moved).
        constexpr float jump = 160.f;
        // A strip smaller than this (units squared) tells no direction.
        constexpr float least = 1e-3f;
        std::vector<SweptStretch> stretches;
        osg::Vec3f sum;
        bool open = false;
        for (std::size_t i = 0; i + 1 < path.size(); ++i)
        {
            const BladeSample& one = path[i];
            const BladeSample& next = path[i + 1];
            if ((bladePoint(next) - bladePoint(one)).length() >= jump || next.mTime - one.mTime > 0.15)
            {
                open = false;
                continue;
            }
            const osg::Vec3f quad = ((next.mTip - one.mBase) ^ (next.mBase - one.mTip)) * 0.5f;
            const float size = quad.length();
            if (size < least)
            {
                // Held still: part of the stretch it is in.
                if (open)
                    stretches.back().mLast = i + 1;
                continue;
            }
            if (!open || quad * sum < sameWay * size * sum.length())
            {
                stretches.push_back(SweptStretch{ i, i + 1 });
                sum = osg::Vec3f();
                open = true;
            }
            sum += quad;
            stretches.back().mLast = i + 1;
        }
        return stretches;
    }

    std::vector<SweptCut> sweptCuts(const std::vector<BladeSample>& swing, const osg::Vec3f& focus,
        float focusRadius)
    {
        struct Stretch
        {
            std::size_t mFirst = 0;
            std::size_t mLast = 0;
            float mNear = 0.f;
        };
        std::vector<Stretch> stretches;
        for (const SweptStretch& found : sweptStretches(swing))
        {
            Stretch stretch{ found.mFirst, found.mLast, 0.f };
            for (std::size_t i = found.mFirst; i < found.mLast; ++i)
            {
                const BladeSample& one = swing[i];
                const BladeSample& next = swing[i + 1];
                if (std::min(bladeDistance(one, focus), bladeDistance(next, focus)) <= focusRadius)
                    stretch.mNear += (((next.mTip - one.mBase) ^ (next.mBase - one.mTip)) * 0.5f).length();
            }
            if (stretch.mNear > 0.f)
                stretches.push_back(stretch);
        }
        std::stable_sort(stretches.begin(), stretches.end(),
            [](const Stretch& left, const Stretch& right) { return left.mNear > right.mNear; });
        std::vector<SweptCut> cuts;
        for (const Stretch& stretch : stretches)
        {
            const std::vector<BladeSample> part(swing.begin() + static_cast<std::ptrdiff_t>(stretch.mFirst),
                swing.begin() + static_cast<std::ptrdiff_t>(stretch.mLast) + 1);
            if (std::optional<SweptCut> cut = fitSweptCut(part, focus, focusRadius))
                cuts.push_back(std::move(*cut));
        }
        return cuts;
    }

    std::optional<BodySegmentKind> bodySegmentKind(std::string_view boneName)
    {
        const std::string name = Misc::StringUtils::lowerCase(boneName);
        const auto has = [&](std::string_view part) { return name.find(part) != std::string::npos; };
        if (has("finger") || has("toe"))
            return std::nullopt;
        if (has("head"))
            return BodySegmentKind::Head;
        if (has("forearm"))
            return BodySegmentKind::Forearm;
        if (has("upperarm") || has("upper arm"))
            return BodySegmentKind::UpperArm;
        if (has("hand"))
            return BodySegmentKind::Hand;
        if (has("thigh") || has("upper leg"))
            return BodySegmentKind::Thigh;
        if (has("calf"))
            return BodySegmentKind::Calf;
        if (has("foot"))
            return BodySegmentKind::Foot;
        return std::nullopt;
    }

    BodySegments bodySegments(const std::vector<BodyBone>& bones)
    {
        BodySegments result;
        result.mSegments.push_back(BodySegment{});
        result.mOfBone.resize(bones.size(), 0);
        bool rooted = false;
        for (std::size_t i = 0; i < bones.size(); ++i)
        {
            const int parent = bones[i].mParent;
            if (parent < 0 || parent >= static_cast<int>(i))
            {
                if (!rooted)
                    result.mSegments[0].mBone = i;
                rooted = true;
                continue;
            }
            const int above = result.mOfBone[static_cast<std::size_t>(parent)];
            const std::optional<BodySegmentKind> kind = bodySegmentKind(bones[i].mName);
            if (!kind || *kind == result.mSegments[static_cast<std::size_t>(above)].mKind)
            {
                result.mOfBone[i] = above;
                continue;
            }
            result.mOfBone[i] = static_cast<int>(result.mSegments.size());
            result.mSegments.push_back(BodySegment{ i, above, *kind });
        }
        return result;
    }

    SlicePlan planSlice(const std::vector<BodySegment>& segments, const std::vector<SegmentCrossing>& crossings,
        const SliceRules& rules)
    {
        const std::size_t count = segments.size();
        SlicePlan plan;
        plan.mCut.assign(count, false);
        plan.mFront.assign(count, 0);
        plan.mBack.assign(count, 0);
        if (count == 0 || crossings.size() < count)
            return plan;

        const auto front = [](std::size_t segment) { return static_cast<int>(segment * 2); };
        const auto back = [](std::size_t segment) { return static_cast<int>(segment * 2 + 1); };
        const auto half = [&](std::size_t segment, bool inFront) { return inFront ? front(segment) : back(segment); };
        const auto crossed = [&](std::size_t s) { return crossings[s].mLength >= rules.mLeastLength; };
        const auto bulkInFront = [&](std::size_t s) { return crossings[s].mFront >= crossings[s].mBack; };

        UnionFind joined(count * 2);
        for (std::size_t s = 0; s < count; ++s)
        {
            const SegmentCrossing& c = crossings[s];
            plan.mCut[s] = crossed(s) && c.mCovered >= rules.mCoverShare * c.mLength && c.mFront >= rules.mLeastArea
                && c.mBack >= rules.mLeastArea;
            if (!plan.mCut[s])
                joined.unite(front(s), back(s));
        }
        for (std::size_t s = 0; s < count; ++s)
        {
            if (segments[s].mParent < 0)
                continue;
            const std::size_t p = static_cast<std::size_t>(segments[s].mParent);
            const SegmentCrossing& c = crossings[s];
            const bool jointInFront = c.mJoint >= 0.f;
            const bool near = std::abs(c.mJoint) < rules.mJointSlack;
            if (plan.mCut[s] && plan.mCut[p])
            {
                // Both cut: each half holds on to the half beside it.
                joined.unite(half(s, jointInFront), half(p, jointInFront));
                if (near)
                    joined.unite(half(s, !jointInFront), half(p, !jointInFront));
            }
            else if (plan.mCut[s])
            {
                if (!near)
                    joined.unite(half(s, jointInFront), front(p));
                else if (crossed(p))
                {
                    // The cut runs on through the joint into a parent it did not sever: both halves hang on.
                    joined.unite(front(s), front(p));
                    joined.unite(back(s), front(p));
                }
                else
                    joined.unite(half(s, bulkInFront(p)), front(p));
            }
            else if (plan.mCut[p])
            {
                const bool known = c.mFront + c.mBack > 0.f;
                joined.unite(front(s), half(p, near && known ? bulkInFront(s) : jointInFront));
            }
            else
                joined.unite(front(s), front(p));
        }

        // The body is what the trunk's own joint is still in.
        const SegmentCrossing& trunk = crossings[0];
        const bool trunkFront = std::abs(trunk.mJoint) < rules.mJointSlack ? bulkInFront(0) : trunk.mJoint >= 0.f;
        std::map<int, int> pieces;
        pieces[joined.find(plan.mCut[0] ? half(0, trunkFront) : front(0))] = 0;
        const auto pieceOf = [&](int node) {
            const auto [it, added] = pieces.emplace(joined.find(node), static_cast<int>(pieces.size()));
            return it->second;
        };
        for (std::size_t s = 0; s < count; ++s)
        {
            plan.mFront[s] = pieceOf(front(s));
            plan.mBack[s] = pieceOf(back(s));
            // Cut, but both halves hang on to the same thing: left whole.
            if (plan.mFront[s] == plan.mBack[s])
                plan.mCut[s] = false;
        }
        plan.mPieces = static_cast<int>(pieces.size());
        return plan;
    }

    MeshSlice sliceMesh(std::size_t vertexCount, const std::vector<unsigned>& indices,
        const std::vector<int>& triangleSegment, const SlicePlan& plan,
        const std::function<float(unsigned vertex, int segment)>& distance)
    {
        MeshSlice result;
        result.mVertices.resize(vertexCount);
        for (std::size_t i = 0; i < vertexCount; ++i)
            result.mVertices[i] = SliceVertex{ static_cast<unsigned>(i), static_cast<unsigned>(i), 0.f };

        std::map<std::tuple<unsigned, unsigned, int>, unsigned> made;
        const auto onEdge = [&](unsigned a, float da, unsigned b, float db, int segment) {
            if (a > b)
            {
                std::swap(a, b);
                std::swap(da, db);
            }
            const auto key = std::make_tuple(a, b, segment);
            const auto found = made.find(key);
            if (found != made.end())
                return found->second;
            const float span = da - db;
            const float t = span != 0.f ? std::clamp(da / span, 0.f, 1.f) : 0.5f;
            const unsigned index = static_cast<unsigned>(result.mVertices.size());
            result.mVertices.push_back(SliceVertex{ a, b, t });
            made.emplace(key, index);
            return index;
        };

        for (std::size_t t = 0; t * 3 + 2 < indices.size(); ++t)
        {
            const unsigned corners[3] = { indices[t * 3], indices[t * 3 + 1], indices[t * 3 + 2] };
            const int segment = t < triangleSegment.size() ? triangleSegment[t] : 0;
            const std::size_t s = static_cast<std::size_t>(std::max(segment, 0));
            if (s >= plan.mCut.size())
                continue;
            if (!plan.mCut[s])
            {
                std::vector<unsigned>& whole = result.mTriangles[plan.mFront[s]];
                whole.insert(whole.end(), { corners[0], corners[1], corners[2] });
                continue;
            }
            const float d[3] = { distance(corners[0], segment), distance(corners[1], segment),
                distance(corners[2], segment) };
            const bool inFront[3] = { d[0] >= 0.f, d[1] >= 0.f, d[2] >= 0.f };
            const int fronts = static_cast<int>(inFront[0]) + static_cast<int>(inFront[1]) + static_cast<int>(inFront[2]);
            if (fronts == 3 || fronts == 0)
            {
                std::vector<unsigned>& whole = result.mTriangles[fronts == 3 ? plan.mFront[s] : plan.mBack[s]];
                whole.insert(whole.end(), { corners[0], corners[1], corners[2] });
                continue;
            }
            // The corner alone on its side, then the other two in the triangle's own order.
            const bool loneFront = fronts == 1;
            int lone = 0;
            while (inFront[lone] != loneFront)
                ++lone;
            const int b = (lone + 1) % 3;
            const int c = (lone + 2) % 3;
            const unsigned ab = onEdge(corners[lone], d[lone], corners[b], d[b], segment);
            const unsigned ac = onEdge(corners[lone], d[lone], corners[c], d[c], segment);
            std::vector<unsigned>& tip = result.mTriangles[loneFront ? plan.mFront[s] : plan.mBack[s]];
            tip.insert(tip.end(), { corners[lone], ab, ac });
            std::vector<unsigned>& rest = result.mTriangles[loneFront ? plan.mBack[s] : plan.mFront[s]];
            rest.insert(rest.end(), { ab, corners[b], corners[c], ab, corners[c], ac });
            result.mRim.push_back(MeshSlice::Rim{ ab, ac, segment });
            result.mSplit = true;
        }
        return result;
    }

    CutFace fillCut(const std::vector<std::pair<osg::Vec3f, osg::Vec3f>>& rim, const osg::Vec3f& point,
        const osg::Vec3f& normal)
    {
        CutFace face;
        osg::Vec3f n = normal;
        if (rim.empty() || n.normalize() < 1e-4f)
            return face;
        osg::Vec3f u = n ^ (std::abs(n.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0));
        u.normalize();
        const osg::Vec3f v = n ^ u;

        // Ends that meet are one corner.
        constexpr float weld = 0.02f;
        std::map<std::tuple<std::int64_t, std::int64_t, std::int64_t>, unsigned> welded;
        std::vector<osg::Vec3f> corners;
        const auto corner = [&](const osg::Vec3f& p) {
            const auto key = std::make_tuple(static_cast<std::int64_t>(std::llround(p.x() / weld)),
                static_cast<std::int64_t>(std::llround(p.y() / weld)),
                static_cast<std::int64_t>(std::llround(p.z() / weld)));
            const auto [it, added] = welded.emplace(key, static_cast<unsigned>(corners.size()));
            if (added)
                corners.push_back(p);
            return it->second;
        };
        std::set<std::pair<unsigned, unsigned>> edges;
        for (const auto& [from, to] : rim)
        {
            const unsigned a = corner(from);
            const unsigned b = corner(to);
            if (a != b)
                edges.emplace(std::min(a, b), std::max(a, b));
        }
        std::vector<std::vector<unsigned>> neighbours(corners.size());
        for (const auto& [a, b] : edges)
        {
            neighbours[a].push_back(b);
            neighbours[b].push_back(a);
        }

        // Outlines: from a loose end if there is one, else anywhere, along edges not yet walked.
        const auto take = [&](unsigned a, unsigned b) { return edges.erase({ std::min(a, b), std::max(a, b) }) > 0; };
        std::vector<std::vector<unsigned>> outlines;
        const auto walk = [&](unsigned start) {
            std::vector<unsigned> outline{ start };
            unsigned at = start;
            for (;;)
            {
                bool moved = false;
                for (const unsigned next : neighbours[at])
                    if (take(at, next))
                    {
                        at = next;
                        moved = true;
                        break;
                    }
                if (!moved || at == start)
                    break;
                outline.push_back(at);
            }
            if (outline.size() >= 3)
                outlines.push_back(std::move(outline));
        };
        for (unsigned i = 0; i < corners.size(); ++i)
            if (neighbours[i].size() == 1)
                walk(i);
        for (unsigned i = 0; i < corners.size(); ++i)
            while (std::any_of(neighbours[i].begin(), neighbours[i].end(), [&](unsigned next) {
                return edges.count({ std::min(i, next), std::max(i, next) }) > 0;
            }))
                walk(i);

        struct Outline
        {
            std::vector<unsigned> mCorners;
            std::vector<osg::Vec2f> mFlat;
            float mArea = 0.f;
        };
        std::vector<Outline> flat;
        for (std::vector<unsigned>& outline : outlines)
        {
            Outline made;
            for (const unsigned index : outline)
            {
                const osg::Vec3f from = corners[index] - point;
                const osg::Vec2f p(from * u, from * v);
                // Corners on top of the last, or straight on from it, add nothing.
                if (!made.mFlat.empty() && (made.mFlat.back() - p).length2() < 1e-6f)
                    continue;
                made.mCorners.push_back(index);
                made.mFlat.push_back(p);
            }
            if (made.mFlat.size() < 3)
                continue;
            made.mArea = signedArea(made.mFlat);
            if (made.mArea < 0.f)
            {
                std::reverse(made.mCorners.begin(), made.mCorners.end());
                std::reverse(made.mFlat.begin(), made.mFlat.end());
                made.mArea = -made.mArea;
            }
            if (made.mArea >= 0.5f)
                flat.push_back(std::move(made));
        }
        std::sort(flat.begin(), flat.end(), [](const Outline& a, const Outline& b) { return a.mArea > b.mArea; });

        std::vector<const Outline*> kept;
        for (const Outline& outline : flat)
        {
            osg::Vec2f middle;
            for (const osg::Vec2f& p : outline.mFlat)
                middle += p;
            middle /= static_cast<float>(outline.mFlat.size());
            if (std::any_of(kept.begin(), kept.end(),
                    [&](const Outline* larger) { return insidePolygon(middle, larger->mFlat); }))
                continue;
            kept.push_back(&outline);
        }

        osg::Vec3f centre;
        for (const Outline* outline : kept)
        {
            const unsigned first = static_cast<unsigned>(face.mPoints.size());
            for (const unsigned index : outline->mCorners)
                face.mPoints.push_back(corners[index]);
            const std::size_t before = face.mTriangles.size();
            clipEars(outline->mFlat, first, face.mTriangles);
            for (std::size_t i = before; i + 2 < face.mTriangles.size(); i += 3)
            {
                const osg::Vec3f& a = face.mPoints[face.mTriangles[i]];
                const osg::Vec3f& b = face.mPoints[face.mTriangles[i + 1]];
                const osg::Vec3f& c = face.mPoints[face.mTriangles[i + 2]];
                const float area = ((b - a) ^ (c - a)).length() * 0.5f;
                centre += (a + b + c) * (area / 3.f);
                face.mArea += area;
            }
        }
        if (face.mArea > 0.f)
            face.mCentre = centre / face.mArea;
        for (const osg::Vec3f& p : face.mPoints)
            face.mRadius = std::max(face.mRadius, (p - face.mCentre).length());
        return face;
    }
}
