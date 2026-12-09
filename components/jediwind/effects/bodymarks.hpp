#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_BODYMARKS_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_BODYMARKS_H

#include <osg/Matrixf>
#include <osg/Node>
#include <osg/Texture2D>
#include <osg/Vec3f>

#include <cstddef>
#include <utility>
#include <vector>

namespace Jediwind::Effects
{
    /// Saber burn marks on a body: where a lit blade cuts someone, a small
    /// scorch with Jedi Academy's burn and glow images (sSaberBurnMark,
    /// sSaberGlowMark) is put on the skin or clothes, glowing as it is made
    /// and cooling to a dark burn. The engine hangs each mark under the bone
    /// nearest the cut, so it moves with the body.
    struct BodyMarkTiming
    {
        float mGlow = 2.5f; ///< seconds the hot glow takes to die away
        float mLife = 180.f; ///< seconds a mark stays, the fade included
        float mFade = 10.f; ///< seconds it takes to fade out at the end
    };

    /// How strongly a mark `age` seconds old glows, 0 to 1.
    float bodyMarkGlow(float age, const BodyMarkTiming& timing);
    /// How opaque its burn is, 0 to 1 (0 once its life is over).
    float bodyMarkOpacity(float age, const BodyMarkTiming& timing);

    /// A ray to find the body's surface by a cut: from `reach` outside the
    /// body, on the side of `contact`, in to the body's vertical axis
    /// (through `bodyBase`, the feet) at the contact's height. `fallbackOut`
    /// gives the side when the contact is on the axis.
    struct SurfaceProbe
    {
        osg::Vec3f mStart;
        osg::Vec3f mEnd;
    };
    SurfaceProbe bodySurfaceProbe(
        const osg::Vec3f& contact, const osg::Vec3f& bodyBase, const osg::Vec3f& fallbackOut, float reach);

    /// The frame of a mark at `position` on a surface facing `normal`: local
    /// X runs along `along` laid flat on the surface (the burn image's
    /// streak), Y across it, Z out of the surface; the origin is lifted
    /// `lift` off it. For row vectors (osg): local * frame = world.
    osg::Matrixf bodyMarkFrame(const osg::Vec3f& position, const osg::Vec3f& normal, const osg::Vec3f& along, float lift);

    using BoneSegment = std::pair<osg::Vec3f, osg::Vec3f>;
    /// The index of the segment nearest `point` (a bone, from its joint to
    /// its child's), or `segments.size()` when there is none.
    std::size_t nearestBoneSegment(const osg::Vec3f& point, const std::vector<BoneSegment>& segments);

    /// One mark `size` across lying in its local XY plane (see
    /// bodyMarkFrame), with its own clock: it ages with the simulation time
    /// from its first update, and hides itself (node mask 0) when its life
    /// is over. `seed` varies the glow's flicker.
    osg::ref_ptr<osg::Node> makeBodyMark(osg::ref_ptr<osg::Texture2D> burn, osg::ref_ptr<osg::Texture2D> glow,
        float size, unsigned seed, const BodyMarkTiming& timing);
}

#endif
