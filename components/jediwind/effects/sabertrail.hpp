#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SABERTRAIL_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SABERTRAIL_H

#include <osg/Geometry>
#include <osg/Group>
#include <osg/Texture2D>
#include <osg/Vec3f>
#include <osg/Vec4f>

#include <deque>
#include <string_view>

namespace Jediwind::Effects
{
    /// Jedi Academy's trail images: a sweep that is bright next to the blade
    /// (U = 0) and fades out behind it, the tip end rounded (V = 1).
    inline constexpr std::string_view sSaberTrailGlow = "gfx/effects/sabers/blurglow";
    inline constexpr std::string_view sSaberTrailCore = "gfx/effects/sabers/blurcore";

    /// The trail a moving blade leaves: a ribbon through where the blade was
    /// over the last `life` seconds, in world space (attach the node under
    /// the scene root). A glow in the blade's colour and a white core, both
    /// additive; U runs from the blade now (0) to where it was `life` seconds
    /// ago (1), so the images' own fade sets how long the trail looks. The glow
    /// also dims what is behind it, so its colour holds against a bright sky,
    /// where adding light alone (Jedi Academy's way, for its dark halls) turns white.
    class SaberTrail
    {
    public:
        SaberTrail(osg::ref_ptr<osg::Texture2D> glow, osg::ref_ptr<osg::Texture2D> core, float life);

        osg::Group* getNode() const { return mNode.get(); }

        /// Where the blade is at `time` (seconds, any steadily rising clock).
        void addSample(const osg::Vec3f& base, const osg::Vec3f& tip, const osg::Vec4f& color, float time);

        /// Drops samples older than the trail's life and rebuilds the ribbon.
        /// False when no sample is left (the trail can be removed).
        bool update(float time);

        std::size_t getSampleCount() const { return mSamples.size(); }
        /// Triangles in the ribbon last built (glow and core each).
        std::size_t getTriangleCount() const;

    private:
        struct Sample
        {
            osg::Vec3f mBase;
            osg::Vec3f mTip;
            float mTime;
        };

        osg::ref_ptr<osg::Geometry> makeRibbon(osg::ref_ptr<osg::Texture2D> texture);
        void rebuild(osg::Geometry& ribbon, const osg::Vec4f& color, float time);

        osg::ref_ptr<osg::Group> mNode;
        osg::ref_ptr<osg::Geometry> mGlow;
        osg::ref_ptr<osg::Geometry> mCore;
        std::deque<Sample> mSamples; ///< oldest first
        osg::Vec4f mColor;
        float mLife;
    };
}

#endif
