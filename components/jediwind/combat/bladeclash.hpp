#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_BLADECLASH_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_BLADECLASH_H

#include <osg/BoundingBox>
#include <osg/Quat>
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

    /// How far to move `b` along `direction` (unit length) for the two blades to
    /// cross, as near the middle of both as they can: the spacing of a saber lock.
    /// Looks from `nearest` to `furthest`.
    float crossingShift(const BladeSegment& a, const BladeSegment& b, const osg::Vec3f& direction, float nearest,
        float furthest);

    /// A blade and the hand it turns in.
    struct HeldBlade
    {
        BladeSegment mBlade;
        osg::Vec3f mHand;
    };

    /// Where the blades of a saber lock should meet: midway between the points where they
    /// pass closest, kept off the hilts and the tips. Only the far side of the hand counts,
    /// unless the weapon reaches well out on both sides of it (a staff).
    osg::Vec3f meetingPoint(const HeldBlade& a, const HeldBlade& b);

    /// The turn (about the hand) that points a blade along `direction` at `toPoint` (from the
    /// hand), by at most `maxAngle` radians. A point behind the hand is met with the other end.
    osg::Quat turnToward(osg::Vec3f direction, osg::Vec3f toPoint, float maxAngle);

    /// Point-wise blend of two segments (0 gives `from`, 1 gives `to`).
    BladeSegment blend(const BladeSegment& from, const BladeSegment& to, float t);

    /// Did two moving blades meet during a frame? Each moved from its previous
    /// to its current position; the motion is sampled at `steps` points (end
    /// included) so that a fast swing cannot pass through the other blade
    /// between frames. Returns the contact point (midway between the closest
    /// points) of the first sample closer than `contactDistance`.
    std::optional<osg::Vec3f> sweptContact(const BladeSegment& previousA, const BladeSegment& currentA,
        const BladeSegment& previousB, const BladeSegment& currentB, float contactDistance, int steps);

    /// An actor's body as an upright capsule: every point within `mRadius`
    /// of the axis from `mBottom` to `mTop`.
    struct BodyCapsule
    {
        osg::Vec3f mBottom;
        osg::Vec3f mTop;
        float mRadius = 0.f;
    };

    /// The capsule of an actor standing at `feet` whose collision box has
    /// `halfExtents` (world units): as wide as the narrower side of the box,
    /// from the feet to the top of the box.
    BodyCapsule bodyCapsule(const osg::Vec3f& feet, const osg::Vec3f& halfExtents);

    /// Where a blade moving from `previous` to `current` first enters `body`,
    /// sampled `steps` times: the point on the blade nearest the body's axis.
    std::optional<osg::Vec3f> sweptBodyContact(
        const BladeSegment& previous, const BladeSegment& current, const BodyCapsule& body, int steps);

    /// Whether two blades in contact stop each other. Only two swinging blades
    /// do: a swing that meets a resting blade (stance or guard) goes on, and
    /// the defender's parry roll at the hit decides it, so every swing faces
    /// one skill-based defence.
    inline bool bladesStopEachOther(bool aSwinging, bool bSwinging)
    {
        return aSwinging && bSwinging;
    }

    /// Diagnostics: clashes so far in this process (counted by the engine's
    /// clash pass; read by JEDIWIND_SCREENSHOT_ON_CLASH).
    std::uint64_t clashCount();
    void countClash();
}

#endif
