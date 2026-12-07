#include "scenedriver.hpp"

#include <components/misc/strings/algorithm.hpp>
#include <components/nifosg/matrixtransform.hpp>
#include <components/sceneutil/skeleton.hpp>

#include <osg/NodeVisitor>

#include <algorithm>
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
    {
        if (mNodes.size() != mRetargeter->getTarget().mNames.size())
            throw std::runtime_error("scene driver node list does not match the target skeleton");
    }

    bool SceneDriver::play(std::string_view sequence, float speed, bool loop)
    {
        const Ghoul2::AnimationSequence* found = mLibrary->mConfig->find(sequence);
        if (!found)
            return false;
        auto copy = std::make_unique<Ghoul2::AnimationSequence>(*found);
        if (loop && copy->mLoopFrame < 0)
            copy->mLoopFrame = 0;
        mSequence = std::move(copy);
        mPlayer = Ghoul2::SequencePlayer(*mSequence, speed);
        mTargetWeight = 1.f;
        return true;
    }

    void SceneDriver::stop()
    {
        mTargetWeight = 0.f;
    }

    void SceneDriver::advance(float seconds)
    {
        if (!mSequence)
            return;
        mPlayer.advance(seconds);
        // A one-shot sequence that reached its end fades back to native.
        if (mPlayer.isFinished())
            mTargetWeight = 0.f;

        const float step = mFadeSeconds > 0.f ? seconds / mFadeSeconds : 1.f;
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
        if (!mSequence || mWeight <= 0.f)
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

        const auto source = mSampler.sample(*mLibrary->mGla, mPlayer.current());
        mRetargeter->apply(source, mPose, mWeight);

        for (int b : mDriven)
        {
            osg::MatrixTransform* node = mNodes[b];
            if (!node)
                continue;
            writeLocal(*node, mPose.mLocal[b]);
            mLastWritten[b] = readLocal(*node);
            mHasWritten[b] = 1;
        }
    }

    void SceneDriver::operator()(osg::Node* node, osg::NodeVisitor* nv)
    {
        traverse(node, nv); // native keyframe/rotate controllers first
        applyToScene();
        // Skinned meshes computed this frame's bone matrices during the
        // traversal above, before the pose was written: make them recompute.
        if (mSequence)
            if (auto* skeleton = dynamic_cast<SceneUtil::Skeleton*>(node))
                skeleton->markBoneMatricesDirty();
    }
}
