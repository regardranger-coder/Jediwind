#include "effectmanager.hpp"

#include <osg/PositionAttitudeTransform>

#include <components/resource/resourcesystem.hpp>
#include <components/resource/scenemanager.hpp>

#include <components/sceneutil/controller.hpp>
#include <components/jediwind/effects/effectinstance.hpp>
#include <components/jediwind/effects/effectloader.hpp>
#include <components/jediwind/effects/lightningbolt.hpp>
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


    void EffectManager::addJediwindEffect(const Jediwind::Effects::EffectFile& effect, const osg::Vec3f& worldPosition)
    {
        const Jediwind::Effects::EffectTextureLoader loadTexture = Jediwind::Effects::makeEffectTextureLoader(
            *mResourceSystem->getVFS(), *mResourceSystem->getImageManager());
        JediwindEffect playing;
        playing.mInstance = std::make_unique<Jediwind::Effects::EffectInstance>(effect, loadTexture,
            osg::Vec3f(0, 0, 1), Jediwind::Saber::sJediAcademyToMorrowind, ++mJediwindEffectSeed);
        playing.mTransform = new osg::PositionAttitudeTransform;
        playing.mTransform->setNodeMask(Mask_Effect);
        playing.mTransform->setPosition(worldPosition);
        playing.mTransform->addChild(playing.mInstance->getNode());
        // Built in code, so it has not been through the scene manager's shader pass.
        mResourceSystem->getSceneManager()->recreateShaders(playing.mInstance->getNode());
        mParentNode->addChild(playing.mTransform);
        mJediwindEffects.push_back(std::move(playing));
    }

    void EffectManager::addJediwindLightning(
        const osg::Vec3f& from, const osg::Vec3f& to, const Jediwind::Effects::BoltShape& shape, float life)
    {
        auto bolt = std::make_unique<Jediwind::Effects::LightningBolt>(
            Jediwind::Effects::makeLightningBolt(from, to, shape, ++mJediwindEffectSeed), life);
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

    void EffectManager::update(float dt)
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
                                       if (effect.mInstance->update(dt))
                                           return false;
                                       mParentNode->removeChild(effect.mTransform);
                                       return true;
                                   }),
            mJediwindEffects.end());

        mJediwindBolts.erase(std::remove_if(mJediwindBolts.begin(), mJediwindBolts.end(),
                                 [dt, this](std::unique_ptr<Jediwind::Effects::LightningBolt>& bolt) {
                                     if (bolt->update(dt))
                                         return false;
                                     mParentNode->removeChild(bolt->getNode());
                                     return true;
                                 }),
            mJediwindBolts.end());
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
    }

}
