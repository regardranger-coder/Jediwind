#include "npcanimation.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include <osg/ComputeBoundsVisitor>
#include <osg/Depth>
#include <osg/MatrixTransform>
#include <osg/Texture2D>
#include <osg/UserDataContainer>

#include <osgUtil/CullVisitor>
#include <osgUtil/RenderBin>

#include <osgDB/WriteFile>

#include <components/debug/debuglog.hpp>
#include <components/jediwind/combat/alignment.hpp>
#include <components/jediwind/combat/blaster.hpp>
#include <components/jediwind/combat/saberstyle.hpp>
#include <components/jediwind/effects/corruption.hpp>
#include <components/jediwind/effects/bodymarks.hpp>
#include <components/jediwind/effects/gore.hpp>
#include <components/jediwind/retarget/scenedriver.hpp>
#include <components/jediwind/saber/blastermodel.hpp>
#include <components/jediwind/weapons/viewweapon.hpp>

#include <components/misc/rng.hpp>

#include <components/misc/resourcehelpers.hpp>
#include <components/misc/strings/algorithm.hpp>

#include <components/esm3/loadbody.hpp>
#include <components/esm3/loadmgef.hpp>
#include <components/esm3/loadrace.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/resource/scenemanager.hpp>
#include <components/sceneutil/attach.hpp>
#include <components/sceneutil/depth.hpp>
#include <components/sceneutil/keyframe.hpp>
#include <components/sceneutil/lightcommon.hpp>
#include <components/sceneutil/morphgeometry.hpp>
#include <components/sceneutil/riggeometry.hpp>
#include <components/sceneutil/visitor.hpp>
#include <components/settings/values.hpp>

#include <components/vfs/manager.hpp>

#include "../mwworld/class.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/inventorystore.hpp"

#include "../mwmechanics/actorutil.hpp"
#include "../mwmechanics/jediwindsaberfx.hpp"
#include "../mwmechanics/npcstats.hpp"
#include "../mwmechanics/weapontype.hpp"

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwbase/world.hpp"

#include "actorutil.hpp"
#include "postprocessor.hpp"
#include "renderbin.hpp"
#include "renderingmanager.hpp"
#include "rotatecontroller.hpp"
#include "vismask.hpp"

namespace
{

    std::string getVampireHead(const ESM::RefId& race, bool female)
    {
        static std::map<std::pair<ESM::RefId, int>, const ESM::BodyPart*> sVampireMapping;

        std::pair<ESM::RefId, int> thisCombination = std::make_pair(race, int(female));

        if (sVampireMapping.find(thisCombination) == sVampireMapping.end())
        {
            const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();
            for (const ESM::BodyPart& bodypart : store.get<ESM::BodyPart>())
            {
                if (!bodypart.mData.mVampire)
                    continue;
                if (bodypart.mData.mType != ESM::BodyPart::MT_Skin)
                    continue;
                if (bodypart.mData.mPart != ESM::BodyPart::MP_Head)
                    continue;
                if (female != (bodypart.mData.mFlags & ESM::BodyPart::BPF_Female))
                    continue;
                if (!(bodypart.mRace == race))
                    continue;
                sVampireMapping[thisCombination] = &bodypart;
            }
        }

        sVampireMapping.emplace(thisCombination, nullptr);

        const ESM::BodyPart* bodyPart = sVampireMapping[thisCombination];
        if (!bodyPart)
            return std::string();
        return Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(bodyPart->mModel)).value();
    }

}

namespace MWRender
{
    class HeadAnimationTime : public SceneUtil::ControllerSource
    {
    private:
        MWWorld::Ptr mReference;
        float mTalkStart;
        float mTalkStop;
        float mBlinkStart;
        float mBlinkStop;

        float mBlinkTimer;

        bool mEnabled;

        float mValue;

    private:
        void resetBlinkTimer();

    public:
        HeadAnimationTime(const MWWorld::Ptr& reference);

        void updatePtr(const MWWorld::Ptr& updated);

        void update(float dt);

        void setEnabled(bool enabled);

        void setTalkStart(float value);
        void setTalkStop(float value);
        void setBlinkStart(float value);
        void setBlinkStop(float value);

        float getValue(osg::NodeVisitor* nv) override;
    };

    // --------------------------------------------------------------------------------------------------------------

    HeadAnimationTime::HeadAnimationTime(const MWWorld::Ptr& reference)
        : mReference(reference)
        , mTalkStart(0)
        , mTalkStop(0)
        , mBlinkStart(0)
        , mBlinkStop(0)
        , mEnabled(true)
        , mValue(0)
    {
        resetBlinkTimer();
    }

    void HeadAnimationTime::updatePtr(const MWWorld::Ptr& updated)
    {
        mReference = updated;
    }

    void HeadAnimationTime::setEnabled(bool enabled)
    {
        mEnabled = enabled;
    }

    void HeadAnimationTime::resetBlinkTimer()
    {
        auto& prng = MWBase::Environment::get().getWorld()->getPrng();
        mBlinkTimer = -(2.0f + Misc::Rng::rollDice(6, prng));
    }

    void HeadAnimationTime::update(float dt)
    {
        if (!mEnabled)
            return;

        if (dt == 0.f)
            return;

        if (!MWBase::Environment::get().getSoundManager()->sayActive(mReference))
        {
            mBlinkTimer += dt;

            float duration = mBlinkStop - mBlinkStart;

            if (mBlinkTimer >= 0 && mBlinkTimer <= duration)
            {
                mValue = mBlinkStart + mBlinkTimer;
            }
            else
                mValue = mBlinkStop;

            if (mBlinkTimer > duration)
                resetBlinkTimer();
        }
        else
        {
            // FIXME: would be nice to hold on to the SoundPtr so we don't have to retrieve it every frame
            mValue = mTalkStart
                + (mTalkStop - mTalkStart)
                    * std::min(1.f,
                        MWBase::Environment::get().getSoundManager()->getSaySoundLoudness(mReference)
                            * 2); // Rescale a bit (most voices are not very loud)
        }
    }

    float HeadAnimationTime::getValue(osg::NodeVisitor*)
    {
        return mValue;
    }

    void HeadAnimationTime::setTalkStart(float value)
    {
        mTalkStart = value;
    }

    void HeadAnimationTime::setTalkStop(float value)
    {
        mTalkStop = value;
    }

    void HeadAnimationTime::setBlinkStart(float value)
    {
        mBlinkStart = value;
    }

    void HeadAnimationTime::setBlinkStop(float value)
    {
        mBlinkStop = value;
    }

    // ----------------------------------------------------

    NpcAnimation::NpcType NpcAnimation::getNpcType() const
    {
        const MWWorld::Class& cls = mPtr.getClass();
        // Dead vampires should typically stay vampires.
        if (mNpcType == Type_Vampire && cls.getNpcStats(mPtr).isDead() && !cls.getNpcStats(mPtr).isWerewolf())
            return mNpcType;
        return getNpcType(mPtr);
    }

    NpcAnimation::NpcType NpcAnimation::getNpcType(const MWWorld::Ptr& ptr)
    {
        const MWWorld::Class& cls = ptr.getClass();
        NpcAnimation::NpcType curType = Type_Normal;
        if (cls.getCreatureStats(ptr).getMagicEffects().getOrDefault(ESM::MagicEffect::Vampirism).getMagnitude() > 0)
            curType = Type_Vampire;
        if (cls.getNpcStats(ptr).isWerewolf())
            curType = Type_Werewolf;

        return curType;
    }

    static const inline NpcAnimation::PartBoneMap createPartListMap()
    {
        return { { ESM::PRT_Head, "Head" },
            { ESM::PRT_Hair, "Head" }, // note it uses "Head" as attach bone, but "Hair" as filter
            { ESM::PRT_Neck, "Neck" }, { ESM::PRT_Cuirass, "Chest" }, { ESM::PRT_Groin, "Groin" },
            { ESM::PRT_Skirt, "Groin" }, { ESM::PRT_RHand, "Right Hand" }, { ESM::PRT_LHand, "Left Hand" },
            { ESM::PRT_RWrist, "Right Wrist" }, { ESM::PRT_LWrist, "Left Wrist" }, { ESM::PRT_Shield, "Shield Bone" },
            { ESM::PRT_RForearm, "Right Forearm" }, { ESM::PRT_LForearm, "Left Forearm" },
            { ESM::PRT_RUpperarm, "Right Upper Arm" }, { ESM::PRT_LUpperarm, "Left Upper Arm" },
            { ESM::PRT_RFoot, "Right Foot" }, { ESM::PRT_LFoot, "Left Foot" }, { ESM::PRT_RAnkle, "Right Ankle" },
            { ESM::PRT_LAnkle, "Left Ankle" }, { ESM::PRT_RKnee, "Right Knee" }, { ESM::PRT_LKnee, "Left Knee" },
            { ESM::PRT_RLeg, "Right Upper Leg" }, { ESM::PRT_LLeg, "Left Upper Leg" },
            { ESM::PRT_RPauldron, "Right Clavicle" }, { ESM::PRT_LPauldron, "Left Clavicle" },
            { ESM::PRT_Weapon, "Weapon Bone" }, // Fallback. The real node name depends on the current weapon type.
            { ESM::PRT_Tail, "Tail" } };
    }
    const NpcAnimation::PartBoneMap NpcAnimation::sPartList = createPartListMap();

    NpcAnimation::~NpcAnimation()
    {
        removeJediwindThrownSaber();
        mAmmunition.reset();
    }

    NpcAnimation::NpcAnimation(const MWWorld::Ptr& ptr, osg::ref_ptr<osg::Group> parentNode,
        Resource::ResourceSystem* resourceSystem, bool disableSounds, ViewMode viewMode, float firstPersonFieldOfView)
        : ActorAnimation(ptr, std::move(parentNode), resourceSystem)
        , mViewMode(viewMode)
        , mShowWeapons(false)
        , mShowCarriedLeft(true)
        , mNpcType(getNpcType(ptr))
        , mFirstPersonFieldOfView(firstPersonFieldOfView)
        , mSoundsDisabled(disableSounds)
        , mAccurateAiming(false)
        , mAimingFactor(0.f)
    {
        mNpc = mPtr.get<ESM::NPC>()->mBase;

        mHeadAnimationTime = std::make_shared<HeadAnimationTime>(mPtr);
        mWeaponAnimationTime = std::make_shared<WeaponAnimationTime>(this);

        for (size_t i = 0; i < ESM::PRT_Count; i++)
        {
            mPartslots[i] = -1; // each slot is empty
            mPartPriorities[i] = 0;
        }

        std::fill(mSounds.begin(), mSounds.end(), nullptr);

        updateNpcBase();
    }

    void NpcAnimation::setViewMode(NpcAnimation::ViewMode viewMode)
    {
        assert(viewMode != VM_HeadOnly);
        if (mViewMode == viewMode)
            return;
        // FIXME: sheathing state must be consistent if the third person skeleton doesn't have the necessary node, but
        // third person skeleton is unavailable in first person view. This is a hack to avoid cosmetic issues.
        bool viewChange = mViewMode == VM_FirstPerson || viewMode == VM_FirstPerson;
        mViewMode = viewMode;
        MWBase::Environment::get().getWorld()->scaleObject(
            mPtr, mPtr.getCellRef().getScale(), true); // apply race height after view change

        mAmmunition.reset();
        rebuild();
        setRenderBin();

        if (viewChange && Settings::game().mShieldSheathing)
        {
            int weaptype = ESM::Weapon::None;
            MWMechanics::getActiveWeapon(mPtr, &weaptype);
            showCarriedLeft(updateCarriedLeftVisible(weaptype));
        }
    }

    /// @brief A RenderBin callback to clear the depth buffer before rendering.
    /// Switches depth attachments to a proxy renderbuffer, reattaches original depth then redraws first person root.
    /// This gives a complete depth buffer which can be used for postprocessing, buffer resolves as if depth was never
    /// cleared.
    class DepthClearCallback : public osgUtil::RenderBin::DrawCallback
    {
    public:
        DepthClearCallback()
        {
            mDepth = new SceneUtil::AutoDepth;
            mDepth->setWriteMask(true);

            mStateSet = new osg::StateSet;
            mStateSet->setAttributeAndModes(new osg::ColorMask(false, false, false, false), osg::StateAttribute::ON);
        }

        void drawImplementation(
            osgUtil::RenderBin* bin, osg::RenderInfo& renderInfo, osgUtil::RenderLeaf*& previous) override
        {
            osg::State* state = renderInfo.getState();

            PostProcessor* postProcessor = static_cast<PostProcessor*>(renderInfo.getCurrentCamera()->getUserData());

            state->applyAttribute(mDepth);

            unsigned int frameId = state->getFrameStamp()->getFrameNumber() % 2;

            postProcessor->getFbo(PostProcessor::FBO_FirstPerson, frameId)->apply(*state);
            glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            // color accumulation pass
            bin->drawImplementation(renderInfo, previous);

            auto primaryFBO = postProcessor->getPrimaryFbo(frameId);
            primaryFBO->apply(*state);

            postProcessor->getFbo(PostProcessor::FBO_OpaqueDepth, frameId)->apply(*state);

            // depth accumulation pass
            osg::ref_ptr<osg::StateSet> restore = bin->getStateSet();
            bin->setStateSet(mStateSet);
            bin->drawImplementation(renderInfo, previous);
            bin->setStateSet(restore);

            primaryFBO->apply(*state);

            state->checkGLErrors("after DepthClearCallback::drawImplementation");
        }

        osg::ref_ptr<osg::Depth> mDepth;
        osg::ref_ptr<osg::StateSet> mStateSet;
    };

    /// Overrides Field of View to given value for rendering the subgraph.
    /// Must be added as cull callback.
    class OverrideFieldOfViewCallback : public osg::NodeCallback
    {
    public:
        OverrideFieldOfViewCallback(float fov, RenderingManager* renderingManager)
            : mFov(fov)
            , mRenderingManager(renderingManager)
        {
        }

        void operator()(osg::Node* node, osg::NodeVisitor* nv) override
        {
            osgUtil::CullVisitor* cv = static_cast<osgUtil::CullVisitor*>(nv);
            float fov, aspect, zNear, zFar;
            if (cv->getProjectionMatrix()->getPerspective(fov, aspect, zNear, zFar) && std::abs(fov - mFov) > 0.001)
            {
                fov = mFov;
                osg::ref_ptr<osg::RefMatrix> newProjectionMatrix = new osg::RefMatrix();
                newProjectionMatrix->makePerspective(fov, aspect, zNear, zFar);

                osg::Vec2f offset = mRenderingManager->getProjectionOffset();

                double offsetX = (offset.x() / cv->getViewport()->width()) * 2.0;
                double offsetY = (offset.y() / cv->getViewport()->height()) * 2.0;

                const osg::Matrix translation = osg::Matrix::translate(offsetX, offsetY, 0.0);
                newProjectionMatrix->postMult(translation);

                osg::ref_ptr<osg::RefMatrix> invertedOldMatrix = cv->getProjectionMatrix();
                invertedOldMatrix = new osg::RefMatrix(osg::RefMatrix::inverse(*invertedOldMatrix));
                osg::ref_ptr<osg::RefMatrix> viewMatrix = new osg::RefMatrix(*cv->getModelViewMatrix());
                viewMatrix->postMult(*newProjectionMatrix);
                viewMatrix->postMult(*invertedOldMatrix);
                cv->pushModelViewMatrix(viewMatrix, osg::Transform::ReferenceFrame::ABSOLUTE_RF);
                traverse(node, nv);
                cv->popModelViewMatrix();
            }
            else
                traverse(node, nv);
        }

