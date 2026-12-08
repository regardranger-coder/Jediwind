#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_BLADECLASH_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_BLADECLASH_H

#include <osg/BoundingBox>
#include <osg/Vec3f>

#include <cstdint>
#include <optional>

namespace Jediwind::Combat
{
    /// A held weapon reduced to a line from its butt (base) to its far end (tip).
    struct BladeSegment
    {
        osg::Vec3f mBase;
        osg::Vec3f mTip;
    };

    /// The weapon line in the frame its bounds were measured in: Morrowind
    /// weapons (and Jediwind sabers) point along +Y, so the line runs through
    /// the middle of the box from its -Y end to its +Y end. Nullopt for an
    /// invalid box.
    std::optional<BladeSegment> segmentAlongY(const osg::BoundingBox& box);

    /// Closest points between two segments: returns the distance, and the
    /// points on each segment when asked.
    float segmentDistance(const BladeSegment& a, const BladeSegment& b, osg::Vec3f* onA = nullptr,
        osg::Vec3f* onB = nullptr);

    /// Point-wise blend of two segments (0 gives `from`, 1 gives `to`).
    BladeSegment blend(const BladeSegment& from, const BladeSegment& to, float t);

    /// Did two moving blades meet during a frame? Each moved from its previous
    /// to its current position; the motion is sampled at `steps` points (end
    /// included) so that a fast swing cannot pass through the other blade
    /// between frames. Returns the contact point (midway between the closest
    /// points) of the first sample closer than `contactDistance`.
    std::optional<osg::Vec3f> sweptContact(const BladeSegment& previousA, const BladeSegment& currentA,
        const BladeSegment& previousB, const BladeSegment& currentB, float contactDistance, int steps);

    /// Diagnostics: clashes so far in this process (counted by the engine's
    /// clash pass; read by JEDIWIND_SCREENSHOT_ON_CLASH).
    std::uint64_t clashCount();
    void countClash();
}

#endif
