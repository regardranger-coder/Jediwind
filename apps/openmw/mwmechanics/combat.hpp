#ifndef OPENMW_MECHANICS_COMBAT_H
#define OPENMW_MECHANICS_COMBAT_H

#include <utility>

namespace Jediwind::Combat
{
    struct DuelRules;
}

namespace osg
{
    class Vec3f;
}

namespace MWWorld
{
    class Ptr;
}

namespace MWMechanics
{

    bool applyOnStrikeEnchantment(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, const MWWorld::Ptr& object,
        const osg::Vec3f& hitPosition, const bool fromProjectile = false);

    /// @return can we block the attack?
    bool blockMeleeAttack(const MWWorld::Ptr& attacker, const MWWorld::Ptr& blocker, const MWWorld::Ptr& weapon,
        float damage, float attackStrength);

    /// Jediwind's Duel Mode, as the player set it (scripts/jediwind/duelmode.lua).
    Jediwind::Combat::DuelRules& jediwindDuelRules();

    /// Duel Mode is on and the attacker fights with a lit lightsaber: its clean hits follow jediwindDuelDamage.
    bool jediwindDuelApplies(const MWWorld::Ptr& attacker);

    /// Duel Mode makes a duellist quick: a Speed, Athletics, Acrobatics or Agility of the actor as it
    /// counts (Jediwind::Combat::duelAgility with a lit lightsaber drawn, else `stat` itself).
    float jediwindDuelAgility(const MWWorld::Ptr& actor, float stat);

    /// What an acrobatic move (a roll, hop, kick, wall move or jump attack) costs the actor in
    /// fatigue: nothing for a duellist.
    float jediwindAcrobaticCost(const MWWorld::Ptr& actor, float cost);

    /// How many times faster than Morrowind's the actor's fatigue comes back: Duel Mode speeds it up
    /// for the player always, and for others with a lit lightsaber drawn. Not for waiting or resting.
    float jediwindFatigueRegen(const MWWorld::Ptr& actor);

    /// What a clean hit by the attacker's lightsaber takes from the victim's health in Duel Mode.
    /// A thrown one kills outright only where every hit does.
    float jediwindDuelDamage(
        const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, bool helpless, bool thrown = false);

    /// Duel Mode: whether the defender's guard meets something that comes from the point `from`
    /// and is neither a swing (jediwindParryMeleeAttack) nor can be read: a thrown
    /// saber, or a shot. Rolls the dice; does not check that a lit saber is in hand.
    bool jediwindDuelGuardMeets(const MWWorld::Ptr& defender, const osg::Vec3f& from, bool shot);

    /// The defender, lit saber in hand, stops a thrown saber that comes from `from` (Duel
    /// Mode only): the block is heard and shown.
    bool jediwindBlockThrownSaber(const MWWorld::Ptr& attacker, const MWWorld::Ptr& defender, const osg::Vec3f& from);

    /// Jediwind: can the defender parry the attack with its own melee weapon
    /// (animated as a saber)? On success it costs the defender fatigue, plays a
    /// Jedi Academy saber block sound, and tells both character controllers
    /// (the defender guards, the attacker's blade bounces). In Duel Mode a lit saber
    /// blocks by the guard set for it (components/jediwind/combat/duelmode.hpp)
    /// instead of skill and fatigue, and the block wears the guard down.
    bool jediwindParryMeleeAttack(const MWWorld::Ptr& attacker, const MWWorld::Ptr& defender,
        const MWWorld::Ptr& weapon, float attackStrength);

    /// @return does normal weapon resistance and weakness apply to the weapon?
    bool isNormalWeapon(const MWWorld::Ptr& weapon);

    void resistNormalWeapon(
        const MWWorld::Ptr& actor, const MWWorld::Ptr& attacker, const MWWorld::Ptr& weapon, float& damage);

    void applyWerewolfDamageMult(const MWWorld::Ptr& actor, const MWWorld::Ptr& weapon, float& damage);

    /// @note for a thrown weapon, \a weapon == \a projectile, for bows/crossbows, \a projectile is the arrow/bolt
    /// @note \a victim may be empty (e.g. for a hit on terrain), a non-actor (environment objects) or an actor
    /// @note Jediwind: with \a certain there is no roll to hit (a blaster bolt turned back by a lightsaber, or
    /// fired Jedi Academy's way); \a damageScale multiplies the damage (a charged shot, the edge of a burst)
    void projectileHit(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, MWWorld::Ptr weapon,
        const MWWorld::Ptr& projectile, const osg::Vec3f& hitPosition, float attackStrength, bool certain = false,
        float damageScale = 1.f);

    /// Get the chance (in percent) for \a attacker to successfully hit \a victim with a given weapon skill value
    float getHitChance(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, int skillValue);

    /// Applies damage to attacker based on the victim's elemental shields.
    void applyElementalShields(const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim);

    /// @param damage Unmitigated weapon damage of the attack
    /// @param hit Was the attack successful?
    /// @param weapon The weapon used.
    /// @note if the weapon is unequipped as result of condition damage, a new Ptr will be assigned to \a weapon.
    void reduceWeaponCondition(float damage, bool hit, MWWorld::Ptr& weapon, const MWWorld::Ptr& attacker);

    /// Adjust weapon damage based on its condition. A used weapon will be less effective.
    void adjustWeaponDamage(float& damage, const MWWorld::Ptr& weapon, const MWWorld::Ptr& attacker);

    void getHandToHandDamage(
        const MWWorld::Ptr& attacker, const MWWorld::Ptr& victim, float& damage, bool& healthdmg, float attackStrength);

    /// Apply the fatigue loss incurred by attacking with the given weapon (weapon may be empty = hand-to-hand)
    void applyFatigueLoss(const MWWorld::Ptr& attacker, const MWWorld::Ptr& weapon, float attackStrength);

    float getFightDistanceBias(const MWWorld::Ptr& actor1, const MWWorld::Ptr& actor2);

    float getAggroDistance(const MWWorld::Ptr& actor, const osg::Vec3f& lhs, const osg::Vec3f& rhs);

    // Cursed distance calculation used for combat proximity and hit checks in Morrowind
    float getDistanceToBounds(const MWWorld::Ptr& actor, const MWWorld::Ptr& target);

    float getMeleeWeaponReach(const MWWorld::Ptr& actor, const MWWorld::Ptr& weapon);

    bool isInMeleeReach(const MWWorld::Ptr& actor, const MWWorld::Ptr& target, const float reach);

    // Similarly cursed hit target selection
    std::pair<MWWorld::Ptr, osg::Vec3f> getHitContact(const MWWorld::Ptr& actor, float reach);

    bool friendlyHit(const MWWorld::Ptr& attacker, const MWWorld::Ptr& target, bool complain);
}

#endif
