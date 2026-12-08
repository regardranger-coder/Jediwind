#ifndef GAME_RENDER_JEDIWINDSABER_H
#define GAME_RENDER_JEDIWINDSABER_H

#include <components/jediwind/saber/saberloader.hpp>
#include <components/jediwind/saber/sabermodel.hpp>

#include <osg/MatrixTransform>
#include <osg/observer_ptr>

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

        /// The blades showing now, in world space (none for an inventory preview).
        std::vector<Jediwind::Saber::LitBlade> getLitBlades() const;

        static constexpr float sIgnitionTime = 0.15f;

    private:
        void setExtent(float extent);

        std::vector<osg::observer_ptr<osg::MatrixTransform>> mBlades;
        std::vector<float> mBladeLengths; ///< per blade, in the blade node's units
        std::vector<osg::Vec4f> mBladeColors;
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
