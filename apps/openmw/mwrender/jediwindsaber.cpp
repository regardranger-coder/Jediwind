#include "jediwindsaber.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/saber/sabermodel.hpp>
#include <components/resource/scenemanager.hpp>
#include <components/sceneutil/lightmanager.hpp>
#include <components/sceneutil/lightutil.hpp>
#include <components/settings/values.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwworld/cellref.hpp"

#include "vismask.hpp"

#include <osg/Transform>

#include <algorithm>

namespace MWRender
{
    namespace
    {
        std::string describe(const MWWorld::Ptr& actor)
        {
            return actor.isEmpty() ? std::string("?") : actor.getCellRef().getRefId().toDebugString();
        }

        /// How far a blade lights, in world units, and how strongly.
        constexpr float sLightRadius = 230.f;
        constexpr float sLightStrength = 0.9f;

        /// Keeps a blade's light in step with how far the blade is out.
        class SaberLightCallback : public SceneUtil::NodeCallback<SaberLightCallback, SceneUtil::LightSource*>
        {
        public:
            explicit SaberLightCallback(const osg::Vec4f& colour)
                : mColour(colour)
            {
            }

            void operator()(SceneUtil::LightSource* node, osg::NodeVisitor* nv)
            {
                osg::Light* light = node->getLight(nv->getTraversalNumber());
                osg::Vec4f colour = mColour * (mExtent * sLightStrength);
                colour.a() = 1.f;
                light->setDiffuse(colour);
                light->setSpecular(colour);
                traverse(node, nv);
            }

            osg::Vec4f mColour;
            float mExtent = 0.f;
        };

        void play(const MWWorld::Ptr& actor, const std::string& file, MWSound::PlayMode mode)
        {
            if (file.empty())
                return;
            const bool playing = MWBase::Environment::get().getSoundManager()->playSound3D(
                                     actor, VFS::Path::Normalized(file), 1.f, 1.f, MWSound::Type::Sfx, mode)
                != nullptr;
            Log(Debug::Verbose) << "Jediwind: saber of " << describe(actor) << (playing ? " plays " : " could not play ")
                                << file;
        }
    }

    void JediwindSaber::attach(osg::Node& weapon, std::string_view model, const MWWorld::Ptr& actor,
        Resource::SceneManager& sceneManager,
        const VFS::Manager& vfs, bool soundsEnabled)
    {
        mBlades.clear();
        mBladeLengths.clear();
        mBladeColors.clear();
        mFlares.clear();
        mSparks.clear();
        const bool reattached = mDetached;
        mDetached = false;
        mActor = actor;
        mSoundsEnabled = soundsEnabled;
        const auto name = Jediwind::Saber::parseSaberModelPath(model);
        if (name)
            for (osg::MatrixTransform* blade : Jediwind::Saber::findBlades(weapon))
            {
                // Blades are hidden while the scene manager shades a new model,
                // so they get their shaders here, once visible.
                // The flare and spark too (hidden again below until an ignition shows them).
                osg::MatrixTransform* flare
                    = Jediwind::Saber::findBladeChild(*blade, Jediwind::Saber::sBladeFlareNodeName);
                osg::MatrixTransform* spark
                    = Jediwind::Saber::findBladeChild(*blade, Jediwind::Saber::sBladeSparkNodeName);
                for (osg::Node* node : { static_cast<osg::Node*>(blade), static_cast<osg::Node*>(flare),
                         static_cast<osg::Node*>(spark) })
                    if (node != nullptr)
                        node->setNodeMask(~0u);
                sceneManager.recreateShaders(blade);
                mBlades.emplace_back(blade);
                mBladeLengths.push_back(Jediwind::Saber::findBladeLength(*blade));
                mBladeColors.push_back(Jediwind::Saber::findBladeColor(*blade));
                mFlares.emplace_back(flare);
                mSparks.emplace_back(spark);
            }
        if (mBlades.empty())
        {
            extinguish(); // not a saber; if one was lit, it was just replaced
            return;
        }
        mLight = nullptr;
        if (osg::ref_ptr<osg::MatrixTransform> blade;
            mSoundsEnabled && Settings::jediwind().mSaberLight && mBlades.front().lock(blade))
        {
            // One light a saber, half way up the (first) blade; a staff's other blade is near enough.
            osg::ref_ptr<osg::Light> light(new osg::Light);
            light->setDiffuse(osg::Vec4f(0.f, 0.f, 0.f, 1.f));
            light->setSpecular(osg::Vec4f(0.f, 0.f, 0.f, 1.f));
            light->setAmbient(osg::Vec4f(0.f, 0.f, 0.f, 1.f));
            SceneUtil::configureLight(light, sLightRadius, true);
            osg::ref_ptr<SceneUtil::LightSource> source = new SceneUtil::LightSource;
            source->setNodeMask(Mask_Lighting);
            source->setRadius(sLightRadius);
            source->setLight(light);
            mLight = new SaberLightCallback(mBladeColors.front());
            source->addUpdateCallback(mLight);
            osg::ref_ptr<osg::MatrixTransform> middle = new osg::MatrixTransform;
            middle->setMatrix(osg::Matrixf::translate(0.f, 0.f, mBladeLengths.front() * 0.5f));
            middle->addChild(source);
            blade->addChild(middle);
        }

        const auto definition = Jediwind::Saber::findSaberDefinition(vfs, name->mSaber);
        const Jediwind::Saber::SaberSounds sounds
            = definition ? Jediwind::Saber::findSaberSounds(vfs, *definition) : Jediwind::Saber::SaberSounds{};
        if (!mSoundsEnabled)
        {
            mSounds = sounds;
            setExtent(1.f);
            setEffects(0.f, 0.f);
            return;
        }
        setEffects(0.f, 0.f);
        mRetracting = false;
        if (mSecondary)
        {
            // No hum of its own. Rebuilt while lit (re-attached within the frame): no second ignition.
            mSounds = sounds;
            mSounds.mLoop.clear();
            if (reattached && mLit && mExtent >= 1.f)
            {
                setExtent(1.f);
                return;
            }
            setExtent(0.f);
            if (mLit)
                ignite();
            return;
        }

        const auto soundManager = MWBase::Environment::get().getSoundManager();
        if (!mHumming.empty() && mHumming != sounds.mLoop)
            soundManager->stopSound3D(mActor, VFS::Path::Normalized(mHumming));
        mSounds = sounds;
        // Already humming (the part or the whole animation was rebuilt while
        // the saber was lit, e.g. a camera switch): no second ignition.
        if (!mSounds.mLoop.empty() && soundManager->getSoundPlaying(mActor, VFS::Path::Normalized(mSounds.mLoop)))
        {
            mHumming = mSounds.mLoop;
            setExtent(1.f);
            return;
        }
        setExtent(0.f);
        if (mLit)
            ignite();
    }

