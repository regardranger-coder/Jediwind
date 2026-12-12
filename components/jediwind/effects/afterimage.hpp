#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_AFTERIMAGE_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_AFTERIMAGE_H

#include <osg/Group>
#include <osg/Material>
#include <osg/Matrixf>
#include <osg/ref_ptr>

namespace Jediwind::Effects
{
    /// A still copy of everything drawn under `body`, posed as last drawn, in
    /// the world frame (`parentToWorld`: the frame `body` hangs in). Textures and
    /// unposed meshes are shared. Lit blades, wounds and nodes with only
    /// `skipMask` bits are left out.
    osg::ref_ptr<osg::Group> copyPosedBody(osg::Node& body, const osg::Matrixf& parentToWorld, unsigned int skipMask);

    /// How solid an afterimage is at `progress` (0..1) of its life.
    float afterimageAlpha(float progress);

    /// What Force speed leaves behind a runner: a see-through copy of the body
    /// that stays where it was and fades.
    class Afterimage
    {
    public:
        Afterimage(osg::ref_ptr<osg::Group> body, float life);

        osg::Group* getNode() const { return mBody.get(); }

        /// False once it has faded.
        bool update(float dt);

    private:
        osg::ref_ptr<osg::Group> mBody;
        osg::ref_ptr<osg::Material> mMaterial;
        float mLife;
        float mAge = 0.f;
    };
}

#endif
