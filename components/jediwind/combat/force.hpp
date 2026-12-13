#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_FORCE_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_FORCE_H

#include "acrobatics.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Jediwind::Combat
{
    /// Force powers (milestone 13): Jedi Academy's single-player powers
    /// except the team ones. The numbers are Jediwind's own design; only the
    /// Jedi Academy sequence and sound names come from the retail data.
    enum class ForcePower
    {
        None,
        Push,
        Pull,
        Jump,
        Heal,
        Speed,
        Sense,
        MindTrick,
        Protect,
        Absorb,
        Grip,
        Lightning,
        Drain,
        Rage,
        SaberThrow,
    };
    /// Every power, in menu order (None left out).
    const std::vector<ForcePower>& allForcePowers();

    /// The Lua names: "push", "pull", "jump", "heal", "speed", "sense",
    /// "mindtrick", "protect", "absorb", "grip", "lightning", "drain", "rage",
    /// "saberthrow"; None for anything else.
    ForcePower forcePowerFromName(std::string_view name);
    std::string_view forcePowerName(ForcePower power);

    /// Held for a while (grip, lightning, drain): Force is spent per second.
    bool isChannelledForcePower(ForcePower power);
    /// Used on someone else (absorb can take it in).
    bool isHostileForcePower(ForcePower power);
    /// A timed effect on the user, made of Morrowind magic effects.
    bool isForceBuff(ForcePower power);
    /// Needs a drawn saber (the saber throw); the rest can be used with
    /// nothing drawn too.
    bool needsSaber(ForcePower power);

    // --- The Force pool (milestone 11) ---

    /// Most Force an actor holds: 50 + half Willpower + half Mysticism
    /// (100 for an average 50/50 character, 150 at 100/100).
    float maxForce(float willpower, float mysticism);

    /// Force regained per second: 5 + Willpower / 10 (10 for Willpower 50, a
    /// full average pool in about 10 s). Nothing comes back for
    /// `sForceRegenDelay` seconds after a power is used.
    float forceRegen(float willpower);
    inline constexpr float sForceRegenDelay = 1.f;

    /// Force regained by resting or waiting `seconds` of real time (game
    /// hours divided by the time scale): the same rate, so an hour's rest
    /// always fills the pool.
    float forceRestoredByRest(float willpower, float seconds);

    // --- Power levels ---

    /// A power's level, 0 (not yet known) to 3, from Mysticism. The basic
    /// powers (push, pull, jump, heal, speed, sense, saber throw) are known
    /// from the start: level 1, 2 from Mysticism 40, 3 from 75. The others
    /// come at Mysticism 25 (level 1), 50 (2) and 75 (3).
    int forcePowerLevel(ForcePower power, float mysticism);
    /// The same for one who was taught the power (a Force trainer,
    /// scripts/jediwind/forcetraining.lua): known (level 1 at least) whatever
    /// their Mysticism, which still raises it to 2 and 3 as above.
    int forcePowerLevel(ForcePower power, float mysticism, bool taught);
    /// The bit of a power in a set of taught powers (JediwindCombatState::mTaughtPowers).
    unsigned forcePowerBit(ForcePower power);
    bool isBasicForcePower(ForcePower power);
    inline constexpr float sForceLevel2Basic = 40.f;
    inline constexpr float sForceLevelAdvanced = 25.f;
    inline constexpr float sForceLevel2Advanced = 50.f;
    inline constexpr float sForceLevel3 = 75.f;

    /// Force a power costs to start, and for a held power each second after.
    float forcePowerCost(ForcePower power);
    float forceChannelCost(ForcePower power);

    /// How long a held power lasts at most (seconds): grip 1 + level, lightning
    /// and drain 1 + level / 2. Pressing the key again lets go sooner.
    float forceChannelTime(ForcePower power, int level);

    // --- Animation and sound ---

    /// The Jedi Academy gesture that starts a power; a Force jump takes off in
    /// `direction`. Empty for powers without one (speed, sense).
    std::string forcePowerSequence(ForcePower power, Direction direction = Direction::Up, int level = 1);

    /// A held power's gestures: start, the loop while held, the release.
    /// Level 3 lightning is Jedi Academy's two-handed lightning.
    struct ForceChannelSequences
    {
        std::string mStart;
        std::string mHold;
        std::string mRelease;
    };
    ForceChannelSequences forceChannelSequences(ForcePower power, int level);

    /// The saber throw's catch, played when the saber is back.
    inline constexpr std::string_view sSaberCatchSequence = "BOTH_SABERTHROW1STOP";
    /// A Force user who holds against a push or pull.
    inline constexpr std::string_view sResistPushSequence = "BOTH_RESISTPUSH";
    /// A gripped victim.
    inline constexpr std::string_view sGrippedSequence = "BOTH_CHOKE1";

    /// The Jedi Academy sound a power makes (a path inside the Jedi Academy
    /// data, without the `jediacademy/` prefix), and the one for too little Force.
    std::string forcePowerSound(ForcePower power);
    inline constexpr std::string_view sNoForceSound = "sound/weapons/force/noforce.mp3";
    /// Sounds on the victim: lightning (variant 0 - 2), drain, an absorbed power.
    std::string lightningHitSound(int variant);
    inline constexpr std::string_view sDrainedSound = "sound/weapons/force/drained.mp3";
    inline constexpr std::string_view sAbsorbHitSound = "sound/weapons/force/absorbhit.mp3";
    inline constexpr std::string_view sSaberSpinSound = "sound/weapons/saber/saberspin.wav";

    /// A Force jump's take-off, air hold and landing for a direction.
    JumpSequences forceJumpSequences(Direction direction);

    /// Seconds into the gesture when the power takes effect (a held power
    /// starts to act, a saber leaves the hand).
    float forcePowerReleaseTime(ForcePower power);

    // --- Reach and targets ---

    /// How far push, pull and mind trick reach: 300 + 3 × Mysticism units (300 - 600).
    float forceReach(float mysticism);

    /// How far a power reaches: grip and drain half of `forceReach`,
    /// lightning 60%, a saber throw 400 + 200 × level, the rest `forceReach`.
    float forcePowerReach(ForcePower power, float mysticism, int level);

    /// Powers take actors within 40° either side of the caster's facing;
    /// level 3 lightning 60°.
    inline constexpr float sForceConeCos = 0.766f;
    float forcePowerConeCos(ForcePower power, int level);

    /// Whether a power takes everyone in its cone, or only the nearest:
    /// push, pull and lightning from level 2, mind trick at level 3; grip and
    /// drain always one.
    bool forcePowerTakesAll(ForcePower power, int level);

    /// Chance that a push or pull knocks its victim down: 0.5 + (caster
    /// Mysticism - victim Willpower) / 100, within 0.1 - 0.9. The rest stagger.
    float forceKnockdownChance(float casterMysticism, float victimWillpower);

    /// A victim who knows push (for a push) or pull (for a pull) at the
    /// caster's level or better, has a saber drawn and is free to, holds
    /// against it (Jedi Academy's resist gesture): no shove, no knockdown.
    bool resistsPush(int victimLevel, int casterLevel);

    /// A victim under absorb at the power's level or better takes a hostile
    /// power in: no effect, and it gains half the power's cost in Force.
    bool absorbs(int absorbLevel, int powerLevel);
    float absorbedForce(ForcePower power);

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

    /// An NPC's vault over its target: a Force jump that rises at `sVaultUp` and goes forward just
    /// fast enough to come down `distance` units on (on level ground), since the fall keeps the
    /// flight's speed.
    WallVelocity vaultVelocity(float distance);
    /// How long such a vault is in the air, seconds.
    float vaultAirTime();
    inline constexpr float sVaultUp = 400.f;
    /// How far past its target (middle to middle) a vault comes down: just behind, within a blade's reach.
    inline constexpr float sVaultPast = 110.f;

    // --- Held powers ---

    /// Health a grip takes each second: none at level 1 (it only holds), 8 at
    /// level 2, 16 at level 3. A gripped victim cannot move or attack.
    float forceGripDamage(int level);
    /// Health lightning takes from each victim each second: 6 + 6 × level,
    /// less the victim's Resist Shock. Victims stagger every
    /// `sLightningStaggerInterval`.
    float forceLightningDamage(int level);
    inline constexpr float sLightningStaggerInterval = 0.6f;
    /// Health lightning does after a Resist Shock (percent, may be negative
    /// for a weakness): never below none.
    float afterShockResistance(float damage, float resistShock);
    /// Health drain moves from the victim to the caster each second: 4 + 4 × level.
    float forceDrainAmount(int level);

    // --- Timed effects (Morrowind magic effects, shown with the others) ---

    /// The Morrowind magic effects Force effects are made of.
    enum class ForceMagicEffect
    {
        FortifySpeed,
        FortifyStrength,
        FortifyAttack,
        NightEye,
        DetectAnimal,
        Shield,
        ResistShock,
        SpellAbsorption,
        Calm,
    };
    struct ForceEffectPart
    {
        ForceMagicEffect mEffect;
        float mMagnitude = 0.f;
    };
    struct ForceEffect
    {
        std::vector<ForceEffectPart> mParts;
        float mDuration = 0.f; ///< seconds
    };

    /// What speed, sense, protect, absorb and rage do to the user, and mind
    /// trick to its victim, at a level (empty for other powers):
    /// - speed: Fortify Speed 30 + 30 × level for 6 + 2 × level s;
    /// - sense: Night Eye 20 + 20 × level and Detect Animal 100 + 100 × level
    ///   for 20 + 10 × level s;
    /// - protect: Shield 10 + 10 × level and Resist Shock 20 × level for
    ///   10 + 5 × level s;
    /// - absorb: Spell Absorption 15 × level for 10 + 5 × level s (and
    ///   hostile Force powers, see `absorbs`);
    /// - rage: Fortify Strength 10 + 10 × level, Fortify Speed 10 × level and
    ///   Fortify Attack 10 × level for 8 + 4 × level s;
    /// - mind trick: Calm 30 + 30 × level for 5 + 5 × level s.
    ForceEffect forceEffect(ForcePower power, int level);

    /// The absorb level a Spell Absorption magnitude from `forceEffect(Absorb)` stands for.
    int absorbLevelFromMagnitude(float magnitude);

    /// Chance a mind trick takes: 0.6 + (caster Mysticism - victim Willpower)
    /// / 100, within 0.2 - 0.95.
    float mindTrickChance(float casterMysticism, float victimWillpower);

    // --- Saber throw ---

    /// The thrown saber flies at `sSaberThrowSpeed`, spinning
    /// `sSaberThrowSpin` radians a second, out to `forcePowerReach` or the
    /// first wall, then back to the thrower's hand; it is caught within
    /// `sSaberThrowCatch` units, or after `sSaberThrowMaxTime`. It hits each
    /// actor once a way, within `sSaberThrowHitRadius` of the actor's body,
    /// for `saberThrowDamage` health and `sSaberThrowFatigue` fatigue.
    inline constexpr float sSaberThrowSpeed = 1000.f;
    inline constexpr float sSaberThrowSpin = 18.85f;
    inline constexpr float sSaberThrowCatch = 50.f;
    inline constexpr float sSaberThrowHitRadius = 25.f;
    inline constexpr float sSaberThrowFatigue = 5.f;
    inline constexpr float sSaberThrowMaxTime = 4.f;
    /// Weapon damage (the saber's best slash) × (0.5 + 0.25 × level).
    float saberThrowDamage(float weaponDamage, int level);

    // --- Breaking a grip ---

    /// A gripped Force user who knows push may spend a push's Force to break
    /// free. The chance: certain with push at the grip's level or better, a
    /// half one level below it, a quarter two below; none without push.
    float gripBreakChance(int pushLevel, int gripLevel);

    // --- NPCs ---

    inline constexpr std::size_t sForcePowerCount = static_cast<std::size_t>(ForcePower::SaberThrow) + 1;

    /// Below this Mysticism (and of neither side, with no lightsaber) an NPC
    /// has no feel for the Force and never uses it.
    inline constexpr float sAiForceSensitive = 5.f;
    /// From this Mysticism, or with a side or a lightsaber, an NPC uses the
    /// Force whatever it fights with; others only with a melee weapon drawn.
    inline constexpr float sAiForceAdept = 25.f;
    bool aiUsesForce(float mysticism, bool ofASide, bool lightsaber, bool meleeDrawn);

    /// What an NPC in a fight sees when it considers a power.
    struct AiForceInput
    {
        float mDistance = 0.f; ///< to its combat target
        bool mFacing = false; ///< the target is within `sForceConeCos` ahead
        float mMysticism = 0.f;
        std::array<int, sForcePowerCount> mLevels{}; ///< by ForcePower: 0 for one it does not know or will not use
        std::array<float, sForcePowerCount> mCosts{}; ///< what each costs this NPC to start
        unsigned mActive = 0; ///< its own timed effects still running (`forcePowerBit` each)
        float mHealthFraction = 1.f;
        float mForce = 0.f;
        bool mSaberDrawn = false; ///< a saber (or a melee weapon swung as one) in hand
        int mEnemies = 1; ///< enemies near it, its target among them
        bool mTargetPlayer = false; ///< nobody tricks the player's mind
        bool mTargetSaber = false; ///< the target has a saber drawn
        bool mTargetRanged = false; ///< the target has a bow, a blaster or a spell ready
        bool mTargetSwinging = false;
        bool mTargetDown = false; ///< knocked down or out
        int mTargetAbsorb = 0; ///< level of the target's Force absorb, 0 without one
        bool mTargetCasting = false; ///< the target is using a hostile power now
        float mTargetSinceHostile = 1000.f; ///< seconds since it last did
        int mRank = -1; ///< a saber fighter's rank (jediai.hpp): what it uses at all goes by it; under 0, no such limit
        float mRoll = 0.f; ///< a uniform 0..1 draw
    };

    /// Sets the levels and costs of every power as `forcePowerLevel` and
    /// `forcePowerCost` list them for the input's Mysticism.
    void setAiForcePowers(AiForceInput& input);

    /// How likely an NPC is to use each power at one consideration, out of
    /// those it knows and can afford (Jediwind design; docs, "NPCs and the
    /// Force"). In the order they are tried; together never over
    /// `sAiForceMaxChance`. `frequency` is the setting "npc force powers".
    struct AiForceOption
    {
        ForcePower mPower = ForcePower::None;
        float mChance = 0.f;
    };
    std::vector<AiForceOption> aiForceOptions(const AiForceInput& input, float frequency = 1.f);
    inline constexpr float sAiForceMaxChance = 0.8f;

    /// The power an NPC uses, decided about once a second, and at once when
    /// its target starts a hostile power: `aiForceOptions` picked by the roll,
    /// None most of the time.
    ForcePower chooseAiForcePower(const AiForceInput& input, float frequency = 1.f);

    /// Chance, at each consideration, that a gripped NPC who can tries to
    /// break free, from its Mysticism: 25% at 0, 50% at 50, 75% at 100.
    float aiGripBreakChance(float mysticism);
    /// Seconds a gripped NPC is held before it first tries, and between tries.
    inline constexpr float sAiGripBreakInterval = 0.6f;
    /// A hostile power this many seconds ago still makes an NPC wary (absorb).
    inline constexpr float sAiForceWary = 10.f;
    inline constexpr float sAiForceInterval = 1.f;
}

#endif
