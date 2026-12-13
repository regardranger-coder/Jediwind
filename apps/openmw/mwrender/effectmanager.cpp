#include "effectmanager.hpp"

#include <osg/PositionAttitudeTransform>

#include <components/resource/resourcesystem.hpp>
#include <components/resource/scenemanager.hpp>

#include <components/sceneutil/controller.hpp>
#include <components/sceneutil/lightmanager.hpp>
#include <components/sceneutil/lightutil.hpp>
#include <components/sceneutil/nodecallback.hpp>
#include <components/jediwind/effects/afterimage.hpp>
#include <components/jediwind/effects/clashflare.hpp>
#include <components/jediwind/effects/effectinstance.hpp>
#include <components/jediwind/effects/effectloader.hpp>
#include <components/jediwind/effects/gore.hpp>
#include <components/jediwind/effects/lightningbolt.hpp>
#include <components/jediwind/effects/sabermarks.hpp>
#include <components/jediwind/effects/sabertrail.hpp>
#include <components/jediwind/effects/scorchmarks.hpp>
#include <components/jediwind/effects/worldsurface.hpp>
#include <components/jediwind/saber/sabermodel.hpp>

#include "animation.hpp"
#include "util.hpp"
#include "vismask.hpp"

#include <algorithm>

namespace MWRender
{

    EffectManager::EffectManager(osg::ref_ptr<osg::Group> parent, Resource::ResourceSystem* resourceSystem)
        : mParentNode(std::move(parent))
        , mResourceSystem(resourceSystem)
    {
        mJediwindGore = std::make_unique<Jediwind::Effects::GoreSystem>(mParentNode.get(), [this](osg::Node& node) {
            node.setNodeMask(Mask_Effect);
            // Built in code, so it has not been through the scene manager's shader pass.
            mResourceSystem->getSceneManager()->recreateShaders(&node);
        });
    }

    Jediwind::Effects::GoreSystem& EffectManager::getJediwindGore()
    {
        return *mJediwindGore;
    }

    EffectManager::~EffectManager()
    {
        clear();
    }

    void EffectManager::addEffect(VFS::Path::NormalizedView model, std::string_view textureOverride,
        const osg::Vec3f& worldPosition, float scale, bool isMagicVFX, bool useAmbientLight, std::string_view effectId,
        bool loop)
    {
        osg::ref_ptr<osg::Node> node = mResourceSystem->getSceneManager()->getInstance(model);

        node->setNodeMask(Mask_Effect);

        Effect effect;
        effect.mAnimTime = std::make_shared<EffectAnimationTime>();
        effect.mLoop = loop;
        effect.mEffectId = effectId;

        SceneUtil::FindMaxControllerLengthVisitor findMaxLengthVisitor;
        node->accept(findMaxLengthVisitor);
        effect.mMaxControllerLength = findMaxLengthVisitor.getMaxLength();

        osg::ref_ptr<osg::PositionAttitudeTransform> trans = new osg::PositionAttitudeTransform;
        trans->setPosition(worldPosition);
        trans->setScale(osg::Vec3f(scale, scale, scale));
        trans->addChild(node);

        effect.mTransform = trans;

        SceneUtil::AssignControllerSourcesVisitor assignVisitor(effect.mAnimTime);
        node->accept(assignVisitor);

        if (isMagicVFX)
            overrideFirstRootTexture(VFS::Path::toNormalized(textureOverride), mResourceSystem, *node);
        else
            overrideTexture(VFS::Path::toNormalized(textureOverride), mResourceSystem, *node);

        mParentNode->addChild(trans);

        if (useAmbientLight)
        {
            // Morrowind has a white ambient light attached to the root VFX node of the scenegraph
            node->getOrCreateStateSet()->setAttributeAndModes(
                getVFXLightModelInstance(), osg::StateAttribute::ON | osg::StateAttribute::OVERRIDE);
        }

        mResourceSystem->getSceneManager()->setUpNormalsRTForStateSet(node->getOrCreateStateSet(), false);

        mEffects.push_back(std::move(effect));
    }


    namespace
    {
        /// Seconds a saber trail spans; the trail images fade out over the first quarter or so of it.
        constexpr float sJediwindTrailLife = 0.2f;
        /// Burn strips kept at once (the oldest gives way): some ten seconds of two blades in a wall.
        constexpr std::size_t sJediwindMarkCapacity = 1024;
        /// Shots' scorch marks kept at once, and how long one stays, its fading included.
        constexpr std::size_t sJediwindScorchCapacity = 192;
        constexpr float sJediwindScorchLife = 45.f;
        constexpr float sJediwindScorchFade = 6.f;
    }

