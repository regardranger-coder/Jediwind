#ifndef GAME_MWMECHANICS_JEDIWINDBALANCE_H
#define GAME_MWMECHANICS_JEDIWINDBALANCE_H

namespace MWWorld
{
    class ConstPtr;
    class Ptr;
}

namespace MWMechanics
{
    /// True Balance (Jediwind::Combat::TrueBalance; the clocks are MWWorld::DateTimeManager's).
    /// Is it on, or the world still coming back to speed?
    bool jediwindBalanceActive();
    /// Is it on, and this the one it is on for (the player)?
    bool jediwindBalanceOf(const MWWorld::ConstPtr& actor);

    /// The player spends a full Force pool and the world slows to `worldSpeed` (0 to 1) for
    /// `duration` seconds. False, and nothing happens, for anyone else, the dead, without
    /// a full pool, or while it is on.
    bool startJediwindBalance(const MWWorld::Ptr& actor, float duration, float worldSpeed);
}

#endif
