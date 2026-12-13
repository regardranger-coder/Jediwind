#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SCORCHMARKS_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SCORCHMARKS_H

#include "effectinstance.hpp"
#include "worldsurface.hpp"

#include <osg/Geometry>
#include <osg/MatrixTransform>
#include <osg/Vec2f>
#include <osg/Vec3f>
#include <osg/observer_ptr>

#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace Jediwind::Effects
{
    /// The marks shots leave on the world (the Decal primitives of their effects):
    /// a square image laid on the triangles that are drawn there, so that it follows
    /// the surface's shape. They stay a while, then fade; the oldest gives way to a
    /// new one when there are too many.
    class ScorchMarks
    {
    public:
        /// `prepare` is given each new drawable, for what built code needs (its shaders).
        ScorchMarks(std::size_t capacity, float life, float fade, std::function<void(osg::Node&)> prepare);

        osg::Group* getNode() const { return mNode.get(); }

        /// Puts the Decal `decal` on `triangles` (those round `contact`). Those that are
        /// WorldTriangle::mMoving take it along as `mover` moves. False if it fell on none.
        bool add(const Primitive& decal, const SurfaceContact& contact, const std::vector<WorldTriangle>& triangles,
            osg::Node* mover, const EffectTextureLoader& loadTexture, const EffectShaderFinder& findShader,
            float unitScale);

        void update(float dt);
        void clear();

        std::size_t getCount() const { return mMarks.size(); }
        /// 0 to 1, oldest first.
        float getOpacity(std::size_t index) const;
        /// Three a triangle, world frame.
        const std::vector<osg::Vec3f>& getVertices(std::size_t index) const { return mMarks.at(index).mVertices; }
        const std::vector<osg::Vec2f>& getTexCoords(std::size_t index) const { return mMarks.at(index).mTexCoords; }

    private:
        struct Mark
        {
            std::string mLayer;
            std::vector<osg::Vec3f> mVertices;
            std::vector<osg::Vec2f> mTexCoords;
            osg::Vec3f mNormal;
            osg::Vec3f mRgb;
            float mAlpha = 1.f;
            bool mCovers = true;
            float mAge = 0.f;
            osg::ref_ptr<osg::Geometry> mOwn; ///< on a see-through surface: drawn right after that
            osg::Vec3f mSortCentre;
            osg::observer_ptr<osg::Node> mMover;
            bool mMoves = false;
            osg::Matrixd mMoverPlace;
        };

        osg::ref_ptr<osg::Geometry> makeLayer(osg::ref_ptr<osg::Texture2D> texture, bool covers, bool blended);
        int getFadeLevel(const Mark& mark) const;
        float getOpacity(const Mark& mark) const;
        void remove(std::size_t index);
        void rebuild();
        float random() { return std::uniform_real_distribution<float>(0.f, 1.f)(mRandom); }

        osg::ref_ptr<osg::MatrixTransform> mNode; ///< keeps the vertices near its origin, where floats are fine
        osg::Vec3f mAnchor;
        std::map<std::string, osg::ref_ptr<osg::Geometry>> mLayers; ///< on solid surfaces, by image
        std::deque<Mark> mMarks; ///< oldest first
        std::size_t mCapacity;
        float mLife;
        float mFade;
        std::function<void(osg::Node&)> mPrepare;
        std::mt19937 mRandom{ 7 };
    };
}

#endif
