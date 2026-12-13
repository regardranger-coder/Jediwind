#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_BODYMARKS_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_BODYMARKS_H

#include "bodysurface.hpp"

#include <osg/Matrixf>
#include <osg/Node>
#include <osg/Texture2D>
#include <osg/Vec2f>
#include <osg/Vec3f>
#include <osg/Vec4f>
#include <osg/ref_ptr>

namespace Jediwind::Effects
{
    /// What a saber cuts into, which sets how the cut flashes and the wound it leaves.
    enum class CutSurface
    {
        Flesh, ///< skin, hide: burned black with raw meat down the middle
        Cloth, ///< clothes, bone, ash: charred, with ashen edges
        Armor, ///< armour and machines: a molten groove in scorched plate
    };
    constexpr int sCutSurfaces = 3;

    /// Saber wounds on a body: where a lit blade cuts someone, a burned slash
    /// is laid over the skin, clothes or armour. White-hot as it is made, it
    /// cools through orange and dull red, flickering as it sizzles, to a dark
    /// burn. Drawn with images made in code. The engine hangs each part of it
    /// under the bone that moves that part of the body, so it stays in place.
    struct BodyMarkTiming
    {
        float mGlow = 6.f; ///< seconds the heat takes to die away
        float mLife = 180.f; ///< seconds a mark stays, the fade included
        float mFade = 10.f; ///< seconds it takes to fade out at the end
    };
    /// Armour holds its heat longest, cloth burns out first.
    BodyMarkTiming bodyMarkTiming(CutSurface surface);

    /// How strongly a mark `age` seconds old glows, 0 to 1.
    float bodyMarkGlow(float age, const BodyMarkTiming& timing);
    /// How opaque its burn is, 0 to 1 (0 once its life is over).
    float bodyMarkOpacity(float age, const BodyMarkTiming& timing);
    /// The light of something glowing at `heat` (0 to 1): nothing, dull red,
    /// orange, yellow, white. Above 1 at its hottest, so it blooms to white.
    osg::Vec3f heatColour(float heat);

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
    /// X runs along `along` laid flat on the surface (the slash), Y across it,
    /// Z out of the surface; the origin is lifted `lift` off it. For row
    /// vectors (osg): local * frame = world.
    osg::Matrixf bodyMarkFrame(const osg::Vec3f& position, const osg::Vec3f& normal, const osg::Vec3f& along, float lift);

    /// What a wound looks like at a place on it: `u` along the slash and `v`
    /// across it, -1 to 1. Each `variant` is torn differently.
    struct WoundTexel
    {
        osg::Vec4f mBurn; ///< colour and opacity of the burn
        float mHeat = 0.f; ///< 0 to 1: how much of the wound's glow shows here
    };
    WoundTexel woundTexel(CutSurface surface, unsigned variant, float u, float v);

    /// One patch of a wound (see wrapMark) as a node in the frame `worldToBone`
    /// leads to, with its own clock: it ages with the simulation time from its
    /// first update, and hides itself (node mask 0) when its life is over.
    /// Patches of one wound share `seed` (its look and flicker).
    osg::ref_ptr<osg::Node> makeBodyMark(const MarkPatch& patch, const osg::Matrixf& worldToBone, CutSurface surface,
        unsigned seed, const BodyMarkTiming& timing);
    /// Makes a patch bend with the skin it lies on: before it is drawn, its vertices are put where
    /// their bones (`carriers`, see MarkPatch::mShares) have them, for as long as it hangs under `bone`,
    /// in whose frame it was made. Taken off that bone (a limb cut off), it keeps its last shape.
    void bendBodyMark(osg::Node& mark, const MarkPatch& patch, const std::vector<osg::MatrixTransform*>& carriers,
        const osg::MatrixTransform& bone);
}

#endif
