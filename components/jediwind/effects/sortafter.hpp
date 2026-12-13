#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SORTAFTER_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_SORTAFTER_H

#include <osg/Drawable>
#include <osgUtil/CullVisitor>

namespace Jediwind::Effects
{
    /// Sorts a layer among the see-through things as if it were where the drawable it lies on
    /// is sorted, only a little nearer, so that it is drawn right after that.
    class SortAfter : public osg::DrawableCullCallback
    {
    public:
        explicit SortAfter(float nearer)
            : mNearer(nearer)
        {
        }

        bool cull(osg::NodeVisitor* nv, osg::Drawable* drawable, osg::RenderInfo*) const override
        {
            osgUtil::CullVisitor* cv = nv->asCullVisitor();
            if (cv == nullptr)
                return false;
            const osg::BoundingBox& box = drawable->getBoundingBox();
            if (!box.valid() || cv->isCulled(box))
                return true;
            osg::RefMatrix* matrix = cv->getModelViewMatrix();
            const double depth = -(osg::Vec3d(mCentre) * *matrix).z();
            cv->pushStateSet(drawable->getStateSet());
            cv->addDrawableAndDepth(drawable, matrix, static_cast<float>(depth) - mNearer);
            cv->popStateSet();
            return true;
        }

        osg::Vec3f mCentre; ///< in the layer's frame
        float mNearer;
    };
}

#endif
