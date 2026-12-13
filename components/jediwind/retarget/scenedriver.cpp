#include "scenedriver.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/combat/bladeclash.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/nifosg/matrixtransform.hpp>
#include <components/sceneutil/skeleton.hpp>

#include <osg/Math>
#include <osg/NodeVisitor>
#include <osg/Transform>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>
#include <unordered_map>

namespace Jediwind::Retarget
{
    namespace
    {
        class CollectTransforms : public osg::NodeVisitor
        {
        public:
            CollectTransforms()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            void apply(osg::MatrixTransform& node) override
            {
                if (!node.getName().empty())
                    mByName.emplace(Misc::StringUtils::lowerCase(node.getName()), &node);
                traverse(node);
            }

            std::unordered_map<std::string, osg::MatrixTransform*> mByName;
        };

        void writeLocal(osg::MatrixTransform& node, const Matrix3x4& local)
        {
            if (auto* nif = dynamic_cast<NifOsg::MatrixTransform*>(&node))
            {
                // Keep NIF's separate rotation/scale bookkeeping consistent.
                nif->setRotation(rotationOnly(local).toOsg().getRotate());
                nif->setTranslation(local.translation());
            }
            else
                node.setMatrix(local.toOsg());
        }

        Matrix3x4 readLocal(const osg::MatrixTransform& node)
        {
            return Matrix3x4::fromOsg(osg::Matrixf(node.getMatrix()));
        }

        BoneTransform toRigid(const Matrix3x4& local)
        {
            return { rotationOnly(local).toOsg().getRotate(), local.translation() };
        }

        /// A shorter step than this says nothing about how fast something moves.
        constexpr float sShortestStep = 1e-4f;
    }

