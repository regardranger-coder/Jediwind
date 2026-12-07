#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_GHOUL2SOURCE_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_GHOUL2SOURCE_H

#include "retargeter.hpp"

#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/playback.hpp>

namespace Jediwind::Retarget
{
    /// Source skeleton (bind pose) of a GLA animation library.
    Skeleton skeletonFromGla(const Ghoul2::GlaFile& gla);

    /// Reusable per-actor scratch buffers for sampling a GLA. Owned by the
    /// actor, so sampling allocates nothing per frame and shares nothing.
    struct GlaSampler
    {
        std::vector<Ghoul2::BoneTransform> mSkin;
        std::vector<Matrix3x4> mModel;

        /// Model-space source pose at a playback sample.
        std::span<const Matrix3x4> sample(const Ghoul2::GlaFile& gla, const Ghoul2::FrameSample& frames);
    };
}

#endif
