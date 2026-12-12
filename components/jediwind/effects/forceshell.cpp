#include "forceshell.hpp"

#include "effectinstance.hpp"

#include <components/sceneutil/depth.hpp>

#include <osg/BlendFunc>
#include <osg/Uniform>
#include <osgUtil/CullVisitor>

#include <algorithm>

namespace Jediwind::Effects
{
    namespace
    {
        /// True while a shell is being gathered in this thread.
        thread_local bool sDrawing = false;

        constexpr unsigned int sOverride = osg::StateAttribute::ON | osg::StateAttribute::OVERRIDE;
        /// The skin's own image stays on unit 0 (its holes are kept); the reflected one goes here.
        constexpr int sImageUnit = 1;
        constexpr float sFadeIn = 0.25f;
        constexpr float sFadeOut = 0.5f;
        /// How far the shell stands off the body, in Morrowind units.
        constexpr float sBulge = 1.6f;

        osg::ref_ptr<osg::Texture2D> repeating(osg::ref_ptr<osg::Texture2D> texture)
        {
            // The fallback glow is shared, so a copy gets the wrapping.
            osg::ref_ptr<osg::Texture2D> result
                = new osg::Texture2D(*(texture != nullptr ? texture : effectGlowTexture()), osg::CopyOp::SHALLOW_COPY);
            result->setWrap(osg::Texture::WRAP_S, osg::Texture::REPEAT);
            result->setWrap(osg::Texture::WRAP_T, osg::Texture::REPEAT);
            return result;
        }
    }

    osg::Vec3f forceShellColour(ForceShellKind kind)
    {
        switch (kind)
        {
            case ForceShellKind::Protect:
                return osg::Vec3f(0.f, 1.f, 0.f);
            case ForceShellKind::Absorb:
                return osg::Vec3f(0.05f, 0.15f, 1.f);
            case ForceShellKind::Rage:
                return osg::Vec3f(1.f, 0.f, 0.f);
            default:
                return osg::Vec3f(0.3f, 0.5f, 1.f);
        }
    }

    float advanceForceShell(float strength, bool on, float dt)
    {
        return on ? std::min(1.f, strength + dt / sFadeIn) : std::max(0.f, strength - dt / sFadeOut);
    }

    void NotInForceShell::operator()(osg::Node* node, osg::NodeVisitor* nv)
    {
        if (!sDrawing)
            traverse(node, nv);
    }

    ForceShell::ForceShell(osg::ref_ptr<osg::Program> program, osg::ref_ptr<osg::Texture2D> shell,
        osg::ref_ptr<osg::Texture2D> sight, unsigned int skipMask, const std::function<void(osg::StateSet&)>& prepare)
        : mSkipMask(skipMask)
    {
        shell = repeating(shell);
        sight = repeating(sight);
        const auto makeState = [&](bool sense, osg::Depth::Function depth) {
            osg::ref_ptr<osg::StateSet> state = new osg::StateSet;
            state->setDataVariance(osg::Object::DYNAMIC);
            state->setAttributeAndModes(program, sOverride);
            state->setAttributeAndModes(new osg::BlendFunc(GL_ONE, GL_ONE), sOverride);
            // AutoDepth follows the renderer's reversed-Z setting.
            state->setAttributeAndModes(new SceneUtil::AutoDepth(depth, 0.0, 1.0, false), sOverride);
            state->setTextureAttributeAndModes(sImageUnit, sense ? sight : shell, sOverride);
            // After the transparent things of the body itself (hair).
            state->setRenderBinDetails(12, "DepthSortedBin", osg::StateSet::OVERRIDE_RENDERBIN_DETAILS);
            state->addUniform(new osg::Uniform("diffuseMap", 0), sOverride);
            state->addUniform(new osg::Uniform("shellMap", sImageUnit), sOverride);
            state->addUniform(new osg::Uniform("shellSight", sense));
            state->addUniform(new osg::Uniform("shellBulge", sBulge));
            state->addUniform(new osg::Uniform("shellColour", osg::Vec3f()));
            state->addUniform(new osg::Uniform("shellTime", 0.f));
            if (prepare)
                prepare(*state);
            return state;
        };
        for (std::size_t i = 0; i < mLayers.size(); ++i)
        {
            const auto kind = static_cast<ForceShellKind>(i);
            mLayers[i].mColour = forceShellColour(kind);
            for (osg::ref_ptr<osg::StateSet>& state : mLayers[i].mStates)
                state = makeState(kind == ForceShellKind::Sense, osg::Depth::LEQUAL);
            if (kind == ForceShellKind::Sense)
                for (osg::ref_ptr<osg::StateSet>& state : mLayers[i].mThroughWalls)
                    state = makeState(true, osg::Depth::ALWAYS);
        }
    }

    void ForceShell::setSense(const osg::Vec3f& colour, bool throughWalls)
    {
        mLayers[static_cast<std::size_t>(ForceShellKind::Sense)].mColour = colour;
        mSenseThroughWalls = throughWalls;
    }

    bool ForceShell::update(float dt)
    {
        mTime += dt;
        bool any = false;
        for (Layer& layer : mLayers)
        {
            layer.mStrength = advanceForceShell(layer.mStrength, layer.mOn, dt);
            any = any || layer.mOn || layer.mStrength > 0.f;
        }
        return any;
    }

    void ForceShell::operator()(osg::Node* node, osgUtil::CullVisitor* cv)
    {
        traverse(node, cv);
        if (sDrawing)
            return;
        const osg::Node::NodeMask mask = cv->getTraversalMask();
        const std::size_t frame = cv->getTraversalNumber() % 2;
        for (const Layer& layer : mLayers)
        {
            if (layer.mStrength <= 0.f)
                continue;
            const bool through = mSenseThroughWalls && layer.mThroughWalls[frame] != nullptr;
            osg::StateSet* state = through ? layer.mThroughWalls[frame] : layer.mStates[frame];
            state->getUniform("shellColour")->set(layer.mColour * layer.mStrength);
            state->getUniform("shellTime")->set(mTime);
            cv->pushStateSet(state);
            cv->setTraversalMask(mask & ~mSkipMask);
            sDrawing = true;
            traverse(node, cv);
            sDrawing = false;
            cv->setTraversalMask(mask);
            cv->popStateSet();
        }
    }
}
