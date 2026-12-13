#ifndef GAME_RENDER_JEDIWINDBODYCUT_H
#define GAME_RENDER_JEDIWINDBODYCUT_H

#include <components/jediwind/effects/limp.hpp>
#include <components/jediwind/effects/slice.hpp>

#include <osg/Group>
#include <osg/Matrixf>
#include <osg/MatrixTransform>
#include <osg/Vec3f>
#include <osg/ref_ptr>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace MWRender
{
    /// Makes a copied part of a body still: skinned meshes become their posed
    /// shape, controllers stop, and blades, body marks and gore are left out. Only
    /// the copy's own nodes are changed; the drawables it shares with the body are not.
    void freezeJediwindCopy(osg::Node& copy);

    /// A piece a blade sliced off a body.
    struct JediwindSlicedPiece
    {
        osg::ref_ptr<osg::Group> mNode; ///< as it was drawn, still, in the world frame, its cut burned shut
        osg::Vec3f mCut; ///< the middle of its cut face
        osg::Vec3f mOut; ///< from the cut into the piece, unit length
        float mCutRadius = 0.f;
        bool mTookGear = false; ///< what the hand held went with it
        std::vector<const osg::Node*> mBones; ///< the bones that went with it whole

        /// So that it falls limp (Jediwind::Effects::LimpBody): its stiff parts (an
        /// upper arm, a forearm, a trunk), each under a node of its own below mNode,
        /// and the points that hold them together (joints, and the parts' middles).
        struct Part
        {
            osg::ref_ptr<osg::Group> mNode;
            std::vector<int> mPoints; ///< indices into mPoints
            float mRadius = 3.f; ///< how thick it is, about
        };
        std::vector<Part> mParts;
        std::vector<osg::Vec3f> mPoints;
    };

    /// A piece as Jediwind::Effects::GoreSystem::addLimpPiece takes it.
    struct JediwindLimpPiece
    {
        std::vector<osg::ref_ptr<osg::Node>> mNodes;
        std::vector<Jediwind::Effects::LimpPart> mParts;
        std::vector<osg::Vec3f> mPoints;
        std::vector<float> mRadii;
    };
    /// Empty if the piece has no parts.
    JediwindLimpPiece makeJediwindLimpPiece(const JediwindSlicedPiece& piece);

    /// Cuts a piece that lies in the world (a still scene under `piece`, which
    /// places it) in two along `cut`: the part behind the plane, then the part
    /// in front, each with the cut burned shut. Nothing if the blade did not go
    /// clean through it; the piece itself is left as it is either way. `limp` is
    /// the piece's body if it fell limp (its parts then stay parts, each side
    /// keeping the points on it); `prepare` is the shader pass for the burned faces.
    std::vector<JediwindSlicedPiece> sliceJediwindPiece(osg::Node& piece, const Jediwind::Effects::SweptCut& cut,
        const Jediwind::Effects::LimpBody* limp, const std::function<void(osg::Node&)>& prepare, unsigned seed);

    /// What slicing a body gave.
    struct JediwindSlicedBody
    {
        std::vector<JediwindSlicedPiece> mPieces;
        std::vector<osg::ref_ptr<osg::Node>> mEnds; ///< the burned ends left on the body, under its bones
        Jediwind::Effects::BodyCut mCut; ///< to keep, so the cut can be made again
        osg::Vec3f mAt; ///< about the middle of the cut, world frame
        std::string mWhat; ///< for the log
    };

    /// Cuts a body's drawn meshes along a blade's path (Jediwind::Effects, slice.hpp):
    /// finds the bones and meshes under a node, works out what a swing severs, and
    /// splits skin, clothes and armour there. A skinned mesh stays skinned; a mesh
    /// other bodies share is replaced by one of this body's own.
    class JediwindBodyCutter
    {
    public:
        struct Setup
        {
            osg::Group* mRoot = nullptr; ///< everything drawn of the body is under it
            osg::Matrixf mRootToWorld; ///< the frame the root is in
            std::function<bool(const osg::Node&)> mIsBone;
            unsigned mSkipMask = 0; ///< nodes with only these bits are no part of the body
            unsigned mEndMask = ~0u; ///< for the burned ends
            std::function<void(osg::Node&)> mPrepare; ///< the shader pass, for what is built in code
            unsigned mSeed = 0;
        };
        /// Where each bone is, by name: a pose to cut the body in later.
        using Pose = std::map<std::string, osg::Matrixf, std::less<>>;

        explicit JediwindBodyCutter(Setup setup);
        ~JediwindBodyCutter();

        Pose getPose() const;
        /// How many cuts every mesh of the body has had made on it; a body just
        /// (re)built has had none.
        unsigned getCutsMade() const;
        /// Whether every mesh can be cut now (a skinned mesh must have been drawn once).
        bool isReady() const;

        /// Cuts the body where `cut` (world frame) went clean through it, the body
        /// being taken as it stood in `struck` (bones missing from it: as now).
        /// Nothing if the blade severed nothing; `why` then says how far it got.
        std::optional<JediwindSlicedBody> slice(const Jediwind::Effects::SweptCut& cut, const Pose& struck, std::string* why = nullptr,
            const Jediwind::Effects::SliceRules& rules = {});

        /// Makes a kept cut again on meshes that have had `index` cuts made;
        /// returns the burned ends (cold).
        std::vector<osg::ref_ptr<osg::Node>> restore(const Jediwind::Effects::BodyCut& cut, unsigned index);

    private:
        struct Impl;
        std::unique_ptr<Impl> mImpl;
    };
}

#endif
