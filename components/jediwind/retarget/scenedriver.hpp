#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_SCENEDRIVER_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_SCENEDRIVER_H

#include "ghoul2source.hpp"
#include "retargeter.hpp"

#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/playback.hpp>

#include <osg/Callback>
#include <osg/MatrixTransform>
#include <osg/Quat>
#include <osg/observer_ptr>

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Jediwind::Retarget
{
    /// Immutable Jedi Academy animation library shared by every actor.
    struct AnimationLibrary
    {
        std::shared_ptr<const Ghoul2::GlaFile> mGla;
        std::shared_ptr<const Ghoul2::AnimationConfig> mConfig;
        Skeleton mSource; ///< Bind skeleton of mGla.
    };

    /// Name of the transform a weapon hangs from, below the target's
    /// `Weapon Bone`; the driver rotates it so that the weapon follows the
    /// Jedi Academy blade.
    inline constexpr std::string_view sWeaponAimNodeName = "Jediwind Aim";
    /// Jedi Academy bone whose +Z is the saber blade in the right hand
    /// (docs/jediwind/formats.md, "Hand tags").
    inline constexpr std::string_view sSourceSaberBone = "rhang_tag_bone";
    inline constexpr std::string_view sTargetWeaponBone = "Weapon Bone";

    /// Rotation, in the frame of a bone whose model-space transform is
    /// `weaponBoneModel`, that turns the Morrowind weapon axis (+Y) onto
    /// `bladeDirection` (target model space). Shortest arc: the weapon keeps
    /// its roll about its own axis as far as possible.
    osg::Quat weaponAimRotation(const Matrix3x4& weaponBoneModel, const osg::Vec3f& bladeDirection);

    /// Finds, for every bone of `skeleton`, the scene node with the same name
    /// (case-insensitive) below `root`. Bones without a node map to nullptr.
    std::vector<osg::MatrixTransform*> findSceneBones(const Skeleton& skeleton, osg::Node& root);

    /// Per-actor driver. Installed as an update callback on the actor's
    /// skeleton root, it lets the native (Morrowind) controllers run first and
    /// then overwrites the driven bones with the retargeted Jedi Academy pose.
    ///
    /// The library and retargeter are shared and immutable; everything in
    /// this object belongs to one actor.
    class SceneDriver : public osg::NodeCallback
    {
    public:
        SceneDriver(std::shared_ptr<const AnimationLibrary> library, std::shared_ptr<const Retargeter> retargeter,
            std::vector<osg::MatrixTransform*> nodes);

        /// Starts a sequence from animation.cfg. `loop` forces looping even
        /// when the sequence does not loop by itself. Returns false when the
        /// sequence does not exist. A one-shot sequence fades back to native
        /// animation when it ends, unless `hold` keeps its last frame.
        bool play(std::string_view sequence, float speed = 1.f, bool loop = false, bool hold = false);
        /// Fades back to the native animation.
        void stop();
        /// Advances playback and the blend weight by `seconds` of game time.
        void advance(float seconds);

        /// True while the driver still affects the pose (playing or fading out).
        bool isActive() const { return mWeight > 0.f || mTargetWeight > 0.f; }
        bool isPlaying() const { return mTargetWeight > 0.f; }
        /// A one-shot sequence reached its end (and holds its last frame if
        /// it was played with `hold`).
        bool isSequenceFinished() const { return mSequence && mPlayer.isFinished(); }
        /// Jumps the current sequence to `fraction` (0..1) of its length.
        void setProgress(float fraction) { mPlayer.setProgress(fraction); }
        /// The animation library has this sequence.
        bool hasSequence(std::string_view sequence) const { return mLibrary->mConfig->find(sequence) != nullptr; }
        std::string_view getSequenceName() const;
        float getWeight() const { return mWeight; }

        /// Drive only the upper body (`Bip01 Spine` and its children except the thighs); the
        /// legs, pelvis and root motion fade back to the native animation over
        /// the fade time. Used for swings while the actor walks or runs.
        void setUpperBodyOnly(bool upperOnly) { mLowerBodyTarget = upperOnly ? 0.f : 1.f; }
        float getLowerBodyWeight() const { return mLowerBodyWeight; }
        /// Target bones outside the upper body (1 = lower body).
        const std::vector<char>& getLowerBodyMask() const { return mLowerBody; }
        /// Scene node bound to a target bone (diagnostics); nullptr if unresolved.
        const osg::MatrixTransform* boundNode(std::string_view name) const
        {
            const auto index = mRetargeter->getTarget().find(name);
            return index ? mNodes[*index] : nullptr;
        }
        /// Diagnostics: does the bound node still hold the driver's last write?
        /// (false = something changed it after the driver ran, or nothing written).
        bool boundNodeHoldsLastWrite(std::string_view name) const
        {
            const auto index = mRetargeter->getTarget().find(name);
            if (!index || !mNodes[*index] || !mHasWritten[*index])
                return false;
            return Matrix3x4::fromOsg(osg::Matrixf(mNodes[*index]->getMatrix())).mValues
                == mLastWritten[*index].mValues;
        }
        void setFadeSeconds(float seconds) { mFadeSeconds = seconds; }

        const AnimationLibrary& getLibrary() const { return *mLibrary; }
        const Retargeter& getRetargeter() const { return *mRetargeter; }
        /// The Jedi Academy pose the last applyToScene retargeted (source model
        /// space, one per GLA bone); empty before the first. For a reference model.
        std::span<const Matrix3x4> getSourcePose() const { return mSampler.mModel; }

        /// First person: drive only the arms (`Bip01 L/R Clavicle` and below). The
        /// rest of the body, the head and so the camera, keep the native pose. The
        /// arms keep their Jedi Academy place relative to the head, which carries
        /// the view's pitch, tilted up about the head's side axis and shifted by
        /// `armOffset` (actor axes at bind: +Y forward, +Z up), so the hands and
        /// the blade come up into view while the shoulders and upper arms stay
        /// below and behind it. The tilt brings the weapon hand to `handElevation`
        /// (radians; below the line of sight is negative) in the stance set by
        /// setStance, and holds through every swing of that stance; a stance that
        /// holds the hand close beside the head (Strong) also moves the arms
        /// forward, so the hand is at least a forearm's length in front of the eyes.
        void setFirstPerson(bool firstPerson, const osg::Vec3f& armOffset = {}, float handElevation = 0.f);
        /// First person: the fighting style's stance sequence, which sets the arm
        /// tilt. A new stance eases the tilt over to its own.
        void setStance(std::string_view sequence);
        /// First person: the current tilt of the arms (radians).
        float getArmPitch() const { return mArmPitch; }
        bool isFirstPerson() const { return mFirstPerson; }
        /// Target bones the first-person mode drives (1 = arm).
        const std::vector<char>& getArmMask() const { return mArms; }
        /// Time over which a new sequence blends in from the pose the previous one
        /// left (0: switch at once).
        void setCrossFadeSeconds(float seconds) { mCrossFadeSeconds = seconds; }
        /// Eased blend factor (0..1) for a linear fade progress: slow out, slow in.
        static float easeFade(float progress);

        /// Writes the current retargeted pose into the scene nodes. Called by
        /// the update callback after the native controllers; public for tests.
        void applyToScene();

        void operator()(osg::Node* node, osg::NodeVisitor* nv) override;

    private:
        std::shared_ptr<const AnimationLibrary> mLibrary;
        std::shared_ptr<const Retargeter> mRetargeter;
        std::vector<osg::MatrixTransform*> mNodes; ///< Indexed by target bone; owned by the scene graph.
        std::vector<int> mDriven;

        std::unique_ptr<Ghoul2::AnimationSequence> mSequence; ///< Stable address for mPlayer.
        Ghoul2::SequencePlayer mPlayer;
        GlaSampler mSampler;
        Pose mPose;
        /// What this driver wrote last frame. A node still holding exactly
        /// this value was not reset by a native controller, so its native
        /// pose is taken from the bind pose instead (no feedback/drift).
        std::vector<Matrix3x4> mLastWritten;
        std::vector<char> mHasWritten;

        float mWeight = 0.f;
        float mTargetWeight = 0.f;
        float mFadeSeconds = 0.2f;
        float mCrossFadeSeconds = 0.12f;
        float mCrossFade = 1.f; ///< progress from the previous sequence's pose to the new one
        std::vector<Matrix3x4> mCrossFrom; ///< the pose written when the new sequence started
        std::vector<char> mHasCrossFrom;
        bool mHold = false;
        std::vector<char> mLowerBody; ///< Indexed by target bone.
        std::vector<float> mBoneWeights; ///< Scratch for masked applies.
        float mLowerBodyWeight = 1.f;
        float mLowerBodyTarget = 1.f;

        std::vector<int> mOrder; ///< Target bones, parents first.
        bool mFirstPerson = false;
        std::vector<char> mArms; ///< Indexed by target bone.
        int mHeadBone = -1;
        osg::Vec3f mArmOffsetHead; ///< The arm offset, in the head's frame.
        osg::Vec3f mArmPitchAxis; ///< The actor's side axis, in the head's frame.
        Matrix3x4 mHeadBindRotation; ///< The head's frame to actor axes, at bind.
        float mHandElevation = 0.f;
        std::string mStance;
        float mStanceTilt = 0.f;
        float mStanceForward = 0.f;
        float mArmPitch = 0.f;
        float mArmForward = 0.f;
        osg::Vec3f mForwardHead; ///< The actor's forward axis, in the head's frame.
        bool mArmPitchSet = false;
        /// The tilt and the forward push (see setFirstPerson) for a pose, given in model space.
        std::pair<float, float> armPlacement(std::span<const Matrix3x4> model) const;
        float mStep = 0.f; ///< Seconds advanced since the last apply.
        std::vector<Matrix3x4> mNative, mPoseModel, mNativeModel; ///< First-person scratch.
        /// First person: JA model space to where the arms are drawn (identity otherwise).
        Matrix3x4 mArmRemap;
        void placeArms(float weight);

        int mSourceSaberBone = -1;
        int mTargetWeaponBone = -1;
        osg::observer_ptr<osg::MatrixTransform> mWeaponAim;
        bool mWeaponAimWritten = false;
        void aimWeapon(std::span<const Matrix3x4> source);
        void resetWeaponAim();
        osg::MatrixTransform* findWeaponAim();
    };
}

#endif
