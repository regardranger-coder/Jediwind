#include "jediwindsaber.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/saber/sabermodel.hpp>
#include <components/resource/scenemanager.hpp>
#include <components/vfs/pathutil.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/soundmanager.hpp"
#include "../mwworld/cellref.hpp"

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
        mDetached = false;
        mActor = actor;
        mSoundsEnabled = soundsEnabled;
        const auto name = Jediwind::Saber::parseSaberModelPath(model);
        if (name)
            for (osg::MatrixTransform* blade : Jediwind::Saber::findBlades(weapon))
            {
                // Blades are hidden while the scene manager shades a new model,
                // so they get their shaders here, once visible.
                blade->setNodeMask(~0u);
                sceneManager.recreateShaders(blade);
                mBlades.emplace_back(blade);
                mBladeLengths.push_back(Jediwind::Saber::findBladeLength(*blade));
                mBladeColors.push_back(Jediwind::Saber::findBladeColor(*blade));
            }
        if (mBlades.empty())
        {
            extinguish(); // not a saber; if one was lit, it was just replaced
            return;
        }

        const auto definition = Jediwind::Saber::findSaberDefinition(vfs, name->mSaber);
        const Jediwind::Saber::SaberSounds sounds
            = definition ? Jediwind::Saber::findSaberSounds(vfs, *definition) : Jediwind::Saber::SaberSounds{};
        if (!mSoundsEnabled)
        {
            mSounds = sounds;
            setExtent(1.f);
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
        mIgnitionElapsed = 0.f;
        Log(Debug::Verbose) << "Jediwind: saber of " << describe(mActor) << " ignites (" << mBlades.size() << " blades)";
        play(mActor, mSounds.mOn, MWSound::PlayMode::Normal);
        play(mActor, mSounds.mLoop, MWSound::PlayMode::Loop);
        mHumming = mSounds.mLoop;
    }

    void JediwindSaber::extinguish()
    {
        if (mSoundsEnabled && !mHumming.empty() && !mActor.isEmpty())
        {
            Log(Debug::Verbose) << "Jediwind: saber of " << describe(mActor) << " goes out";
            MWBase::Environment::get().getSoundManager()->stopSound3D(mActor, VFS::Path::Normalized(mHumming));
            play(mActor, mSounds.mOff, MWSound::PlayMode::Normal);
        }
        mHumming.clear();
        mBlades.clear();
        mBladeLengths.clear();
        mBladeColors.clear();
        mDetached = false;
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
                || mBladeLengths[i] <= 0.f)
                continue;
            // The extent node scales the blade's length: its frame puts the tip at the core's full length.
            osg::Node* reach = blade->getChild(0);
            const osg::NodePathList paths = reach->getParentalNodePaths();
            if (paths.empty())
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
        if (mBlades.empty() || mExtent >= 1.f)
            return;
        mIgnitionElapsed += duration;
        setExtent(std::min(1.f, mExtent + duration / sIgnitionTime));
        if (mExtent >= 1.f)
            Log(Debug::Verbose) << "Jediwind: saber of " << describe(mActor) << " fully extended after "
                                << mIgnitionElapsed << " s";
    }

    void JediwindSaber::setExtent(float extent)
    {
        mExtent = extent;
        // A zero scale would make the blade's normals degenerate: hide it instead.
        const float scale = std::max(extent, 0.001f);
        for (const auto& observed : mBlades)
        {
            osg::ref_ptr<osg::MatrixTransform> blade;
            if (!observed.lock(blade) || blade->getNumChildren() == 0)
                continue;
            blade->setNodeMask(extent > 0.f ? ~0u : 0u);
            if (auto* reach = dynamic_cast<osg::MatrixTransform*>(blade->getChild(0)))
                reach->setMatrix(osg::Matrixf::scale(1.f, 1.f, scale));
        }
    }
}
