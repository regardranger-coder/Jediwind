#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_SCENEDRIVER_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_SCENEDRIVER_H

#include "carriedblend.hpp"
#include "ghoul2source.hpp"
#include "groundfit.hpp"
#include "ragdoll.hpp"
#include "retargeter.hpp"

#include <components/jediwind/combat/swingmotion.hpp>
#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/playback.hpp>

#include <osg/Callback>
#include <osg/MatrixTransform>
#include <osg/Quat>
#include <osg/observer_ptr>

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <map>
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
    /// Dual wielding: the same for the saber in the left hand. The aim node hangs (below a
    /// translation to the palm) from the target's left hand bone.
    inline constexpr std::string_view sOffhandAimNodeName = "Jediwind Aim Left";
    inline constexpr std::string_view sSourceOffhandBone = "lhang_tag_bone";
    inline constexpr std::string_view sTargetOffhandBone = "Bip01 L Hand";

    /// Rotation, in the frame of a bone whose model-space transform is
    /// `weaponBoneModel`, that turns the Morrowind weapon axis (+Y) onto
    /// `bladeDirection` (target model space). Shortest arc: the weapon keeps
    /// its roll about its own axis as far as possible.
    osg::Quat weaponAimRotation(const Matrix3x4& weaponBoneModel, const osg::Vec3f& bladeDirection);
    /// The turn of a gun held in that hand: its grip line (the weapon's +Y) along `gripDirection` and its
    /// barrel (+X) as near `barrelDirection` as that allows. Model space; falls back to weaponAimRotation.
    osg::Quat weaponAimFrame(const Matrix3x4& weaponBoneModel, const osg::Vec3f& gripDirection,
        const osg::Vec3f& barrelDirection);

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
        /// `blendSeconds`: how long it blends in from the pose on screen (0 or less: as
        /// setCrossFadeSeconds says); `settle`: fast at first, then easing to rest.
        /// The motion under way runs on into the blend and dies down there, so the body does
        /// not stop between two moves; `carry`: how much of it (0: something stopped it).
        bool play(std::string_view sequence, float speed = 1.f, bool loop = false, bool hold = false,
            float blendSeconds = 0.f, bool settle = false, float carry = 1.f);
        /// Fades back to the native animation (or to the movement layer).
        void stop();

        /// Movement layer: a looping sequence (walk, run, strafe, turn, crouch,
        /// swim, fall) under the one play() starts. It replaces the native pose of
        /// every driven bone (or, see setBaseUpperBody, of the lower body only),
        /// and what play() starts blends over it: a swing or gesture limited to the
        /// upper body (setUpperBodyOnly) leaves the legs to this layer instead of
        /// the native animation. A new sequence crosses over from the old one in
        /// the fade time, starting at the same point of its cycle; one that comes
        /// while two are still crossing blends in from the legs as they are. Not used in
        /// first person. Returns false when the sequence does not exist.
        bool playBase(std::string_view sequence, float speed = 1.f, bool loop = true);
        bool isBaseFinished() const { return mBasePlayer.isFinished(); }
        /// Fades the movement layer out (back to the native animation).
        void stopBase() { mBaseTargetWeight = 0.f; }
        /// The movement layer also drives the upper body (spine, arms, head), or
        /// only the pelvis and legs (while the arms hold a bow or cast natively).
        void setBaseUpperBody(bool upperBody) { mBaseUpperTarget = upperBody ? 1.f : 0.f; }
        std::string_view getBaseSequenceName() const;
        float getBaseWeight() const { return mBaseWeight; }
        /// Movement layer: turns the pelvis and legs about the vertical by `radians`
        /// (positive to the left, as a rotation about +Z) while the chest, arms and
        /// head keep facing ahead; the lower spine takes half of the twist. With it a
        /// forward or backward gait travels along a diagonal, the way Jedi Academy
        /// turns the legs under the torso, and the feet do not slide. The turn eases
        /// to a new value, and gives way to a sequence that drives the legs itself.
        void setBaseLegsYaw(float radians) { mLegsYawTarget = radians; }
        float getBaseLegsYaw() const { return mLegsYaw; }
        /// Time the Jedi Academy layers take to cross into each other: one gait into
        /// the next, the legs between a full-body sequence and the movement layer, a
        /// sequence over a running movement layer. Fades to and from native
        /// animation keep the fade time (setFadeSeconds).
        void setLayerFadeSeconds(float seconds) { mLayerFadeSeconds = seconds; }
        /// The sequence play() starts also takes the skeleton root (`Bip01`) to
        /// its rest pose, so a native fall or death under a Jedi Academy one
        /// does not tip the body twice. getRootRestWeight is how far, with fades.
        void setRootAtRest(bool atRest) { mRootAtRest = atRest; }
        float getRootRestWeight() const { return std::max(mBaseWeight, mRootAtRest ? mWeight : 0.f); }
        /// Finds the ground along a world-space segment (from above to below);
        /// nullopt where there is none.
        using GroundProbe = std::function<std::optional<osg::Vec3f>(const osg::Vec3f& from, const osg::Vec3f& to)>;
        /// While the root is held at rest (a fall, a death), a body going down
        /// lies on the ground the probe finds instead of on flat ground
        /// (fitToGround). The ground is sampled again when the body moves.
        /// An empty probe turns this off.
        void setGroundProbe(GroundProbe probe)
        {
            mGroundProbe = std::move(probe);
            mGround.clear();
        }
        /// Finds what a world-space segment runs into: the point and the surface's
        /// normal there; nullopt for nothing.
        using WallProbe
            = std::function<std::optional<std::pair<osg::Vec3f, osg::Vec3f>>(const osg::Vec3f& from, const osg::Vec3f& to)>;
        /// Walls for the ragdoll (it has the ground from the ground probe).
        void setWallProbe(WallProbe probe) { mWallProbe = std::move(probe); }
        /// A death: while the root is held at rest and there is a ground probe,
        /// the body falls by itself, mixed with the sequence it dies with
        /// (retarget/ragdoll.hpp): it follows the sequence until that has it
        /// toppling, then falls by itself. A sequence already at its end (a
        /// body found dead) comes to rest at once. `push`: a shove away from the
        /// blow, in units per second, in the actor's own axes (+Y forward).
        void setRagdoll(bool enabled, const osg::Vec3f& push = {});
        bool isRagdoll() const { return mRagdollOn; }
        /// After setRagdoll, with the sequence at its end: the body lies as it did when
        /// getRagdollPoints gave `points`, instead of coming to rest anew.
        void layRagdoll(std::vector<osg::Vec3f> points) { mRagdollLaid = std::move(points); }
        /// The body moves by itself and has come to rest.
        bool isRagdollAtRest() const { return isRagdollAlone() && mRagdoll->isAsleep(); }
        /// A blow to the falling or lying body, in world space: where it lands,
        /// and the speed it gives what is there (Ragdoll::strike); with
        /// `whole`, the speed the whole body is thrown at (Ragdoll::toss).
        /// Given with the next frame.
        void strikeRagdoll(const osg::Vec3f& at, const osg::Vec3f& velocity, bool whole);
        /// Holds the body up by the chest at `at` (world) for `seconds`; call
        /// again to keep holding or to move it. Let go, it keeps its speed.
        void holdRagdoll(const osg::Vec3f& at, float seconds);
        /// The body's points in world space (Ragdoll::Point), empty before it starts.
        std::vector<osg::Vec3f> getRagdollPoints() const;
        /// The body has left its animation and moves by itself.
        bool isRagdollAlone() const;
        /// The body, once it has started (diagnostics, tests).
        const Ragdoll* getRagdoll() const { return mRagdoll.get(); }
        /// How fast a movement loop carries the feet over the ground when played
        /// at speed 1, in target units per second: the travel of the lower
        /// (planted) foot over one cycle, scaled by the retargeter's root scale.
        /// 0 for an unknown sequence. Measured once per sequence.
        float groundSpeed(std::string_view sequence);
        /// How long a sequence runs at speed 1, in seconds (0: unknown).
        float sequenceDuration(std::string_view sequence) const;
        /// Advances playback and the blend weight by `seconds` of game time.
        void advance(float seconds);

        /// True while the driver still affects the pose (playing or fading out).
        bool isActive() const
        {
            return mWeight > 0.f || mTargetWeight > 0.f || mBaseWeight > 0.f || mBaseTargetWeight > 0.f;
        }
        bool isPlaying() const { return mTargetWeight > 0.f; }
        /// A one-shot sequence reached its end (and holds its last frame if
        /// it was played with `hold`).
        bool isSequenceFinished() const { return mSequence && mPlayer.isFinished(); }
        /// Jumps the current sequence to `fraction` (0..1) of its length.
        void setProgress(float fraction) { mPlayer.setProgress(fraction); }
        /// Shows the current sequence in full from now on, without fading or blending in.
        void skipFade();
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
        std::span<const Matrix3x4> getSourcePose() const
        {
            return baseActive() && mWeight <= 0.f ? mBaseSampler.mModel : mSampler.mModel;
        }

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
        /// The held weapon is a gun: the aim node takes the hand's whole turn, so the barrel points where
        /// the hand does (weaponAimFrame), not only the grip's line.
        /// With `ahead` (a gun brought up to aim) the barrel points straight ahead of the body.
        void setAimBarrel(bool barrel, bool ahead = false)
        {
            mAimBarrel = barrel;
            mAimBarrelAhead = ahead;
        }
        /// First person: how the view is turned up or down (actor axes). With it the arms hang from
        /// the head's place and this turn alone: the head of Morrowind's own animation, which
        /// nobody sees, turns at once when an attack starts or ends, and would take them along.
        void setViewTurn(const osg::Quat& turn) { mViewTurn = turn; }
        /// Target bones the first-person mode drives (1 = arm).
        const std::vector<char>& getArmMask() const { return mArms; }
        /// Time over which a new sequence blends in from the pose the previous one
        /// left (0: switch at once).
        /// A one-shot sequence shorter than twice this (a fast swing, a guard
        /// pose) blends in over half of its own length instead, but not under
        /// `sMinCrossFadeSeconds`, so the blend does not eat the swing.
        void setCrossFadeSeconds(float seconds) { mCrossFadeSeconds = seconds; }
        static constexpr float sMinCrossFadeSeconds = 0.08f;
        /// The blend-in time play() gives a sequence of `length` seconds at its
        /// playback speed (0 or less: unknown, a held pose).
        static float crossFadeFor(float setting, float length, bool oneShot);
        /// Eased blend factor (0..1) for a linear fade progress: slow out, slow in.
        static float easeFade(float progress);
        /// The other curve: most of the way at once, then settling.
        static float settleFade(float progress);

        /// Turns the weapon in the hand so that its blade points at `point` (world), by at most
        /// `maxAngle` radians: the crossed blades of a saber lock. Eases in, and stays until cleared.
        void setWeaponTarget(const osg::Vec3f& point, float maxAngle);
        void clearWeaponTarget() { mWeaponTarget.reset(); }
        /// The weapon's aim the pose gives on its own, before any turn toward a target.
        const osg::Quat& getNaturalAim() const { return mNaturalAim; }

        /// Procedural swing motion (combat/swingmotion.hpp), third person only: until
        /// cleared, the sequence play() started is bent before it is retargeted. The
        /// variation turns the arms with the blade about the chest and leans and twists
        /// the chest; it eases in and out, so the pose never jumps. The weight makes the
        /// blade follow its authored path on a spring: both arms turn about the chest as
        /// one, so a two-handed grip holds, and the wrist gives a little more to the
        /// blade alone. The legs are not touched. Nothing happens in first person or
        /// once the body falls by itself.
        void setSwingMotion(const Combat::SwingVariation& variation, const Combat::BladeWeight& weight);
        void clearSwingMotion();
        bool hasSwingMotion() const { return mMotionOn; }
        /// How far the weighted blade is from its authored place now (source model space).
        const osg::Quat& getBladeLag() const { return mBladeLag; }
        /// A contact knocks the blade, and the arms with it, about the chest: `spin` in radians
        /// per second about the world's axes (Combat::knockSpin). It springs back by itself, over
        /// whatever plays meanwhile. Not in first person, nor once the body falls by itself.
        void strikeBlade(const osg::Vec3f& spin, const Combat::RecoilSpring& spring);
        /// The sequence play() started goes on at `rate` of its speed (a blade held back by what
        /// it cuts through), easing over; the next play() is back at full speed.
        void setSwingRate(float rate) { mSwingRateTarget = rate; }
        float getSwingRate() const { return mSwingRate; }
        /// How far contacts have the blade knocked aside now (in the world).
        osg::Quat getBladeRecoil() const { return mBladeRecoil.getTurn(); }
        /// The sequence play() started is bent down (or, negative, up) by `radians` above the waist,
        /// spread over the spine (Combat::sSwingPitchShares): a swing follows the view. It eases to
        /// a new value. Third person only, as the swing motion.
        void setViewPitch(float radians) { mViewPitchTarget = radians; }
        float getViewPitch() const { return mViewPitch; }
        /// The variation as far as it has eased in.
        const Combat::SwingVariation& getSwingVariation() const { return mVariation; }

        /// Writes the current retargeted pose into the scene nodes. Called by
        /// the update callback after the native controllers; public for tests.
        void applyToScene();

        void operator()(osg::Node* node, osg::NodeVisitor* nv) override;

    private:
        std::shared_ptr<const AnimationLibrary> mLibrary;
        std::shared_ptr<const Retargeter> mRetargeter;
        std::vector<osg::MatrixTransform*> mNodes; ///< Indexed by target bone; owned by the scene graph.
        std::vector<int> mDriven;
        std::vector<bool> mMapped; ///< Bones with an action mapping, excluding movement-only rest joints.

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
        float mCrossSeconds = 0.12f; ///< the blend-in time of the sequence playing
        float mLayerFadeSeconds = 0.14f;
        float mCrossFade = 1.f; ///< progress from the previous sequence's pose to the new one
        /// What was written last frame, as blends take it: relative to the parent, but the
        /// first-person shoulders to the view (heldFrame).
        std::vector<BoneTransform> mLastHeld;
        std::vector<CarriedBlend> mCross; ///< from the pose written when the new sequence started
        std::vector<char> mHasCross;
        std::vector<Momentum> mMomentum; ///< per target bone, how it moved over the last frame
        Momentum mAimMomentum, mOffhandAimMomentum;
        float mWriteStep = 0.f; ///< seconds advanced since the pose was last written
        bool mHold = false;
        std::vector<char> mLowerBody; ///< Indexed by target bone.
        std::vector<float> mBoneWeights; ///< Scratch for masked applies.
        float mLowerBodyWeight = 1.f;
        float mLowerBodyTarget = 1.f;

        std::vector<int> mOrder; ///< Target bones, parents first.
        bool mFirstPerson = false;
        bool mAimBarrel = false;
        bool mAimBarrelAhead = false;
        std::vector<char> mArms; ///< Indexed by target bone.
        int mHeadBone = -1;
        osg::Vec3f mArmOffsetHead; ///< The arm offset, in the head's frame.
        osg::Vec3f mArmPitchAxis; ///< The actor's side axis, in the head's frame.
        Matrix3x4 mHeadBindRotation; ///< The head's frame to actor axes, at bind.
        std::optional<osg::Quat> mViewTurn;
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
        Matrix3x4 mArmView; ///< where placeArms hung the arms: the head's place, the view's turn
        /// From a bone's parent to the frame its blends are kept in; nullopt: the parent itself.
        /// First person: the neck is Morrowind's and jumps as its animations change.
        std::optional<Matrix3x4> heldFrame(int bone) const;

        int mSourceSaberBone = -1;
        int mTargetWeaponBone = -1;
        osg::observer_ptr<osg::MatrixTransform> mWeaponAim;
        bool mWeaponAimWritten = false;
        // Blends of the aim are kept as the blade stands in the hand, not as it is turned
        // under the weapon bone: that bone is Morrowind's, and jumps as its animations change.
        osg::Quat mLastAim; ///< the blade's turn in the hand last written
        osg::Quat mWeaponBoneTurn; ///< the weapon bone's own, under it
        bool mCrossAims = false; ///< there was a blade to cross-fade from
        bool mCrossOffhandAims = false;
        osg::Quat mNaturalAim; ///< the same without the turn toward mWeaponTarget
        std::optional<osg::Vec3f> mWeaponTarget;
        float mWeaponTargetAngle = 0.f;
        osg::Quat mWeaponTargetTurn; ///< as far as it has eased in
        float mWeaponTargetStep = 0.f; ///< seconds advanced since it was last eased
        static constexpr float sWeaponTargetEaseSeconds = 0.05f; ///< its time constant
        bool mCrossSettle = false;
        void turnWeaponToTarget();
        CarriedBlend mCrossAim; ///< the aim's own cross-fade (the blade follows the body's blend)
        /// Where a saber points under the movement layer alone, for one hand (turn in the hand).
        struct LayerAim
        {
            osg::Quat mLast;
            Momentum mMomentum;
            CarriedBlend mCross; ///< from the gait before
            SteadyAim mBaseTurn; ///< the layer's own aim
            SteadyAim mMainTurn; ///< and that of what play() started
            SteadyBlend mOverNative; ///< the layer's fade
            SteadyBlend mMainOver; ///< the fade of what play() started
            bool mShown = false;
        };
        std::array<LayerAim, 2> mLayerAims; ///< right hand, left hand
        /// What the saber poses are taken from this frame. Empty: that layer does not show.
        struct AimSources
        {
            std::span<const Matrix3x4> mMain;
            float mWeight = 0.f;
            std::span<const Matrix3x4> mBase;
            float mBaseWeight = 0.f;
            float mCross = 1.f;
        };
        /// The turn in the hand that points the saber as the sequence has it, over the
        /// movement layer's, over the native one, `boneTurn` (the turn of `targetBone` itself
        /// in the hand); without the sequence's cross-fade.
        osg::Quat layeredAim(int sourceBone, int targetBone, const osg::Quat& boneTurn, const AimSources& sources,
            LayerAim& layer);
        void aimWeapon(const AimSources& sources);
        // The off hand's saber, aimed the same way (no target turn).
        int mSourceOffhandBone = -1;
        int mTargetOffhandBone = -1;
        osg::observer_ptr<osg::MatrixTransform> mOffhandAim;
        bool mOffhandAimWritten = false;
        osg::Quat mLastOffhandAim;
        CarriedBlend mCrossOffhandAim;
        osg::MatrixTransform* findOffhandAim();
        void aimOffhand(const AimSources& sources);

        std::unique_ptr<Ghoul2::AnimationSequence> mBaseSequence;
        Ghoul2::SequencePlayer mBasePlayer;
        GlaSampler mBaseSampler;
        std::unique_ptr<Ghoul2::AnimationSequence> mBasePrevious; ///< crossed over from
        Ghoul2::SequencePlayer mBasePreviousPlayer;
        GlaSampler mBasePreviousSampler;
        bool mRootAtRest = false;
        GroundProbe mGroundProbe;
        GroundGrid mGround;
        std::optional<GroundFitBones> mGroundBones;
        bool mGroundBonesLooked = false;
        osg::Matrixd mWorld; ///< the driven node's local-to-world, this frame
        osg::Matrixd mGroundWorld; ///< mWorld when the ground was sampled
        void fitGround(float weight);
        WallProbe mWallProbe;
        bool mRagdollOn = false;
        bool mRagdollBonesLooked = false;
        std::optional<RagdollBones> mRagdollBones;
        std::unique_ptr<Ragdoll> mRagdoll;
        osg::Vec3f mRagdollPush;
        std::vector<osg::Vec3f> mRagdollLaid; ///< world space, for its first frame
        struct RagdollBlow
        {
            osg::Vec3f mAt;
            osg::Vec3f mVelocity;
            bool mWhole;
        };
        std::vector<RagdollBlow> mRagdollBlows; ///< world space, for the next frame
        osg::Vec3f mRagdollHeldAt;
        float mRagdollHeld = 0.f; ///< seconds it is still held up
        osg::Matrixd mRagdollWorld; ///< mWorld when the body last moved
        osg::Vec3f mRagdollCarried; ///< how fast its actor was moving, in model space
        bool mGroundDeep = false; ///< sampled for a body on its own
        osg::Vec2f mGroundCentre; ///< middle of the ground grid, in the model space of mGroundWorld
        void sampleGround(const osg::Vec2f& centre, float top, float bottom, float missing, bool extend);
        float groundUnder(float x, float y) const;
        float mRagdollSeconds = 0.f; ///< advanced since the body last moved
        bool mRagdollAtRest = false; ///< logged as at rest
        void fallRagdoll();
        void logRagdollRest();
        float mBaseCrossFade = 1.f;
        std::vector<Matrix3x4> mBaseShown; ///< the layer's own pose, last frame
        std::vector<Momentum> mBaseMomentum; ///< and how it moved
        std::vector<CarriedBlend> mBaseCross;
        std::vector<SteadyBlend> mGaitBlends; ///< per target bone: one gait into the next
        std::vector<SteadyBlend> mBaseBlends; ///< the movement layer over the native pose
        std::vector<SteadyBlend> mMainBlends; ///< what play() started over what is below it
        bool mBaseCarried = false; ///< crossing from mBaseCross, not from mBasePrevious
        float mBaseWeight = 0.f;
        float mBaseTargetWeight = 0.f;
        float mBaseUpper = 0.f;
        float mBaseUpperTarget = 1.f;
        Pose mBasePose; ///< Scratch: the sequence crossed over from.
        std::vector<Matrix3x4> mBaseNative; ///< Scratch: the native pose.
        std::vector<float> mBaseBoneWeights; ///< Per target bone, this frame.
        std::map<std::string, float, std::less<>> mGroundSpeeds;
        float mLegsYaw = 0.f;
        float mLegsYawTarget = 0.f;
        /// Per target bone: the share of the legs' turn its model-space rotation
        /// takes (pelvis and lowest spine 1, the next spine 0.5, the one above 0);
        /// below 0 the bone just follows its parent. Empty: the skeleton has no spine chain.
        std::vector<float> mLegsYawShare;
        std::vector<Matrix3x4> mYawModel, mYawTurned; ///< Scratch.
        void applyLegsYaw(float radians);
        bool baseActive() const { return !mFirstPerson && mBaseSequence && mBaseWeight > 0.f; }
        /// Writes the movement layer into mPose (which holds the native pose).
        std::span<const Matrix3x4> applyBase();
        void resetWeaponAim();
        osg::MatrixTransform* findWeaponAim();

        // Procedural swing motion (setSwingMotion).
        static constexpr float sVariationEaseSeconds = 0.05f; ///< a variation's time constant
        static constexpr float sMotionFadeSeconds = 0.15f; ///< the blade's weight comes and goes
        static constexpr float sBladeReach = 24.f; ///< along the blade, where its weight is felt (source units)
        static constexpr float sRecoilWristShare = 0.35f; ///< a knock turns the blade in the hand, too
        void applyViewPitch();
        float mViewPitchTarget = 0.f;
        float mViewPitch = 0.f;
        std::array<int, 3> mSourceSpine{ -1, -1, -1 }; ///< source bones: lower back, upper back, chest
        std::array<std::vector<char>, 3> mSourceAbove; ///< what each of them carries, itself included
        bool mMotionOn = false;
        Combat::SwingVariation mVariationTarget;
        Combat::SwingVariation mVariation;
        Combat::BladeWeight mBladeWeight;
        Combat::BladeInertia mBladeInertia;
        float mMotionAmount = 0.f; ///< how far the blade's weight is in, 0..1
        float mMotionStep = 0.f; ///< seconds advanced since the motion was last applied
        osg::Quat mBladeLag;
        Combat::BladeRecoil mBladeRecoil;
        static constexpr float sSwingRateEaseSeconds = 0.015f; ///< a swing rate's time constant
        float mSwingRate = 1.f;
        float mSwingRateTarget = 1.f;
        std::vector<char> mSourceArms; ///< source bones: the clavicles and below, and the sabers
        std::vector<char> mSourceChest; ///< source bones: the upper spine and all it carries
        int mSourceArmPivot = -1; ///< the arms turn about this source bone
        int mSourceChestPivot = -1; ///< the chest about this one
        /// Bends the sampled source pose (mSampler.mModel) in place.
        void applySwingMotion();
        void applyBladeWeight(float seconds);
        /// Turns the arms with the blade about the chest by `turn` (in the world) times `amount`,
        /// and the blade alone by `wristShare` of that again. Returns the arms' turn, source space.
        osg::Quat turnArms(const osg::Quat& turn, float amount, float wristShare);
    };
}

#endif