    std::vector<osg::MatrixTransform*> findSceneBones(const Skeleton& skeleton, osg::Node& root)
    {
        CollectTransforms visitor;
        root.accept(visitor);
        std::vector<osg::MatrixTransform*> nodes(skeleton.mNames.size(), nullptr);
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            // First match in traversal order wins (equipment parts never
            // reuse skeleton bone names in vanilla data).
            const auto it = visitor.mByName.find(Misc::StringUtils::lowerCase(skeleton.mNames[i]));
            if (it != visitor.mByName.end())
                nodes[i] = it->second;
        }
        return nodes;
    }

    SceneDriver::SceneDriver(std::shared_ptr<const AnimationLibrary> library,
        std::shared_ptr<const Retargeter> retargeter, std::vector<osg::MatrixTransform*> nodes)
        : mLibrary(std::move(library))
        , mRetargeter(std::move(retargeter))
        , mNodes(std::move(nodes))
        , mDriven(mRetargeter->drivenBones())
        , mPose{ mRetargeter->getTarget().mBindLocal }
        , mLastWritten(mNodes.size())
        , mHasWritten(mNodes.size(), 0)
        , mLastHeld(mNodes.size())
        , mCross(mNodes.size())
        , mHasCross(mNodes.size(), 0)
        , mMomentum(mNodes.size())
        , mBaseMomentum(mNodes.size())
        , mBaseCross(mNodes.size())
        , mGaitBlends(mNodes.size())
        , mBaseBlends(mNodes.size())
        , mMainBlends(mNodes.size())
    {
        mBaseSampler.mCurved = mBasePreviousSampler.mCurved = true;
        const Skeleton& target = mRetargeter->getTarget();
        if (mNodes.size() != target.mNames.size())
            throw std::runtime_error("scene driver node list does not match the target skeleton");

        mMapped.resize(mNodes.size());
        for (int b : mDriven)
            mMapped[b] = true;
        // The source has no tail or articulated toes/fingertips. During
        // locomotion these joints follow the mapped parent in their rest pose.
        // The Bip01 root and equipment attachments stay under engine control.
        for (std::size_t b = 0; b < target.mNames.size(); ++b)
            if (!mMapped[b] && target.mNames[b].starts_with("Bip01 "))
                mDriven.push_back(static_cast<int>(b));

        if (const auto bone = mLibrary->mSource.find(sSourceSaberBone))
            mSourceSaberBone = *bone;
        if (const auto bone = target.find(sTargetWeaponBone))
            mTargetWeaponBone = *bone;
        if (const auto bone = mLibrary->mSource.find(sSourceOffhandBone))
            mSourceOffhandBone = *bone;
        if (const auto bone = target.find(sTargetOffhandBone))
            mTargetOffhandBone = *bone;

        // Upper body: Bip01 Spine and everything below it in the hierarchy,
        // except the legs (a Biped skeleton hangs the thighs under the spine).
        // Without a spine bone nothing is masked.
        mLowerBody.assign(target.mNames.size(), 0);
        if (const auto spine = target.find("Bip01 Spine"))
        {
            const auto leftThigh = target.find("Bip01 L Thigh");
            const auto rightThigh = target.find("Bip01 R Thigh");
            std::vector<char> upper(target.mNames.size(), 0);
            for (int b : target.topologicalOrder())
            {
                const int parent = target.mParents[b];
                const bool thigh = (leftThigh && b == *leftThigh) || (rightThigh && b == *rightThigh);
                upper[b] = !thigh && (b == *spine || (parent >= 0 && upper[parent]));
            }
            for (std::size_t b = 0; b < upper.size(); ++b)
                mLowerBody[b] = !upper[b];
        }
        mBoneWeights.assign(target.mNames.size(), 1.f);
        mBaseBoneWeights.assign(target.mNames.size(), 0.f);
        mBasePose = Pose{ target.mBindLocal };

        mOrder = target.topologicalOrder();
        // Arms: the clavicles and everything below them (the hands, the fingers, the weapon bone).
        mArms.assign(target.mNames.size(), 0);
        const auto leftClavicle = target.find("Bip01 L Clavicle");
        const auto rightClavicle = target.find("Bip01 R Clavicle");
        for (int b : mOrder)
        {
            const int parent = target.mParents[b];
            mArms[b] = (leftClavicle && b == *leftClavicle) || (rightClavicle && b == *rightClavicle)
                || (parent >= 0 && mArms[parent]);
        }
        // The legs' turn (setBaseLegsYaw): the pelvis and the spine bone the thighs
        // hang from turn fully, the next one half, the chest not at all.
        {
            const auto spine = target.find("Bip01 Spine");
            const auto spine1 = target.find("Bip01 Spine1");
            const auto spine2 = target.find("Bip01 Spine2");
            if (spine && spine1 && spine2)
            {
                mLegsYawShare.assign(target.mNames.size(), -1.f);
                if (const auto pelvis = target.find("Bip01 Pelvis"))
                    mLegsYawShare[*pelvis] = 1.f;
                mLegsYawShare[*spine] = 1.f;
                mLegsYawShare[*spine1] = 0.5f;
                mLegsYawShare[*spine2] = 0.f;
            }
        }
        if (const auto head = target.find("Bip01 Head"))
            mHeadBone = *head;
        else if (const auto neck = target.find("Bip01 Neck"))
            mHeadBone = *neck;

        // Procedural swing motion works on the source pose: the arms (with the sabers)
        // turn about the upper chest, the chest about the lower spine.
        {
            const Skeleton& source = mLibrary->mSource;
            const auto chestPivot = source.find("lower_lumbar");
            const auto chest = source.find("upper_lumbar");
            const auto armPivot = source.find("thoracic");
            const auto rightArm = source.find("rclavical");
            const auto leftArm = source.find("lclavical");
            if (chestPivot && chest && armPivot && rightArm && leftArm)
            {
                mSourceSpine = { *chestPivot, *chest, *armPivot };
                for (std::size_t i = 0; i < mSourceSpine.size(); ++i)
                {
                    mSourceAbove[i].assign(source.mNames.size(), 0);
                    for (int b : source.topologicalOrder())
                    {
                        const int parent = source.mParents[b];
                        mSourceAbove[i][b] = b == mSourceSpine[i] || (parent >= 0 && mSourceAbove[i][parent]);
                    }
                }
                mSourceChestPivot = *chestPivot;
                mSourceArmPivot = *armPivot;
                mSourceArms.assign(source.mNames.size(), 0);
                mSourceChest.assign(source.mNames.size(), 0);
                for (int b : source.topologicalOrder())
                {
                    const int parent = source.mParents[b];
                    mSourceArms[b] = b == *rightArm || b == *leftArm || b == mSourceSaberBone
                        || b == mSourceOffhandBone || (parent >= 0 && mSourceArms[parent]);
                    mSourceChest[b] = b == *chest || mSourceArms[b] || (parent >= 0 && mSourceChest[parent]);
                }
            }
        }
    }

    void SceneDriver::setSwingMotion(const Combat::SwingVariation& variation, const Combat::BladeWeight& weight)
    {
        mVariationTarget = variation;
        mBladeWeight = weight;
        mMotionOn = mSourceArmPivot >= 0 && !(variation.isNone() && weight.isNone());
        if (!mMotionOn)
            mVariationTarget = {};
    }

    void SceneDriver::clearSwingMotion()
    {
        mMotionOn = false;
        mVariationTarget = {};
    }

    void SceneDriver::applyViewPitch()
    {
        std::vector<Matrix3x4>& model = mSampler.mModel;
        // From the waist up, so that each bone turns about where those below have left it.
        for (std::size_t i = 0; i < mSourceSpine.size(); ++i)
        {
            const osg::Quat turn(mViewPitch * Combat::sSwingPitchShares[i], osg::Vec3f(1, 0, 0));
            const osg::Vec3f pivot = model[mSourceSpine[i]].translation();
            const Matrix3x4 about = Matrix3x4::fromRotationTranslation(turn, pivot - turn * pivot);
            for (std::size_t b = 0; b < model.size() && b < mSourceAbove[i].size(); ++b)
                if (mSourceAbove[i][b])
                    model[b] = about * model[b];
        }
    }

    void SceneDriver::applySwingMotion()
    {
        const float seconds = std::exchange(mMotionStep, 0.f);
        std::vector<Matrix3x4>& model = mSampler.mModel;
        const auto turnAbout = [&](const std::vector<char>& bones, const osg::Quat& turn, const osg::Vec3f& pivot) {
            const Matrix3x4 about = Matrix3x4::fromRotationTranslation(turn, pivot - turn * pivot);
            for (std::size_t b = 0; b < model.size() && b < bones.size(); ++b)
                if (bones[b])
                    model[b] = about * model[b];
        };
        // Jedi Academy's model space: +X to the side, -Y ahead, +Z up.
        const osg::Vec3f side(1, 0, 0), ahead(0, -1, 0), up(0, 0, 1);
        const Combat::SwingVariation& v = mVariation;
        if (v.mLean != 0.f || v.mTwist != 0.f)
            turnAbout(mSourceChest, osg::Quat(v.mLean, side) * osg::Quat(v.mTwist, up),
                model[mSourceChestPivot].translation());
        if (v.mTilt != 0.f || v.mYaw != 0.f || v.mPitch != 0.f)
            turnAbout(mSourceArms, osg::Quat(v.mTilt, ahead) * osg::Quat(v.mPitch, side) * osg::Quat(v.mYaw, up),
                model[mSourceArmPivot].translation());

        applyBladeWeight(seconds);
        // What the blade ran into, on top: the weight's target stays the authored blade.
        if (mBladeRecoil.isActive())
            turnArms(mBladeRecoil.getTurn(), 1.f, sRecoilWristShare);
    }

    void SceneDriver::applyBladeWeight(float seconds)
    {
        const std::vector<Matrix3x4>& model = mSampler.mModel;
        mBladeLag = osg::Quat();
        if (mSourceSaberBone < 0 || mBladeWeight.isNone() || mMotionAmount <= 0.f)
        {
            mBladeInertia.reset();
            return;
        }
        // The blade's weight sits some way along it, seen from the chest: both where the
        // hand is and how the wrist holds the blade count. The simulated blade lives in
        // the world, so the fighter turning drags it as a swing does.
        const osg::Vec3f pivot = model[mSourceArmPivot].translation();
        const Matrix3x4& saber = model[mSourceSaberBone];
        const osg::Vec3f target = saber.transformPoint(osg::Vec3f(0, 0, sBladeReach)) - pivot;
        const osg::Vec3f world = osg::Matrixd::transform3x3(osg::Vec3d(mRetargeter->toTargetDirection(target)), mWorld);
        const osg::Quat lag = mBladeInertia.update(world, seconds, mBladeWeight);
        mBladeLag = turnArms(lag, easeFade(mMotionAmount), mBladeWeight.mWristShare);
    }

    void SceneDriver::strikeBlade(const osg::Vec3f& spin, const Combat::RecoilSpring& spring)
    {
        if (!mFirstPerson && !mRagdollOn && mSourceArmPivot >= 0)
            mBladeRecoil.strike(spin, spring);
    }

    osg::Quat SceneDriver::turnArms(const osg::Quat& turn, float amount, float wristShare)
    {
        std::vector<Matrix3x4>& model = mSampler.mModel;
        double angle = 0;
        osg::Vec3d axis;
        turn.getRotate(angle, axis);
        if (angle > osg::PI)
            angle -= 2 * osg::PI;
        angle *= amount;
        if (std::abs(angle) < 1e-5)
            return osg::Quat();
        // The world's rotation undone (its transpose; a uniform scale drops out with the length).
        osg::Vec3f sourceAxis = mRetargeter->toSourceDirection(osg::Vec3f(osg::Matrixd::transform3x3(mWorld, axis)));
        if (!(sourceAxis.normalize() > 0.f))
            return osg::Quat();
        const osg::Quat arms(angle, sourceAxis);
        const osg::Vec3f pivot = model[mSourceArmPivot].translation();
        const Matrix3x4 about = Matrix3x4::fromRotationTranslation(arms, pivot - arms * pivot);
        for (std::size_t b = 0; b < model.size() && b < mSourceArms.size(); ++b)
            if (mSourceArms[b])
                model[b] = about * model[b];
        if (wristShare > 0.f && mSourceSaberBone >= 0)
        {
            Matrix3x4& blade = model[mSourceSaberBone];
            const osg::Quat wrist(angle * wristShare, sourceAxis);
            const osg::Vec3f hand = blade.translation();
            blade = Matrix3x4::fromRotationTranslation(wrist, hand - wrist * hand) * blade;
        }
        return arms;
    }

    void SceneDriver::setFirstPerson(bool firstPerson, const osg::Vec3f& armOffset, float handElevation)
    {
        mHandElevation = handElevation;
        mArmPitchSet = false;
        mStance.clear();
        mStanceTilt = 0.f;
        mStanceForward = 0.f;
        mFirstPerson = firstPerson && mHeadBone >= 0;
        mArmOffsetHead = {};
        mArmRemap = Matrix3x4();
        if (!mFirstPerson)
            return;
        const Skeleton& target = mRetargeter->getTarget();
        Matrix3x4 head = target.mBindLocal[mHeadBone];
        for (int parent = target.mParents[mHeadBone]; parent >= 0; parent = target.mParents[parent])
            head = target.mBindLocal[parent] * head;
        mHeadBindRotation = rotationOnly(head);
        const Matrix3x4 toHead = mHeadBindRotation.inverse();
        mArmOffsetHead = toHead.transformPoint(armOffset);
        mArmPitchAxis = toHead.transformPoint(osg::Vec3f(1, 0, 0));
        mForwardHead = toHead.transformPoint(osg::Vec3f(0, 1, 0));
    }

    std::pair<float, float> SceneDriver::armPlacement(std::span<const Matrix3x4> model) const
    {
        // The nearest in front of the eyes the weapon hand is held.
        constexpr float minForward = 22.f;
        // The weapon hand as seen from the head (actor axes), where placeArms puts it before tilting.
        const osg::Vec3f hand = mHeadBindRotation.transformPoint(
            (model[mHeadBone].inverse() * model[mTargetWeaponBone]).translation() + mArmOffsetHead);
        const float elevation = std::atan2(hand.z(), std::max(hand.y(), 1.f));
        const float tilt = std::clamp(mHandElevation - elevation, 0.f, osg::DegreesToRadians(80.f));
        const float forward = hand.y() * std::cos(tilt) - hand.z() * std::sin(tilt);
        return { tilt, std::max(0.f, minForward - forward) };
    }

    void SceneDriver::setStance(std::string_view sequence)
    {
        if (!mFirstPerson || mTargetWeaponBone < 0 || sequence == mStance)
            return;
        const Ghoul2::AnimationSequence* found = mLibrary->mConfig->find(sequence);
        if (!found)
            return;
        mStance = sequence;
        const Skeleton& target = mRetargeter->getTarget();
        GlaSampler sampler;
        Pose pose{ target.mBindLocal };
        mRetargeter->apply(sampler.sample(*mLibrary->mGla, Ghoul2::sampleSequence(*found, 0.0)), pose, 1.f);
        std::vector<Matrix3x4> model(pose.mLocal.size());
        for (int b : mOrder)
        {
            const int parent = target.mParents[b];
            model[b] = parent >= 0 ? model[parent] * pose.mLocal[b] : pose.mLocal[b];
        }
        std::tie(mStanceTilt, mStanceForward) = armPlacement(model);
        if (!mArmPitchSet)
        {
            mArmPitch = mStanceTilt;
            mArmForward = mStanceForward;
        }
        mArmPitchSet = true;
    }

    void SceneDriver::placeArms(float weight)
    {
        // How long the first-person arm tilt takes to follow a new stance.
        constexpr float sArmPitchSeconds = 0.25f;
        const Skeleton& target = mRetargeter->getTarget();
        const std::size_t count = mPose.mLocal.size();
        mPoseModel.resize(count);
        mNativeModel.resize(count);
        for (int b : mOrder)
        {
            const int parent = target.mParents[b];
            mPoseModel[b] = parent >= 0 ? mPoseModel[parent] * mPose.mLocal[b] : mPose.mLocal[b];
            mNativeModel[b] = parent >= 0 ? mNativeModel[parent] * mNative[b] : mNative[b];
        }
        if (mArmPitchSet)
        {
            const float follow = std::min(1.f, mStep / sArmPitchSeconds);
            mArmPitch += (mStanceTilt - mArmPitch) * follow;
            mArmForward += (mStanceForward - mArmForward) * follow;
        }
        mStep = 0.f;
        // Where the Jedi Academy pose holds the arms relative to its head, put them
        // relative to the native head (the camera), shifted into view.
        const Matrix3x4 shift = Matrix3x4::fromRotationTranslation(
            osg::Quat(mArmPitch * weight, mArmPitchAxis), (mArmOffsetHead + mForwardHead * mArmForward) * weight);
        Matrix3x4 head = mNativeModel[mHeadBone];
        if (mViewTurn)
        {
            Matrix3x4 steady = Matrix3x4::fromRotationTranslation(*mViewTurn, {}) * mHeadBindRotation;
            for (int axis = 0; axis < 3; ++axis)
                steady.at(axis, 3) = head.at(axis, 3);
            head = blendRigid(head, steady, weight);
        }
        mArmView = head;
        mArmRemap = head * shift * mPoseModel[mHeadBone].inverse();
        for (int b : mOrder)
        {
            const int parent = target.mParents[b];
            if (!mArms[b])
                mPose.mLocal[b] = mNative[b];
            else if (parent >= 0 && !mArms[parent])
                mPose.mLocal[b] = mNativeModel[parent].inverse() * mArmRemap * mPoseModel[b];
        }
    }

    std::optional<Matrix3x4> SceneDriver::heldFrame(int bone) const
    {
        const int parent = mRetargeter->getTarget().mParents[bone];
        if (!mFirstPerson || parent < 0 || !mArms[bone] || mArms[parent])
            return std::nullopt;
        return mArmView.inverse() * mNativeModel[parent];
    }

    float SceneDriver::easeFade(float progress)
    {
        const float t = std::clamp(progress, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    float SceneDriver::settleFade(float progress)
    {
        const float left = 1.f - std::clamp(progress, 0.f, 1.f);
        return 1.f - left * left * left;
    }

    bool SceneDriver::play(
        std::string_view sequence, float speed, bool loop, bool hold, float blendSeconds, bool settle, float carry)
    {
        mHold = hold;
        const Ghoul2::AnimationSequence* found = mLibrary->mConfig->find(sequence);
        if (!found)
            return false;
        // Blend in from the pose on screen, so a swing, a chain transition, a parry or the
        // return to the stance never snaps from one sequence to the next.
        const float rate = found->framesPerSecond() * std::abs(speed);
        mCrossSeconds = blendSeconds > 0.f && mCrossFadeSeconds > 0.f
            ? blendSeconds
            : crossFadeFor(mCrossFadeSeconds, rate > 0.f ? found->mFrameCount / rate : 0.f,
                !loop && (hold || found->mLoopFrame < 0));
        mCrossSettle = settle;
        if (mSequence && mWeight > 0.f && mCrossSeconds > 0.f)
        {
            mHasCross = mHasWritten;
            for (int b : mDriven)
                if (mHasCross[b])
                    mCross[b].start(mLastHeld[b], mMomentum[b], carry);
            mCrossAims = mWeaponAimWritten;
            if (mCrossAims)
                mCrossAim.start({ mLastAim, {} }, mAimMomentum, carry);
            mCrossOffhandAims = mOffhandAimWritten;
            if (mCrossOffhandAims)
                mCrossOffhandAim.start({ mLastOffhandAim, {} }, mOffhandAimMomentum, carry);
            mCrossFade = 0.f;
        }
        // (The jump in what is faded in is the cross-fade's to cover.)
        for (SteadyBlend& blend : mMainBlends)
            blend.reset();
        for (LayerAim& aim : mLayerAims)
        {
            aim.mMainTurn.reset();
            aim.mMainOver.reset();
        }
        mSwingRate = mSwingRateTarget = 1.f;
        // The new sequence blends in by itself: the weighted blade does not chase the jump.
        mBladeInertia.rebase();
        auto copy = std::make_unique<Ghoul2::AnimationSequence>(*found);
        if (loop && copy->mLoopFrame < 0)
            copy->mLoopFrame = 0;
        else if (!loop && hold) // once through, though the animation itself would go round (BOTH_SPINATTACK6)
            copy->mLoopFrame = -1;
        mSequence = std::move(copy);
        mPlayer = Ghoul2::SequencePlayer(*mSequence, speed);
        mTargetWeight = 1.f;
        return true;
    }

    float SceneDriver::crossFadeFor(float setting, float length, bool oneShot)
    {
        if (!oneShot || !(length > 0.f) || !(setting > 0.f))
            return std::max(setting, 0.f);
        return std::min(setting, std::max(0.5f * length, sMinCrossFadeSeconds));
    }

    void SceneDriver::skipFade()
    {
        mWeight = mTargetWeight;
        mLowerBodyWeight = mLowerBodyTarget;
        mCrossFade = 1.f;
    }

    void SceneDriver::stop()
    {
        mTargetWeight = 0.f;
    }

    bool SceneDriver::playBase(std::string_view sequence, float speed, bool loop)
    {
        if (mBaseSequence && mBaseTargetWeight > 0.f && mBaseSequence->loops() == loop
            && Misc::StringUtils::ciEqual(mBaseSequence->mName, sequence))
        {
            mBasePlayer.setSpeed(speed);
            mBaseTargetWeight = 1.f;
            return true;
        }
        const Ghoul2::AnimationSequence* found = mLibrary->mConfig->find(sequence);
        if (!found)
            return false;
        // The new loop starts where the old one was in its cycle, so walking into a
        // run does not restart the stride.
        float fraction = 0.f;
        if (loop && mBaseSequence && mBaseSequence->loops() && mBaseSequence->mFrameCount > 0)
        {
            fraction = static_cast<float>(mBasePlayer.getPosition() / mBaseSequence->mFrameCount);
            fraction -= std::floor(fraction);
        }
        if (mBaseSequence && mBaseWeight > 0.f && mLayerFadeSeconds > 0.f)
        {
            // Two gaits cross while both go on. A third that comes meanwhile takes
            // over from the legs as they are, not from one of the two.
            mBaseCarried = mBaseCrossFade < 1.f && mBaseShown.size() == mBaseCross.size();
            if (mBaseCarried)
            {
                for (int b : mDriven)
                    mBaseCross[b].start(toRigid(mBaseShown[b]), mBaseMomentum[b]);
                mBasePreviousPlayer = Ghoul2::SequencePlayer();
                mBasePrevious.reset();
            }
            else
            {
                mBasePrevious = std::move(mBaseSequence);
                mBasePreviousPlayer = mBasePlayer;
            }
            for (LayerAim& aim : mLayerAims)
            {
                if (aim.mShown)
                    aim.mCross.start({ aim.mLast, {} }, aim.mMomentum);
                aim.mBaseTurn.reset();
            }
            for (SteadyBlend& blend : mGaitBlends)
                blend.reset();
            mBaseCrossFade = 0.f;
        }
        auto copy = std::make_unique<Ghoul2::AnimationSequence>(*found);
        copy->mLoopFrame = loop ? std::max(copy->mLoopFrame, 0) : -1;
        mBaseSequence = std::move(copy);
        mBasePlayer = Ghoul2::SequencePlayer(*mBaseSequence, speed);
        if (fraction > 0.f)
            mBasePlayer.setProgress(fraction);
        mBaseTargetWeight = 1.f;
        return true;
    }

    std::string_view SceneDriver::getBaseSequenceName() const
    {
        if (!mBaseSequence || mBaseTargetWeight <= 0.f)
            return {};
        return mBaseSequence->mName;
    }

    float SceneDriver::sequenceDuration(std::string_view sequence) const
    {
        const Ghoul2::AnimationSequence* found = mLibrary->mConfig->find(sequence);
        return found != nullptr ? found->durationSeconds() : 0.f;
    }

    float SceneDriver::groundSpeed(std::string_view sequence)
    {
        if (const auto it = mGroundSpeeds.find(sequence); it != mGroundSpeeds.end())
            return it->second;
        float speed = 0.f;
        const Ghoul2::AnimationSequence* found = mLibrary->mConfig->find(sequence);
        const auto left = mLibrary->mSource.find("ltalus");
        const auto right = mLibrary->mSource.find("rtalus");
        if (found && left && right && found->mFrameCount > 1 && found->framesPerSecond() > 0.f)
        {
            Ghoul2::AnimationSequence loop = *found;
            if (loop.mLoopFrame < 0)
                loop.mLoopFrame = 0;
            const int count = loop.mFrameCount;
            std::vector<osg::Vec3f> leftFoot(count + 1), rightFoot(count + 1);
            GlaSampler sampler;
            for (int i = 0; i <= count; ++i)
            {
                const auto model = sampler.sample(*mLibrary->mGla, Ghoul2::sampleSequence(loop, i));
                leftFoot[i] = model[*left].translation();
                rightFoot[i] = model[*right].translation();
            }
            // The planted foot is the lower one (Jedi Academy is Z up); it slides back
            // under the body at the speed the body moves over the ground.
            float travel = 0.f;
            for (int i = 0; i < count; ++i)
            {
                const std::vector<osg::Vec3f>& planted = leftFoot[i].z() <= rightFoot[i].z() ? leftFoot : rightFoot;
                const osg::Vec3f step = planted[i + 1] - planted[i];
                travel += osg::Vec2f(step.x(), step.y()).length();
            }
            speed = travel * loop.framesPerSecond() / count * mRetargeter->getRootScale();
        }
        mGroundSpeeds.emplace(std::string(sequence), speed);
        return speed;
    }

    std::span<const Matrix3x4> SceneDriver::applyBase()
    {
        const float weight = easeFade(mBaseWeight);
        const float upper = easeFade(mBaseUpper);
        for (std::size_t b = 0; b < mBaseBoneWeights.size(); ++b)
            mBaseBoneWeights[b] = weight * (mLowerBody[b] ? 1.f : upper);
        mBaseNative = mPose.mLocal;
        // Solve movement in skeleton space. The live root already carries OpenMW's
        // turn-to-movement yaw and swimming pitch. Solving against that rotation
        // would cancel it at the pelvis, making diagonal travel face straight ahead.
        const auto& bind = mRetargeter->getTarget().mBindLocal;
        mPose.mLocal = bind;
        const auto source = mBaseSampler.sample(*mLibrary->mGla, mBasePlayer.current());
        mRetargeter->apply(source, mPose, 1.f);
        if (mBaseCarried && mBaseCrossFade < 1.f)
        {
            const float cross = easeFade(mBaseCrossFade);
            const float since = mBaseCrossFade * mLayerFadeSeconds;
            for (int b : mDriven)
                mPose.mLocal[b] = mBaseCross[b].blend(toRigid(mPose.mLocal[b]), since, cross).toMatrix();
        }
        else if (mBasePrevious && mBaseCrossFade < 1.f)
        {
            mBasePose.mLocal = bind;
            mRetargeter->apply(
                mBasePreviousSampler.sample(*mLibrary->mGla, mBasePreviousPlayer.current()), mBasePose, 1.f);
            const float cross = easeFade(mBaseCrossFade);
            for (std::size_t b = 0; b < mPose.mLocal.size(); ++b)
                mPose.mLocal[b] = blendRigid(mBasePose.mLocal[b], mPose.mLocal[b], cross, mGaitBlends[b]);
        }
        if (mWriteStep > sShortestStep && mBaseShown.size() == mPose.mLocal.size())
            for (int b : mDriven)
                mBaseMomentum[b] = measureMomentum(toRigid(mBaseShown[b]), toRigid(mPose.mLocal[b]), mWriteStep);
        mBaseShown = mPose.mLocal;
        // Keep attachment nodes and the actor root supplied by the engine.
        mPose.mLocal.swap(mBaseNative);
        for (int b : mDriven)
            mPose.mLocal[b] = blendRigid(mPose.mLocal[b], mBaseNative[b], mBaseBoneWeights[b], mBaseBlends[b]);
        return source;
    }

    void SceneDriver::advance(float seconds)
    {
        mStep += seconds;
        mWriteStep += seconds;
        mWeaponTargetStep += seconds;
        if (mRagdollOn)
            mRagdollSeconds += seconds;
        if (mFirstPerson || mRagdollOn)
            mBladeRecoil.reset();
        mBladeRecoil.update(seconds);
        {
            // Quick enough to be on the mouse, slow enough to ease into a swing.
            constexpr float viewPitchEase = 0.05f;
            mViewPitch += (mViewPitchTarget - mViewPitch) * (1.f - std::exp(-seconds / viewPitchEase));
            if (std::abs(mViewPitchTarget - mViewPitch) < 1e-4f)
                mViewPitch = mViewPitchTarget;
        }
        if (mMotionOn || mMotionAmount > 0.f || !mVariation.isNone())
        {
            mMotionStep += seconds;
            const float fade = seconds / sMotionFadeSeconds;
            mMotionAmount = mMotionOn && !mBladeWeight.isNone() ? std::min(1.f, mMotionAmount + fade)
                                                                : std::max(0.f, mMotionAmount - fade);
            const float follow = 1.f - std::exp(-seconds / sVariationEaseSeconds);
            const auto ease = [&](float& value, float to) {
                value += (to - value) * follow;
                if (std::abs(to - value) < 1e-4f)
                    value = to;
            };
            ease(mVariation.mTilt, mVariationTarget.mTilt);
            ease(mVariation.mYaw, mVariationTarget.mYaw);
            ease(mVariation.mPitch, mVariationTarget.mPitch);
            ease(mVariation.mLean, mVariationTarget.mLean);
            ease(mVariation.mTwist, mVariationTarget.mTwist);
        }
        {
            const float step = mFadeSeconds > 0.f ? seconds / mFadeSeconds : 1.f;
            if (mBaseSequence)
                mBasePlayer.advance(seconds);
            // The legs ease round to a new travel direction (about 0.15 s for most of it).
            const float yawStep = mLegsYawTarget - mLegsYaw;
            mLegsYaw = std::abs(yawStep) < 0.002f ? mLegsYawTarget
                                                  : mLegsYaw + yawStep * (1.f - std::exp(-seconds * 14.f));
            if (mBasePrevious || mBaseCarried)
            {
                mBasePreviousPlayer.advance(seconds);
                mBaseCrossFade
                    = std::min(1.f, mBaseCrossFade + (mLayerFadeSeconds > 0.f ? seconds / mLayerFadeSeconds : 1.f));
                if (mBaseCrossFade >= 1.f)
                {
                    mBasePreviousPlayer = Ghoul2::SequencePlayer();
                    mBasePrevious.reset();
                    mBaseCarried = false;
                }
            }
            if (mBaseWeight < mBaseTargetWeight)
                mBaseWeight = std::min(mBaseTargetWeight, mBaseWeight + step);
            else
                mBaseWeight = std::max(mBaseTargetWeight, mBaseWeight - step);
            if (mBaseUpper < mBaseUpperTarget)
                mBaseUpper = std::min(mBaseUpperTarget, mBaseUpper + step);
            else
                mBaseUpper = std::max(mBaseUpperTarget, mBaseUpper - step);
        }
        if (!mSequence)
            return;
        mSwingRate += (mSwingRateTarget - mSwingRate) * (1.f - std::exp(-seconds / sSwingRateEaseSeconds));
        if (std::abs(mSwingRateTarget - mSwingRate) < 0.001f)
            mSwingRate = mSwingRateTarget;
        mPlayer.advance(seconds * mSwingRate);
        if (mCrossFade < 1.f)
            mCrossFade = mCrossSeconds > 0.f ? std::min(1.f, mCrossFade + seconds / mCrossSeconds) : 1.f;
        // A one-shot sequence that reached its end fades back to native,
        // unless it was asked to hold its last frame.
        if (mPlayer.isFinished() && !mHold)
            mTargetWeight = 0.f;

        // Over a movement layer that is fully in, the sequence and its legs cross with
        // Jedi Academy animation, not native: the shorter layer fade.
        const float fade = !mFirstPerson && mBaseSequence && mBaseWeight >= 1.f ? mLayerFadeSeconds : mFadeSeconds;
        const float step = fade > 0.f ? seconds / fade : 1.f;
        if (mLowerBodyWeight < mLowerBodyTarget)
            mLowerBodyWeight = std::min(mLowerBodyTarget, mLowerBodyWeight + step);
        else
            mLowerBodyWeight = std::max(mLowerBodyTarget, mLowerBodyWeight - step);
        if (mWeight < mTargetWeight)
            mWeight = std::min(mTargetWeight, mWeight + step);
        else
            mWeight = std::max(mTargetWeight, mWeight - step);
    }

    std::string_view SceneDriver::getSequenceName() const
    {
        if (!mSequence || !isPlaying())
            return {};
        return mSequence->mName;
    }

    void SceneDriver::applyToScene()
    {
        const Skeleton& target = mRetargeter->getTarget();
        const bool base = baseActive();
        const bool main = mSequence && mWeight > 0.f;
        if (!main && !base)
        {
            // Fully faded out: bones that no native controller resets would
            // otherwise keep the last Jedi Academy pose forever.
            for (int b : mDriven)
            {
                if (!mHasWritten[b] || !mNodes[b])
                    continue;
                if (readLocal(*mNodes[b]).mValues == mLastWritten[b].mValues)
                    writeLocal(*mNodes[b], target.mBindLocal[b]);
                mHasWritten[b] = 0;
            }
            resetWeaponAim();
            mBaseShown.clear();
            mWriteStep = 0.f;
            return;
        }
        for (std::size_t b = 0; b < mNodes.size(); ++b)
        {
            if (!mNodes[b])
            {
                mPose.mLocal[b] = target.mBindLocal[b];
                continue;
            }
            const Matrix3x4 native = readLocal(*mNodes[b]);
            mPose.mLocal[b] = mHasWritten[b] && native.mValues == mLastWritten[b].mValues ? target.mBindLocal[b] : native;
        }
        if (mFirstPerson)
            mNative = mPose.mLocal;

        // The movement layer first; what play() started blends over it.
        std::span<const Matrix3x4> baseSource;
        if (base)
            baseSource = applyBase();
        else
            mBaseShown.clear();
        std::span<const Matrix3x4> source;
        const bool masked = main && mLowerBodyWeight < 1.f;
        // Fades to and from the native animation ease in and out instead of moving linearly.
        const float weight = main ? easeFade(mWeight) : 0.f;
        if (main)
        {
            // (What a body falls by stays as the ragdoll was tuned on.)
            mSampler.mCurved = !mRootAtRest && !mRagdollOn;
            source = mSampler.sample(*mLibrary->mGla, mPlayer.current());
            if (!mFirstPerson && !mRagdollOn && mSourceArmPivot >= 0 && mViewPitch != 0.f)
                applyViewPitch();
            if (!mFirstPerson && !mRagdollOn && mSourceArmPivot >= 0
                && (mMotionOn || mMotionAmount > 0.f || !mVariation.isNone() || mBladeRecoil.isActive()))
                applySwingMotion();
            else
            {
                mBladeInertia.reset();
                mBladeLag = osg::Quat();
            }
            // Both layers express hip travel relative to rest. Remove the
            // covered part of the base displacement before adding the action.
            const int root = mRetargeter->getTranslationRoot();
            if (base && root >= 0)
            {
                const float coverage = weight * (mLowerBody[root] ? easeFade(mLowerBodyWeight) : 1.f);
                for (int axis = 0; axis < 3; ++axis)
                {
                    float& offset = mPose.mLocal[root].at(axis, 3);
                    offset += coverage * (target.mBindLocal[root].at(axis, 3) - offset);
                }
            }
            if (masked)
            {
                const float lowerWeight = easeFade(mLowerBodyWeight);
                for (std::size_t b = 0; b < mBoneWeights.size(); ++b)
                    mBoneWeights[b] = mLowerBody[b] ? lowerWeight : 1.f;
                mRetargeter->apply(source, mPose, weight, mBoneWeights, mMainBlends);
            }
            else
                mRetargeter->apply(source, mPose, weight, {}, mMainBlends);
            if (mFirstPerson)
                placeArms(weight);
            else if (mRootAtRest && mGroundProbe)
            {
                // The root as it will be drawn: at rest, on the actor's spot (ResetAccumRootCallback).
                if (const auto top = target.find("Bip01"))
                {
                    Matrix3x4& local = mPose.mLocal[*top];
                    local = blendRigid(local, target.mBindLocal[*top], mWeight * mWeight * (3.f - 2.f * mWeight));
                    local.at(0, 3) = local.at(1, 3) = 0.f;
                }
                fitGround(weight);
                if (mRagdollOn)
                    fallRagdoll();
            }
        }
        const float cross = main && mCrossFade < 1.f ? (mCrossSettle ? settleFade(mCrossFade) : easeFade(mCrossFade)) : 1.f;

        // The movement layer's legs turn toward where the actor travels, as far as
        // that layer still shows in the legs.
        if (base && mLegsYaw != 0.f && !mLegsYawShare.empty())
        {
            const float covered = main ? weight * (masked ? easeFade(mLowerBodyWeight) : 1.f) : 0.f;
            const float yaw = mLegsYaw * easeFade(mBaseWeight) * (1.f - covered);
            if (std::abs(yaw) > 1e-4f)
                applyLegsYaw(yaw);
        }

        const bool crossing = cross < 1.f;
        const float since = mCrossFade * mCrossSeconds;
        for (int b : mDriven)
        {
            osg::MatrixTransform* node = mNodes[b];
            if (!node)
                continue;
            const bool mainCovers = main && mMapped[b] && !(masked && mLowerBody[b] && mLowerBodyWeight <= 0.f);
            const bool baseCovers = base && mBaseBoneWeights[b] > 0.f;
            if ((!mainCovers && !baseCovers) || (mFirstPerson && !mArms[b]))
            {
                // Fully native (the legs under an upper-body swing with no movement
                // layer, the arms holding a bow): leave the node to its own
                // controllers, restoring bind if nothing else wrote it.
                if (mHasWritten[b] && readLocal(*node).mValues == mLastWritten[b].mValues)
                    writeLocal(*node, target.mBindLocal[b]);
                mHasWritten[b] = 0;
                mMomentum[b] = {};
                continue;
            }
            const std::optional<Matrix3x4> frame = heldFrame(b);
            BoneTransform held = toRigid(frame ? *frame * mPose.mLocal[b] : mPose.mLocal[b]);
            if (crossing && mHasCross[b])
            {
                held = mCross[b].blend(held, since, cross);
                writeLocal(*node, frame ? frame->inverse() * held.toMatrix() : held.toMatrix());
            }
            else
                writeLocal(*node, mPose.mLocal[b]);
            if (!mHasWritten[b])
                mMomentum[b] = {};
            else if (mWriteStep > sShortestStep)
                mMomentum[b] = measureMomentum(mLastHeld[b], held, mWriteStep);
            mLastHeld[b] = held;
            mLastWritten[b] = readLocal(*node);
            mHasWritten[b] = 1;
        }
        const bool hadAim = mWeaponAimWritten;
        const bool hadOffhandAim = mOffhandAimWritten;
        const osg::Quat aimBefore = mLastAim;
        const osg::Quat offhandAimBefore = mLastOffhandAim;
        const AimSources aims{ source, weight, baseSource, easeFade(mBaseWeight) * easeFade(mBaseUpper), cross };
        aimWeapon(aims);
        aimOffhand(aims);
        if (mWriteStep > sShortestStep)
        {
            mAimMomentum = hadAim ? measureMomentum({ aimBefore, {} }, { mLastAim, {} }, mWriteStep) : Momentum{};
            mOffhandAimMomentum = hadOffhandAim
                ? measureMomentum({ offhandAimBefore, {} }, { mLastOffhandAim, {} }, mWriteStep)
                : Momentum{};
        }
        mWriteStep = 0.f;
    }

    void SceneDriver::applyLegsYaw(float radians)
    {
        const Skeleton& target = mRetargeter->getTarget();
        mYawModel.resize(mPose.mLocal.size());
        mYawTurned.resize(mPose.mLocal.size());
        for (int b : mOrder)
        {
            const int parent = target.mParents[b];
            const Matrix3x4 local = mPose.mLocal[b];
            mYawModel[b] = parent >= 0 ? mYawModel[parent] * local : local;
            const float share = mLegsYawShare[b];
            if (share < 0.f)
            {
                mYawTurned[b] = parent >= 0 ? mYawTurned[parent] * local : local;
                continue;
            }
            // Model space is the actor's own frame: +Z is up.
            const Matrix3x4 turn
                = Matrix3x4::fromRotationTranslation(osg::Quat(radians * share, osg::Vec3f(0, 0, 1)), {});
            Matrix3x4 turned = turn * rotationOnly(mYawModel[b]);
            if (parent >= 0)
                turned = rotationOnly(mYawTurned[parent]).inverse() * turned;
            for (int axis = 0; axis < 3; ++axis)
                turned.at(axis, 3) = local.at(axis, 3);
            mPose.mLocal[b] = turned;
            mYawTurned[b] = parent >= 0 ? mYawTurned[parent] * turned : turned;
        }
    }

    void SceneDriver::operator()(osg::Node* node, osg::NodeVisitor* nv)
    {
        traverse(node, nv); // native keyframe/rotate controllers first
        if (mGroundProbe || mMotionOn || mMotionAmount > 0.f)
            mWorld = osg::computeLocalToWorld(nv->getNodePath());
        applyToScene();
        turnWeaponToTarget(); // the hands are where they will be drawn now
        // Skinned meshes computed this frame's bone matrices during the
        // traversal above, before the pose was written: make them recompute.
        if (mSequence || mBaseSequence)
            if (auto* skeleton = dynamic_cast<SceneUtil::Skeleton*>(node))
                skeleton->markBoneMatricesDirty();
    }
}

namespace Jediwind::Retarget
{
    void SceneDriver::fitGround(float weight)
    {
        const Skeleton& target = mRetargeter->getTarget();
        if (!mGroundBonesLooked)
        {
            mGroundBones = findGroundFitBones(target);
            mGroundBonesLooked = true;
        }
        if (!mGroundBones)
            return;
        // Sample again once the body has moved or turned noticeably.
        const osg::Vec3d moved = mWorld.getTrans() - mGroundWorld.getTrans();
        const osg::Vec3d facing = osg::Matrixd::transform3x3(osg::Vec3d(0, 1, 0), mWorld)
            - osg::Matrixd::transform3x3(osg::Vec3d(0, 1, 0), mGroundWorld);
        if (isRagdollAlone())
        {
            // The body may be a good way from its actor: the ground is sampled round
            // the body, further down (it may fall off something), and its pose is its own.
            const osg::Vec3f pelvis = mRagdoll->getPoints()[Ragdoll::Pelvis];
            const osg::Vec3d shift = mWorld.getTrans() * osg::Matrixd::inverse(mGroundWorld);
            const osg::Vec2f off = osg::Vec2f(pelvis.x() + shift.x(), pelvis.y() + shift.y()) - mGroundCentre;
            if (!mGround.isValid() || !mGroundDeep || off.length2() > 900.f || facing.length2() > 0.01)
            {
                sampleGround(osg::Vec2f(pelvis.x(), pelvis.y()), pelvis.z() + 80.f, pelvis.z() - 1500.f,
                    mGround.isValid() ? groundUnder(pelvis.x(), pelvis.y()) : 0.f, true);
                mGroundDeep = true;
            }
            return;
        }
        if (!mGround.isValid() || moved.length2() > 16.0 || facing.length2() > 0.01)
        {
            sampleGround(osg::Vec2f(), 100.f, -150.f, 0.f, false);
            mGroundDeep = false;
            Log(Debug::Verbose) << "Jediwind: ground under a falling body: centre " << mGround.heightAt(0, 0)
                                << ", +x " << mGround.heightAt(75, 0) << ", -x " << mGround.heightAt(-75, 0) << ", +y "
                                << mGround.heightAt(0, 75) << ", -y " << mGround.heightAt(0, -75) << " (world z "
                                << mWorld.getTrans().z() << ", up z " << osg::Matrixd::transform3x3(osg::Vec3d(0, 0, 1), mWorld).z() << ")";
        }
        fitToGround(target, *mGroundBones, mPose.mLocal,
            [this](float x, float y) { return mGround.heightAt(x, y); }, weight);
    }

    void SceneDriver::sampleGround(const osg::Vec2f& centre, float top, float bottom, float missing, bool extend)
    {
        std::array<std::optional<float>, GroundGrid::sSize * GroundGrid::sSize> heights;
        float lowest = std::numeric_limits<float>::max();
        const osg::Matrixd toModel = osg::Matrixd::inverse(mWorld);
        for (int j = 0; j < GroundGrid::sSize; ++j)
            for (int i = 0; i < GroundGrid::sSize; ++i)
            {
                const osg::Vec2f point = centre + GroundGrid::samplePoint(i, j);
                const osg::Vec3f from = osg::Vec3d(point.x(), point.y(), top) * mWorld;
                const osg::Vec3f to = osg::Vec3d(point.x(), point.y(), bottom) * mWorld;
                if (const auto hit = mGroundProbe(from, to))
                {
                    heights[j * GroundGrid::sSize + i] = float((osg::Vec3d(*hit) * toModel).z());
                    lowest = std::min(lowest, *heights[j * GroundGrid::sSize + i]);
                }
            }
        // Past the edge of the world there is nothing: the ground goes on as it was, so that
        // no body falls out of it.
        if (extend && lowest < std::numeric_limits<float>::max())
            missing = lowest;
        for (int j = 0; j < GroundGrid::sSize; ++j)
            for (int i = 0; i < GroundGrid::sSize; ++i)
                mGround.set(i, j, heights[j * GroundGrid::sSize + i].value_or(missing));
        mGround.markValid();
        mGroundWorld = mWorld;
        mGroundCentre = centre;
    }

    float SceneDriver::groundUnder(float x, float y) const
    {
        // The actor may have moved since the ground was sampled (it has not turned).
        const osg::Vec3d shift = mWorld.getTrans() * osg::Matrixd::inverse(mGroundWorld);
        return mGround.heightAt(x + float(shift.x()) - mGroundCentre.x(), y + float(shift.y()) - mGroundCentre.y())
            - float(shift.z());
    }

    void SceneDriver::strikeRagdoll(const osg::Vec3f& at, const osg::Vec3f& velocity, bool whole)
    {
        if (mRagdollOn)
            mRagdollBlows.push_back({ at, velocity, whole });
    }

    void SceneDriver::holdRagdoll(const osg::Vec3f& at, float seconds)
    {
        if (!mRagdollOn)
            return;
        mRagdollHeldAt = at;
        mRagdollHeld = seconds;
    }

    bool SceneDriver::isRagdollAlone() const
    {
        return mRagdollOn && mRagdoll && mRagdoll->isStarted() && mRagdoll->getLead() <= 0.f;
    }

    std::vector<osg::Vec3f> SceneDriver::getRagdollPoints() const
    {
        std::vector<osg::Vec3f> points;
        if (mRagdollOn && mRagdoll && mRagdoll->isStarted())
            for (const osg::Vec3f& point : mRagdoll->getPoints())
                points.push_back(osg::Vec3d(point) * mRagdollWorld);
        return points;
    }

    void SceneDriver::setRagdoll(bool enabled, const osg::Vec3f& push)
    {
        if (enabled == mRagdollOn)
            return;
        mRagdollOn = enabled;
        mRagdollPush = push;
        mRagdollLaid.clear();
        mRagdollSeconds = 0.f;
        mRagdollBlows.clear();
        mRagdollHeld = 0.f;
        mRagdollCarried.set(0.f, 0.f, 0.f);
        mGround.clear(); // sampled round the actor again
        if (mRagdoll)
            mRagdoll->reset();
    }

    void SceneDriver::fallRagdoll()
    {
        if (!mGround.isValid() || !mSequence)
            return;
        if (!mRagdollBonesLooked)
        {
            mRagdollBones = findRagdollBones(mRetargeter->getTarget());
            mRagdollBonesLooked = true;
        }
        if (!mRagdollBones)
            return;
        if (!mRagdoll)
            mRagdoll = std::make_unique<Ragdoll>(mRetargeter->getTarget(), *mRagdollBones);

        Ragdoll::World world;
        world.mHeightAt = [this](float x, float y) { return groundUnder(x, y); };
        const osg::Matrixd toModel = osg::Matrixd::inverse(mWorld);
        if (mWallProbe)
            world.mSweep = [&](const osg::Vec3f& from, const osg::Vec3f& to) -> std::optional<Ragdoll::Contact> {
                const auto hit = mWallProbe(osg::Vec3d(from) * mWorld, osg::Vec3d(to) * mWorld);
                if (!hit)
                    return std::nullopt;
                osg::Vec3f normal = osg::Matrixd::transform3x3(osg::Vec3d(hit->second), toModel);
                if (normal.normalize() < 1e-6f)
                    return std::nullopt;
                return Ragdoll::Contact{ osg::Vec3f(osg::Vec3d(hit->first) * toModel), normal };
            };

        const float seconds = std::exchange(mRagdollSeconds, 0.f);
        if (mRagdoll->isStarted() && !(mRagdollWorld == mWorld))
        {
            const osg::Vec3d moved = mWorld.getTrans() - mRagdollWorld.getTrans();
            if (moved.length2() < 150.0 * 150.0)
            {
                // On its own, the body stays where it is in the world, and the actor follows
                // it. Until then the actor carries it. (Further: the actor was put somewhere
                // else, and the body goes with it.)
                if (isRagdollAlone())
                    mRagdoll->rebase(mRagdollWorld * toModel);
                else if (seconds > 1e-4f)
                    mRagdollCarried = osg::Matrixd::transform3x3(moved, toModel) / seconds;
            }
        }
        else if (seconds > 1e-4f)
            mRagdollCarried.set(0.f, 0.f, 0.f);
        mRagdollWorld = mWorld;
        const bool starting = !mRagdoll->isStarted();
        if (starting)
            mRagdoll->push(mRagdollPush);
        for (const RagdollBlow& blow : mRagdollBlows)
        {
            const osg::Vec3f velocity = osg::Matrixd::transform3x3(osg::Vec3d(blow.mVelocity), toModel);
            if (blow.mWhole)
                mRagdoll->toss(velocity);
            else
                mRagdoll->strike(osg::Vec3d(blow.mAt) * toModel, velocity);
            Log(Debug::Verbose) << "Jediwind: ragdoll " << (blow.mWhole ? "thrown" : "struck") << " at "
                                << blow.mVelocity.length() << " units/s";
        }
        mRagdollBlows.clear();
        if (mRagdollHeld > 0.f)
        {
            const osg::Vec3f at = osg::Vec3d(mRagdollHeldAt) * toModel;
            mRagdoll->hold(&at);
            mRagdollHeld -= seconds;
        }
        else
            mRagdoll->hold(nullptr);
        if (starting)
        {
            mRagdollAtRest = false;
            Log(Debug::Verbose) << "Jediwind: ragdoll starts under " << mSequence->mName
                                << (mPlayer.isFinished() ? " (already down)" : "");
            if (mPlayer.isFinished())
            {
                // A body found already dead: as it lay, or at rest before it is seen.
                std::vector<osg::Vec3f> laid = std::move(mRagdollLaid);
                mRagdollLaid.clear();
                for (osg::Vec3f& point : laid)
                    point = osg::Vec3d(point) * toModel;
                if (!laid.empty() && mRagdoll->lie(mPose.mLocal, laid))
                    Log(Debug::Verbose) << "Jediwind: ragdoll lies as it lay before";
                else
                    mRagdoll->settle(mPose.mLocal, 3.f, world);
                logRagdollRest();
                return;
            }
        }
        const bool led = mRagdoll->getLead() > 0.f;
        mRagdoll->fall(mPose.mLocal, seconds, world);
        if (led && mRagdoll->getLead() <= 0.f)
        {
            // What carried it until now, it keeps.
            if (const float speed = mRagdollCarried.length(); speed > 30.f && speed < 1500.f)
                mRagdoll->toss(mRagdollCarried);
            Log(Debug::Verbose) << "Jediwind: ragdoll on its own at frame " << mPlayer.getPosition() << " of "
                                << mSequence->mFrameCount << " of " << mSequence->mName;
        }
        logRagdollRest();
    }

    void SceneDriver::logRagdollRest()
    {
        if (mRagdoll->isAsleep() == mRagdollAtRest)
            return;
        mRagdollAtRest = mRagdoll->isAsleep();
        if (!mRagdollAtRest)
            return;
        // How the body lies: each point's clearance over the ground under it.
        const auto points = mRagdoll->getPoints();
        float lowest = 1e9f, highest = -1e9f;
        for (int p = 0; p < Ragdoll::PointCount; ++p)
        {
            const float above = points[p].z() - groundUnder(points[p].x(), points[p].y()) - mRagdoll->getRadius(p);
            lowest = std::min(lowest, above);
            highest = std::max(highest, above);
        }
        const osg::Vec3f pelvis = points[Ragdoll::Pelvis];
        const osg::Vec3f head = points[Ragdoll::Head];
        Log(Debug::Verbose) << "Jediwind: ragdoll at rest: pelvis (" << pelvis.x() << ", " << pelvis.y() << ", " << pelvis.z()
                            << "), head (" << head.x() << ", " << head.y() << ", " << head.z()
                            << "), points " << lowest << " to " << highest << " over the ground";
    }

    osg::Quat weaponAimRotation(const Matrix3x4& weaponBoneModel, const osg::Vec3f& bladeDirection)
    {
        const Matrix3x4 inverse = rotationOnly(weaponBoneModel).inverse();
        osg::Vec3f local = inverse.transformPoint(bladeDirection) - inverse.translation();
        if (local.normalize() == 0.f)
            return {};
        osg::Quat rotation;
        rotation.makeRotate(osg::Vec3f(0, 1, 0), local);
        return rotation;
    }

    osg::Quat weaponAimFrame(const Matrix3x4& weaponBoneModel, const osg::Vec3f& gripDirection,
        const osg::Vec3f& barrelDirection)
    {
        const Matrix3x4 inverse = rotationOnly(weaponBoneModel).inverse();
        osg::Vec3f grip = inverse.transformPoint(gripDirection) - inverse.translation();
        osg::Vec3f barrel = inverse.transformPoint(barrelDirection) - inverse.translation();
        if (grip.normalize() == 0.f)
            return {};
        barrel -= grip * (barrel * grip);
        if (barrel.normalize() < 1e-4f)
            return weaponAimRotation(weaponBoneModel, gripDirection);
        const osg::Vec3f side = barrel ^ grip;
        // Rows are where the weapon's X, Y and Z go (osg: row vectors).
        return osg::Matrixf(barrel.x(), barrel.y(), barrel.z(), 0, grip.x(), grip.y(), grip.z(), 0, side.x(), side.y(),
            side.z(), 0, 0, 0, 0, 1)
            .getRotate();
    }

    osg::MatrixTransform* SceneDriver::findWeaponAim()
    {
        osg::ref_ptr<osg::MatrixTransform> cached;
        if (mWeaponAim.lock(cached))
            return cached.get();
        if (mTargetWeaponBone < 0 || !mNodes[mTargetWeaponBone])
            return nullptr;
        // The aim node sits directly below the weapon bone, or below a
        // translation-only offset node (SceneUtil::attach, "BoneOffset").
        std::vector<osg::Group*> level{ mNodes[mTargetWeaponBone] };
        for (int depth = 0; depth < 2 && !level.empty(); ++depth)
        {
            std::vector<osg::Group*> next;
            for (osg::Group* group : level)
                for (unsigned i = 0; i < group->getNumChildren(); ++i)
                {
                    osg::Node* child = group->getChild(i);
                    if (child->getName() == sWeaponAimNodeName)
                        if (auto* aim = dynamic_cast<osg::MatrixTransform*>(child))
                        {
                            mWeaponAim = aim;
                            return aim;
                        }
                    if (osg::Group* childGroup = child->asGroup())
                        next.push_back(childGroup);
                }
            level = std::move(next);
        }
        return nullptr;
    }

    osg::Quat SceneDriver::layeredAim(int sourceBone, int targetBone, const osg::Quat& boneTurn,
        const AimSources& sources, LayerAim& layer)
    {
        const Skeleton& target = mRetargeter->getTarget();
        Matrix3x4 hand = mPose.mLocal[targetBone];
        for (int parent = target.mParents[targetBone]; parent >= 0; parent = target.mParents[parent])
            hand = mPose.mLocal[parent] * hand;
        const auto aimOf = [&](std::span<const Matrix3x4> source) {
            const Matrix3x4& saber = source[sourceBone];
            osg::Vec3f blade
                = mRetargeter->toTargetDirection(saber.transformPoint(osg::Vec3f(0, 0, 1)) - saber.translation());
            if (mFirstPerson)
                blade = rotationOnly(mArmRemap).transformPoint(blade);
            if (mAimBarrel && sourceBone == mSourceSaberBone)
            {
                // A gun: its barrel goes where the hand's points (the hand bone's -Y in Jedi Academy's gun
                // poses), so the whole turn is the hand's, not only the line of the grip.
                osg::Vec3f barrel
                    = mRetargeter->toTargetDirection(saber.translation() - saber.transformPoint(osg::Vec3f(0, 1, 0)));
                // Aimed, it points straight ahead of the body (the model's +Y), as high or low as the hand
                // holds it: Jedi Academy's ready pose alone holds it some 19 degrees aside, and that game
                // turns the torso to make up for it.
                if (mAimBarrelAhead)
                    barrel = osg::Vec3f(0.f, std::sqrt(barrel.x() * barrel.x() + barrel.y() * barrel.y()), barrel.z());
                return weaponAimFrame(hand, blade, barrel) * boneTurn;
            }
            return weaponAimRotation(hand, blade) * boneTurn; // (osg: the first is applied first)
        };
        osg::Quat rotation = boneTurn;
        if (sources.mBase.empty())
        {
            layer.mShown = false;
            layer.mBaseTurn.reset();
        }
        else
        {
            osg::Quat aim = layer.mBaseTurn.follow(
                aimOf(sources.mBase), sources.mBaseWeight >= 1.f && mBaseCrossFade >= 1.f, mWriteStep);
            // One gait crosses into the next: the blade with the arms.
            if (mBaseCrossFade < 1.f && layer.mShown)
                aim = layer.mCross.blend({ aim, {} }, mBaseCrossFade * mLayerFadeSeconds, easeFade(mBaseCrossFade))
                          .mRotation;
            if (!layer.mShown)
                layer.mMomentum = {};
            else if (mWriteStep > sShortestStep)
                layer.mMomentum = measureMomentum({ layer.mLast, {} }, { aim, {} }, mWriteStep);
            layer.mLast = aim;
            layer.mShown = true;
            rotation = layer.mOverNative.blend({ boneTurn, {} }, { aim, {} }, sources.mBaseWeight).mRotation;
        }
        if (!sources.mMain.empty())
        {
            const osg::Quat aim = layer.mMainTurn.follow(
                aimOf(sources.mMain), sources.mWeight >= 1.f && sources.mCross >= 1.f, mWriteStep);
            rotation = layer.mMainOver.blend({ rotation, {} }, { aim, {} }, sources.mWeight).mRotation;
        }
        return rotation;
    }

    void SceneDriver::aimWeapon(const AimSources& sources)
    {
        if (mSourceSaberBone < 0 || mTargetWeaponBone < 0)
            return;
        osg::MatrixTransform* aim = findWeaponAim();
        if (!aim)
            return;
        mWeaponBoneTurn = toRigid(mPose.mLocal[mTargetWeaponBone]).mRotation;
        osg::Quat rotation
            = layeredAim(mSourceSaberBone, mTargetWeaponBone, mWeaponBoneTurn, sources, mLayerAims[0]);
        // The blade blends from where the last sequence left it, as the body does:
        // without this a new swing, roll or special move snaps the blade at its start.
        if (sources.mCross < 1.f && mCrossAims)
            rotation = mCrossAim.blend({ rotation, {} }, mCrossFade * mCrossSeconds, sources.mCross).mRotation;
        mLastAim = rotation;
        mNaturalAim = rotation * mWeaponBoneTurn.inverse();
        aim->setMatrix(osg::Matrix::rotate(mNaturalAim));
        mWeaponAimWritten = true;
    }

    osg::MatrixTransform* SceneDriver::findOffhandAim()
    {
        osg::ref_ptr<osg::MatrixTransform> cached;
        if (mOffhandAim.lock(cached) && cached->getNumParents() > 0)
            return cached.get();
        if (mTargetOffhandBone < 0 || !mNodes[mTargetOffhandBone])
            return nullptr;
        // Below the hand bone: a translation to the palm, then the aim node.
        osg::Group* hand = mNodes[mTargetOffhandBone];
        for (unsigned i = 0; i < hand->getNumChildren(); ++i)
        {
            osg::Group* mount = hand->getChild(i)->asGroup();
            if (mount == nullptr)
                continue;
            for (unsigned j = 0; j < mount->getNumChildren(); ++j)
                if (mount->getChild(j)->getName() == sOffhandAimNodeName)
                    if (auto* aim = dynamic_cast<osg::MatrixTransform*>(mount->getChild(j)))
                    {
                        mOffhandAim = aim;
                        return aim;
                    }
        }
        return nullptr;
    }

    void SceneDriver::aimOffhand(const AimSources& sources)
    {
        if (mSourceOffhandBone < 0 || mTargetOffhandBone < 0)
            return;
        osg::MatrixTransform* aim = findOffhandAim();
        if (!aim)
            return;
        osg::Quat rotation = layeredAim(mSourceOffhandBone, mTargetOffhandBone, osg::Quat(), sources, mLayerAims[1]);
        if (sources.mCross < 1.f && mCrossOffhandAims)
            rotation = mCrossOffhandAim.blend({ rotation, {} }, mCrossFade * mCrossSeconds, sources.mCross).mRotation;
        aim->setMatrix(osg::Matrix::rotate(rotation));
        mLastOffhandAim = rotation;
        mOffhandAimWritten = true;
    }

    void SceneDriver::setWeaponTarget(const osg::Vec3f& point, float maxAngle)
    {
        if (!mWeaponTarget)
        {
            mWeaponTargetTurn = osg::Quat();
            mWeaponTargetStep = 0.f;
        }
        mWeaponTarget = point;
        mWeaponTargetAngle = maxAngle;
    }

    void SceneDriver::turnWeaponToTarget()
    {
        if (!mWeaponTarget || !mWeaponAimWritten || mWeaponTargetAngle <= 0.f)
            return;
        osg::MatrixTransform* aim = findWeaponAim();
        if (!aim || aim->getNumParents() == 0)
            return;
        const osg::NodePathList paths = aim->getParent(0)->getParentalNodePaths();
        if (paths.empty())
            return;
        // Everything in the weapon bone's own frame, where the hand is the origin.
        const osg::Matrix toBone = osg::Matrix::inverse(osg::computeLocalToWorld(paths[0]));
        const osg::Vec3f point = *mWeaponTarget * toBone;
        // The natural aim is still on its way in from the swing that led here, and may pass where
        // the other way round to the point is the shorter: the turn follows softly.
        const osg::Quat turn = Combat::turnToward(mNaturalAim * osg::Vec3f(0, 1, 0), point, mWeaponTargetAngle);
        osg::Quat eased;
        eased.slerp(1.0 - std::exp(-std::exchange(mWeaponTargetStep, 0.f) / sWeaponTargetEaseSeconds),
            mWeaponTargetTurn, turn);
        mWeaponTargetTurn = eased;
        const osg::Quat turned = mNaturalAim * eased;
        aim->setMatrix(osg::Matrix::rotate(turned));
        mLastAim = turned * mWeaponBoneTurn; // what comes next blends from here
    }

    void SceneDriver::resetWeaponAim()
    {
        if (mOffhandAimWritten)
        {
            if (osg::MatrixTransform* aim = findOffhandAim())
                aim->setMatrix(osg::Matrix::identity());
            mOffhandAimWritten = false;
        }
        if (!mWeaponAimWritten)
            return;
        if (osg::MatrixTransform* aim = findWeaponAim())
            aim->setMatrix(osg::Matrix::identity());
        mWeaponAimWritten = false;
    }
}
