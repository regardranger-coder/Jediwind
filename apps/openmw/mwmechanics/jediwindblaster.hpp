#ifndef GAME_MWMECHANICS_JEDIWINDBLASTER_H
#define GAME_MWMECHANICS_JEDIWINDBLASTER_H

#include <osg/Vec3f>

#include <optional>

#include <components/esm/refid.hpp>
#include <components/jediwind/saber/blastermodel.hpp>
#include <components/jediwind/weapons/gun.hpp>

namespace MWWorld
{
    class Ptr;
    class ConstPtr;
}

namespace MWMechanics
{
    /// Jediwind: blasters (weapon records whose model is a `.jwblaster` gun,
    /// components/jediwind/saber/blastermodel.hpp) and lightsabers turning
    /// their bolts aside (components/jediwind/combat/deflect.hpp).

    /// The kind of blaster an item is, nullopt if it is not one.
    std::optional<Jediwind::Saber::BlasterModelKind> jediwindBlasterKind(const MWWorld::ConstPtr& item);

    /// The kind of blaster the actor has in hand, nullopt for none.
    std::optional<Jediwind::Saber::BlasterModelKind> jediwindHeldBlaster(const MWWorld::Ptr& actor);

    /// Speed of a blaster bolt, Morrowind units a second. It flies straight.
    constexpr float sJediwindBoltSpeed = 4200.f;

    /// A blaster goes off: its sound on the shooter and the flash at the muzzle.
    void jediwindBlasterFired(const MWWorld::Ptr& shooter, Jediwind::Saber::BlasterModelKind kind,
        const osg::Vec3f& muzzle, const osg::Vec3f& direction);

    /// The gun an item is (components/jediwind/weapons/gun.hpp), nullopt if it is not one.
    std::optional<Jediwind::Weapons::Gun> jediwindGun(const MWWorld::ConstPtr& item);

    /// What a gun fired Jedi Academy's way needs to know of the hand that holds it.
    struct JediwindGunAim
    {
        osg::Vec3f mMuzzle; ///< where the bolts start, in the world
        osg::Vec3f mForward; ///< the line of aim and the shooter's right and up, unit vectors
        osg::Vec3f mRight;
        osg::Vec3f mUp;
    };

    /// A gun goes off in Morrowind's own attack (an NPC's): that gun's sound and flash.
    void jediwindGunFired(const MWWorld::Ptr& shooter, Jediwind::Weapons::Gun gun, const osg::Vec3f& muzzle,
        const osg::Vec3f& direction);

    /// How many power cells the actor's gun is loaded with (the ammunition slot), 0 for none.
    int jediwindLoadedCells(const MWWorld::Ptr& actor);

    /// The gun in `actor`'s hand goes off, Jedi Academy's way: `alt` picks the way of firing and
    /// `charge` (0..1) how long it was held. Takes the cells, sends the bolts, makes the sound and
    /// the flash. Returns false, having done nothing, without a gun or the cells for it.
    bool jediwindFireGun(const MWWorld::Ptr& actor, bool alt, float charge, const JediwindGunAim& aim);

    /// What the player's line of sight meets (the middle of the screen, where the crosshair is).
    struct JediwindSight
    {
        osg::Vec3f mFrom; ///< the eye
        osg::Vec3f mPoint; ///< where the line ends: on what it meets, or as far as it is followed
        bool mHit = false;
    };

    /// Follows the camera's line of sight for Jediwind::Weapons::sCrosshairReach. `seen` gets the
    /// person or creature it ends on, if it does (alive or dead).
    JediwindSight jediwindPlayerSight(MWWorld::Ptr* seen = nullptr);

    /// What the crosshair of the player's drawn gun rests on (Jediwind::Weapons::crosshairMark);
    /// nullopt when the player has no gun drawn, and Morrowind's own crosshair is the one to show.
    std::optional<Jediwind::Weapons::CrosshairMark> jediwindGunCrosshair();

    /// The living person or creature under the player's crosshair, for a shot that seeks its mark.
    MWWorld::Ptr jediwindPlayerMark();

    /// The click of a trigger pulled on an empty gun; a gun's sound as it comes up; its sound as it charges.
    void jediwindGunEmpty(const MWWorld::Ptr& actor);
    void jediwindGunSelected(const MWWorld::Ptr& actor, Jediwind::Weapons::Gun gun);
    void jediwindGunCharging(const MWWorld::Ptr& actor, Jediwind::Weapons::Gun gun, bool alt);

    /// A gun's bolt ends at `where`, flying along `velocity`: its effect and sound, on `victim` or the world.
    void jediwindShotImpact(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& velocity,
        const Jediwind::Weapons::Shot& shot);

    /// A bolt glances off the scenery at `where` and flies on: sparks, a flash and its sound, quieter.
    void jediwindShotGlances(const osg::Vec3f& where, const osg::Vec3f& velocity,
        const Jediwind::Weapons::Shot& shot);

    /// A shot that bursts: everyone within its radius of `where` but `direct` (who took the hit
    /// itself) takes a part of the damage (Jediwind::Weapons::splashFalloff); the shooter half of that.
    void jediwindSplash(const MWWorld::Ptr& caster, const MWWorld::Ptr& direct, const MWWorld::Ptr& bow,
        const MWWorld::Ptr& projectile, const osg::Vec3f& where, const Jediwind::Weapons::Shot& shot);

    /// A bolt ends at `where`, flying along `direction`: on `victim`, or on the world when it is empty.
    void jediwindBoltImpact(const MWWorld::Ptr& victim, const osg::Vec3f& where, const osg::Vec3f& direction);

    /// Whether any Morrowind script, or any line of dialogue (its result script or its
    /// conditions), looks for the item `id` (Jediwind::Combat::scriptUsesItem): such an
    /// item may be what a quest sends the player after, and is never replaced by a blaster.
    /// Looked up once for each item and kept.
    bool jediwindScriptsUseItem(const ESM::RefId& id);

    enum class JediwindDeflect
    {
        None, ///< the shot lands
        Turned, ///< a blaster bolt batted away: it flies on along mDirection, now the defender's
        Burned, ///< an arrow, bolt or thrown weapon cut out of the air: it is gone
    };

    struct JediwindDeflectResult
    {
        JediwindDeflect mResult = JediwindDeflect::None;
        osg::Vec3f mDirection;
    };

    /// A projectile from `shooter` is in flight at `where` along `velocity`: everyone near with a lit
    /// lightsaber free, whom it is coming at from the front, takes the guard for it before it lands
    /// (Jediwind::Combat::deflectPoseWanted). Called every frame for every projectile.
    void jediwindShotIncoming(const MWWorld::Ptr& shooter, const osg::Vec3f& where, const osg::Vec3f& velocity);

    /// A projectile from `shooter` (may be empty) reaches `defender` at `where`,
    /// flying along `velocity`. A defender with a lit lightsaber may meet it:
    /// rolls the chance, and when it does plays the guard, the sound and the
    /// flash and takes the fatigue. `bolt`: a blaster bolt (else something solid).
    JediwindDeflectResult jediwindDeflectProjectile(const MWWorld::Ptr& defender, const MWWorld::Ptr& shooter,
        const osg::Vec3f& where, const osg::Vec3f& velocity, bool bolt);
}

#endif