    void EffectManager::addJediwindEffect(const Jediwind::Effects::EffectFile& effect, const osg::Vec3f& worldPosition)
    {
        addJediwindEffect(effect, worldPosition, osg::Vec3f(0, 0, 1));
    }

    void EffectManager::sampleJediwindSaberTrail(
        const void* owner, std::size_t index, const Jediwind::Saber::LitBlade& blade)
    {
        std::unique_ptr<Jediwind::Effects::SaberTrail>& trail = mJediwindTrails[{ owner, index }];
        if (!trail)
        {
            const Jediwind::Effects::EffectTextureLoader loadTexture = Jediwind::Effects::makeEffectTextureLoader(
                *mResourceSystem->getVFS(), *mResourceSystem->getImageManager());
            trail = std::make_unique<Jediwind::Effects::SaberTrail>(loadTexture(Jediwind::Effects::sSaberTrailGlow),
                loadTexture(Jediwind::Effects::sSaberTrailCore), sJediwindTrailLife);
            trail->getNode()->setNodeMask(Mask_Effect);
            // Built in code, so it has not been through the scene manager's shader pass.
            mResourceSystem->getSceneManager()->recreateShaders(trail->getNode());
            mParentNode->addChild(trail->getNode());
        }
        trail->addSample(blade.mBase, blade.mTip, blade.mColor, mJediwindTime);
    }

    Jediwind::Effects::SaberMarks& EffectManager::getJediwindMarks()
    {
        if (!mJediwindMarks)
        {
            const Jediwind::Effects::EffectTextureLoader loadTexture = Jediwind::Effects::makeEffectTextureLoader(
                *mResourceSystem->getVFS(), *mResourceSystem->getImageManager());
            mJediwindMarks = std::make_unique<Jediwind::Effects::SaberMarks>(
                loadTexture(Jediwind::Effects::sSaberBurnMark), loadTexture(Jediwind::Effects::sSaberGlowMark),
                sJediwindMarkCapacity);
            mJediwindMarks->getNode()->setNodeMask(Mask_Effect);
            mResourceSystem->getSceneManager()->recreateShaders(mJediwindMarks->getNode());
            mParentNode->addChild(mJediwindMarks->getNode());
        }
        return *mJediwindMarks;
    }

    void EffectManager::addJediwindEffect(
        const Jediwind::Effects::EffectFile& effect, const osg::Vec3f& worldPosition, const osg::Vec3f& axis)
    {
        const Jediwind::Effects::EffectTextureLoader loadTexture = Jediwind::Effects::makeEffectTextureLoader(
            *mResourceSystem->getVFS(), *mResourceSystem->getImageManager());
        JediwindEffect playing;
        playing.mInstance = std::make_unique<Jediwind::Effects::EffectInstance>(effect, loadTexture,
            axis, Jediwind::Saber::sJediAcademyToMorrowind, ++mJediwindEffectSeed);
        playing.mTransform = new osg::PositionAttitudeTransform;
        playing.mTransform->setNodeMask(Mask_Effect);
        playing.mTransform->setPosition(worldPosition);
        playing.mTransform->addChild(playing.mInstance->getNode());
        // Built in code, so it has not been through the scene manager's shader pass.
        mResourceSystem->getSceneManager()->recreateShaders(playing.mInstance->getNode());
        mParentNode->addChild(playing.mTransform);
        mJediwindEffects.push_back(std::move(playing));
    }

    void EffectManager::addJediwindForceEffect(
        const Jediwind::Effects::EffectFile& effect, const osg::Vec3f& worldPosition, const osg::Vec3f& axis)
    {
        const Jediwind::Effects::EffectTextureLoader load = Jediwind::Effects::makeEffectTextureLoader(
            *mResourceSystem->getVFS(), *mResourceSystem->getImageManager());
        const Jediwind::Effects::EffectTextureLoader loadOnce = [&](std::string_view shader) {
            const auto found = mJediwindForceTextures.find(shader);
            if (found != mJediwindForceTextures.end())
                return found->second;
            return mJediwindForceTextures.emplace(std::string(shader), load(shader)).first->second;
        };
        JediwindEffect playing;
        playing.mInstance = std::make_unique<Jediwind::Effects::EffectInstance>(effect, loadOnce, axis,
            Jediwind::Saber::sJediAcademyToMorrowind, ++mJediwindEffectSeed, Jediwind::Effects::EffectDetail::Full);
        playing.mInstance->setView(mJediwindViewRight, mJediwindViewUp);
        playing.mTransform = new osg::PositionAttitudeTransform;
        playing.mTransform->setNodeMask(Mask_Effect);
        playing.mTransform->setPosition(worldPosition);
        playing.mTransform->addChild(playing.mInstance->getNode());
        // Built in code, so it has not been through the scene manager's shader pass.
        mResourceSystem->getSceneManager()->recreateShaders(playing.mInstance->getNode());
        mParentNode->addChild(playing.mTransform);
        mJediwindEffects.push_back(std::move(playing));
    }

