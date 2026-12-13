#include "ghoul2source.hpp"

namespace Jediwind::Retarget
{
    Skeleton skeletonFromGla(const Ghoul2::GlaFile& gla)
    {
        Skeleton skeleton;
        const auto& bones = gla.getBones();
        for (const auto& bone : bones)
        {
            skeleton.mNames.push_back(bone.mName);
            skeleton.mParents.push_back(bone.mParent);
            skeleton.mBindLocal.push_back(
                bone.mParent < 0 ? bone.mBasePose : bones[bone.mParent].mBasePose.inverse() * bone.mBasePose);
        }
        skeleton.computeModelSpace();
        return skeleton;
    }

    std::span<const Matrix3x4> GlaSampler::sample(const Ghoul2::GlaFile& gla, const Ghoul2::FrameSample& frames)
    {
        mSkin.resize(gla.getBoneCount());
        mModel.resize(gla.getBoneCount());
        if (!mCurved)
            gla.sampleSkin(frames.mFrameA, frames.mFrameB, frames.mBlend, mSkin);
        else
            gla.sampleSkin(frames.mFrameBefore, frames.mFrameA, frames.mFrameB, frames.mFrameAfter, frames.mBlend, mSkin);
        gla.toModelSpace(mSkin, mModel);
        return mModel;
    }
}