    private:
        float mFov;
        RenderingManager* mRenderingManager;
    };

    void NpcAnimation::setRenderBin()
    {
        if (mViewMode == VM_FirstPerson)
        {
            [[maybe_unused]] static const bool prototypeAdded = [&] {
                osg::ref_ptr<osgUtil::RenderBin> depthClearBin(new osgUtil::RenderBin);
                depthClearBin->setDrawCallback(new DepthClearCallback());
                osgUtil::RenderBin::addRenderBinPrototype("DepthClear", depthClearBin);
                return true;
            }();
            mObjectRoot->getOrCreateStateSet()->setRenderBinDetails(
                RenderBin_FirstPerson, "DepthClear", osg::StateSet::OVERRIDE_RENDERBIN_DETAILS);
        }
        else if (osg::StateSet* stateset = mObjectRoot->getStateSet())
            stateset->setRenderBinToInherit();
    }

    void NpcAnimation::rebuild()
    {
        removeJediwindViewWeapon();
        mScabbard.reset();
        mHolsteredShield.reset();
        updateNpcBase();

        MWBase::Environment::get().getMechanicsManager()->forceStateUpdate(mPtr);
    }

    int NpcAnimation::getSlot(const osg::NodePath& path) const
    {
        for (int i = 0; i < ESM::PRT_Count; ++i)
        {
            const PartHolder* const part = mObjectParts[i].get();
            if (part == nullptr)
                continue;
            if (std::find(path.begin(), path.end(), part->getNode().get()) != path.end())
            {
                return mPartslots[i];
            }
        }
        return -1;
    }

    void NpcAnimation::updateNpcBase()
    {
        clearAnimSources();
        for (size_t i = 0; i < ESM::PRT_Count; i++)
            removeIndividualPart((ESM::PartReferenceType)i);

        const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();
        const ESM::Race* race = store.get<ESM::Race>().find(mNpc->mRace);
        NpcType curType = getNpcType();
        bool isWerewolf = (curType == Type_Werewolf);
        bool isVampire = (curType == Type_Vampire);
        bool isFemale = !mNpc->isMale();

        mHeadModel.clear();
        mHairModel.clear();

        const ESM::RefId headName = isWerewolf ? ESM::RefId::stringRefId("WerewolfHead") : mNpc->mHead;
        const ESM::RefId hairName = isWerewolf ? ESM::RefId::stringRefId("WerewolfHair") : mNpc->mHair;

        if (!headName.empty())
        {
            const ESM::BodyPart* bp = store.get<ESM::BodyPart>().search(headName);
            if (bp)
                mHeadModel = Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(bp->mModel));
            else
                Log(Debug::Warning) << "Warning: Failed to load body part '" << headName << "'";
        }