    void EffectManager::addJediwindShotEffect(const Jediwind::Effects::EffectFile& effect,
        const osg::Vec3f& worldPosition, const osg::Vec3f& axis,
        const std::vector<Jediwind::Effects::SurfaceContact>& barriers,
        const Jediwind::Effects::SurfaceContact* surface,
        const std::vector<Jediwind::Effects::WorldTriangle>& triangles, osg::Node* mover, float scale)
    {
        using namespace Jediwind::Effects;
        if (!mJediwindShaders)
            mJediwindShaders = loadEffectShaders(*mResourceSystem->getVFS());
        const EffectTextureLoader load
            = makeEffectTextureLoader(*mResourceSystem->getVFS(), *mResourceSystem->getImageManager());
        const EffectTextureLoader loadOnce
            = [&](std::string_view image) { return mJediwindShotTextures.get(image, load); };
        const EffectShaderFinder findShader
            = [this](std::string_view name) { return findEffectShader(*mJediwindShaders, name); };

        JediwindEffect playing;
        playing.mInstance = std::make_unique<EffectInstance>(effect, loadOnce, axis,
            Jediwind::Saber::sJediAcademyToMorrowind * scale, ++mJediwindEffectSeed, EffectDetail::World, findShader);
        playing.mInstance->setView(mJediwindViewRight, mJediwindViewUp);
        playing.mInstance->setEye(mJediwindEye - worldPosition);
        for (const SurfaceContact& barrier : barriers)
            playing.mInstance->addBarrier(barrier.mPoint - worldPosition, barrier.mNormal);
        playing.mTransform = new osg::PositionAttitudeTransform;
        playing.mTransform->setNodeMask(Mask_Effect);
        playing.mTransform->setPosition(worldPosition);
        playing.mTransform->addChild(playing.mInstance->getNode());
        // Built in code, so it has not been through the scene manager's shader pass.
        mResourceSystem->getSceneManager()->recreateShaders(playing.mInstance->getNode());
        mParentNode->addChild(playing.mTransform);
        mJediwindEffects.push_back(std::move(playing));

        if (surface == nullptr)
            return;
        for (const Primitive& primitive : effect.mPrimitives)
        {
            if (primitive.mType != PrimitiveType::Decal)
                continue;
            if (mJediwindScorches == nullptr)
            {
                mJediwindScorches = std::make_unique<ScorchMarks>(sJediwindScorchCapacity, sJediwindScorchLife,
                    sJediwindScorchFade,
                    [this](osg::Node& node) { mResourceSystem->getSceneManager()->recreateShaders(&node); });
                mJediwindScorches->getNode()->setNodeMask(Mask_Effect);
                mParentNode->addChild(mJediwindScorches->getNode());
            }
            mJediwindScorches->add(primitive, *surface, triangles, mover, loadOnce, findShader,
                Jediwind::Saber::sJediAcademyToMorrowind);
        }
    }

    void EffectManager::setJediwindView(const osg::Vec3f& right, const osg::Vec3f& up, const osg::Vec3f& eye)
    {
        mJediwindEye = eye;
        mJediwindViewRight = right;
        mJediwindViewUp = up;
    }

    void EffectManager::addJediwindAfterimage(osg::ref_ptr<osg::Group> body, float life)
    {
        auto image = std::make_unique<Jediwind::Effects::Afterimage>(std::move(body), life);
        image->getNode()->setNodeMask(Mask_Effect);
        image->getNode()->addCullCallback(new SceneUtil::LightListCallback);
        mResourceSystem->getSceneManager()->setUpNormalsRTForStateSet(image->getNode()->getOrCreateStateSet(), false);
        mParentNode->addChild(image->getNode());
        mJediwindAfterimages.push_back(std::move(image));
    }

