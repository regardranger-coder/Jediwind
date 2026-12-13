#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_RETARGETER_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_RETARGETER_H

#include "carriedblend.hpp"

#include <components/jediwind/ghoul2/transform.hpp>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Retarget
{
    using Ghoul2::Matrix3x4;

    /// A skeleton reduced to what retargeting needs: names, hierarchy and the
    /// bind pose. Built from a Ghoul2 GLA (source) or a Morrowind NIF/OSG
    /// skeleton (target); never replaces either.
    struct Skeleton
    {
        std::vector<std::string> mNames;
        std::vector<int> mParents; ///< -1 for roots.
        std::vector<Matrix3x4> mBindLocal; ///< Parent-relative bind transforms.
        std::vector<Matrix3x4> mBindModel; ///< Model-space bind transforms (derived).

        std::optional<int> find(std::string_view name) const;
        /// Fills mBindModel from mBindLocal; throws on cycles or bad parents.
        void computeModelSpace();
        /// Bones ordered so that parents precede children.
        std::vector<int> topologicalOrder() const;
    };

    enum class MappingMode
    {
        /// Target bone frame follows the source bone frame after rest-pose
        /// alignment (bone directions match the source pose).
        Aim,
        /// Source rotation *change* since its bind pose is applied to the
        /// target's own bind pose. Uses decoded GLA bone rotations, which do
        /// not follow the joints on retail data (docs/jediwind/formats.md);
        /// kept for custom sources, not used by the built-in profiles.
        Delta,
        /// Like Delta, but the rotation change is measured from a frame built
        /// from source joint *positions* (forward = A->B, side = C->D).
        /// Preserves the target's own bind shape (heads, beast thighs).
        Orient,
    };

    struct BoneMapping
    {
        std::string mSource;
        std::string mTarget;
        MappingMode mMode = MappingMode::Aim;
        std::string mSourceAim; ///< Aim: child joint defining the source bone direction. Orient: forward end.
        std::string mTargetAim; ///< Aim: child joint defining the target bone direction.
        /// Optional source joints whose direction (A->B) fixes the twist about
        /// the aim axis (Aim) or the side axis (Orient). Empty = derive twist
        /// from the source bone rotation.
        std::string mSideA;
        std::string mSideB;
        std::string mForwardFrom; ///< Orient: forward start joint.
        /// Aim only, optional: a second twist reference. Each reference is weighted by
        /// how far it is from parallel to the aim, so a nearly parallel line (an
        /// ill-conditioned twist) hands over to the other one instead of spinning the bone.
        std::string mSideA2;
        std::string mSideB2;
    };

    enum class RootTranslation
    {
        None, ///< Keep the target's own root placement.
        Vertical, ///< Copy height changes only (crouch, jump arcs); no horizontal root motion.
        Full, ///< Copy all root motion (scripted use only; can fight collision).
    };

    /// Data-driven description of how one source skeleton drives one family of
    /// target skeletons (e.g. "humanoid", "beast"). Loaded from text so mod
    /// authors can add profiles for custom races.
    struct Profile
    {
        std::string mName;
        float mBasisRotationZDegrees = 0; ///< Source -> target axis change (rotation about +Z).
        std::string mSourceRoot;
        std::string mTargetRoot; ///< Node receiving root translation (e.g. "Bip01").
        std::string mTargetRootReference; ///< Joint whose height scales root motion (e.g. "Bip01 Pelvis").
        RootTranslation mRootTranslation = RootTranslation::Vertical;
        /// The floor root motion is measured from: a standing source sequence
        /// (its first frame) and the left and right foot joints of each skeleton.
        /// Without it, heights count from the source bind pose, whose floor
        /// need not be the animations' floor.
        std::string mGroundSequence;
        std::array<std::string, 2> mSourceFeet;
        std::array<std::string, 2> mTargetFeet;
        std::vector<BoneMapping> mBones;

        /// Parses the profile text format (see docs/jediwind/retargeting.md).
        static Profile parse(std::string_view text);
    };

    /// A target pose: parent-relative transform for every target bone.
    struct Pose
    {
        std::vector<Matrix3x4> mLocal;
    };

    /// Immutable binding of one profile to one concrete source and target
    /// skeleton. Thread-safe to share between actors; all per-frame state is
    /// passed in by the caller.
    class Retargeter
    {
    public:
        Retargeter(const Profile& profile, const Skeleton& source, const Skeleton& target,
            std::span<const Matrix3x4> groundPose = {});
        ///< `groundPose`: the source model pose of the profile's ground sequence
        /// (empty: no ground correction).
        /// How far the source animations' floor lies above the source bind
        /// pose's floor (negative: below), as measured from the ground pose.
        float getSourceGroundShift() const { return mSourceGroundShift; }

        /// Source animation for one instant, as model-space transforms of
        /// every source bone (same indexing as the source skeleton).
        /// `pose` must hold the target's current native pose; mapped bones are
        /// overwritten, unmapped bones (tails, toes, attachment nodes, body
        /// part nodes) keep their native transform. `weight` blends between
        /// the native pose (0) and the retargeted pose (1). `boneWeights`, if
        /// not empty, holds one extra factor per target bone (masks: 0 keeps a
        /// bone native, for example the legs while the upper body swings).
        /// `blends`, if not empty, holds the caller's state of each target bone's blend
        /// with the native pose: needed wherever a fade plays over several frames.
        void apply(std::span<const Matrix3x4> sourceModel, Pose& pose, float weight = 1.f,
            std::span<const float> boneWeights = {}, std::span<SteadyBlend> blends = {}) const;

        /// Target bones that this binding drives (for masking/diagnostics).
        std::vector<int> drivenBones() const;
        /// Profile entries whose bones are missing from either skeleton.
        const std::vector<std::string>& getUnresolved() const { return mUnresolved; }
        const Skeleton& getTarget() const { return mTarget; }
        /// A source (model-space) direction in target model coordinates.
        osg::Vec3f toTargetDirection(const osg::Vec3f& sourceDirection) const;
        /// And back: a target model direction in source (model-space) coordinates.
        osg::Vec3f toSourceDirection(const osg::Vec3f& targetDirection) const;
        /// Source model space to target model space for drawing the source
        /// itself beside the target (a reference model): the floor of the
        /// source animations onto the target's origin, the axis change, and the
        /// root motion scale (relative hip height).
        Matrix3x4 sourceToTargetPlacement() const;
        /// Target size over source size (relative hip height): source lengths and
        /// speeds times this are the target's.
        float getRootScale() const { return mRootScale; }
        int getTranslationRoot() const { return mTargetRoot; }

    private:
        struct Binding
        {
            int mSource;
            int mTarget;
            MappingMode mMode;
            /// Delta: R_target_model = Delta' * mOffset.
            /// Aim:   R_target_model = F(now) * mOffset, F built from the source joint direction.
            Matrix3x4 mOffset;
            int mSourceAim = -1;
            int mForwardFrom = -1; ///< Orient: forward = mForwardFrom -> mSourceAim.
            int mSideA = -1;
            int mSideB = -1;
            int mSideA2 = -1; ///< Aim: second twist reference (-1 = none).
            int mSideB2 = -1;
            Matrix3x4 mOffset2; ///< Aim: mOffset for the second twist reference.
            osg::Vec3f mTwistReference; ///< Aim without side: secondary axis of the source bind frame (target coords).
        };

        /// Source joint direction a -> b, converted to target coordinates.
        osg::Vec3f sourceDirection(std::span<const Matrix3x4> sourceModel, int a, int b) const;

        Matrix3x4 mBasis; ///< Rotation-only, source -> target coordinates.
        Matrix3x4 mBasisInverse;
        Skeleton mSource;
        Skeleton mTarget;
        std::vector<int> mOrder;
        std::vector<int> mBindingOfTarget; ///< target bone -> index into mBindings or -1
        std::vector<Binding> mBindings;
        int mSourceRoot = -1;
        int mTargetRoot = -1;
        float mRootScale = 1.f;
        float mSourceGroundShift = 0.f;
        float mSourceFloor = 0.f; ///< Height of the source animations' floor (source model space).
        RootTranslation mRootTranslation = RootTranslation::None;
        std::vector<std::string> mUnresolved;
    };

    /// Rotation part of an affine transform (translation dropped).
    Matrix3x4 rotationOnly(const Matrix3x4& m);
    /// Orthonormal frame whose X axis is `aim` and whose plane contains `reference`.
    Matrix3x4 frameFromAim(const osg::Vec3f& aim, const osg::Vec3f& reference);
    /// Blends two rigid transforms (slerp rotation, lerp translation).
    Matrix3x4 blendRigid(const Matrix3x4& a, const Matrix3x4& b, float t);
    /// The same as one frame of a fade, keeping the way round.
    Matrix3x4 blendRigid(const Matrix3x4& a, const Matrix3x4& b, float t, SteadyBlend& fade);
}

#endif
