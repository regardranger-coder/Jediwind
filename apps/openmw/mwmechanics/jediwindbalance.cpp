#include "jediwindbalance.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/combat/force.hpp>
#include <components/jediwind/combat/truebalance.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/world.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/datetimemanager.hpp"

#include "actorutil.hpp"
#include "creaturestats.hpp"

namespace MWMechanics
{
    bool jediwindBalanceActive()
    {
        return MWBase::Environment::get().getWorld()->getTimeManager()->getJediwindBalance().isActive();
    }

    bool jediwindBalanceOf(const MWWorld::ConstPtr& actor)
    {
        return !actor.isEmpty() && jediwindBalanceActive() && actor == getPlayer();
    }

    bool startJediwindBalance(const MWWorld::Ptr& actor, float duration, float worldSpeed)
    {
        if (actor.isEmpty() || actor != getPlayer() || jediwindBalanceActive())
            return false;
        CreatureStats& stats = actor.getClass().getCreatureStats(actor);
        JediwindCombatState& combat = stats.getJediwindCombat();
        if (stats.isDead() || !Jediwind::Combat::canStartTrueBalance(combat.mForce, combat.mForceMax))
            return false;

        MWBase::World* const world = MWBase::Environment::get().getWorld();
        Jediwind::Combat::TrueBalanceRules rules;
        rules.mDuration = duration;
        rules.mWorldRate = worldSpeed;
        world->getTimeManager()->startJediwindBalance(rules);
        const Jediwind::Combat::TrueBalance& balance = world->getTimeManager()->getJediwindBalance();

        // All of it, and none comes back before time does.
        combat.mForce = 0.f;
        combat.mForceRegenDelay = balance.getLength() + Jediwind::Combat::sForceRegenDelay;

        osg::Vec3f chest = actor.getRefData().getPosition().asVec3();
        chest.z() += world->getHalfExtents(actor).z() * 1.4f;
        world->spawnJediwindFlash(chest, osg::Vec4f(0.75f, 0.88f, 1.f, 1.f), 700.f, 0.7f);
        Log(Debug::Verbose) << "Jediwind: True Balance for " << balance.getRules().mDuration << " s, the world at "
                            << balance.getRules().mWorldRate;
        return true;
    }
}
