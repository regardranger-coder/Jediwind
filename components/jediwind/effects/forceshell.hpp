#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_FORCESHELL_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_FORCESHELL_H

#include <components/sceneutil/nodecallback.hpp>

#include <osg/Node>
#include <osg/Program>
#include <osg/StateSet>
#include <osg/Texture2D>
#include <osg/Vec3f>

#include <array>
#include <cstddef>
#include <functional>
#include <string_view>

namespace osgUtil
{
    class CullVisitor;
}

namespace Jediwind::Effects
{
    /// The images Jedi Academy's force shells reflect (read from the user's install).
    inline constexpr std::string_view sForceShellImage = "gfx/mp/forceshell";
    inline constexpr std::string_view sSightShellImage = "gfx/mp/sightshell";

    enum class ForceShellKind
    {
        Protect, ///< green
        Absorb, ///< blue
        Rage, ///< red
        Sense, ///< someone seen by another's Force sense, in a colour of its own
        Count,
    };

    /// A shell's colour; Sense's is set by whoever uses it (ForceShell::setSense).
    osg::Vec3f forceShellColour(ForceShellKind kind);

    /// How bright a shell is after `dt` more seconds: up in about a quarter of
    /// a second once on, down in half a second once off.
    float advanceForceShell(float strength, bool on, float dt);

    /// A cull callback that leaves its node (a saber's blade) out of force shells.
    class NotInForceShell : public SceneUtil::NodeCallback<NotInForceShell>
    {
    public:
        void operator()(osg::Node* node, osg::NodeVisitor* nv);
    };

    /// Draws what is under its node once more for each Force shell that is on:
    /// swelled a little along its normals, in the shell's colour, reflecting a
    /// drifting image, added to the picture. Add it as a cull callback.
    class ForceShell : public SceneUtil::NodeCallback<ForceShell, osg::Node*, osgUtil::CullVisitor*>
    {
    public:
        /// `program`: the shader jediwind_forceshell. `skipMask`: nodes with only these
        /// bits are not part of a shell. `prepare` may add to each state set made.
        ForceShell(osg::ref_ptr<osg::Program> program, osg::ref_ptr<osg::Texture2D> shell,
            osg::ref_ptr<osg::Texture2D> sight, unsigned int skipMask,
            const std::function<void(osg::StateSet&)>& prepare);

        void set(ForceShellKind kind, bool on) { mLayers[static_cast<std::size_t>(kind)].mOn = on; }
        void setSense(const osg::Vec3f& colour, bool throughWalls);

        /// Moves the fades and the drift on; false once every shell has faded out.
        bool update(float dt);

        void operator()(osg::Node* node, osgUtil::CullVisitor* cv);

    private:
        struct Layer
        {
            bool mOn = false;
            float mStrength = 0.f;
            osg::Vec3f mColour;
            /// One for each of the two frames that may be in flight, seen and through walls.
            std::array<osg::ref_ptr<osg::StateSet>, 2> mStates;
            std::array<osg::ref_ptr<osg::StateSet>, 2> mThroughWalls;
        };

        std::array<Layer, static_cast<std::size_t>(ForceShellKind::Count)> mLayers;
        unsigned int mSkipMask;
        float mTime = 0.f;
        bool mSenseThroughWalls = false;
    };
}

#endif
