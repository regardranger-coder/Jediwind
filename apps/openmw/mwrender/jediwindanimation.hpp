#ifndef OPENMW_MWRENDER_JEDIWINDANIMATION_H
#define OPENMW_MWRENDER_JEDIWINDANIMATION_H

#include <components/jediwind/retarget/scenedriver.hpp>

#include <osg/Vec3f>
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

    /// How far the first-person arms are moved from where the Jedi Academy pose
    /// holds them relative to the head (actor axes: +Y forward, +Z up), so the
    /// hands and the blade sit in view, and the height in view (radians from the
    /// line of sight) the arms are tilted to bring the weapon hand to. The debug
    /// environment variable JEDIWIND_FP_ARMS="x y z elevationDegrees" overrides them.
    struct FirstPersonArms
    {
        osg::Vec3f mOffset;
        float mHandElevation = 0.f;
    };
    FirstPersonArms firstPersonArms();
}

#endif
