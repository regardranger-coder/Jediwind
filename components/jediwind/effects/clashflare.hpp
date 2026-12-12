#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_CLASHFLARE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_CLASHFLARE_H

#include <osg/Geometry>
#include <osg/Group>
#include <osg/Texture2D>
#include <osg/Vec3f>

#include <string_view>

namespace Jediwind::Effects
{
    /// Jedi Academy's image for the flare where two blades meet.
    inline constexpr std::string_view sSaberFlare = "gfx/effects/saberflare";

    /// The flare's radius in world units, seen from `distance` away: it grows
    /// with distance (more slowly than it shrinks on screen), so a clash across
    /// the room still reads as one.
    float flareRadius(float distance);
    /// 1 up close, falling to 0 for clashes too far off to matter.
    float flareDistanceFade(float distance);

    enum class FlareKind
    {
        Burst, ///< full at once, then a fast fall: two blades striking
        Glow, ///< swells and fades evenly; one every half life adds up to a steady light (a saber lock)
    };
    /// Brightness (0..1) at `progress` (0..1) of the flare's life.
    float flareEnvelope(FlareKind kind, float progress);

    /// A clash's flare: the image facing the camera, drawn additively over
    /// everything (the spawner checks that the clash is in sight), in the
    /// blades' colour with a near-white heart. Place the node with a transform.
    class ClashFlare
    {
    public:
        /// A null texture draws a soft round glow. `strength` scales its size
        /// and, below 1, its brightness; `life` is in seconds.
        ClashFlare(osg::ref_ptr<osg::Texture2D> texture, const osg::Vec3f& colour, float strength, float life,
            FlareKind kind);

        osg::Group* getNode() const { return mNode.get(); }

        /// Advances by `dt` seconds; false once it has faded.
        bool update(float dt);

        float getBrightness() const { return mBrightness; }

    private:
        void recolour();

        osg::ref_ptr<osg::Group> mNode;
        osg::ref_ptr<osg::Geometry> mGeometry;
        osg::Vec3f mColour;
        float mStrength;
        float mLife;
        FlareKind mKind;
        float mAge = 0.f;
        float mBrightness = 0.f;
    };
}

#endif
