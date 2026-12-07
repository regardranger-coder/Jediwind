#ifndef OPENMW_MWRENDER_JEDIWINDANIMATION_H
#define OPENMW_MWRENDER_JEDIWINDANIMATION_H

#include <components/jediwind/retarget/scenedriver.hpp>

#include <osg/ref_ptr>

#include <string>

namespace osg
{
    class Group;
}

namespace Resource
{
    class ResourceSystem;
}

namespace MWRender::Jediwind
{
    /// Creates a Jedi Academy animation driver for an actor whose skeleton
    /// root is `root` and whose bind skeleton comes from `skeletonModel`
    /// (e.g. meshes/base_anim.nif). Shared data (GLA, animation.cfg,
    /// profiles, retargeters) is loaded once and cached. Returns nullptr,
    /// after logging why once, when Jedi Academy data is not mounted or the
    /// skeleton cannot be retargeted.
    osg::ref_ptr<::Jediwind::Retarget::SceneDriver> createDriver(
        Resource::ResourceSystem& resourceSystem, const std::string& skeletonModel, osg::Group& root);
}

#endif