    void JediwindSaber::ignite()
    {
        mRetracting = false;
        mIgnitionElapsed = 0.f;
        mFlareElapsed = 0.f;
        if (mBlades.empty() || !mSoundsEnabled)
            return;
        Log(Debug::Verbose) << "Jediwind: saber of " << describe(mActor) << " ignites (" << mBlades.size() << " blades)";
        play(mActor, mSounds.mOn, MWSound::PlayMode::Normal);
        if (mSecondary)
            return;
        play(mActor, mSounds.mLoop, MWSound::PlayMode::Loop);
        mHumming = mSounds.mLoop;
    }

    void JediwindSaber::retract()
    {
        if (mBlades.empty() || mExtent <= 0.f)
            return;
        mRetracting = true;
        mRetractElapsed = 0.f;
        mFlareElapsed = -1.f;
        if (mSoundsEnabled && sounding() && !mActor.isEmpty())
        {
            Log(Debug::Verbose) << "Jediwind: saber of " << describe(mActor) << " retracts";
            if (!mHumming.empty())
                MWBase::Environment::get().getSoundManager()->stopSound3D(mActor, VFS::Path::Normalized(mHumming));
            play(mActor, mSounds.mOff, MWSound::PlayMode::Normal);
        }
        mHumming.clear();
    }

    void JediwindSaber::setLit(bool lit)
    {
        if (lit == mLit)
            return;
        mLit = lit;
        if (mBlades.empty())
            return; // applies when a saber is next attached
        if (lit)
            ignite();
        else
            retract();
    }

    void JediwindSaber::extinguish()
    {
        if (mSoundsEnabled && sounding() && !mActor.isEmpty())
        {
            Log(Debug::Verbose) << "Jediwind: saber of " << describe(mActor) << " goes out";
            if (!mHumming.empty())
                MWBase::Environment::get().getSoundManager()->stopSound3D(mActor, VFS::Path::Normalized(mHumming));
            play(mActor, mSounds.mOff, MWSound::PlayMode::Normal);
        }
        mHumming.clear();
        mBlades.clear();
        mBladeLengths.clear();
        mBladeColors.clear();
        mFlares.clear();
        mSparks.clear();
        mDetached = false;
        mRetracting = false;
        mFlareElapsed = -1.f;
        mExtent = 0.f;
    }

    std::vector<Jediwind::Saber::LitBlade> JediwindSaber::getLitBlades() const
    {
        std::vector<Jediwind::Saber::LitBlade> result;
        if (!mSoundsEnabled || mDetached || mExtent <= 0.f)
            return result;
        for (std::size_t i = 0; i < mBlades.size(); ++i)
        {
            osg::ref_ptr<osg::MatrixTransform> blade;
            if (!mBlades[i].lock(blade) || blade->getNodeMask() == 0 || blade->getNumChildren() == 0
                || blade->getChild(0)->getNodeMask() == 0 || mBladeLengths[i] <= 0.f)
                continue;
            // The extent node scales the blade's length: its frame puts the tip at the core's full length.
            osg::Node* reach = blade->getChild(0);
            const osg::NodePathList paths = reach->getParentalNodePaths();
            if (paths.empty())
                continue;
            // A hilt hidden because its hand was cut off takes its blade along, though that still has to go out.
            if (std::any_of(paths[0].begin(), paths[0].end(),
                    [](const osg::Node* node) { return node->getNodeMask() == 0; }))
                continue;
            const osg::Matrix world = osg::computeLocalToWorld(paths[0]);
            result.push_back({ osg::Vec3f(0, 0, 0) * world, osg::Vec3f(0, 0, mBladeLengths[i]) * world,
                mBladeColors[i] });
        }
        return result;
    }

