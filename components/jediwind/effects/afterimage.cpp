#include "afterimage.hpp"

#include <components/misc/strings/algorithm.hpp>
#include <components/sceneutil/depth.hpp>
#include <components/sceneutil/morphgeometry.hpp>
#include <components/sceneutil/riggeometry.hpp>

#include <osg/BlendFunc>
#include <osg/Geometry>
#include <osg/MatrixTransform>
#include <osg/NodeVisitor>
#include <osg/Transform>

#include <algorithm>
#include <string_view>

namespace Jediwind::Effects
{
    namespace
    {
        class CopyBodyVisitor : public osg::NodeVisitor
        {
        public:
            explicit CopyBodyVisitor(const osg::Matrixf& parentToWorld)
                : osg::NodeVisitor(TRAVERSE_ACTIVE_CHILDREN)
                , mParentToWorld(parentToWorld)
            {
            }

            void apply(osg::Node& node) override
            {
                for (std::string_view left : { "Jediwind Blade", "Jediwind Body Mark", "Jediwind Gore" })
                    if (Misc::StringUtils::ciStartsWith(node.getName(), left))
                        return;
                traverse(node);
            }

            void apply(osg::Drawable& drawable) override
            {
                osg::ref_ptr<osg::Geometry> still;
                if (const auto* rig = dynamic_cast<const SceneUtil::RigGeometry*>(&drawable))
                    still = rig->copyPosedGeometry();
                else if (const auto* morph = dynamic_cast<const SceneUtil::MorphGeometry*>(&drawable))
                {
                    if (const osg::ref_ptr<osg::Geometry> source = morph->getSourceGeometry())
                        still = new osg::Geometry(*source, osg::CopyOp::SHALLOW_COPY);
                }
                else if (const osg::Geometry* geometry = drawable.asGeometry())
                    still = new osg::Geometry(*geometry, osg::CopyOp::SHALLOW_COPY);
                if (still == nullptr)
                    return;
                still->setUpdateCallback(nullptr);
                still->setCullCallback(nullptr);
                still->setNodeMask(~0u);

                // All the state on the way down, as it is now.
                osg::ref_ptr<osg::StateSet> state = new osg::StateSet;
                for (const osg::Node* node : getNodePath())
                    if (const osg::StateSet* own = node->getStateSet())
                        state->merge(*own);
                osg::ref_ptr<osg::MatrixTransform> place
                    = new osg::MatrixTransform(osg::Matrixf(osg::computeLocalToWorld(getNodePath())) * mParentToWorld);
                place->setStateSet(state);
                place->addChild(still);
                mCopy->addChild(place);
            }

            osg::ref_ptr<osg::Group> mCopy = new osg::Group;

        private:
            osg::Matrixf mParentToWorld;
        };
    }

    osg::ref_ptr<osg::Group> copyPosedBody(osg::Node& body, const osg::Matrixf& parentToWorld, unsigned int skipMask)
    {
        CopyBodyVisitor visitor(parentToWorld);
        visitor.setTraversalMask(~skipMask);
        body.accept(visitor);
        return visitor.mCopy;
    }

    float afterimageAlpha(float progress)
    {
        constexpr float most = 0.4f;
        return most * (1.f - std::clamp(progress, 0.f, 1.f));
    }

    Afterimage::Afterimage(osg::ref_ptr<osg::Group> body, float life)
        : mBody(std::move(body))
        , mMaterial(new osg::Material)
        , mLife(std::max(life, 0.01f))
    {
        constexpr unsigned int everywhere = osg::StateAttribute::ON | osg::StateAttribute::OVERRIDE;
        mBody->setName("Jediwind Afterimage");
        osg::StateSet* state = mBody->getOrCreateStateSet();
        state->setDataVariance(osg::Object::DYNAMIC);
        state->setAttributeAndModes(new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA), everywhere);
        // AutoDepth follows the renderer's reversed-Z setting.
        state->setAttributeAndModes(new SceneUtil::AutoDepth(osg::Depth::LEQUAL, 0.0, 1.0, false), everywhere);
        state->setRenderBinDetails(10, "DepthSortedBin", osg::StateSet::OVERRIDE_RENDERBIN_DETAILS);
        mMaterial->setDataVariance(osg::Object::DYNAMIC);
        mMaterial->setColorMode(osg::Material::OFF);
        mMaterial->setDiffuse(osg::Material::FRONT_AND_BACK, osg::Vec4f(1, 1, 1, afterimageAlpha(0.f)));
        mMaterial->setAmbient(osg::Material::FRONT_AND_BACK, osg::Vec4f(1, 1, 1, 1));
        state->setAttributeAndModes(mMaterial, everywhere);
        state->addUniform(new osg::Uniform("colorMode", 0), everywhere);
    }

    bool Afterimage::update(float dt)
    {
        mAge += dt;
        mMaterial->setAlpha(osg::Material::FRONT_AND_BACK, afterimageAlpha(mAge / mLife));
        return mAge < mLife;
    }
}
