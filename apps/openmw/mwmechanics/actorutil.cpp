#include "actorutil.hpp"

#include "../mwbase/environment.hpp"
#include "../mwbase/mechanicsmanager.hpp"
#include "../mwbase/world.hpp"

#include "../mwworld/class.hpp"
#include "../mwworld/player.hpp"

#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/magiceffects.hpp"

#include <components/esm3/loadmgef.hpp>

#include <algorithm>
#include <vector>

namespace MWMechanics
{
    MWWorld::Ptr getPlayer()
    {
        return MWBase::Environment::get().getWorld()->getPlayerPtr();
    }

    bool isPlayerSide(const MWWorld::Ptr& actor)
    {
        if (actor.isEmpty())
            return false;
        const MWWorld::Ptr player = getPlayer();
        if (actor == player)
            return true;
        const std::vector<MWWorld::Ptr> side
            = MWBase::Environment::get().getMechanicsManager()->getActorsSidingWith(player);
        return std::find(side.begin(), side.end(), actor) != side.end();
    }

    void noteJediwindHurt(const MWWorld::Ptr& victim, const MWWorld::Ptr& attacker)
    {
        if (victim.isEmpty() || attacker.isEmpty() || victim == attacker || !attacker.getClass().isActor())
            return;
        auto& combat = victim.getClass().getCreatureStats(victim).getJediwindCombat();
        if (!combat.mHurtByPlayerSide && isPlayerSide(attacker))
            combat.mHurtByPlayerSide = true;
        combat.mLastHurtByPlayer = attacker == getPlayer();
    }

    bool isPlayerInCombat()
    {
        return MWBase::Environment::get().getWorld()->getPlayer().isInCombat();
    }

    bool canActorMoveByZAxis(const MWWorld::Ptr& actor)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        return (actor.getClass().canSwim(actor) && world->isSwimming(actor)) || world->isFlying(actor);
    }

    bool hasWaterWalking(const MWWorld::Ptr& actor)
    {
        const MWMechanics::MagicEffects& effects = actor.getClass().getCreatureStats(actor).getMagicEffects();
        return effects.getOrDefault(ESM::MagicEffect::WaterWalking).getMagnitude() > 0;
    }

    bool isTargetMagicallyHidden(const MWWorld::Ptr& actor)
    {
        const MagicEffects& magicEffects = actor.getClass().getCreatureStats(actor).getMagicEffects();
        return (magicEffects.getOrDefault(ESM::MagicEffect::Invisibility).getMagnitude() > 0)
            || (magicEffects.getOrDefault(ESM::MagicEffect::Chameleon).getMagnitude() >= 75);
    }
}
