#ifndef OPENMW_WEAPON_PRIORITY_H
#define OPENMW_WEAPON_PRIORITY_H

namespace MWWorld
{
    class Ptr;
}

namespace MWMechanics
{
    /// Jediwind: whether an NPC leaves this melee weapon in its pack because it carries a
    /// lightsaber: a quest weapon of Morrowind's beside the saber that stands in for it.
    bool isLeftForJediwindSaber(const MWWorld::Ptr& item, const MWWorld::Ptr& actor);

    float rateWeapon(const MWWorld::Ptr& item, const MWWorld::Ptr& actor, const MWWorld::Ptr& enemy, int type = -1,
        float arrowRating = 0.f, float boltRating = 0.f);

    float rateAmmo(const MWWorld::Ptr& actor, const MWWorld::Ptr& enemy, MWWorld::Ptr& bestAmmo, int ammoType);
    float rateAmmo(const MWWorld::Ptr& actor, const MWWorld::Ptr& enemy, int ammoType);

    float vanillaRateWeaponAndAmmo(
        const MWWorld::Ptr& weapon, const MWWorld::Ptr& ammo, const MWWorld::Ptr& actor, const MWWorld::Ptr& enemy);
}

#endif