    namespace
    {
        /// Sets a clash flash's light each frame (the light is double-buffered by frame).
        class JediwindFlashCallback : public SceneUtil::NodeCallback<JediwindFlashCallback, SceneUtil::LightSource*>
        {
        public:
            explicit JediwindFlashCallback(const osg::Vec4f& colour)
                : mColour(colour)
            {
            }

            void operator()(SceneUtil::LightSource* node, osg::NodeVisitor* nv)
            {
                osg::Light* light = node->getLight(nv->getTraversalNumber());
                light->setDiffuse(mColour * mStrength);
                light->setSpecular(mColour * mStrength);
                traverse(node, nv);
            }

            osg::Vec4f mColour;
            float mStrength = 1.f;
        };
    }

    void EffectManager::addJediwindFlash(
        const osg::Vec3f& worldPosition, const osg::Vec4f& colour, float radius, float life)
    {
        osg::ref_ptr<osg::Light> light(new osg::Light);
        light->setDiffuse(colour);
        light->setSpecular(colour);
        light->setAmbient(osg::Vec4f(0.f, 0.f, 0.f, 1.f));
        SceneUtil::configureLight(light, radius, true);
        osg::ref_ptr<SceneUtil::LightSource> source = new SceneUtil::LightSource;
        source->setNodeMask(Mask_Lighting);
        source->setRadius(radius);
        source->setLight(light);
        osg::ref_ptr<JediwindFlashCallback> callback = new JediwindFlashCallback(colour);
        source->addUpdateCallback(callback);
        JediwindFlash flash;
        flash.mTransform = new osg::PositionAttitudeTransform;
        flash.mTransform->setPosition(worldPosition);
        flash.mTransform->addChild(source);
        flash.mCallback = callback;
        flash.mLife = std::max(life, 0.01f);
        mParentNode->addChild(flash.mTransform);
        mJediwindFlashes.push_back(std::move(flash));
    }

    void EffectManager::addJediwindFlare(const osg::Vec3f& worldPosition, const osg::Vec3f& colour, float strength,
        float life, Jediwind::Effects::FlareKind kind)
    {
        const Jediwind::Effects::EffectTextureLoader loadTexture = Jediwind::Effects::makeEffectTextureLoader(
            *mResourceSystem->getVFS(), *mResourceSystem->getImageManager());
        JediwindFlare flare;
        flare.mFlare = std::make_unique<Jediwind::Effects::ClashFlare>(
            loadTexture(Jediwind::Effects::sSaberFlare), colour, strength, life, kind);
        flare.mTransform = new osg::PositionAttitudeTransform;
        flare.mTransform->setNodeMask(Mask_Effect);
        flare.mTransform->setPosition(worldPosition);
        flare.mTransform->setCullingActive(false);
        flare.mTransform->addChild(flare.mFlare->getNode());
        // Built in code, so it has not been through the scene manager's shader pass.
        mResourceSystem->getSceneManager()->recreateShaders(flare.mFlare->getNode());
        mParentNode->addChild(flare.mTransform);
        mJediwindFlares.push_back(std::move(flare));
    }

    void EffectManager::addJediwindLightning(
        const osg::Vec3f& from, const osg::Vec3f& to, const Jediwind::Effects::BoltShape& shape, float life,
        const Jediwind::Effects::BoltColours& colours)
    {
        auto bolt = std::make_unique<Jediwind::Effects::LightningBolt>(
            Jediwind::Effects::makeLightningBolt(from, to, shape, ++mJediwindEffectSeed), life, colours);
        bolt->getNode()->setNodeMask(Mask_Effect);
        // Built in code, so it has not been through the scene manager's shader pass.
        mResourceSystem->getSceneManager()->recreateShaders(bolt->getNode());
        mParentNode->addChild(bolt->getNode());
        mJediwindBolts.push_back(std::move(bolt));
    }

    void EffectManager::removeEffect(std::string_view effectId)
    {
        mEffects.erase(std::remove_if(mEffects.begin(), mEffects.end(),
                           [effectId, this](Effect& effect) {
                               if (effectId == effect.mEffectId)
                               {
                                   mParentNode->removeChild(effect.mTransform);
                                   return true;
                               }

                               return false;
                           }),
            mEffects.end());
    }

