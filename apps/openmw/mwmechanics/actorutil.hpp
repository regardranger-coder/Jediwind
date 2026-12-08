#ifndef OPENMW_MWMECHANICS_ACTORUTIL_H
#define OPENMW_MWMECHANICS_ACTORUTIL_H

namespace MWWorld
{
    class Ptr;
}

namespace MWMechanics
{
    MWWorld::Ptr getPlayer();
    bool isPlayerInCombat();
    bool canActorMoveByZAxis(const MWWorld::Ptr& actor);
    bool hasWaterWalking(const MWWorld::Ptr& actor);
    bool isTargetMagicallyHidden(const MWWorld::Ptr& actor);
    /// Jediwind: the player or an actor siding with the player (a follower).
    bool isPlayerSide(const MWWorld::Ptr& actor);
    /// Jediwind: note that `attacker` hurt `victim`, for the player's kills.
    void noteJediwindHurt(const MWWorld::Ptr& victim, const MWWorld::Ptr& attacker);
}

#endif
