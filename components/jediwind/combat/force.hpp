#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_FORCE_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_FORCE_H

#include "acrobatics.hpp"

#include <string>
#include <string_view>

namespace Jediwind::Combat
{
    /// Force powers (milestone 13). The numbers are Jediwind's own design;
    /// only the Jedi Academy sequence names come from the retail
    /// `animation.cfg`.
    enum class ForcePower
    {
        None,
        Push,
        Pull,
        Jump,
        Heal,
    };

    /// "push", "pull", "jump", "heal" (the Lua names); None for anything else.
    ForcePower forcePowerFromName(std::string_view name);
    std::string_view forcePowerName(ForcePower power);

    // --- The Force pool (milestone 11) ---

    /// Most Force an actor holds: 50 + half Willpower + half Mysticism
    /// (100 for an average 50/50 character, 150 at 100/100).
    float maxForce(float willpower, float mysticism);

    /// Force regained per second: 5 + Willpower / 10 (10 for Willpower 50, a
    /// full average pool in about 10 s). Nothing comes back for
    /// `sForceRegenDelay` seconds after a power is used.
    float forceRegen(float willpower);
    inline constexpr float sForceRegenDelay = 1.f;

    /// Force a power costs.
    float forcePowerCost(ForcePower power);

    // --- The powers ---

    /// The Jedi Academy gesture for a power; a Force jump takes off in
    /// `direction` (Up for straight up).
    std::string forcePowerSequence(ForcePower power, Direction direction = Direction::Up);

    /// The Jedi Academy sound a power makes (a path inside the Jedi Academy
    /// data, without the `jediacademy/` prefix), and the one for too little Force.
    std::string forcePowerSound(ForcePower power);
    inline constexpr std::string_view sNoForceSound = "sound/weapons/force/noforce.mp3";

    /// A Force jump's take-off, air hold and landing for a direction.
    JumpSequences forceJumpSequences(Direction direction);

    /// Seconds into the gesture when the power takes effect.
    float forcePowerReleaseTime(ForcePower power);

    /// How far push and pull reach: 300 + 3 × Mysticism units (300 - 600).
    float forceReach(float mysticism);

    /// Push and pull take everyone within `forceReach` and 40° either side of
    /// the caster's facing.
    inline constexpr float sForceConeCos = 0.766f;

    /// Chance that a push or pull knocks its victim down: 0.5 + (caster
    /// Mysticism - victim Willpower) / 100, within 0.1 - 0.9. The rest stagger.
    float forceKnockdownChance(float casterMysticism, float victimWillpower);

    /// Fatigue a push or pull takes from each victim.
    inline constexpr float sForceShoveFatigue = 10.f;

    /// Victims of a push slide away, of a pull towards the caster, at
    /// `sForceShoveSpeed` for up to `sForceShoveTime`. A pull stops
    /// `sForcePullStop` units from the caster.
    inline constexpr float sForceShoveSpeed = 350.f;
    inline constexpr float sForceShoveTime = 0.35f;
    inline constexpr float sForcePullStop = 90.f;
    /// How long a victim at `distance` slides.
    float forceShoveTime(ForcePower power, float distance);

    /// Health a Force heal restores: 10 + 0.4 × Mysticism (10 - 50).
    float forceHealAmount(float mysticism);

    /// A Force jump flies the jumper for `sForceJumpTime` (no gravity), then
    /// lets it fall: up at 450 + 2 × Mysticism units/s (450 - 650), and 250
    /// units/s the way it jumped (none straight up). Same axes as
    /// `WallVelocity`.
    inline constexpr float sForceJumpTime = 0.35f;
    WallVelocity forceJumpVelocity(Direction direction, float mysticism);

    /// What an NPC in a fight uses, decided about once a second (Jediwind
    /// design): a heal below 35% health (half the time), a push at an enemy
    /// within 60% of its reach (15%), a pull at one further out but in reach
    /// (10%); otherwise None. `roll` is a uniform 0..1 draw; powers the actor
    /// cannot afford are skipped.
    ForcePower chooseAiForcePower(
        float distance, float reach, float healthFraction, float force, float roll);
    inline constexpr float sAiForceInterval = 1.f;
}

#endif
