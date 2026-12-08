#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SABERMARKS_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SABERMARKS_H

#include <osg/Geometry>
#include <osg/Group>
#include <osg/Texture2D>
#include <osg/Vec3f>

#include <cstddef>
#include <deque>
#include <string_view>

namespace Jediwind::Effects
{
    /// Jedi Academy's saber burn mark (alpha blended) and the glow drawn over
    /// it while it is hot (additive).
    inline constexpr std::string_view sSaberBurnMark = "gfx/damage/saberburnmark2";
    inline constexpr std::string_view sSaberGlowMark = "gfx/damage/saberglowmark";

    /// The burn marks a lit blade leaves where it touches the world: square
    /// decals lying on the surface, in world space (attach the node under the
    /// scene root). Jedi Academy's mark images are a streak along U, so marks
    /// laid close together along a path join into one scorched line. Each
    /// glows orange as it is made, cools over a few
    /// seconds to a dark scorch, and fades out at the end of its life. The
    /// oldest mark gives way once `capacity` marks are down.
    class SaberMarks
    {
    public:
        struct Timing
        {
            float mGlow = 2.5f; ///< seconds the hot glow takes to die away
            float mLife = 60.f; ///< seconds a mark stays, the fade included
            float mFade = 5.f; ///< seconds it takes to fade out at the end
        };

        SaberMarks(osg::ref_ptr<osg::Texture2D> burn, osg::ref_ptr<osg::Texture2D> glow, std::size_t capacity,
            const Timing& timing);
        SaberMarks(osg::ref_ptr<osg::Texture2D> burn, osg::ref_ptr<osg::Texture2D> glow, std::size_t capacity)
            : SaberMarks(std::move(burn), std::move(glow), capacity, Timing{})
        {
        }

        osg::Group* getNode() const { return mNode.get(); }

        /// A mark `size` across at `position` on a surface facing `normal`,
        /// its streak along `along` (laid flat on the surface).
        void add(const osg::Vec3f& position, const osg::Vec3f& normal, const osg::Vec3f& along, float size);

        /// Ages the marks by `dt` seconds and rebuilds them.
        void update(float dt);

        std::size_t getCount() const { return mMarks.size(); }
        /// How strongly mark `index` (oldest first) glows and how opaque its
        /// burn is, both 0 to 1.
        float getGlow(std::size_t index) const;
        float getOpacity(std::size_t index) const;

    private:
        struct Mark
        {
            osg::Vec3f mCorner[4];
            osg::Vec3f mNormal;
            float mAge = 0.f;
            float mFlicker = 0.f; ///< phase of the glow's flicker
        };

        osg::ref_ptr<osg::Geometry> makeLayer(osg::ref_ptr<osg::Texture2D> texture);
        void rebuild();

        osg::ref_ptr<osg::Group> mNode;
        osg::ref_ptr<osg::Geometry> mBurn;
        osg::ref_ptr<osg::Geometry> mGlow;
        std::deque<Mark> mMarks; ///< oldest first
        std::size_t mCapacity;
        Timing mTiming;
        unsigned mSeed = 0;
    };
}

#endif
