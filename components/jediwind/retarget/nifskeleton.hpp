#ifndef OPENMW_COMPONENTS_JEDIWIND_RETARGET_NIFSKELETON_H
#define OPENMW_COMPONENTS_JEDIWIND_RETARGET_NIFSKELETON_H

#include "retargeter.hpp"

namespace Nif
{
    struct NiAVObject;
}

namespace Jediwind::Retarget
{
    /// Every NiNode under `root` (geometry leaves are skipped) with its bind
    /// transform, e.g. Morrowind's meshes/base_anim.nif skeleton.
    Skeleton skeletonFromNif(const Nif::NiAVObject& root);
}

#endif
