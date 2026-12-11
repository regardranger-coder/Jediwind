#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_LIGHTNINGBOLT_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_LIGHTNINGBOLT_H

#include <osg/Vec3f>
#include <osg/Vec4f>
#include <osg/ref_ptr>

#include <vector>

namespace osg
{
    class Geometry;
    class Group;
    class Node;
}

namespace Jediwind::Effects
{
    /// One straight piece of a bolt, in world units.
    struct BoltSegment
    {
        osg::Vec3f mFrom;
        osg::Vec3f mTo;
        float mWidth = 1.f;
        float mBrightness = 1.f;
    };

    /// How jagged and how forked a bolt is.
    struct BoltShape
    {
        int mDepth = 5; ///< midpoint subdivisions: the main channel has 2^depth segments
        float mJitter = 0.14f; ///< first sideways displacement, as a fraction of the bolt's length
        float mWidth = 3.f; ///< width of the main channel at the hand, Morrowind units
        int mBranches = 3; ///< forks off the main channel
        float mBranchLength = 0.35f; ///< longest fork, as a fraction of the bolt's length
    };

    /// A jagged bolt from `from` to `to`. The main channel comes first: its segments
    /// join end to end, start exactly at `from` and end exactly at `to`, and taper
    /// towards the target. Forks follow: thinner, dimmer, each leaving from a point
    /// on the main channel. The same seed gives the same bolt.
    std::vector<BoltSegment> makeLightningBolt(
        const osg::Vec3f& from, const osg::Vec3f& to, const BoltShape& shape, unsigned seed);

    /// Number of segments in the main channel of a bolt of this shape.
    int mainChannelSegments(const BoltShape& shape);

    struct BoltColours
    {
        osg::Vec4f mCore{ 0.85f, 0.9f, 1.f, 1.f };
        osg::Vec4f mGlow{ 0.22f, 0.28f, 0.75f, 1.f };
    };

    /// A bolt drawn as glowing crossed ribbons, added to the scene's colour.
    /// It fades out over `life` seconds.
    class LightningBolt
    {
    public:
        LightningBolt(const std::vector<BoltSegment>& segments, float life, const BoltColours& colours = {});
        ~LightningBolt();

        osg::Node* getNode() const;

        /// Advances the fade by `dt` seconds; false once the bolt has faded out.
        bool update(float dt);

    private:
        osg::ref_ptr<osg::Group> mNode;
        osg::ref_ptr<osg::Geometry> mGeometry;
        std::vector<osg::Vec4f> mBaseColours;
        float mLife;
        float mAge = 0.f;
    };
}

#endif
