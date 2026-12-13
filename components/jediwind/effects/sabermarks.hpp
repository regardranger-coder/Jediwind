#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SABERMARKS_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SABERMARKS_H

#include "worldsurface.hpp"

#include <osg/Geometry>
#include <osg/MatrixTransform>
#include <osg/Texture2D>
#include <osg/Vec2f>
#include <osg/Vec3f>
#include <osg/observer_ptr>

#include <cstddef>
#include <deque>
#include <string_view>
#include <vector>

namespace Jediwind::Effects
{
    /// Jedi Academy's saber burn mark (it darkens and lightens what is under it)
    /// and the glow over it while it is hot (added light, tinted orange).
    inline constexpr std::string_view sSaberBurnMark = "gfx/damage/rivetmark";
    inline constexpr std::string_view sSaberGlowMark = "gfx/effects/saberDamageGlow";

    /// The burn marks a lit blade leaves where it touches the world, as Jedi
    /// Academy makes them: a thin strip from where the blade met the surface last
    /// to where it meets it now, cut out of the very triangles that are drawn
    /// there, so it lies on whatever shape the surface has. A strip runs a little
    /// past both ends; one that goes on from another is mitred to it, so that a
    /// stroke is one even line. Drawn before the see-through things, so a blade's
    /// glow always comes over them.
    class SaberMarks
    {
    public:
        struct Timing
        {
            float mLife = 10.f; ///< seconds a burn stays, the fade included
            float mFade = 1.f; ///< seconds it takes to fade out at the end
            float mGlow = 1.5f; ///< seconds the glow stays, the fade included
            float mGlowFade = 1.f; ///< seconds the glow takes to fade out
        };

        SaberMarks(osg::ref_ptr<osg::Texture2D> burn, osg::ref_ptr<osg::Texture2D> glow, std::size_t capacity,
            const Timing& timing);
        SaberMarks(osg::ref_ptr<osg::Texture2D> burn, osg::ref_ptr<osg::Texture2D> glow, std::size_t capacity)
            : SaberMarks(std::move(burn), std::move(glow), capacity, Timing{})
        {
        }

        osg::Group* getNode() const { return mNode.get(); }

        /// Half the width of a strip, and how far it runs past its ends.
        static float getRadius();
        /// How far from the surface (either way) a strip of this length looks for triangles.
        static float getDepth(float length);

        /// Burns a strip from `from` to `to` into `triangles` (those round both). Where the two
        /// face different ways, round a corner, each side is burned from its own. Triangles that
        /// are WorldTriangle::mMoving keep their part of the mark as `mover` moves.
        void burn(const SurfaceContact& from, const SurfaceContact& to, const std::vector<WorldTriangle>& triangles,
            osg::Node* mover = nullptr);

        /// Ages the marks by `dt` seconds.
        void update(float dt);

        std::size_t getCount() const { return mMarks.size(); }
        /// How strongly mark `index` (oldest first) glows and how opaque its
        /// burn is, both 0 to 1.
        float getGlow(std::size_t index) const;
        float getOpacity(std::size_t index) const;
        /// The triangles' corners of mark `index`, world frame.
        const std::vector<osg::Vec3f>& getVertices(std::size_t index) const { return mMarks.at(index).mVertices; }

    private:
        struct Mark
        {
            std::vector<osg::Vec3f> mVertices; ///< world frame, three a triangle
            std::vector<osg::Vec2f> mTexCoords; ///< along the stroke, and across the strip from 0 to 1
            std::vector<float> mTints; ///< how far from the stroke's first colour to its last, 0 to 1
            osg::Vec3f mGlowColour[2];
            osg::Vec3f mEnd; ///< the contact it goes to, where the next strip of the stroke starts
            osg::Vec3f mDirection; ///< from its first contact to its last
            float mStrokeLength = 0.f; ///< of the stroke, this strip included
            float mImageScale = 0.f; ///< of the stroke: how much of the image a unit along it takes
            float mAge = 0.f;
            bool mBlended = false;
            osg::Vec3f mSortCentre; ///< of the see-through drawable it lies on
            bool mMoving = false;
            osg::observer_ptr<osg::Node> mMover;
            osg::Matrixd mMoverPlace; ///< the mover's frame when the vertices were last set
        };

        /// One kind of layer (0 burn, 1 glow) on each see-through drawable that has marks: it is
        /// drawn right after that drawable, which is sorted among the other see-through things.
        struct BlendedLayers
        {
            osg::Vec3f mSortCentre;
            osg::ref_ptr<osg::Geometry> mLayers[2];
        };

        osg::ref_ptr<osg::Geometry> makeLayer(osg::StateSet* state, bool glow);
        osg::ref_ptr<osg::StateSet> makeState(osg::ref_ptr<osg::Texture2D> texture, bool glow, bool blended);
        void fill(osg::Geometry& layer, bool glow, const osg::Vec3f* sortCentre);
        /// Cuts a mark to the side of a plane through `point` that `normal` points away from.
        static void cut(Mark& mark, const osg::Vec3f& point, const osg::Vec3f& normal);
        float random();
        int getFadeLevel(std::size_t index) const;
        void rebuild(bool glow);

        osg::ref_ptr<osg::MatrixTransform> mNode; ///< keeps the vertices near its origin, where floats are fine
        osg::Vec3f mAnchor;
        osg::ref_ptr<osg::Geometry> mSolid[2]; ///< burn and glow on solid surfaces
        /// Never filled: they carry the state, shaders included, that the blended layers share.
        osg::ref_ptr<osg::Geometry> mBlendedState[2];
        std::vector<BlendedLayers> mBlended;
        std::deque<Mark> mMarks; ///< oldest first
        std::size_t mCapacity;
        Timing mTiming;
        unsigned mSeed = 0;
        bool mChanged = false; ///< marks were added since the last update
    };
}

#endif