        if (!hairName.empty())
        {
            const ESM::BodyPart* bp = store.get<ESM::BodyPart>().search(hairName);
            if (bp)
                mHairModel = Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(bp->mModel));
            else
                Log(Debug::Warning) << "Warning: Failed to load body part '" << hairName << "'";
        }

        const std::string vampireHead = getVampireHead(mNpc->mRace, isFemale);
        if (!isWerewolf && isVampire && !vampireHead.empty())
            mHeadModel = vampireHead;

        bool is1stPerson = mViewMode == VM_FirstPerson;
        bool isBeast = (race->mData.mFlags & ESM::Race::Beast) != 0;

        std::string_view base;
        if (!isWerewolf)
        {
            if (!is1stPerson)
                base = Settings::models().mXbaseanim.get().value();
            else
                base = Settings::models().mXbaseanim1st.get().value();
        }

        const std::string defaultSkeleton = Misc::ResourceHelpers::correctActorModelPath(
            VFS::Path::toNormalized(getActorSkeleton(is1stPerson, isFemale, isBeast, isWerewolf)),
            mResourceSystem->getVFS());

        std::string smodel = defaultSkeleton;
        bool isCustomModel = false;
        if (!is1stPerson && !isWerewolf && !mNpc->mModel.empty())
        {
            VFS::Path::Normalized model = Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(mNpc->mModel));
            isCustomModel = !isDefaultActorSkeleton(model);
            smodel = Misc::ResourceHelpers::correctActorModelPath(model, mResourceSystem->getVFS());
        }

        setObjectRoot(smodel, true, true, false);
        mJediwindSkeletonModel = defaultSkeleton;

        updateParts();

        if (!base.empty())
            addAnimSource(base, smodel);

        if (defaultSkeleton != base)
            addAnimSource(defaultSkeleton, smodel);

        if (isCustomModel)
            addAnimSource(smodel, smodel);

        const bool customArgonianSwim = !is1stPerson && !isWerewolf && isBeast && mNpc->mRace.contains("argonian");
        if (customArgonianSwim)
            addAnimSource(Settings::models().mXargonianswimkna.get().value(), smodel);

        if (is1stPerson)
        {
            mObjectRoot->setNodeMask(Mask_FirstPerson);
            mObjectRoot->addCullCallback(new OverrideFieldOfViewCallback(
                mFirstPersonFieldOfView, MWBase::Environment::get().getWorld()->getRenderingManager()));
        }

        mWeaponAnimationTime->updateStartTime();
    }

    std::string NpcAnimation::getSheathedShieldMesh(const MWWorld::ConstPtr& shield) const
    {
        std::string mesh = getShieldMesh(shield, !mNpc->isMale());

        if (mesh.empty())
            return std::string();

        const VFS::Path::Normalized holsteredName(addSuffixBeforeExtension(mesh, "_sh"));
        if (mResourceSystem->getVFS()->exists(holsteredName))
        {
            osg::ref_ptr<osg::Node> shieldTemplate = mResourceSystem->getSceneManager()->getInstance(holsteredName);
            SceneUtil::FindByNameVisitor findVisitor("Bip01 Sheath");
            shieldTemplate->accept(findVisitor);
            osg::ref_ptr<osg::Node> sheathNode = findVisitor.mFoundNode;
            if (!sheathNode)
                return std::string();
        }

        return mesh;
    }

    void NpcAnimation::updateParts()
    {
        if (!mObjectRoot.get())
            return;

        NpcType curType = getNpcType();
        if (curType != mNpcType)
        {
            mNpcType = curType;
            rebuild();
            return;
        }

        static const struct
        {
            int mSlot;
            int mBasePriority;
        } slotlist[] = { // FIXME: Priority is based on the number of reserved slots. There should be a better way.
            { MWWorld::InventoryStore::Slot_Robe, 11 }, { MWWorld::InventoryStore::Slot_Skirt, 3 },
            { MWWorld::InventoryStore::Slot_Helmet, 0 }, { MWWorld::InventoryStore::Slot_Cuirass, 0 },
            { MWWorld::InventoryStore::Slot_Greaves, 0 }, { MWWorld::InventoryStore::Slot_LeftPauldron, 0 },
            { MWWorld::InventoryStore::Slot_RightPauldron, 0 }, { MWWorld::InventoryStore::Slot_Boots, 0 },
            { MWWorld::InventoryStore::Slot_LeftGauntlet, 0 }, { MWWorld::InventoryStore::Slot_RightGauntlet, 0 },
            { MWWorld::InventoryStore::Slot_Shirt, 0 }, { MWWorld::InventoryStore::Slot_Pants, 0 },
            { MWWorld::InventoryStore::Slot_CarriedLeft, 0 }, { MWWorld::InventoryStore::Slot_CarriedRight, 0 }
        };
        static const size_t slotlistsize = sizeof(slotlist) / sizeof(slotlist[0]);

        bool wasArrowAttached = isArrowAttached();
        mAmmunition.reset();

        // A body a blade has cut is built anew whole, so that its cuts are made again on all of it
        // together (their burned ends are filled in from every mesh they pass through).
        if (const std::vector<::Jediwind::Effects::BodyCut>* cuts = getJediwindBodyCuts();
            cuts != nullptr && !cuts->empty() && mViewMode == VM_Normal)
        {
            for (int part = 0; part < ESM::PRT_Count; ++part)
                removeIndividualPart(static_cast<ESM::PartReferenceType>(part));
            mJediwindCutsMade = 0;
        }

        const MWWorld::InventoryStore& inv = mPtr.getClass().getInventoryStore(mPtr);
        for (size_t i = 0; i < slotlistsize && mViewMode != VM_HeadOnly; i++)
        {
            MWWorld::ConstContainerStoreIterator store = inv.getSlot(slotlist[i].mSlot);

            removePartGroup(slotlist[i].mSlot);

            if (store == inv.end())
                continue;

            if (slotlist[i].mSlot == MWWorld::InventoryStore::Slot_Helmet)
                removeIndividualPart(ESM::PRT_Hair);

            int prio = 1;
            bool enchantedGlow = !store->getClass().getEnchantment(*store).empty();
            osg::Vec4f glowColor = store->getClass().getEnchantmentColor(*store);
            if (store->getType() == ESM::Clothing::sRecordId)
            {
                prio = ((slotlist[i].mBasePriority + 1) << 1) + 0;
                const ESM::Clothing* clothes = store->get<ESM::Clothing>()->mBase;
                addPartGroup(slotlist[i].mSlot, prio, clothes->mParts.mParts, enchantedGlow, &glowColor);
            }
            else if (store->getType() == ESM::Armor::sRecordId)
            {
                prio = ((slotlist[i].mBasePriority + 1) << 1) + 1;
                const ESM::Armor* armor = store->get<ESM::Armor>()->mBase;
                addPartGroup(slotlist[i].mSlot, prio, armor->mParts.mParts, enchantedGlow, &glowColor);
            }

            if (slotlist[i].mSlot == MWWorld::InventoryStore::Slot_Robe)
            {
                ESM::PartReferenceType parts[] = { ESM::PRT_Groin, ESM::PRT_Skirt, ESM::PRT_RLeg, ESM::PRT_LLeg,
                    ESM::PRT_RUpperarm, ESM::PRT_LUpperarm, ESM::PRT_RKnee, ESM::PRT_LKnee, ESM::PRT_RForearm,
                    ESM::PRT_LForearm, ESM::PRT_Cuirass };
                const size_t partsSize = sizeof(parts) / sizeof(parts[0]);
                for (size_t p = 0; p < partsSize; ++p)
                    reserveIndividualPart(parts[p], slotlist[i].mSlot, prio);
            }
            else if (slotlist[i].mSlot == MWWorld::InventoryStore::Slot_Skirt)
            {
                reserveIndividualPart(ESM::PRT_Groin, slotlist[i].mSlot, prio);
                reserveIndividualPart(ESM::PRT_RLeg, slotlist[i].mSlot, prio);
                reserveIndividualPart(ESM::PRT_LLeg, slotlist[i].mSlot, prio);
            }
        }

        if (mViewMode != VM_FirstPerson)
        {
            if (mPartPriorities[ESM::PRT_Head] < 1 && !mHeadModel.empty())
                addOrReplaceIndividualPart(ESM::PRT_Head, -1, 1, mHeadModel);
            if (mPartPriorities[ESM::PRT_Hair] < 1 && mPartPriorities[ESM::PRT_Head] <= 1 && !mHairModel.empty())
                addOrReplaceIndividualPart(ESM::PRT_Hair, -1, 1, mHairModel);
        }
        if (mViewMode == VM_HeadOnly)
            return;

        if (mPartPriorities[ESM::PRT_Shield] < 1)
        {
            MWWorld::ConstContainerStoreIterator store = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedLeft);
            MWWorld::ConstPtr part;
            if (store != inv.end() && (part = *store).getType() == ESM::Light::sRecordId)
            {
                const ESM::Light* light = part.get<ESM::Light>()->mBase;
                addOrReplaceIndividualPart(ESM::PRT_Shield, MWWorld::InventoryStore::Slot_CarriedLeft, 1,
                    Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(light->mModel)), false, nullptr, true);
                if (mObjectParts[ESM::PRT_Shield])
                    addExtraLight(mObjectParts[ESM::PRT_Shield]->getNode()->asGroup(), SceneUtil::LightCommon(*light));
            }
        }

        showWeapons(mShowWeapons);
        showCarriedLeft(mShowCarriedLeft);

        bool isWerewolf = (getNpcType() == Type_Werewolf);
        ESM::RefId race = (isWerewolf ? ESM::RefId::stringRefId("werewolf") : mNpc->mRace);

        const std::vector<const ESM::BodyPart*>& parts
            = getBodyParts(race, !mNpc->isMale(), mViewMode == VM_FirstPerson, isWerewolf);
        for (int part = ESM::PRT_Neck; part < ESM::PRT_Count; ++part)
        {
            if (mPartPriorities[part] < 1)
            {
                if (const ESM::BodyPart* bodypart = parts[part])
                    addOrReplaceIndividualPart(static_cast<ESM::PartReferenceType>(part), -1, 1,
                        Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(bodypart->mModel)));
            }
        }

        if (wasArrowAttached)
            attachArrow();

        applyJediwindSevered();
    }

    PartHolderPtr NpcAnimation::insertBoundedPart(VFS::Path::NormalizedView model, std::string_view bonename,
        std::string_view bonefilter, bool enchantedGlow, osg::Vec4f* glowColor, bool isLight, bool weaponGrip)
    {
        osg::ref_ptr<osg::Node> attached = attach(model, bonename, bonefilter, isLight);
        if (enchantedGlow)
            mGlowUpdater = SceneUtil::addEnchantedGlow(attached, mResourceSystem, *glowColor);
        if (weaponGrip)
        {
            wrapJediwindGrip(attached, Jediwind::Saber::blasterGun(model.value()));
            mJediwindSaber.attach(*attached, model.value(), mPtr, *mResourceSystem->getSceneManager(),
                *mResourceSystem->getVFS(), !mSoundsDisabled);
        }

        return std::make_unique<PartHolder>(std::move(attached));
    }

    namespace
    {
        /// How one of Jediwind's blasters (barrel +X, top +Z) sits in a hand that plays Morrowind's
        /// own crossbow animation, as in first person: its barrel along a crossbow's stock (+Y of
        /// the weapon bone) and its top where the crossbow's is (-X). Checked in game.
        osg::Quat nativeGunGrip()
        {
            return osg::Matrixf(0, 1, 0, 0, 0, 0, -1, 0, -1, 0, 0, 0, 0, 0, 0, 1).getRotate();
        }
    }

    void NpcAnimation::wrapJediwindGrip(osg::ref_ptr<osg::Node>& weapon, std::optional<Jediwind::Weapons::Gun> gun)
    {
        mJediwindGunGrip = false;
        mJediwindHeldGun.reset();
        mJediwindHeldMesh = false;
        // Rigid weapons only: a skinned part hangs under the object root and is
        // posed by the skeleton, so a transform above it would have no effect.
        if (weapon->getNumParents() != 1 || weapon->getParent(0) == mObjectRoot.get())
            return;
        osg::ComputeBoundsVisitor bounds;
        weapon->accept(bounds);
        osg::ref_ptr<osg::MatrixTransform> grip = new osg::MatrixTransform;
        grip->setName("Jediwind Grip");
        grip->setDataVariance(osg::Object::DYNAMIC);
        // Weapon Bone -> Jediwind Aim (rotation, written by the scene driver so
        // the weapon follows the Jedi Academy blade) -> Jediwind Grip -> weapon.
        osg::ref_ptr<osg::MatrixTransform> aim = new osg::MatrixTransform;
        aim->setName(std::string(Jediwind::Retarget::sWeaponAimNodeName));
        aim->setDataVariance(osg::Object::DYNAMIC);
        weapon->getParent(0)->replaceChild(weapon, aim);
        aim->addChild(grip);
        // A gun that looks like a game mesh is first turned into a gun's own axes.
        SceneUtil::FindByNameVisitor findFrame(Jediwind::Saber::sGunFrameNodeName);
        if (gun)
            weapon->accept(findFrame);
        if (const auto* frame = dynamic_cast<osg::MatrixTransform*>(findFrame.mFoundNode))
        {
            osg::ref_ptr<osg::MatrixTransform> turn = new osg::MatrixTransform(frame->getMatrix());
            turn->setName("Jediwind Gun Turn");
            turn->addChild(weapon);
            grip->addChild(turn);
            mJediwindHeldMesh = true;
        }
        else
            grip->addChild(weapon);
        mJediwindGrip = grip;
        mJediwindGripOffset = Jediwind::Combat::centerGripOffset(bounds.getBoundingBox());
        mJediwindGripBlend = 0.f;
        mJediwindGunGrip = gun.has_value();
        mJediwindHeldGun = gun;
        if (gun)
            grip->setMatrix(osg::Matrix::rotate(nativeGunGrip()));
        weapon = aim; // the part holder removes this outermost node with the part
    }

    void NpcAnimation::updateJediwindGrip(float duration)
    {
        osg::ref_ptr<osg::MatrixTransform> grip;
        if (!mJediwindGrip.lock(grip))
            return;
        const std::string_view sequence = getJediAcademySequence();
        const float blendTime = Settings::jediwind().mBlendTime;
        const float step = blendTime > 0.f ? duration / blendTime : 1.f;
        const auto approach = [step](float& value, float target) {
            const float previous = value;
            value = value < target ? std::min(target, value + step) : std::max(target, value - step);
            return value != previous;
        };
        // A staff is held at its centre; a blaster is turned to point its barrel
        // where the Jedi Academy pose aims (Jediwind::Combat::blasterGripPitch).
        const bool staffPose
            = mJediwindStaffGrip && (!sequence.empty() || !getJediAcademyMovement().empty());
        const bool centre = approach(
            mJediwindGripBlend, Jediwind::Combat::usesCenterGrip(sequence) || staffPose ? 1.f : 0.f);
        const bool blaster
            = approach(mJediwindBlasterGripBlend, Jediwind::Combat::isBlasterSequence(sequence) ? 1.f : 0.f);
        if (mJediwindDriver)
        {
            using namespace Jediwind::Combat;
            const bool aimed = isBlasterSequence(sequence) && sequence != blasterPoseSequence(BlasterGrip::Pistol, false)
                && sequence != blasterPoseSequence(BlasterGrip::Rifle, false);
            mJediwindDriver->setAimBarrel(mJediwindGunGrip, aimed);
        }
        if (mJediwindGunGrip)
        {
            // In Jedi Academy's gun poses: the gun's own hold (Weapons::gunHold), then the quarter turn that
            // stands its top along the line of the grip.
            Jediwind::Weapons::GunHold hold;
            if (mJediwindHeldGun)
                hold = mJediwindHeldMesh
                    ? Jediwind::Weapons::gunMeshHold(Jediwind::Weapons::gunSpec(*mJediwindHeldGun).mGrip)
                    : Jediwind::Weapons::gunHold(*mJediwindHeldGun);
            if (const char* debug = std::getenv("JEDIWIND_DEBUG_GUNHOLD"))
                std::sscanf(debug, "%f %f %f %f %f %f", &hold.mOffset.x(), &hold.mOffset.y(), &hold.mOffset.z(),
                    &hold.mYaw, &hold.mPitch, &hold.mRoll);
            const osg::Quat own = osg::Quat(osg::DegreesToRadians(hold.mRoll), osg::X_AXIS)
                * osg::Quat(osg::DegreesToRadians(-hold.mPitch), osg::Y_AXIS)
                * osg::Quat(osg::DegreesToRadians(hold.mYaw), osg::Z_AXIS);
            const osg::Quat posed = own * osg::Quat(Jediwind::Combat::blasterGripPitch(), osg::X_AXIS);
            osg::Quat turn;
            turn.slerp(mJediwindBlasterGripBlend, nativeGunGrip(), posed);
            // (osg: the first is applied first: the gun is moved in its own axes, then turned.)
            grip->setMatrix(osg::Matrix::translate(hold.mOffset * mJediwindBlasterGripBlend) * osg::Matrix::rotate(turn));
        }
        else if (centre || blaster)
            grip->setMatrix(osg::Matrix::rotate(
                                Jediwind::Combat::blasterGripPitch() * mJediwindBlasterGripBlend, osg::X_AXIS)
                * osg::Matrix::translate(mJediwindGripOffset * mJediwindGripBlend));
    }

    namespace
    {
        /// Draws its subgraph fixed to the eye, with a field of view of its own: the gun in
        /// first person. The subgraph is in Jedi Academy's view space (the eye at the origin
        /// looking along +X, +Y to the left, +Z up, Jedi Academy units); `mPlace` moves it
        /// within that space (the bob, the kick, coming up).
        class JediwindViewWeaponCallback : public osg::NodeCallback
        {
        public:
            JediwindViewWeaponCallback(float fov, float scale, RenderingManager* renderingManager)
                : mFov(fov)
                , mRenderingManager(renderingManager)
            {
                // Jedi Academy's forward, left and up are the eye's -Z, -X and +Y.
                mToEye = osg::Matrixf::scale(scale, scale, scale)
                    * osg::Matrixf(0, 0, -1, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1);
            }

            void setPlace(const osg::Matrixf& place) { mPlace = place; }

            void operator()(osg::Node* node, osg::NodeVisitor* nv) override
            {
                osgUtil::CullVisitor* cv = static_cast<osgUtil::CullVisitor*>(nv);
                osg::ref_ptr<osg::RefMatrix> modelView = new osg::RefMatrix(mPlace * mToEye);
                float fov, aspect, zNear, zFar;
                if (cv->getProjectionMatrix()->getPerspective(fov, aspect, zNear, zFar))
                {
                    // As OverrideFieldOfViewCallback does: the projection wanted, then the one in use undone.
                    osg::Matrix projection;
                    projection.makePerspective(mFov, aspect, zNear, zFar);
                    const osg::Vec2f offset = mRenderingManager->getProjectionOffset();
                    projection.postMult(osg::Matrix::translate((offset.x() / cv->getViewport()->width()) * 2.0,
                        (offset.y() / cv->getViewport()->height()) * 2.0, 0.0));
                    modelView->postMult(projection);
                    modelView->postMult(osg::Matrix::inverse(*cv->getProjectionMatrix()));
                }
                cv->pushModelViewMatrix(modelView, osg::Transform::ReferenceFrame::ABSOLUTE_RF);
                traverse(node, nv);
                cv->popModelViewMatrix();
            }

        private:
            float mFov;
            RenderingManager* mRenderingManager;
            osg::Matrixf mToEye;
            osg::Matrixf mPlace;
        };

        /// A cull callback that draws nothing below it (Morrowind's arms behind the gun).
        class JediwindHideCallback : public osg::NodeCallback
        {
        public:
            void operator()(osg::Node*, osg::NodeVisitor*) override {}
        };

        osg::ref_ptr<JediwindHideCallback> jediwindHideCallback()
        {
            static const osg::ref_ptr<JediwindHideCallback> sCallback = new JediwindHideCallback;
            return sCallback;
        }

        struct JediwindViewSettings
        {
            float mFov = 62.f; ///< degrees, top to bottom (Jedi Academy's 80 from side to side on a 4:3 screen)
            float mScale = 2.15f; ///< Jedi Academy units to Morrowind's
            osg::Vec3f mOffset; ///< Jedi Academy units forward, left, up, on top of the model's own place
        };

        /// JEDIWIND_VIEW_GUN="fov scale forward left up" overrides them (tests).
        const JediwindViewSettings& jediwindViewSettings()
        {
            static const JediwindViewSettings sSettings = [] {
                JediwindViewSettings settings;
                if (const char* value = std::getenv("JEDIWIND_VIEW_GUN"))
                {
                    float f = 0.f, s = 0.f, x = 0.f, y = 0.f, z = 0.f;
                    if (std::sscanf(value, "%f %f %f %f %f", &f, &s, &x, &y, &z) == 5 && f > 1.f && f < 170.f && s > 0.f)
                    {
                        settings.mFov = f;
                        settings.mScale = s;
                        settings.mOffset = osg::Vec3f(x, y, z);
                    }
                }
                return settings;
            }();
            return sSettings;
        }
    }

    void NpcAnimation::removeJediwindViewWeapon()
    {
        for (const osg::observer_ptr<osg::Node>& hidden : mJediwindHiddenArms)
        {
            osg::ref_ptr<osg::Node> node;
            if (hidden.lock(node))
                node->removeCullCallback(jediwindHideCallback().get());
        }
        mJediwindHiddenArms.clear();
        if (mJediwindViewWeapon)
        {
            while (mJediwindViewWeapon->getNumParents() > 0)
                mJediwindViewWeapon->getParent(0)->removeChild(mJediwindViewWeapon);
            mJediwindViewWeapon = nullptr;
        }
        mJediwindViewModel.clear();
        mJediwindViewRaise = 0.f;
    }

    void NpcAnimation::updateJediwindViewWeapon(float duration)
    {
        std::string viewModel; // empty: no gun in hand
        if (mViewMode == VM_FirstPerson && mShowWeapons && mObjectRoot && mPtr.getClass().hasInventoryStore(mPtr))
        {
            const MWWorld::InventoryStore& inv = mPtr.getClass().getInventoryStore(mPtr);
            const MWWorld::ConstContainerStoreIterator weapon = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
            if (weapon != inv.end() && weapon->getType() == ESM::Weapon::sRecordId)
                viewModel = Jediwind::Saber::blasterViewModelPath(weapon->get<ESM::Weapon>()->mBase->mModel);
        }
        if (viewModel.empty())
        {
            if (mJediwindViewWeapon || !mJediwindHiddenArms.empty())
                removeJediwindViewWeapon();
            return;
        }
        const JediwindViewSettings& settings = jediwindViewSettings();
        if (viewModel != mJediwindViewModel || !mJediwindViewWeapon)
        {
            removeJediwindViewWeapon();
            osg::ref_ptr<osg::Node> model;
            try
            {
                model = mResourceSystem->getSceneManager()->getInstance(VFS::Path::Normalized(viewModel));
            }
            catch (const std::exception& e)
            {
                Log(Debug::Warning) << "Jediwind: no first-person model for the gun in hand: " << e.what();
            }
            mJediwindViewModel = viewModel;
            if (!model)
                return; // Morrowind's arms and the gun's outside model, as before
            mJediwindViewWeapon = new osg::Group;
            mJediwindViewWeapon->setName("Jediwind View Weapon Mount");
            mJediwindViewWeapon->addChild(model);
            mJediwindViewWeapon->setCullCallback(new JediwindViewWeaponCallback(settings.mFov, settings.mScale,
                MWBase::Environment::get().getWorld()->getRenderingManager()));
            // Never culled by where the eye-space model would be in the world.
            mJediwindViewWeapon->setCullingActive(false);
            mJediwindViewSinceShot = 1000.f;
        }
        if (!mJediwindViewWeapon)
            return;
        if (mJediwindViewWeapon->getNumParents() == 0)
            mObjectRoot->addChild(mJediwindViewWeapon);
        // Through a scope the gun itself is out of sight.
        const bool scoped = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat().mGunScope > 0.f;
        mJediwindViewWeapon->setNodeMask(scoped ? 0u : ~0u);

        // Everything else under the root is Morrowind's arms and what they hold.
        const osg::ref_ptr<JediwindHideCallback> hide = jediwindHideCallback();
        for (unsigned i = 0; i < mObjectRoot->getNumChildren(); ++i)
        {
            osg::Node* child = mObjectRoot->getChild(i);
            if (child == mJediwindViewWeapon.get())
                continue;
            const bool known = std::any_of(mJediwindHiddenArms.begin(), mJediwindHiddenArms.end(),
                [&](const osg::observer_ptr<osg::Node>& hidden) { return hidden.get() == child; });
            if (!known)
            {
                child->addCullCallback(hide.get());
                mJediwindHiddenArms.emplace_back(child);
            }
        }

        // The walk's bob, the last shot's kick, and coming up into view.
        mJediwindViewRaise = std::min(1.f, mJediwindViewRaise + duration / Jediwind::Weapons::sRaiseTime);
        mJediwindViewSinceShot += duration;
        const MWBase::World* world = MWBase::Environment::get().getWorld();
        const float most = mPtr.getClass().getMaxSpeed(mPtr);
        const float pace = most > 1.f && world->isOnGround(mPtr)
            ? std::clamp(mPtr.getClass().getCurrentSpeed(mPtr) / most, 0.f, 1.f)
            : 0.f;
        if (pace > 0.05f)
            mJediwindViewBob += duration * (0.6f + 0.6f * pace);
        const Jediwind::Weapons::ViewOffset offset = Jediwind::Weapons::viewOffset(
            mJediwindViewBob, pace, mJediwindViewSinceShot, mJediwindViewKick, mJediwindViewRaise);
        // The pitch turns the gun about where the hand would be.
        const osg::Vec3f pivot = Jediwind::Weapons::sDefaultViewPlace;
        const osg::Matrixf place = osg::Matrixf::translate(-pivot)
            * osg::Matrixf::rotate(-osg::DegreesToRadians(offset.mPitch), osg::Vec3f(0, 1, 0))
            * osg::Matrixf::translate(pivot + offset.mOffset + settings.mOffset);
        if (auto* callback = dynamic_cast<JediwindViewWeaponCallback*>(mJediwindViewWeapon->getCullCallback()))
            callback->setPlace(place);
    }

    void NpcAnimation::jediwindGunKick(float kick)
    {
        mJediwindViewSinceShot = 0.f;
        mJediwindViewKick = kick;
    }

    std::optional<osg::Vec3f> NpcAnimation::getJediwindMuzzle()
    {
        if (!mShowWeapons || mViewMode == VM_FirstPerson)
            return std::nullopt;
        osg::Node* weaponNode = getWeaponNode();
        if (!weaponNode)
            return std::nullopt;
        SceneUtil::FindByNameVisitor findMuzzle(Jediwind::Saber::sMuzzleNodeName);
        weaponNode->accept(findMuzzle);
        if (!findMuzzle.mFoundNode)
            return std::nullopt;
        const osg::NodePathList paths = findMuzzle.mFoundNode->getParentalNodePaths();
        if (paths.empty())
            return std::nullopt;
        return osg::Vec3f(osg::computeLocalToWorld(paths[0]).getTrans());
    }

    std::vector<Jediwind::Saber::LitBlade> NpcAnimation::getJediwindLitBlades() const
    {

        if (!mShowWeapons)
            return {};
        std::vector<Jediwind::Saber::LitBlade> blades = mJediwindSaber.getLitBlades();
        const std::vector<Jediwind::Saber::LitBlade> offhand = mJediwindOffhand.getLitBlades();
        blades.insert(blades.end(), offhand.begin(), offhand.end());
        return blades;
    }

    std::optional<Jediwind::Combat::BladeSegment> NpcAnimation::getJediwindOffhandBlade() const
    {
        if (!mShowWeapons)
            return std::nullopt;
        const std::vector<Jediwind::Saber::LitBlade> lit = mJediwindOffhand.getLitBlades();
        if (lit.empty())
            return std::nullopt;
        return Jediwind::Combat::BladeSegment{ lit.front().mBase, lit.front().mTip };
    }

    void NpcAnimation::removeJediwindOffhand(bool putAway)
    {
        if (mJediwindOffhandMount)
        {
            while (mJediwindOffhandMount->getNumParents() > 0)
                mJediwindOffhandMount->getParent(0)->removeChild(mJediwindOffhandMount);
            mJediwindOffhandMount = nullptr;
        }
        mJediwindOffhandModel.clear();
        if (putAway)
            mJediwindOffhand.extinguish();
        else
            mJediwindOffhand.detach();
    }

    void NpcAnimation::updateJediwindOffhand()
    {
        std::string model;
        if (mShowWeapons && mViewMode != VM_HeadOnly)
        {
            const MWWorld::Ptr item = MWMechanics::jediwindOffhandSaber(mPtr);
            if (!item.isEmpty())
                model = item.getClass().getCorrectedModel(item).value();
        }
        const bool attached = mJediwindOffhandMount && mJediwindOffhandMount->getNumParents() > 0;
        if (model == mJediwindOffhandModel && (model.empty() || attached))
            return;
        if (model.empty())
        {
            removeJediwindOffhand(true);
            return;
        }
        // The same saber on a rebuilt skeleton goes back as it was; another one ignites anew.
        removeJediwindOffhand(model != mJediwindOffhandModel && !mJediwindOffhandModel.empty());
        const NodeMap& nodeMap = getNodeMap();
        const auto hand = nodeMap.find(Jediwind::Retarget::sTargetOffhandBone);
        if (hand == nodeMap.end())
            return;
        // The palm: where the weapon bone sits in the right hand, mirrored.
        osg::Vec3f palm(6.26f, 0.78f, -2.33f);
        if (const auto weaponBone = nodeMap.find(Jediwind::Retarget::sTargetWeaponBone); weaponBone != nodeMap.end())
        {
            const osg::Vec3f right = weaponBone->second->getMatrix().getTrans();
            palm = osg::Vec3f(right.x(), right.y(), -right.z());
        }
        try
        {
            osg::ref_ptr<osg::MatrixTransform> mount = new osg::MatrixTransform(osg::Matrix::translate(palm));
            mount->setName("Jediwind Offhand");
            osg::ref_ptr<osg::MatrixTransform> aim = new osg::MatrixTransform;
            aim->setName(std::string(Jediwind::Retarget::sOffhandAimNodeName));
            aim->setDataVariance(osg::Object::DYNAMIC);
            mount->addChild(aim);
            Resource::SceneManager* sceneManager = mResourceSystem->getSceneManager();
            osg::ref_ptr<osg::Node> saber = SceneUtil::attach(
                sceneManager->getTemplate(VFS::Path::Normalized(model)), mObjectRoot, "Weapon Bone", aim, sceneManager);
            hand->second->addChild(mount);
            mJediwindOffhandMount = mount;
            mJediwindOffhandModel = model;
            mJediwindOffhand.setSecondary(true);
            mJediwindOffhand.attach(*saber, model, mPtr, *sceneManager, *mResourceSystem->getVFS(), !mSoundsDisabled);
        }
        catch (std::exception& e)
        {
            Log(Debug::Error) << "Jediwind: could not put a saber in the off hand: " << e.what();
            mJediwindOffhandModel = model; // not tried again every frame
            mJediwindOffhandMount = new osg::MatrixTransform;
            hand->second->addChild(mJediwindOffhandMount);
        }
    }

    std::optional<Jediwind::Combat::BladeSegment> NpcAnimation::getJediwindBlade() const
    {
        osg::ref_ptr<osg::MatrixTransform> grip;
        if (!mShowWeapons || !mJediwindGrip.lock(grip) || grip->getNumParents() != 1)
            return std::nullopt;
        // Bounds of the grip (its own offset included) are in the aim node's
        // frame; hidden saber blades take no part in them.
        osg::ComputeBoundsVisitor bounds;
        grip->accept(bounds);
        const std::optional<Jediwind::Combat::BladeSegment> local
            = Jediwind::Combat::segmentAlongY(bounds.getBoundingBox());
        const osg::NodePathList paths = grip->getParent(0)->getParentalNodePaths();
        if (!local || paths.empty())
            return std::nullopt;
        const osg::Matrix world = osg::computeLocalToWorld(paths[0]);
        return Jediwind::Combat::BladeSegment{ local->mBase * world, local->mTip * world };
    }

    std::optional<Jediwind::Combat::HeldBlade> NpcAnimation::getJediwindHeldBlade() const
    {
        const std::optional<Jediwind::Combat::BladeSegment> drawn = getJediwindBlade();
        osg::ref_ptr<osg::MatrixTransform> grip;
        if (!drawn || !mJediwindDriver || !mJediwindGrip.lock(grip))
            return std::nullopt;
        // From where it is drawn back to the weapon bone's frame, and out again along the pose's own aim.
        const auto* aim = dynamic_cast<const osg::MatrixTransform*>(grip->getParent(0));
        if (aim == nullptr || aim->getNumParents() == 0)
            return std::nullopt;
        const osg::NodePathList paths = aim->getParent(0)->getParentalNodePaths();
        if (paths.empty())
            return std::nullopt;
        const osg::Matrix bone = osg::computeLocalToWorld(paths[0]);
        const osg::Matrix undo = osg::Matrix::inverse(aim->getMatrix() * bone)
            * osg::Matrix::rotate(mJediwindDriver->getNaturalAim()) * bone;
        return Jediwind::Combat::HeldBlade{ { drawn->mBase * undo, drawn->mTip * undo }, bone.getTrans() };
    }

    void NpcAnimation::setJediwindThrownSaber(const osg::Vec3f* position, float spin)
    {
        if (position == nullptr)
        {
            removeJediwindThrownSaber();
            return;
        }
        osg::ref_ptr<osg::MatrixTransform> grip;
        if (!mJediwindThrown)
        {
            // The weapon (with its lit blades) is copied into the world; the
            // node graph is copied, geometry and state are shared.
            if (!mJediwindGrip.lock(grip) || grip->getNumChildren() == 0 || mInsert->getNumParents() == 0)
                return;
            osg::Node* weapon = grip->getChild(0);
            osg::ComputeBoundsVisitor bounds;
            weapon->accept(bounds);
            mJediwindThrownCenter = bounds.getBoundingBox().valid() ? bounds.getBoundingBox().center() : osg::Vec3f();
            osg::ref_ptr<osg::Node> copy = static_cast<osg::Node*>(weapon->clone(osg::CopyOp::DEEP_COPY_NODES));
            mJediwindThrown = new osg::MatrixTransform;
            mJediwindThrown->setName("Jediwind Thrown Saber");
            mJediwindThrown->setDataVariance(osg::Object::DYNAMIC);
            mJediwindThrown->addChild(copy);
            // The actor's own node sits in the world frame (the cell's node).
            mInsert->getParent(0)->addChild(mJediwindThrown);
            grip->setNodeMask(0);
        }
        // The weapon lies along its +Y axis; spin it flat about the vertical.
        mJediwindThrown->setMatrix(osg::Matrix::translate(-mJediwindThrownCenter)
            * osg::Matrix::rotate(spin, osg::Vec3f(0.f, 0.f, 1.f)) * osg::Matrix::translate(*position));
    }

    void NpcAnimation::removeJediwindThrownSaber()
    {
        if (!mJediwindThrown)
            return;
        while (mJediwindThrown->getNumParents() > 0)
            mJediwindThrown->getParent(0)->removeChild(mJediwindThrown);
        mJediwindThrown = nullptr;
        osg::ref_ptr<osg::MatrixTransform> grip;
        if (mJediwindGrip.lock(grip))
            grip->setNodeMask(~0u);
    }

    osg::Vec3f NpcAnimation::runAnimation(float timepassed)
    {
        osg::Vec3f ret = Animation::runAnimation(timepassed);

        mHeadAnimationTime->update(timepassed);
        updateJediwindCorruption();

        if (mFirstPersonNeckController)
        {
            if (mAccurateAiming)
                mAimingFactor = 1.f;
            else
                mAimingFactor = std::max(0.f, mAimingFactor - timepassed * 0.5f);

            float rotateFactor = 0.75f + 0.25f * mAimingFactor;

            const osg::Quat viewTurn(mPtr.getRefData().getPosition().rot[0] * rotateFactor, osg::Vec3f(-1, 0, 0));
            mFirstPersonNeckController->setRotate(viewTurn);
            if (mJediwindDriver)
                mJediwindDriver->setViewTurn(viewTurn);
            mFirstPersonNeckController->setOffset(mFirstPersonOffset);
        }

        WeaponAnimation::configureControllers(mPtr.getRefData().getPosition().rot[0] + getBodyPitchRadians());
        updateJediwindGrip(timepassed);
        updateJediwindViewWeapon(timepassed);
        mJediwindSaber.update(timepassed);
        updateJediwindOffhand();
        mJediwindOffhand.update(timepassed);

        return ret;
    }

    void NpcAnimation::removeIndividualPart(ESM::PartReferenceType type)
    {
        mPartPriorities[type] = 0;
        mPartslots[type] = -1;

        if (type == ESM::PRT_Weapon)
            mJediwindSaber.detach();
        mObjectParts[type].reset();
        if (mSounds[type] != nullptr && !mSoundsDisabled)
        {
            MWBase::Environment::get().getSoundManager()->stopSound(mSounds[type]);
            mSounds[type] = nullptr;
        }
    }

    void NpcAnimation::reserveIndividualPart(ESM::PartReferenceType type, int group, int priority)
    {
        if (priority > mPartPriorities[type])
        {
            removeIndividualPart(type);
            mPartPriorities[type] = priority;
            mPartslots[type] = group;
        }
    }

    void NpcAnimation::removePartGroup(int group)
    {
        for (int i = 0; i < ESM::PRT_Count; i++)
        {
            if (mPartslots[i] == group)
                removeIndividualPart((ESM::PartReferenceType)i);
        }
    }

    bool NpcAnimation::isFemalePart(const ESM::BodyPart* bodypart)
    {
        return bodypart->mData.mFlags & ESM::BodyPart::BPF_Female;
    }

    bool NpcAnimation::addOrReplaceIndividualPart(ESM::PartReferenceType type, int group, int priority,
        VFS::Path::NormalizedView mesh, bool enchantedGlow, osg::Vec4f* glowColor, bool isLight)
    {
        if (priority <= mPartPriorities[type])
            return false;

        removeIndividualPart(type);
        mPartslots[type] = group;
        mPartPriorities[type] = priority;
        try
        {
            std::string_view bonename = sPartList.at(type);
            if (type == ESM::PRT_Weapon)
            {
                const MWWorld::InventoryStore& inv = mPtr.getClass().getInventoryStore(mPtr);
                MWWorld::ConstContainerStoreIterator weapon = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
                if (weapon != inv.end() && weapon->getType() == ESM::Weapon::sRecordId)
                {
                    int weaponType = weapon->get<ESM::Weapon>()->mBase->mData.mType;
                    const std::string& weaponBonename = MWMechanics::getWeaponType(weaponType)->mAttachBone;

                    if (weaponBonename != bonename)
                    {
                        const NodeMap& nodeMap = getNodeMap();
                        NodeMap::const_iterator found = nodeMap.find(weaponBonename);
                        if (found != nodeMap.end())
                            bonename = weaponBonename;
                    }
                }
            }

            // PRT_Hair seems to be the only type that breaks consistency and uses a filter that's different from the
            // attachment bone
            const std::string_view bonefilter = (type == ESM::PRT_Hair) ? std::string_view{ "hair" } : bonename;
            mObjectParts[type] = insertBoundedPart(
                mesh, bonename, bonefilter, enchantedGlow, glowColor, isLight, type == ESM::PRT_Weapon);
        }
        catch (std::exception& e)
        {
            Log(Debug::Error) << "Error adding NPC part: " << e.what();
            return false;
        }

        if (!mSoundsDisabled && group == MWWorld::InventoryStore::Slot_CarriedLeft)
        {
            const MWWorld::InventoryStore& inv = mPtr.getClass().getInventoryStore(mPtr);
            MWWorld::ConstContainerStoreIterator csi = inv.getSlot(group);
            if (csi != inv.end())
            {
                const auto soundId = csi->getClass().getSound(*csi);
                if (!soundId.empty())
                {
                    mSounds[type] = MWBase::Environment::get().getSoundManager()->playSound3D(
                        mPtr, soundId, 1.0f, 1.0f, MWSound::Type::Sfx, MWSound::PlayMode::Loop);
                }
            }
        }

        osg::Node* node = mObjectParts[type]->getNode();
        if (group == -1) // the body's own parts, not what is worn or carried
            applyJediwindCorruption(type, node);
        // A limb a saber took off stays off, whatever is put on it.
        if ((::Jediwind::Effects::goreSeveredParts(jediwindSeveredLimbs()) & (1u << type)) != 0)
            node->setNodeMask(0);
        if (node->getNumChildrenRequiringUpdateTraversal() > 0)
        {
            std::shared_ptr<SceneUtil::ControllerSource> src;
            if (type == ESM::PRT_Head)
            {
                src = mHeadAnimationTime;

                if (node->getUserDataContainer())
                {
                    for (unsigned int i = 0; i < node->getUserDataContainer()->getNumUserObjects(); ++i)
                    {
                        osg::Object* obj = node->getUserDataContainer()->getUserObject(i);
                        if (SceneUtil::TextKeyMapHolder* keys = dynamic_cast<SceneUtil::TextKeyMapHolder*>(obj))
                        {
                            for (const auto& key : keys->mTextKeys)
                            {
                                if (Misc::StringUtils::ciEqual(key.second, "talk: start"))
                                    mHeadAnimationTime->setTalkStart(key.first);
                                if (Misc::StringUtils::ciEqual(key.second, "talk: stop"))
                                    mHeadAnimationTime->setTalkStop(key.first);
                                if (Misc::StringUtils::ciEqual(key.second, "blink: start"))
                                    mHeadAnimationTime->setBlinkStart(key.first);
                                if (Misc::StringUtils::ciEqual(key.second, "blink: stop"))
                                    mHeadAnimationTime->setBlinkStop(key.first);
                            }

                            break;
                        }
                    }
                }
                SceneUtil::ForceControllerSourcesVisitor assignVisitor(std::move(src));
                node->accept(assignVisitor);
            }
            else
            {
                if (type == ESM::PRT_Weapon)
                    src = mWeaponAnimationTime;
                else
                    src = mAnimationTimePtr[0];
                SceneUtil::AssignControllerSourcesVisitor assignVisitor(std::move(src));
                node->accept(assignVisitor);
            }
        }

        return true;
    }

    namespace
    {
        // JEDIWIND_DEBUG_CORRUPTION=<0..1>[,blood|power|guile|fiend]: every NPC shows
        // that much of the dark side's mark, of that path (power if none is named),
        // to look at each race (docs/jediwind/testing.md).
        struct DebugCorruption
        {
            float mAmount = -1.f;
            Jediwind::Effects::CorruptionLook mLook;
        };

        const DebugCorruption& debugJediwindCorruption()
        {
            static const DebugCorruption value = [] {
                DebugCorruption debug;
                const char* env = std::getenv("JEDIWIND_DEBUG_CORRUPTION");
                if (!env)
                    return debug;
                const std::string_view text(env);
                debug.mAmount = std::clamp(static_cast<float>(std::atof(env)), 0.f, 1.f);
                debug.mLook.mAmount = debug.mAmount;
                const std::size_t comma = text.find(',');
                const std::string_view path = comma == std::string_view::npos ? std::string_view() : text.substr(comma + 1);
                debug.mLook.mPower = 0.f;
                if (path == "blood")
                    debug.mLook.mBlood = 1.f;
                else if (path == "guile")
                    debug.mLook.mGuile = 1.f;
                else
                    debug.mLook.mPower = 1.f;
                if (path == "fiend")
                    debug.mLook.mFiend = 1.f;
                return debug;
            }();
            return value;
        }

        /// The texels of a face texture from (x0, y0), `width` by `height`
        /// (clamped at the edges). False for a pixel format not read here.
        bool readTexels(const osg::Image& image, int x0, int y0, int width, int height,
            Jediwind::Effects::EyeImage& out)
        {
            using Jediwind::Effects::Rgb;
            if (!image.data() || image.s() < 1 || image.t() < 1)
                return false;
            const GLenum format = image.getPixelFormat();
            const bool dxt1 = format == 0x83F0 || format == 0x83F1; // GL_COMPRESSED_RGB(A)_S3TC_DXT1_EXT
            const bool dxt35 = format == 0x83F2 || format == 0x83F3; // ..._DXT3_EXT, ..._DXT5_EXT
            if (!dxt1 && !dxt35 && (image.isCompressed() || image.getDataType() != GL_UNSIGNED_BYTE))
                return false;
            out.mWidth = width;
            out.mHeight = height;
            out.mPixels.assign(static_cast<std::size_t>(width) * height, Rgb{});
            const int blocksAcross = (image.s() + 3) / 4;
            const int blockSize = dxt1 ? 8 : 16;
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                {
                    const int s = std::clamp(x0 + x, 0, image.s() - 1);
                    const int t = std::clamp(y0 + y, 0, image.t() - 1);
                    Rgb& texel = out.mPixels[static_cast<std::size_t>(y) * width + x];
                    if (dxt1 || dxt35)
                    {
                        const unsigned char* block
                            = image.data() + (static_cast<std::size_t>(t / 4) * blocksAcross + s / 4) * blockSize;
                        Rgb colors[16];
                        Jediwind::Effects::decodeS3tcColors(block + (dxt1 ? 0 : 8), dxt1, colors);
                        texel = colors[(t % 4) * 4 + s % 4];
                    }
                    else
                    {
                        const osg::Vec4 color = image.getColor(static_cast<unsigned>(s), static_cast<unsigned>(t));
                        texel = Rgb{ color.r(), color.g(), color.b() };
                    }
                }
            return true;
        }

        /// JEDIWIND_DEBUG_EYES=<folder>: a picture of every eye looked at (the
        /// texture around it, enlarged) with the lids' edges and the iris found.
        void dumpEye(const osg::Image& image, const Jediwind::Effects::EyeImage& texels,
            const Jediwind::Effects::EyeShape& shape, int side, const float box[4], bool upperAtGreater)
        {
            static const char* const folder = std::getenv("JEDIWIND_DEBUG_EYES");
            if (!folder)
                return;
            const int scale = 12;
            osg::ref_ptr<osg::Image> picture = new osg::Image;
            picture->allocateImage(texels.mWidth * scale * 2, texels.mHeight * scale, 1, GL_RGB, GL_UNSIGNED_BYTE);
            const auto put = [&](int x, int y, float r, float g, float b) {
                if (x < 0 || y < 0 || x >= picture->s() || y >= picture->t())
                    return;
                unsigned char* p = picture->data(x, y);
                p[0] = static_cast<unsigned char>(std::clamp(r, 0.f, 1.f) * 255.f);
                p[1] = static_cast<unsigned char>(std::clamp(g, 0.f, 1.f) * 255.f);
                p[2] = static_cast<unsigned char>(std::clamp(b, 0.f, 1.f) * 255.f);
            };
            for (int y = 0; y < picture->t(); ++y)
                for (int x = 0; x < picture->s(); ++x)
                {
                    const auto& c = texels.at((x / scale) % texels.mWidth, y / scale);
                    put(x, y, c.r, c.g, c.b);
                }
            for (int i = 0; i <= 200; ++i)
            {
                const float x = (box[0] + (box[2] - box[0]) * i / 200.f) * scale, y = (box[1] + (box[3] - box[1]) * i / 200.f) * scale;
                put(static_cast<int>(x), static_cast<int>(box[1] * scale), 1, 1, 0);
                put(static_cast<int>(x), static_cast<int>(box[3] * scale), 1, 1, 0);
                put(static_cast<int>(box[0] * scale), static_cast<int>(y), 1, 1, 0);
                put(static_cast<int>(box[2] * scale), static_cast<int>(y), 1, 1, 0);
                put(static_cast<int>(x), static_cast<int>(box[upperAtGreater ? 3 : 1] * scale) + (upperAtGreater ? 2 : -2), 1, 1, 1);
            }
            if (shape.mFound)
            {
                for (int i = 0; i <= 400; ++i)
                {
                    const float t = -1.f + i / 200.f;
                    const float x = (shape.mCentreX + t * shape.mHalfWidth) * scale;
                    put(static_cast<int>(x), static_cast<int>((shape.mUpper[0] + shape.mUpper[1] * t + shape.mUpper[2] * t * t) * scale), 0, 1, 0);
                    put(static_cast<int>(x), static_cast<int>((shape.mLower[0] + shape.mLower[1] * t + shape.mLower[2] * t * t) * scale), 1, 0, 0);
                    const float a = i * 0.0157f;
                    put(static_cast<int>((shape.mIrisX + std::cos(a) * shape.mIrisRadius) * scale),
                        static_cast<int>((shape.mIrisY + std::sin(a) * shape.mIrisRadius) * scale), 0.f, 0.5f, 1);
                }
            }
            std::string name = image.getFileName();
            for (char& c : name)
                if (c == '/' || c == '\\' || c == ':')
                    c = '_';
            osgDB::writeImageFile(*picture, std::string(folder) + "/" + name + (side == 0 ? "-a" : "-b") + ".png");
        }
    }

    namespace
    {
        /// Where a Morrowind head's eyes are painted on its texture. Heads blink
        /// by a morph target that moves only the upper lids (four vertices a side
        /// on the vanilla heads). The eye's opening in the mesh is ringed by those
        /// upper lid vertices, the lower lid vertices they close onto and the two
        /// corners between (in a triangle with each lid); its box on the texture
        /// is where the eye is painted. Each eye: centre u, v and half-width,
        /// half-height (texture space). Found from the mesh, so it holds for every
        /// face (checked against all 131 vanilla human and elf heads).
        struct EyeFinder : osg::NodeVisitor
        {
            EyeFinder()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            bool mFound = false;
            osg::Vec4f mEyes[2];
            /// How much more of the mesh a unit of v covers than a unit of u, at the eyes (for a round iris).
            float mAcross = 1.f;
            /// Whether the upper lid is the one at greater v on the texture.
            bool mUpperAtGreaterV[2] = { true, true };
            /// The face texture the eyes are painted in, if it is at hand.
            osg::ref_ptr<const osg::Image> mImage;

            /// The eyeball between the lids as a lens on the texture: its middle
            /// (from the middle of the opening's box), half-width in u,
            /// half-height in v and slant (v over the half-width).
            struct Lens
            {
                bool mFound = false;
                float mU = 0.f, mV = 0.f, mHalfWidth = 0.f, mHalfHeight = 0.f, mSlant = 0.f;
            };

            /// The eyeball is told from the lids texel by texel in the face
            /// texture (Jediwind::Effects::analyseEye).
            Lens lens(int side) const
            {
                Lens result;
                if (!mImage)
                    return result;
                const osg::Vec4f& box = mEyes[side];
                const float width = static_cast<float>(mImage->s()), height = static_cast<float>(mImage->t());
                const float x0 = (box.x() - box.z()) * width, x1 = (box.x() + box.z()) * width;
                const float y0 = (box.y() - box.w()) * height, y1 = (box.y() + box.w()) * height;
                const int marginX = std::max(3, static_cast<int>(0.6f * (x1 - x0)));
                const int marginY = std::max(3, static_cast<int>(0.9f * (y1 - y0)));
                const int originX = static_cast<int>(std::floor(x0)) - marginX;
                const int originY = static_cast<int>(std::floor(y0)) - marginY;
                Jediwind::Effects::EyeImage texels;
                if (!readTexels(*mImage, originX, originY, static_cast<int>(std::ceil(x1)) + marginX - originX,
                        static_cast<int>(std::ceil(y1)) + marginY - originY, texels))
                    return result;
                const float inTexels[4] = { x0 - originX, y0 - originY, x1 - originX, y1 - originY };
                const Jediwind::Effects::EyeShape shape
                    = Jediwind::Effects::analyseEye(texels, inTexels[0], inTexels[1], inTexels[2], inTexels[3]);
                dumpEye(*mImage, texels, shape, side, inTexels, mUpperAtGreaterV[side]);
                if (!shape.mFound)
                    return result;
                result.mFound = true;
                result.mU = (originX + shape.mCentreX) / width - box.x();
                result.mV = (originY + 0.5f * (shape.mUpper[0] + shape.mLower[0])) / height - box.y();
                result.mHalfWidth = shape.mHalfWidth / width;
                result.mHalfHeight = 0.5f * (shape.mLower[0] - shape.mUpper[0]) / height;
                result.mSlant = shape.mUpper[1] / height;
                return result;
            }

            /// The shader's four values for each eye (objects.frag, jediwindEye).
            /// A face's two eyes are painted alike, mirrored: both get the mean
            /// of what was found in each. Where neither was, a lens in the box
            /// stands in, toward greater v (the vanilla faces paint the eye
            /// there; the rest of the opening is lid).
            void shaderValues(osg::Vec4f out[8]) const
            {
                Lens found[2] = { lens(0), lens(1) };
                Lens mean;
                int count = 0;
                for (int side = 0; side < 2; ++side)
                {
                    if (!found[side].mFound)
                        continue;
                    const float mirror = side == 0 ? 1.f : -1.f;
                    mean.mU += found[side].mU * mirror;
                    mean.mV += found[side].mV;
                    mean.mHalfWidth += found[side].mHalfWidth;
                    mean.mHalfHeight += found[side].mHalfHeight;
                    mean.mSlant += found[side].mSlant * mirror;
                    ++count;
                }
                for (int side = 0; side < 2; ++side)
                {
                    const osg::Vec4f& box = mEyes[side];
                    const float mirror = side == 0 ? 1.f : -1.f;
                    Lens eye;
                    if (count > 0)
                    {
                        eye.mU = mean.mU / count * mirror;
                        eye.mV = mean.mV / count;
                        eye.mHalfWidth = mean.mHalfWidth / count;
                        eye.mHalfHeight = mean.mHalfHeight / count;
                        eye.mSlant = mean.mSlant / count * mirror;
                    }
                    else
                    {
                        eye.mV = 0.35f * box.w();
                        eye.mHalfWidth = 0.85f * box.z();
                        eye.mHalfHeight = 0.6f * box.w();
                    }
                    const float u = box.x() + eye.mU, v = box.y() + eye.mV;
                    const float texelU = mImage ? 1.f / mImage->s() : 0.1f * box.z();
                    const float texelV = mImage ? 1.f / mImage->t() : 0.2f * box.w();
                    // The upper lid's edge, which way the eye lies from it, and the lower lid's.
                    const float way = mUpperAtGreaterV[side] ? -1.f : 1.f;
                    osg::Vec4f* values = out + side * 4;
                    values[0] = osg::Vec4f(u, eye.mHalfWidth, texelV, texelU);
                    values[1] = osg::Vec4f(v - way * eye.mHalfHeight, eye.mSlant, way * eye.mHalfHeight, way);
                    values[2] = osg::Vec4f(v + way * eye.mHalfHeight, eye.mSlant, -way * eye.mHalfHeight, 0.f);
                    values[3] = osg::Vec4f(u, v, 1.25f * eye.mHalfHeight * mAcross, 1.25f * eye.mHalfHeight);
                }
            }

            void apply(osg::Drawable& drawable) override
            {
                auto* morph = dynamic_cast<SceneUtil::MorphGeometry*>(&drawable);
                if (mFound || !morph || !morph->getSourceGeometry())
                    return;
                // The face texture: on the drawable or a node above it.
                const auto imageOf = [](const osg::StateSet* stateset) -> const osg::Image* {
                    const auto* texture = stateset
                        ? dynamic_cast<const osg::Texture2D*>(stateset->getTextureAttribute(0, osg::StateAttribute::TEXTURE))
                        : nullptr;
                    return texture ? texture->getImage() : nullptr;
                };
                mImage = imageOf(drawable.getStateSet());
                for (auto it = getNodePath().rbegin(); !mImage && it != getNodePath().rend(); ++it)
                    mImage = imageOf((*it)->getStateSet());
                osg::ref_ptr<osg::Geometry> source = morph->getSourceGeometry();
                const auto* verts = dynamic_cast<const osg::Vec3Array*>(source->getVertexArray());
                const auto* uvs = dynamic_cast<const osg::Vec2Array*>(source->getTexCoordArray(0));
                if (!verts || !uvs || uvs->size() != verts->size())
                    return;
                // Target 0 is the rest shape; of the others the blink is the small one highest on the face
                // (the talk target moves the mouth, lower down).
                const SceneUtil::MorphGeometry::MorphTargetList& targets = morph->getMorphTargetList();
                int blink = -1;
                float blinkHeight = -std::numeric_limits<float>::max();
                for (size_t t = 1; t < targets.size(); ++t)
                {
                    const osg::Vec3Array* offsets = targets[t].getOffsets();
                    if (!offsets)
                        continue;
                    int moved = 0;
                    float height = 0.f;
                    for (size_t i = 0; i < offsets->size() && i < verts->size(); ++i)
                        if ((*offsets)[i].length2() > 0.0025f)
                        {
                            ++moved;
                            height += (*verts)[i].z();
                        }
                    if (moved < 2 || moved > 40)
                        continue;
                    height /= moved;
                    if (height > blinkHeight)
                    {
                        blinkHeight = height;
                        blink = static_cast<int>(t);
                    }
                }
                if (blink < 0)
                    return;
                const osg::Vec3Array* offsets = targets[blink].getOffsets();
                // The triangles, as vertex indices.
                std::vector<std::array<unsigned, 3>> triangles;
                for (unsigned p = 0; p < source->getNumPrimitiveSets(); ++p)
                {
                    const osg::DrawElements* elements = source->getPrimitiveSet(p)->getDrawElements();
                    if (!elements || elements->getMode() != GL_TRIANGLES)
                        continue;
                    for (unsigned i = 0; i + 2 < elements->getNumIndices(); i += 3)
                        triangles.push_back({ elements->index(i), elements->index(i + 1), elements->index(i + 2) });
                }
                for (int side = 0; side < 2; ++side)
                {
                    const auto onSide = [&](size_t i) { return ((*verts)[i].x() < 0.f) == (side == 0); };
                    // A vertex may be split along a texture seam: match by position.
                    const auto near = [&](size_t i, const std::vector<osg::Vec3f>& group) {
                        for (const osg::Vec3f& p : group)
                            if (((*verts)[i] - p).length2() < 1e-4f)
                                return true;
                        return false;
                    };
                    // The upper lid: what the blink moves.
                    std::vector<size_t> upper;
                    std::vector<osg::Vec3f> upperAt;
                    for (size_t i = 0; i < offsets->size() && i < verts->size(); ++i)
                        if ((*offsets)[i].length2() > 0.0025f && onSide(i))
                        {
                            upper.push_back(i);
                            upperAt.push_back((*verts)[i]);
                        }
                    if (upper.size() < 2)
                        return;
                    // The lower lid: where the upper lid closes to.
                    std::vector<size_t> lower;
                    std::vector<osg::Vec3f> lowerAt;
                    for (size_t u : upper)
                    {
                        const osg::Vec3f closed = (*verts)[u] + (*offsets)[u];
                        size_t best = verts->size();
                        float bestDistance = std::numeric_limits<float>::max();
                        for (size_t i = 0; i < verts->size(); ++i)
                        {
                            if (!onSide(i) || near(i, upperAt))
                                continue;
                            const float distance = ((*verts)[i] - closed).length2();
                            if (distance < bestDistance)
                            {
                                bestDistance = distance;
                                best = i;
                            }
                        }
                        if (best < verts->size())
                        {
                            lower.push_back(best);
                            lowerAt.push_back((*verts)[best]);
                        }
                    }
                    // The corners: in a triangle with the upper lid and in one with the lower lid.
                    std::vector<bool> byUpper(verts->size()), byLower(verts->size());
                    for (const auto& triangle : triangles)
                    {
                        bool hasUpper = false, hasLower = false;
                        for (unsigned i : triangle)
                        {
                            hasUpper = hasUpper || near(i, upperAt);
                            hasLower = hasLower || near(i, lowerAt);
                        }
                        for (unsigned i : triangle)
                        {
                            byUpper[i] = byUpper[i] || hasUpper;
                            byLower[i] = byLower[i] || hasLower;
                        }
                    }
                    std::vector<size_t> loop = upper;
                    loop.insert(loop.end(), lower.begin(), lower.end());
                    for (size_t i = 0; i < verts->size(); ++i)
                        if (byUpper[i] && byLower[i] && !near(i, upperAt) && !near(i, lowerAt))
                            loop.push_back(i);
                    // The opening on the texture: the loop's box, near the upper lid (a seam can put a copy of a
                    // vertex elsewhere on the texture).
                    osg::Vec2f lid;
                    for (size_t u : upper)
                        lid += (*uvs)[u];
                    lid /= static_cast<float>(upper.size());
                    osg::Vec2f low(std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
                    osg::Vec2f high(-low.x(), -low.y());
                    for (size_t i : loop)
                    {
                        const osg::Vec2f& uv = (*uvs)[i];
                        if (std::abs(uv.x() - lid.x()) > 0.08f || std::abs(uv.y() - lid.y()) > 0.06f)
                            continue;
                        low.x() = std::min(low.x(), uv.x());
                        low.y() = std::min(low.y(), uv.y());
                        high.x() = std::max(high.x(), uv.x());
                        high.y() = std::max(high.y(), uv.y());
                    }
                    const osg::Vec2f half = (high - low) * 0.5f;
                    if (half.x() <= 0.f || half.y() <= 0.f)
                        return;
                    mEyes[side] = osg::Vec4f((low.x() + high.x()) * 0.5f, (low.y() + high.y()) * 0.5f, half.x(), half.y());
                    mUpperAtGreaterV[side] = lid.y() > (low.y() + high.y()) * 0.5f;
                }
                // How the texture lies on the mesh about the eyes: for each triangle there, how far the
                // surface runs per unit of u and per unit of v, weighted by the triangle's size on the texture.
                double perU = 0, perV = 0;
                for (const auto& triangle : triangles)
                {
                    bool close = false;
                    for (unsigned i : triangle)
                        for (const osg::Vec4f& eye : mEyes)
                            close = close
                                || (std::abs((*uvs)[i].x() - eye.x()) < 1.5f * eye.z()
                                       && std::abs((*uvs)[i].y() - eye.y()) < 1.5f * eye.w());
                    if (!close)
                        continue;
                    const osg::Vec3f e1 = (*verts)[triangle[1]] - (*verts)[triangle[0]];
                    const osg::Vec3f e2 = (*verts)[triangle[2]] - (*verts)[triangle[0]];
                    const osg::Vec2f d1 = (*uvs)[triangle[1]] - (*uvs)[triangle[0]];
                    const osg::Vec2f d2 = (*uvs)[triangle[2]] - (*uvs)[triangle[0]];
                    const float det = d1.x() * d2.y() - d2.x() * d1.y();
                    if (std::abs(det) < 1e-9f)
                        continue;
                    // |det| is the weight, so the division by it cancels.
                    perU += (e1 * d2.y() - e2 * d1.y()).length();
                    perV += (e2 * d1.x() - e1 * d2.x()).length();
                }
                if (perU > 0.0 && perV > 0.0)
                    mAcross = std::clamp(static_cast<float>(perV / perU), 0.5f, 2.f);
                mFound = true;

            }
        };
    }

    namespace
    {
        /// How large a part's texture lies on its mesh: mesh units per unit of
        /// texture, from the triangles' areas on the mesh and on the texture.
        /// The corruption's cracks, scales and runes are drawn in texture
        /// space; with this they come out about the same size on every part,
        /// however much of its texture it uses.
        struct UvScaleFinder : osg::NodeVisitor
        {
            UvScaleFinder()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            double mMeshArea = 0, mTextureArea = 0;

            void apply(osg::Drawable& drawable) override
            {
                osg::ref_ptr<osg::Geometry> geometry;
                if (auto* rig = dynamic_cast<SceneUtil::RigGeometry*>(&drawable))
                    geometry = rig->getSourceGeometry();
                else
                    geometry = drawable.asGeometry();
                if (auto* morph = dynamic_cast<SceneUtil::MorphGeometry*>(geometry.get()))
                    geometry = morph->getSourceGeometry();
                else if (auto* direct = dynamic_cast<SceneUtil::MorphGeometry*>(&drawable))
                    geometry = direct->getSourceGeometry();
                if (!geometry)
                    return;
                const auto* verts = dynamic_cast<const osg::Vec3Array*>(geometry->getVertexArray());
                const auto* uvs = dynamic_cast<const osg::Vec2Array*>(geometry->getTexCoordArray(0));
                if (!verts || !uvs || uvs->size() != verts->size())
                    return;
                for (unsigned p = 0; p < geometry->getNumPrimitiveSets(); ++p)
                {
                    const osg::DrawElements* elements = geometry->getPrimitiveSet(p)->getDrawElements();
                    if (!elements || elements->getMode() != GL_TRIANGLES)
                        continue;
                    for (unsigned i = 0; i + 2 < elements->getNumIndices(); i += 3)
                    {
                        const unsigned a = elements->index(i), b = elements->index(i + 1), c = elements->index(i + 2);
                        if (a >= verts->size() || b >= verts->size() || c >= verts->size())
                            continue;
                        mMeshArea += (((*verts)[b] - (*verts)[a]) ^ ((*verts)[c] - (*verts)[a])).length();
                        const osg::Vec2f ab = (*uvs)[b] - (*uvs)[a], ac = (*uvs)[c] - (*uvs)[a];
                        mTextureArea += std::abs(ab.x() * ac.y() - ab.y() * ac.x());
                    }
                }
            }

            /// Mesh units per unit of texture; 0 if the part has no textured triangles.
            float scale() const
            {
                return mTextureArea > 0.0 ? static_cast<float>(std::sqrt(mMeshArea / mTextureArea)) : 0.f;
            }
        };

        /// The mesh units per unit of texture the corruption's patterns were drawn for (a vanilla
        /// head's).
        constexpr float sJediwindPatternScale = 25.f;
    }

    void NpcAnimation::applyJediwindCorruption(ESM::PartReferenceType type, osg::Node* node)
    {
        if (type == ESM::PRT_Weapon || type == ESM::PRT_Shield || getNpcType() == Type_Werewolf
            || (!(mPtr == MWMechanics::getPlayer()) && debugJediwindCorruption().mAmount < 0.f))
            return;
        const ESM::Race* race = MWBase::Environment::get().getESMStore()->get<ESM::Race>().search(mNpc->mRace);
        const bool beast = race && (race->mData.mFlags & ESM::Race::Beast);
        // Hair greys too: some heads carry their ears on the hair mesh (Orcs), and a beast's "hair" is
        // fur, scales or horns.
        const bool patchy = beast && Misc::StringUtils::ciFind(mNpc->mRace.getRefIdString(), "khajiit") != std::string_view::npos;
        // Faces other than the beasts' have their eyes painted in: found from the head's blink.
        EyeFinder eyeFinder;
        if (type == ESM::PRT_Head && !beast)
            node->accept(eyeFinder);
        const bool eyes = eyeFinder.mFound;
        UvScaleFinder scaleFinder;
        node->accept(scaleFinder);
        float uvScale = scaleFinder.scale() / sJediwindPatternScale;
        if (uvScale <= 0.f)
            uvScale = 1.f;
        if (std::getenv("JEDIWIND_DEBUG_EYES"))
            Log(Debug::Info) << "Jediwind corruption: part " << static_cast<int>(type) << " texture scale " << scaleFinder.scale() << " eye " << eyeFinder.mAcross;
        if (!mJediwindCorruption)
        {
            mJediwindCorruption = new osg::Uniform("jediwindCorruption", 0.f);
            mJediwindCorruption->setDataVariance(osg::Object::DYNAMIC);
            mJediwindCorruptionPath = new osg::Uniform("jediwindCorruptionPath", osg::Vec4f(0.f, 1.f, 0.f, 0.f));
            mJediwindCorruptionPath->setDataVariance(osg::Object::DYNAMIC);
        }
        // The part's state set may be shared with other instances of the mesh.
        osg::ref_ptr<osg::StateSet> stateset = node->getStateSet()
            ? new osg::StateSet(*node->getStateSet(), osg::CopyOp::SHALLOW_COPY)
            : new osg::StateSet;
        stateset->addUniform(mJediwindCorruption);
        stateset->addUniform(mJediwindCorruptionPath);
        stateset->addUniform(new osg::Uniform(
            "jediwindCorruptionStyle", osg::Vec4f(patchy ? 1.f : 0.f, eyes ? 1.f : 0.f, uvScale, uvScale)));
        if (eyes)
        {
            osg::ref_ptr<osg::Uniform> uniform = new osg::Uniform(osg::Uniform::FLOAT_VEC4, "jediwindEye", 8);
            osg::Vec4f values[8];
            eyeFinder.shaderValues(values);
            for (int i = 0; i < 8; ++i)
                uniform->setElement(i, values[i]);
            stateset->addUniform(uniform);
        }
        node->setStateSet(stateset);
        updateJediwindCorruption();
    }

    void NpcAnimation::updateJediwindCorruption()
    {
        if (!mJediwindCorruption)
            return;
        const MWMechanics::JediwindCombatState& combat
            = mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat();
        Jediwind::Effects::CorruptionLook look;
        if (debugJediwindCorruption().mAmount >= 0.f)
            look = debugJediwindCorruption().mLook;
        else if (combat.mAligned)
            look = Jediwind::Effects::corruptionLook(combat.mAlignment, combat.mDarkDeeds);
        float current = 0.f;
        mJediwindCorruption->get(current);
        if (current != look.mAmount)
            mJediwindCorruption->set(look.mAmount);
        const osg::Vec4f path(look.mBlood, look.mPower, look.mGuile, look.mFiend);
        osg::Vec4f currentPath;
        mJediwindCorruptionPath->get(currentPath);
        if (currentPath != path)
            mJediwindCorruptionPath->set(path);
    }

    void NpcAnimation::addPartGroup(int group, int priority, const std::vector<ESM::PartReference>& parts,
        bool enchantedGlow, osg::Vec4f* glowColor)
    {
        const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();
        const MWWorld::Store<ESM::BodyPart>& partStore = store.get<ESM::BodyPart>();

        const char* ext = (mViewMode == VM_FirstPerson) ? ".1st" : "";
        for (const ESM::PartReference& part : parts)
        {
            const ESM::BodyPart* bodypart = nullptr;
            if (!mNpc->isMale() && !part.mFemale.empty())
            {
                bodypart = partStore.search(ESM::RefId::stringRefId(part.mFemale.getRefIdString() + ext));
                if (!bodypart && mViewMode == VM_FirstPerson)
                {
                    bodypart = partStore.search(part.mFemale);
                    if (bodypart
                        && !(bodypart->mData.mPart == ESM::BodyPart::MP_Hand
                            || bodypart->mData.mPart == ESM::BodyPart::MP_Wrist
                            || bodypart->mData.mPart == ESM::BodyPart::MP_Forearm
                            || bodypart->mData.mPart == ESM::BodyPart::MP_Upperarm))
                        bodypart = nullptr;
                }
                else if (!bodypart)
                    Log(Debug::Warning) << "Warning: Failed to find body part '" << part.mFemale << "'";
            }
            if (!bodypart && !part.mMale.empty())
            {
                bodypart = partStore.search(ESM::RefId::stringRefId(part.mMale.getRefIdString() + ext));
                if (!bodypart && mViewMode == VM_FirstPerson)
                {
                    bodypart = partStore.search(part.mMale);
                    if (bodypart
                        && !(bodypart->mData.mPart == ESM::BodyPart::MP_Hand
                            || bodypart->mData.mPart == ESM::BodyPart::MP_Wrist
                            || bodypart->mData.mPart == ESM::BodyPart::MP_Forearm
                            || bodypart->mData.mPart == ESM::BodyPart::MP_Upperarm))
                        bodypart = nullptr;
                }
                else if (!bodypart)
                    Log(Debug::Warning) << "Warning: Failed to find body part '" << part.mMale << "'";
            }

            if (bodypart)
                addOrReplaceIndividualPart(static_cast<ESM::PartReferenceType>(part.mPart), group, priority,
                    Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(bodypart->mModel)), enchantedGlow,
                    glowColor);
            else
                reserveIndividualPart((ESM::PartReferenceType)part.mPart, group, priority);
        }
    }

    void NpcAnimation::addControllers()
    {
        Animation::addControllers();

        mFirstPersonNeckController = nullptr;
        WeaponAnimation::deleteControllers();

        if (mViewMode == VM_FirstPerson)
        {
            // If there is no active animation, then the bip01 neck node will not be updated each frame, and the
            // RotateController will accumulate rotations.
            if (mStates.size() > 0)
            {
                NodeMap::iterator found = mNodeMap.find("bip01 neck");
                if (found != mNodeMap.end())
                {
                    osg::MatrixTransform* node = found->second.get();
                    mFirstPersonNeckController = new RotateController(mObjectRoot.get());
                    node->addUpdateCallback(mFirstPersonNeckController);
                    mActiveControllers.emplace_back(node, mFirstPersonNeckController);
                }
            }
        }
        else if (mViewMode == VM_Normal)
        {
            WeaponAnimation::addControllers(mNodeMap, mActiveControllers, mObjectRoot.get());
        }
    }

    void NpcAnimation::showWeapons(bool showWeapon)
    {
        mShowWeapons = showWeapon;
        mAmmunition.reset();
        if (showWeapon)
        {
            const MWWorld::InventoryStore& inv = mPtr.getClass().getInventoryStore(mPtr);
            MWWorld::ConstContainerStoreIterator weapon = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
            if (weapon != inv.end())
            {
                osg::Vec4f glowColor = weapon->getClass().getEnchantmentColor(*weapon);
                const VFS::Path::Normalized mesh = weapon->getClass().getCorrectedModel(*weapon);
                addOrReplaceIndividualPart(ESM::PRT_Weapon, MWWorld::InventoryStore::Slot_CarriedRight, 1, mesh,
                    !weapon->getClass().getEnchantment(*weapon).empty(), &glowColor);

                // Crossbows start out with a bolt attached
                if (weapon->getType() == ESM::Weapon::sRecordId
                    && weapon->get<ESM::Weapon>()->mBase->mData.mType == ESM::Weapon::MarksmanCrossbow)
                {
                    int ammotype = MWMechanics::getWeaponType(ESM::Weapon::MarksmanCrossbow)->mAmmoType;
                    MWWorld::ConstContainerStoreIterator ammo = inv.getSlot(MWWorld::InventoryStore::Slot_Ammunition);
                    if (ammo != inv.end() && ammo->get<ESM::Weapon>()->mBase->mData.mType == ammotype)
                        attachArrow();
                }
            }
        }
        else
        {
            mJediwindSaber.extinguish();
            removeJediwindOffhand(true);
            removeIndividualPart(ESM::PRT_Weapon);
            // If we remove/hide weapon from player, we should reset attack animation as well
            if (mPtr == MWMechanics::getPlayer())
                mPtr.getClass().getCreatureStats(mPtr).setAttackingOrSpell(false);
        }

        updateHolsteredWeapon(!mShowWeapons);
        updateQuiver();
    }

    bool NpcAnimation::updateCarriedLeftVisible(const int weaptype) const
    {
        if (Settings::game().mShieldSheathing)
        {
            const MWWorld::Class& cls = mPtr.getClass();
            MWMechanics::CreatureStats& stats = cls.getCreatureStats(mPtr);
            if (stats.getDrawState() == MWMechanics::DrawState::Nothing)
            {
                SceneUtil::FindByNameVisitor findVisitor("Bip01 AttachShield");
                mObjectRoot->accept(findVisitor);
                if (findVisitor.mFoundNode || mViewMode == VM_FirstPerson)
                {
                    const MWWorld::InventoryStore& inv = cls.getInventoryStore(mPtr);
                    const MWWorld::ConstContainerStoreIterator shield
                        = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedLeft);
                    if (shield != inv.end() && shield->getType() == ESM::Armor::sRecordId
                        && !getSheathedShieldMesh(*shield).empty())
                        return false;
                }
            }
        }

        return !(MWMechanics::getWeaponType(weaptype)->mFlags & ESM::WeaponType::TwoHanded);
    }

    void NpcAnimation::showCarriedLeft(bool show)
    {
        mShowCarriedLeft = show;
        const MWWorld::InventoryStore& inv = mPtr.getClass().getInventoryStore(mPtr);
        MWWorld::ConstContainerStoreIterator iter = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedLeft);
        if (show && iter != inv.end())
        {
            osg::Vec4f glowColor = iter->getClass().getEnchantmentColor(*iter);
            VFS::Path::Normalized mesh = iter->getClass().getCorrectedModel(*iter);
            // For shields we must try to use the body part model
            if (iter->getType() == ESM::Armor::sRecordId)
            {
                mesh = getShieldMesh(*iter, !mNpc->isMale());
            }
            if (mesh.empty()
                || addOrReplaceIndividualPart(ESM::PRT_Shield, MWWorld::InventoryStore::Slot_CarriedLeft, 1, mesh,
                    !iter->getClass().getEnchantment(*iter).empty(), &glowColor,
                    iter->getType() == ESM::Light::sRecordId))
            {
                if (mesh.empty())
                    reserveIndividualPart(ESM::PRT_Shield, MWWorld::InventoryStore::Slot_CarriedLeft, 1);
                if (iter->getType() == ESM::Light::sRecordId && mObjectParts[ESM::PRT_Shield])
                    addExtraLight(mObjectParts[ESM::PRT_Shield]->getNode()->asGroup(),
                        SceneUtil::LightCommon(*iter->get<ESM::Light>()->mBase));
            }
        }
        else
            removeIndividualPart(ESM::PRT_Shield);

        updateHolsteredShield(mShowCarriedLeft);
    }

    void NpcAnimation::attachArrow()
    {
        WeaponAnimation::attachArrow(mPtr);

        const MWWorld::InventoryStore& inv = mPtr.getClass().getInventoryStore(mPtr);
        MWWorld::ConstContainerStoreIterator ammo = inv.getSlot(MWWorld::InventoryStore::Slot_Ammunition);
        if (ammo != inv.end() && !ammo->getClass().getEnchantment(*ammo).empty())
        {
            osg::Group* bone = getArrowBone();
            if (bone != nullptr && bone->getNumChildren())
                SceneUtil::addEnchantedGlow(
                    bone->getChild(0), mResourceSystem, ammo->getClass().getEnchantmentColor(*ammo));
        }

        updateQuiver();
    }

    void NpcAnimation::detachArrow()
    {
        WeaponAnimation::detachArrow(mPtr);
        updateQuiver();
    }

    void NpcAnimation::releaseArrow(float attackStrength)
    {
        WeaponAnimation::releaseArrow(mPtr, attackStrength);
        updateQuiver();
    }

    osg::Group* NpcAnimation::getArrowBone()
    {
        const PartHolder* const part = mObjectParts[ESM::PRT_Weapon].get();
        if (part == nullptr)
            return nullptr;

        const MWWorld::InventoryStore& inv = mPtr.getClass().getInventoryStore(mPtr);
        MWWorld::ConstContainerStoreIterator weapon = inv.getSlot(MWWorld::InventoryStore::Slot_CarriedRight);
        if (weapon == inv.end() || weapon->getType() != ESM::Weapon::sRecordId)
            return nullptr;

        int type = weapon->get<ESM::Weapon>()->mBase->mData.mType;
        int ammoType = MWMechanics::getWeaponType(type)->mAmmoType;
        if (ammoType == ESM::Weapon::None)
            return nullptr;

        // Try to find and attachment bone in actor's skeleton, otherwise fall back to the ArrowBone in weapon's mesh
        osg::Group* bone = getBoneByName(MWMechanics::getWeaponType(ammoType)->mAttachBone);
        if (bone == nullptr)
        {
            SceneUtil::FindByNameVisitor findVisitor("ArrowBone");
            part->getNode()->accept(findVisitor);
            bone = findVisitor.mFoundNode;
        }
        return bone;
    }

    osg::Node* NpcAnimation::getWeaponNode()
    {
        const PartHolder* const part = mObjectParts[ESM::PRT_Weapon].get();
        if (part == nullptr)
            return nullptr;
        return part->getNode();
    }

    Resource::ResourceSystem* NpcAnimation::getResourceSystem()
    {
        return mResourceSystem;
    }

    void NpcAnimation::enableHeadAnimation(bool enable)
    {
        mHeadAnimationTime->setEnabled(enable);
    }

    void NpcAnimation::setWeaponGroup(const std::string& group, bool relativeDuration)
    {
        mWeaponAnimationTime->setGroup(group, relativeDuration);
    }

    void NpcAnimation::equipmentChanged()
    {
        if (Settings::game().mShieldSheathing)
        {
            int weaptype = ESM::Weapon::None;
            MWMechanics::getActiveWeapon(mPtr, &weaptype);
            showCarriedLeft(updateCarriedLeftVisible(weaptype));
        }

        updateParts();
    }

    void NpcAnimation::setVampire(bool vampire)
    {
        if (mNpcType == Type_Werewolf) // we can't have werewolf vampires, can we
            return;
        if ((mNpcType == Type_Vampire) != vampire)
        {
            if (mPtr == MWMechanics::getPlayer())
                MWBase::Environment::get().getWorld()->reattachPlayerCamera();
            else
                rebuild();
        }
    }

    void NpcAnimation::setFirstPersonOffset(const osg::Vec3f& offset)
    {
        mFirstPersonOffset = offset;
    }

    void NpcAnimation::updatePtr(const MWWorld::Ptr& updated)
    {
        Animation::updatePtr(updated);
        mHeadAnimationTime->updatePtr(updated);
    }

    // Remember body parts so we only have to search through the store once for each race/gender/viewmode combination
    typedef std::map<std::pair<ESM::RefId, int>, std::vector<const ESM::BodyPart*>> RaceMapping;
    static RaceMapping sRaceMapping;

    const std::vector<const ESM::BodyPart*>& NpcAnimation::getBodyParts(
        const ESM::RefId& race, bool female, bool firstPerson, bool werewolf)
    {
        constexpr int flagFirstPerson = 1 << 1;
        constexpr int flagFemale = 1 << 0;

        int flags = (werewolf ? -1 : 0);
        if (female)
            flags |= flagFemale;
        if (firstPerson)
            flags |= flagFirstPerson;

        RaceMapping::iterator found = sRaceMapping.find(std::make_pair(race, flags));
        if (found != sRaceMapping.end())
            return found->second;
        else
        {
            std::vector<const ESM::BodyPart*>& parts = sRaceMapping[std::make_pair(race, flags)];

            typedef std::multimap<ESM::BodyPart::MeshPart, ESM::PartReferenceType> BodyPartMapType;
            static const BodyPartMapType sBodyPartMap = { { ESM::BodyPart::MP_Neck, ESM::PRT_Neck },
                { ESM::BodyPart::MP_Chest, ESM::PRT_Cuirass }, { ESM::BodyPart::MP_Groin, ESM::PRT_Groin },
                { ESM::BodyPart::MP_Hand, ESM::PRT_RHand }, { ESM::BodyPart::MP_Hand, ESM::PRT_LHand },
                { ESM::BodyPart::MP_Wrist, ESM::PRT_RWrist }, { ESM::BodyPart::MP_Wrist, ESM::PRT_LWrist },
                { ESM::BodyPart::MP_Forearm, ESM::PRT_RForearm }, { ESM::BodyPart::MP_Forearm, ESM::PRT_LForearm },
                { ESM::BodyPart::MP_Upperarm, ESM::PRT_RUpperarm }, { ESM::BodyPart::MP_Upperarm, ESM::PRT_LUpperarm },
                { ESM::BodyPart::MP_Foot, ESM::PRT_RFoot }, { ESM::BodyPart::MP_Foot, ESM::PRT_LFoot },
                { ESM::BodyPart::MP_Ankle, ESM::PRT_RAnkle }, { ESM::BodyPart::MP_Ankle, ESM::PRT_LAnkle },
                { ESM::BodyPart::MP_Knee, ESM::PRT_RKnee }, { ESM::BodyPart::MP_Knee, ESM::PRT_LKnee },
                { ESM::BodyPart::MP_Upperleg, ESM::PRT_RLeg }, { ESM::BodyPart::MP_Upperleg, ESM::PRT_LLeg },
                { ESM::BodyPart::MP_Tail, ESM::PRT_Tail } };

            parts.resize(ESM::PRT_Count, nullptr);

            if (werewolf)
                return parts;

            const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();

            for (const ESM::BodyPart& bodypart : store.get<ESM::BodyPart>())
            {
                if (bodypart.mData.mFlags & ESM::BodyPart::BPF_NotPlayable)
                    continue;
                if (bodypart.mData.mType != ESM::BodyPart::MT_Skin)
                    continue;

                if (!(bodypart.mRace == race))
                    continue;

                const bool partFirstPerson = ESM::isFirstPersonBodyPart(bodypart);

                bool isHand = bodypart.mData.mPart == ESM::BodyPart::MP_Hand
                    || bodypart.mData.mPart == ESM::BodyPart::MP_Wrist
                    || bodypart.mData.mPart == ESM::BodyPart::MP_Forearm
                    || bodypart.mData.mPart == ESM::BodyPart::MP_Upperarm;

                bool isSameGender = isFemalePart(&bodypart) == female;

                /* A fallback for the arms if 1st person is missing:
                 1. Try to use 3d person skin for same gender
                 2. Try to use 1st person skin for male, if female == true
                 3. Try to use 3d person skin for male, if female == true

                 A fallback in another cases: allow to use male bodyparts, if female == true
                */
                if (firstPerson && isHand && !partFirstPerson)
                {
                    // Allow 3rd person skins as a fallback for the arms if 1st person is missing
                    BodyPartMapType::const_iterator bIt
                        = sBodyPartMap.lower_bound(BodyPartMapType::key_type(bodypart.mData.mPart));
                    while (bIt != sBodyPartMap.end() && bIt->first == bodypart.mData.mPart)
                    {
                        // If we have no fallback bodypart now and bodypart is for same gender (1)
                        if (!parts[bIt->second] && isSameGender)
                            parts[bIt->second] = &bodypart;

                        // If we have fallback bodypart for other gender and found fallback for current gender (1)
                        else if (isSameGender && isFemalePart(parts[bIt->second]) != female)
                            parts[bIt->second] = &bodypart;

                        // If we have no fallback bodypart and searching for female bodyparts (3)
                        else if (!parts[bIt->second] && female)
                            parts[bIt->second] = &bodypart;

                        ++bIt;
                    }

                    continue;
                }

                // Don't allow to use podyparts for a different view
                if (partFirstPerson != firstPerson)
                    continue;

                if (female && !isFemalePart(&bodypart))
                {
                    // Allow male parts as fallback for females if female parts are missing
                    BodyPartMapType::const_iterator bIt
                        = sBodyPartMap.lower_bound(BodyPartMapType::key_type(bodypart.mData.mPart));
                    while (bIt != sBodyPartMap.end() && bIt->first == bodypart.mData.mPart)
                    {
                        // If we have no fallback bodypart now
                        if (!parts[bIt->second])
                            parts[bIt->second] = &bodypart;

                        // If we have 3d person fallback bodypart for hand and 1st person fallback found (2)
                        else if (isHand && !ESM::isFirstPersonBodyPart(*parts[bIt->second]) && partFirstPerson)
                            parts[bIt->second] = &bodypart;

                        ++bIt;
                    }

                    continue;
                }

                // Don't allow to use podyparts for another gender
                if (female != isFemalePart(&bodypart))
                    continue;

                // Use properly found bodypart, replacing fallbacks
                BodyPartMapType::const_iterator bIt
                    = sBodyPartMap.lower_bound(BodyPartMapType::key_type(bodypart.mData.mPart));
                while (bIt != sBodyPartMap.end() && bIt->first == bodypart.mData.mPart)
                {
                    parts[bIt->second] = &bodypart;
                    ++bIt;
                }
            }
            return parts;
        }
    }

    void NpcAnimation::setAccurateAiming(bool enabled)
    {
        mAccurateAiming = enabled;
    }

    bool NpcAnimation::isArrowAttached() const
    {
        return mAmmunition != nullptr;
    }

    namespace
    {
        osg::Matrixf jediwindWorldMatrix(const osg::Node& node)
        {
            const osg::MatrixList matrices = node.getWorldMatrices();
            return matrices.empty() ? osg::Matrixf() : osg::Matrixf(matrices.front());
        }

    }

    unsigned NpcAnimation::jediwindSeveredLimbs() const
    {
        if (mViewMode != VM_Normal || mPtr.isEmpty())
            return 0;
        return mPtr.getClass().getCreatureStats(mPtr).getJediwindCombat().mSeveredLimbs;
    }

    osg::ref_ptr<osg::MatrixTransform> NpcAnimation::makeJediwindStump(
        ::Jediwind::Effects::GoreLimb limb, bool hot, osg::Vec3f* joint, osg::Vec3f* out)
    {
        const ::Jediwind::Effects::GoreLimbInfo& info = ::Jediwind::Effects::goreLimbInfo(limb);
        const NodeMap& nodes = getNodeMap();
        const auto root = nodes.find(info.mRootBone);
        if (info.mRootBone.empty() || root == nodes.end())
            return nullptr;
        osg::MatrixTransform* bone = root->second.get();
        const osg::Matrixf rootWorld = jediwindWorldMatrix(*bone);
        osg::Vec3f at = osg::Vec3f() * rootWorld;
        const auto near = info.mNearBone.empty() ? nodes.end() : nodes.find(info.mNearBone);
        const osg::Vec3f nearAt
            = near != nodes.end() ? osg::Vec3f() * jediwindWorldMatrix(*near->second) : at;
        // Out of the body: along the limb toward its end, or for the head on
        // from the neck.
        osg::Vec3f direction;
        if (!info.mFarBone.empty())
        {
            const auto far = nodes.find(info.mFarBone);
            if (far != nodes.end())
                direction = osg::Vec3f() * jediwindWorldMatrix(*far->second) - at;
        }
        if (direction.length2() < 1e-4f)
            direction = at - nearAt;
        if (direction.normalize() < 1e-3f)
            direction = osg::Vec3f(0.f, 0.f, 1.f);

        // A cut short of the root bone (the head's, low on the neck) is carried by
        // the near bone, so the end stays on what is left of the body.
        if (info.mCutAlong < 1.f && near != nodes.end())
        {
            at = nearAt + (at - nearAt) * info.mCutAlong;
            bone = near->second.get();
        }
        const osg::Matrixf boneWorld = bone == root->second.get() ? rootWorld : jediwindWorldMatrix(*bone);

        osg::ref_ptr<osg::MatrixTransform> place = new osg::MatrixTransform(
            ::Jediwind::Effects::goreCapFrame(at, direction) * osg::Matrixf::inverse(boneWorld));
        place->setName("Jediwind Gore Stump");
        place->setNodeMask(Mask_Effect);
        place->addChild(::Jediwind::Effects::makeGoreCap(info.mStumpRadius, 6.f, !hot, ++mJediwindStumpSeed));
        // Built in code, so it has not been through the scene manager's shader pass.
        mResourceSystem->getSceneManager()->recreateShaders(place);
        bone->addChild(place);
        if (joint != nullptr)
            *joint = at;
        if (out != nullptr)
            *out = direction;
        return place;
    }

    void NpcAnimation::applyJediwindSevered()
    {
        const unsigned limbs = jediwindSeveredLimbs();
        if (limbs == 0)
            return;
        const unsigned parts = ::Jediwind::Effects::goreSeveredParts(limbs);
        for (int type = 0; type < ESM::PRT_Count; ++type)
            if ((parts & (1u << type)) != 0 && mObjectParts[type] != nullptr)
                mObjectParts[type]->getNode()->setNodeMask(0);

        // A rebuilt skeleton has new bones: ends left on the old ones go.
        const NodeMap& nodes = getNodeMap();
        std::erase_if(mJediwindStumps, [&](const auto& stump) {
            if (stump.second->getNumParents() == 0)
                return true;
            for (int i = 1; i < static_cast<int>(::Jediwind::Effects::GoreLimb::Count); ++i)
            {
                const auto limb = static_cast<::Jediwind::Effects::GoreLimb>(i);
                if (::Jediwind::Effects::goreLimbBit(limb) != stump.first)
                    continue;
                // On the root bone, or the near bone for a cut short of the joint.
                const ::Jediwind::Effects::GoreLimbInfo& info = ::Jediwind::Effects::goreLimbInfo(limb);
                for (std::string_view name : { info.mRootBone, info.mNearBone })
                {
                    const auto bone = name.empty() ? nodes.end() : nodes.find(name);
                    if (bone != nodes.end() && stump.second->getParent(0) == bone->second.get())
                        return false;
                }
            }
            stump.second->getParent(0)->removeChild(stump.second);
            return true;
        });
        for (int i = 1; i < static_cast<int>(::Jediwind::Effects::GoreLimb::Count); ++i)
        {
            const auto limb = static_cast<::Jediwind::Effects::GoreLimb>(i);
            const unsigned bit = ::Jediwind::Effects::goreLimbBit(limb);
            if ((limbs & bit) == 0)
                continue;
            if (std::any_of(mJediwindStumps.begin(), mJediwindStumps.end(),
                    [bit](const auto& stump) { return stump.first == bit; }))
                continue;
            if (osg::ref_ptr<osg::MatrixTransform> stump = makeJediwindStump(limb, false))
                mJediwindStumps.emplace_back(bit, stump);
        }
    }

    ::Jediwind::Effects::CutSurface NpcAnimation::getJediwindCutSurface(const osg::NodePath& path) const
    {
        const int slot = getSlot(path);
        if (slot < 0) // the body itself
            return Animation::getJediwindCutSurface(path);
        const MWWorld::InventoryStore& inventory = mPtr.getClass().getInventoryStore(mPtr);
        const MWWorld::ConstContainerStoreIterator worn = inventory.getSlot(slot);
        return worn != inventory.end() && worn->getType() == ESM::Armor::sRecordId
            ? ::Jediwind::Effects::CutSurface::Armor
            : ::Jediwind::Effects::CutSurface::Cloth;
    }

    ::Jediwind::Effects::GoreLimb NpcAnimation::pickJediwindGoreLimb(const osg::Vec3f& contact) const
    {
        using ::Jediwind::Effects::GoreLimb;
        if (mViewMode != VM_Normal)
            return GoreLimb::None;
        const unsigned severed = jediwindSeveredLimbs();
        const NodeMap& nodes = getNodeMap();
        std::vector<::Jediwind::Effects::GoreLimbSegment> limbs;
        for (int i = 1; i < static_cast<int>(GoreLimb::Count); ++i)
        {
            const auto limb = static_cast<GoreLimb>(i);
            if ((severed & ::Jediwind::Effects::goreLimbBit(limb)) != 0)
                continue;
            const ::Jediwind::Effects::GoreLimbInfo& info = ::Jediwind::Effects::goreLimbInfo(limb);
            // Something of it must be there to take off.
            bool shown = false;
            for (int type = 0; type < ESM::PRT_Count && !shown; ++type)
                shown = (info.mParts & (1u << type)) != 0 && mObjectParts[type] != nullptr
                    && mObjectParts[type]->getNode()->getNodeMask() != 0;
            const auto root = nodes.find(info.mRootBone);
            if (!shown || root == nodes.end())
                continue;
            ::Jediwind::Effects::GoreLimbSegment segment;
            segment.mLimb = limb;
            segment.mFrom = osg::Vec3f() * jediwindWorldMatrix(*root->second);
            const auto far = info.mFarBone.empty() ? nodes.end() : nodes.find(info.mFarBone);
            const auto near = info.mNearBone.empty() ? nodes.end() : nodes.find(info.mNearBone);
            if (far != nodes.end())
                segment.mTo = osg::Vec3f() * jediwindWorldMatrix(*far->second);
            else if (near != nodes.end())
            {
                // The head: from the top of the neck on up past the crown.
                osg::Vec3f up = segment.mFrom - osg::Vec3f() * jediwindWorldMatrix(*near->second);
                if (up.normalize() < 1e-3f)
                    up = osg::Vec3f(0.f, 0.f, 1.f);
                segment.mTo = segment.mFrom + up * 20.f;
            }
            else
                continue;
            limbs.push_back(segment);
        }
        // Close enough to the bone that the blade went through the limb.
        return ::Jediwind::Effects::nearestGoreLimb(contact, limbs, 14.f);
    }

    std::optional<Animation::JediwindSeveredLimb> NpcAnimation::severJediwindLimb(::Jediwind::Effects::GoreLimb limb)
    {
        if (limb == ::Jediwind::Effects::GoreLimb::None || mViewMode != VM_Normal || mPtr == MWMechanics::getPlayer())
            return std::nullopt;
        const unsigned bit = ::Jediwind::Effects::goreLimbBit(limb);
        if ((jediwindSeveredLimbs() & bit) != 0)
            return std::nullopt;
        const ::Jediwind::Effects::GoreLimbInfo& info = ::Jediwind::Effects::goreLimbInfo(limb);

        // The limb as it is drawn now: each of its parts copied where it is.
        osg::ref_ptr<osg::Group> piece = new osg::Group;
        piece->setName("Severed Limb");
        std::vector<osg::Node*> taken;
        for (int type = 0; type < ESM::PRT_Count; ++type)
        {
            if ((info.mParts & (1u << type)) == 0 || mObjectParts[type] == nullptr)
                continue;
            osg::Node* node = mObjectParts[type]->getNode();
            if (node == nullptr || node->getNodeMask() == 0 || node->getNumParents() == 0)
                continue;
            osg::NodePathList paths = node->getParentalNodePaths();
            if (paths.empty())
                continue;
            osg::NodePath path = paths.front();
            if (!path.empty() && path.back() == node)
                path.pop_back();
            osg::ref_ptr<osg::MatrixTransform> place = new osg::MatrixTransform(osg::computeLocalToWorld(path));
            place->addChild(static_cast<osg::Node*>(node->clone(osg::CopyOp::DEEP_COPY_NODES)));
            freezeJediwindCopy(*place);
            piece->addChild(place);
            taken.push_back(node);
        }
        if (taken.empty())
            return std::nullopt;

        JediwindSeveredLimb result;
        result.mStump = makeJediwindStump(limb, true, &result.mJoint, &result.mOut);
        if (result.mStump == nullptr)
            return std::nullopt;
        for (osg::Node* node : taken)
            node->setNodeMask(0);
        // Wounds on the limb go with it: those on its bones, and for a cut short of
        // the joint (the head's) those on the bone it was cut along.
        const NodeMap& nodes = getNodeMap();
        const auto limbBone = nodes.find(info.mRootBone);
        const auto nearBone = info.mCutAlong < 1.f ? nodes.find(info.mNearBone) : nodes.end();
        const auto onLimb = [&](const osg::Node& bone) {
            if (nearBone != nodes.end() && &bone == nearBone->second.get())
                return true;
            for (const osg::Node* at = &bone; at != nullptr; at = at->getNumParents() > 0 ? at->getParent(0) : nullptr)
                if (limbBone != nodes.end() && at == limbBone->second.get())
                    return true;
            return false;
        };
        for (const osg::ref_ptr<osg::Node>& wound : takeJediwindWounds(onLimb))
            piece->addChild(wound);
        mJediwindStumps.emplace_back(bit, static_cast<osg::MatrixTransform*>(result.mStump.get()));
        result.mPiece = piece;
        result.mCapRadius = info.mStumpRadius;
        return result;
    }

}
