#ifndef GAME_MWMECHANICS_JEDIWINDSABERFX_H
#define GAME_MWMECHANICS_JEDIWINDSABERFX_H

#include <components/jediwind/saber/sabermodel.hpp>

#include "../mwworld/ptr.hpp"

#include <osg/Vec3f>

#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace Jediwind::Effects
{
    struct EffectFile;
}

namespace MWMechanics
{
    /// A Jedi Academy effect file, parsed once and kept (a mounted mod
    /// archive's copy wins over the game's); null when there is none.
    const Jediwind::Effects::EffectFile* findJediwindEffect(std::string_view path);

    /// Plays one of Jedi Academy's numbered saber sounds on `actor`:
    /// sound/weapons/saber/<stem><1..count> (.wav or .mp3, so a sound mod
    /// that ships mp3s replaces them).
    void playJediwindSaberSound(const MWWorld::Ptr& actor, std::string_view stem, int count);

    /// The actor holds a lit lightsaber (not a Morrowind blade used with saber animation).
    bool hasJediwindLitBlade(const MWWorld::Ptr& actor);

    /// Dual wielding: the lightsaber an NPC (or the player) holds in the off hand, or an
    /// empty Ptr. That is the item of the record it chose (JediwindCombatState::mOffhandSaber)
    /// while that item is still in the inventory and is a single-bladed lightsaber, another
    /// single-bladed lightsaber is in the weapon hand (the same stack counts when it holds two)
    /// and the shield hand is empty.
    MWWorld::Ptr jediwindOffhandSaber(const MWWorld::Ptr& actor);

    enum class JediwindBladeImpact
    {
        Cut, ///< the blade went into the victim
        Blocked, ///< stopped by a shield
        Parried, ///< stopped by the victim's blade
    };

    /// Saber gore, set from the Jediwind settings page (scripts/jediwind/controls.lua).
    struct JediwindGoreOptions
    {
        bool mEnabled = true; ///< cuts sizzle and throw burned chunks; kills take bodies apart
        float mDismemberChance = 0.5f; ///< share of saber kills that take a limb off (0 to 1)
        float mChunks = 1.f; ///< how many chunks fly, times the usual (0 none)
    };
    JediwindGoreOptions& jediwindGoreOptions();

    /// Saber gore when an actor dies: if a lit blade cut it just before, burned
    /// chunks fly from the cut, smoke and embers rise and, by chance, the limb
    /// nearest the cut comes off (NPCs other than the player). Call once, when
    /// the actor has just died of a hit from `attacker`.
    void jediwindSaberKill(const MWWorld::Ptr& victim, const MWWorld::Ptr& attacker);

    /// The sound and effect of a lit blade landing on a body at `where`.
    void jediwindBladeImpact(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, const osg::Vec3f& where,
        JediwindBladeImpact impact);

    /// A thrown saber passing through a body at `where`, flying along `path`.
    void jediwindThrownSaberImpact(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& path);

    /// A lit blade going into a dead body at `where`; `middle` is inside the part it cuts.
    void jediwindBodyCut(
        const MWWorld::Ptr& attacker, const MWWorld::Ptr& body, const osg::Vec3f& where, const osg::Vec3f& middle);

    /// Diagnostics (JEDIWIND_DEBUG_CUTS): a harmless cut somewhere on the side of
    /// `victim` that faces the camera, to look at.
    void debugJediwindCut(const MWWorld::Ptr& victim);

    /// Two blades striking at `where`: Jedi Academy's clash effect under Jediwind's
    /// sparks in the blades' colours, the flare over it and a flash that lights the
    /// fighters and the ground. `strength` about 1 (a parry less, two swings more).
    /// No sound.
    void spawnJediwindClash(
        const osg::Vec3f& where, const MWWorld::Ptr& first, const MWWorld::Ptr& second, float strength);

    /// One beat of a saber lock's light and sparks at `where`, to be repeated every
    /// `interval` seconds (the flares overlap into a steady glow, not a strobe).
    void spawnJediwindLockGlow(
        const osg::Vec3f& where, const MWWorld::Ptr& first, const MWWorld::Ptr& second, float interval);

    /// The sound of a clash, from the clash effect's own list.
    void playJediwindClashSound(const MWWorld::Ptr& actor);

    /// Lit blades against the world, every frame: each blade's trail, and
    /// where a blade touches a wall, floor or other world geometry, sparks,
    /// the wall-hit sound and a trail of burn marks.
    class JediwindSaberContact
    {
    public:
        /// `blades` are `actor`'s lit blades this frame.
        void update(const MWWorld::Ptr& actor, const std::vector<Jediwind::Saber::LitBlade>& blades, float duration);
        /// Forgets the blades not updated since the last call.
        void endFrame();

    private:
        struct Blade
        {
            std::optional<osg::Vec3f> mLastMark;
            osg::Vec3f mLastNormal;
            float mSparkWait = 0.f;
            float mSoundWait = 0.f;
            bool mTouching = false;
            bool mSeen = false;
        };
        std::map<std::pair<const void*, std::size_t>, Blade> mBlades;
    };
}

#endif