    void JediwindSaber::detach()
    {
        mBlades.clear();
        mBladeLengths.clear();
        mBladeColors.clear();
        mFlares.clear();
        mSparks.clear();
        mDetached = true;
    }

    void JediwindSaber::update(float duration)
    {
        if (mDetached)
        {
            // Removed and not attached again before the next frame: unequipped.
            extinguish();
            return;
        }
        if (mBlades.empty())
            return;
        if (mRetracting)
        {
            // Drawn back in: slow to start, then snapping into the hilt; the emitter
            // flares as the blade disappears.
            mRetractElapsed += duration;
            const float t = std::min(1.f, mRetractElapsed / sRetractionTime);
            setExtent(std::max(0.f, 1.f - t * t * t));
            if (t >= 1.f)
            {
                mRetracting = false;
                mFlareElapsed = 0.f;
            }
            setEffects(t > 0.6f ? (t - 0.6f) / 0.4f : 0.f, t < 1.f ? 0.6f : 0.f);
            if (mFlareElapsed < 0.f)
                return;
        }
        if (mFlareElapsed >= 0.f)
        {
            // The flare: a burst at the emitter that fades out over sFlareTime.
            mFlareElapsed += duration;
            const float f = std::max(0.f, 1.f - mFlareElapsed / sFlareTime);
            if (!mLit)
            {
                // The retraction's closing flash: a quick bright fade.
                setEffects(f * f * (mFlareElapsed < 0.04f ? 1.3f : 1.f), 0.f);
                if (f <= 0.f)
                    mFlareElapsed = -1.f;
                return;
            }
        }
        if (!mLit || mExtent >= 1.f)
        {
            if (mFlareElapsed >= 0.f)
            {
                const float f = std::max(0.f, 1.f - mFlareElapsed / sFlareTime);
                setEffects(f * f, 0.f);
                if (f <= 0.f)
                    mFlareElapsed = -1.f;
            }
            return;
        }
        // Ignition: the blade shoots out and settles with a small overshoot past
        // full length; a spark rides the tip; the emitter flares bright at once.
        mIgnitionElapsed += duration;
        const float t = std::min(1.f, mIgnitionElapsed / sIgnitionTime);
        constexpr float overshoot = 1.4f;
        const float s = t - 1.f;
        const float extent = t >= 1.f ? 1.f : 1.f + (overshoot + 1.f) * s * s * s + overshoot * s * s;
        setExtent(std::max(0.f, extent));
        const float flare = std::max(0.f, 1.f - mFlareElapsed / sFlareTime);
        setEffects(std::min(1.f, mFlareElapsed / 0.03f) * flare, t < 1.f ? 1.f - t * 0.5f : 0.f);
        if (t >= 1.f)
            Log(Debug::Verbose) << "Jediwind: saber of " << describe(mActor) << " fully extended after "
                                << mIgnitionElapsed << " s";
    }

    void JediwindSaber::setEffects(float flare, float spark)
    {
        for (std::size_t i = 0; i < mBlades.size(); ++i)
        {
            osg::ref_ptr<osg::MatrixTransform> node;
            if (i < mFlares.size() && mFlares[i].lock(node))
            {
                node->setNodeMask(flare > 0.f ? ~0u : 0u);
                node->setMatrix(osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * std::max(0.001f, flare)));
            }
            if (i < mSparks.size() && mSparks[i].lock(node))
            {
                const float length = i < mBladeLengths.size() ? mBladeLengths[i] : 0.f;
                node->setNodeMask(spark > 0.f && mExtent > 0.02f ? ~0u : 0u);
                node->setMatrix(osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * std::max(0.001f, spark))
                    * osg::Matrixf::translate(0.f, 0.f, length * std::min(mExtent, 1.f)));
            }
        }
    }

    void JediwindSaber::setExtent(float extent)
    {
        mExtent = extent;
        if (mLight != nullptr)
            static_cast<SaberLightCallback*>(mLight.get())->mExtent = std::clamp(extent, 0.f, 1.f);
        // A zero scale would make the blade's normals degenerate: hide it instead.
        const float scale = std::max(extent, 0.001f);
        for (const auto& observed : mBlades)
        {
            osg::ref_ptr<osg::MatrixTransform> blade;
            if (!observed.lock(blade) || blade->getNumChildren() == 0)
                continue;
            // The blade node stays shown (its flare and spark live under it); the extent hides.
            blade->setNodeMask(~0u);
            if (auto* reach = dynamic_cast<osg::MatrixTransform*>(blade->getChild(0)))
            {
                reach->setNodeMask(extent > 0.f ? ~0u : 0u);
                reach->setMatrix(osg::Matrixf::scale(1.f, 1.f, scale));
            }
        }
    }
}
