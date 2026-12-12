#ifndef GAME_RENDER_JEDIWINDSABER_H
#define GAME_RENDER_JEDIWINDSABER_H

#include <components/jediwind/saber/saberloader.hpp>
#include <components/jediwind/saber/sabermodel.hpp>

#include <osg/MatrixTransform>
#include <osg/observer_ptr>

#include <components/sceneutil/nodecallback.hpp>

#include "../mwworld/ptr.hpp"

#include <string_view>
#include <vector>

namespace Resource
{
    class SceneManager;
}

namespace VFS
{
    class Manager;
}

namespace MWRender
{
    /// Jediwind: the lightsaber an actor holds. Attached when a `.jwsaber`
    /// weapon goes into the hand: the blades extend over a short ignition with
    /// the saber's on-sound, then the hum loops until the saber is put away.
    class JediwindSaber
    {
    public:
        /// Takes over the blades under `weapon` if `model` is a saber model.
        /// With `soundsEnabled` false (inventory preview) the blades show
        /// fully extended and nothing is heard.
        void attach(osg::Node& weapon, std::string_view model, const MWWorld::Ptr& actor,
            Resource::SceneManager& sceneManager, const VFS::Manager& vfs,
            bool soundsEnabled);
        /// The saber left the hand because it was put away: off-sound, hum stops.
        void extinguish();
        /// The weapon node is being removed. If no saber is attached again
        /// before the next update (a part rebuild re-attaches at once), the
        /// saber was unequipped and is extinguished then.
        void detach();
        void update(float duration);

        bool isActive() const { return !mBlades.empty(); }

        /// Lit (the default) or not. A saber attached while unlit shows its hilt
        /// with no blade and no sound; lighting it ignites it (the blade shoots
        /// out from a flare at the emitter, a spark riding its tip), putting it
        /// out retracts it the same way back.
        void setLit(bool lit);
        bool isLit() const { return mLit; }

        /// A second saber on an actor (dual wielding): it leaves the hum to the first, so that
        /// neither stops the other's, and plays only its own on- and off-sounds. Set before attach.
        void setSecondary(bool secondary) { mSecondary = secondary; }

        /// The blades showing now, in world space (none for an inventory preview).
        std::vector<Jediwind::Saber::LitBlade> getLitBlades() const;

        static constexpr float sIgnitionTime = 0.18f;
        static constexpr float sRetractionTime = 0.22f;
        static constexpr float sFlareTime = 0.3f; ///< the emitter flare after ignition starts or retraction ends

    private:
        void setExtent(float extent);
        void ignite();
        void retract();
        /// The flare at each emitter at `flare` (0 hidden .. 1 full) and the spark at the blade tip at `spark`.
        void setEffects(float flare, float spark);

        std::vector<osg::observer_ptr<osg::MatrixTransform>> mBlades;
        std::vector<float> mBladeLengths; ///< per blade, in the blade node's units
        std::vector<osg::Vec4f> mBladeColors;
        std::vector<osg::observer_ptr<osg::MatrixTransform>> mFlares;
        std::vector<osg::observer_ptr<osg::MatrixTransform>> mSparks;
        /// The blade's light on its surroundings: how strong it is, read by the light each frame.
        osg::ref_ptr<osg::Callback> mLight;
        bool mLit = true;
        bool mSecondary = false;
        /// Whether putting it out should be heard: the hum is playing, or a secondary's blade is out.
        bool sounding() const { return mSecondary ? mExtent > 0.f : !mHumming.empty(); }
        bool mRetracting = false;
        float mRetractElapsed = 0.f;
        float mFlareElapsed = -1.f; ///< time since the flare started; negative = none
        MWWorld::Ptr mActor;
        Jediwind::Saber::SaberSounds mSounds;
        std::string mHumming; ///< loop sound currently playing, if any
        bool mSoundsEnabled = false;
        bool mDetached = false;
        float mExtent = 0.f;
        float mIgnitionElapsed = 0.f;
    };
}

#endif