    void EffectManager::update(float dt, float playerDt, bool heldSmoke)
    {
        mEffects.erase(std::remove_if(mEffects.begin(), mEffects.end(),
                           [dt, this](Effect& effect) {
                               bool remove = false;
                               effect.mAnimTime->addTime(dt);
                               if (effect.mAnimTime->getTime() >= effect.mMaxControllerLength)
                               {
                                   if (effect.mLoop)
                                   {
                                       float remainder = effect.mAnimTime->getTime() - effect.mMaxControllerLength;
                                       effect.mAnimTime->resetTime(remainder);
                                   }
                                   else
                                   {
                                       mParentNode->removeChild(effect.mTransform);
                                       remove = true;
                                   }
                               }

                               return remove;
                           }),
            mEffects.end());

        mJediwindEffects.erase(std::remove_if(mJediwindEffects.begin(), mJediwindEffects.end(),
                                   [dt, this](JediwindEffect& effect) {
                                       effect.mInstance->setView(mJediwindViewRight, mJediwindViewUp);
                                       effect.mInstance->setEye(
                                           mJediwindEye - osg::Vec3f(effect.mTransform->getPosition()));
                                       if (effect.mInstance->update(dt))
                                           return false;
                                       mParentNode->removeChild(effect.mTransform);
                                       return true;
                                   }),
            mJediwindEffects.end());

        mJediwindFlashes.erase(std::remove_if(mJediwindFlashes.begin(), mJediwindFlashes.end(),
                                   [playerDt, this](JediwindFlash& flash) {
                                       flash.mAge += playerDt;
                                       if (flash.mAge < flash.mLife)
                                       {
                                           // Full at once, then a fast fall (squared), as a flash does.
                                           const float left = 1.f - flash.mAge / flash.mLife;
                                           static_cast<JediwindFlashCallback*>(flash.mCallback.get())->mStrength
                                               = left * left;
                                           return false;
                                       }
                                       mParentNode->removeChild(flash.mTransform);
                                       return true;
                                   }),
            mJediwindFlashes.end());

        std::erase_if(mJediwindFlares, [playerDt, this](JediwindFlare& flare) {
            if (flare.mFlare->update(playerDt))
                return false;
            mParentNode->removeChild(flare.mTransform);
            return true;
        });

        mJediwindBolts.erase(std::remove_if(mJediwindBolts.begin(), mJediwindBolts.end(),
                                 [playerDt, this](std::unique_ptr<Jediwind::Effects::LightningBolt>& bolt) {
                                     if (bolt->update(playerDt))
                                         return false;
                                     mParentNode->removeChild(bolt->getNode());
                                     return true;
                                 }),
            mJediwindBolts.end());

        std::erase_if(mJediwindAfterimages, [playerDt, this](const std::unique_ptr<Jediwind::Effects::Afterimage>& image) {
            if (image->update(playerDt))
                return false;
            mParentNode->removeChild(image->getNode());
            return true;
        });

        mJediwindGore->setHeld(heldSmoke);
        mJediwindGore->update(dt, playerDt);

        mJediwindTime += playerDt;
        for (auto it = mJediwindTrails.begin(); it != mJediwindTrails.end();)
        {
            if (it->second->update(mJediwindTime))
                ++it;
            else
            {
                mParentNode->removeChild(it->second->getNode());
                it = mJediwindTrails.erase(it);
            }
        }
        if (mJediwindMarks)
            mJediwindMarks->update(dt);
        if (mJediwindScorches)
            mJediwindScorches->update(dt);
    }

    void EffectManager::clear()
    {
        for (const auto& effect : mEffects)
        {
            mParentNode->removeChild(effect.mTransform);
        }
        mEffects.clear();
        for (const auto& effect : mJediwindEffects)
            mParentNode->removeChild(effect.mTransform);
        mJediwindEffects.clear();
        for (const auto& bolt : mJediwindBolts)
            mParentNode->removeChild(bolt->getNode());
        mJediwindBolts.clear();
        for (const auto& flash : mJediwindFlashes)
            mParentNode->removeChild(flash.mTransform);
        mJediwindFlashes.clear();
        for (const auto& flare : mJediwindFlares)
            mParentNode->removeChild(flare.mTransform);
        mJediwindFlares.clear();
        for (const auto& image : mJediwindAfterimages)
            mParentNode->removeChild(image->getNode());
        mJediwindAfterimages.clear();
        if (mJediwindGore != nullptr)
            mJediwindGore->clear();
        for (const auto& [key, trail] : mJediwindTrails)
            mParentNode->removeChild(trail->getNode());
        mJediwindTrails.clear();
        if (mJediwindMarks)
            mParentNode->removeChild(mJediwindMarks->getNode());
        mJediwindMarks.reset();
        if (mJediwindScorches)
            mParentNode->removeChild(mJediwindScorches->getNode());
        mJediwindScorches.reset();
    }

}
