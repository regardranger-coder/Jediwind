#include "force.hpp"

#include <components/misc/constants.hpp>

#include "specialmove.hpp"
#include "jediai.hpp"

#include <algorithm>
#include <cmath>
#include <array>
#include <utility>

namespace Jediwind::Combat
{
    namespace
    {
        constexpr std::array<std::pair<ForcePower, std::string_view>, 14> sNames{ {
            { ForcePower::Push, "push" },
            { ForcePower::Pull, "pull" },
            { ForcePower::Jump, "jump" },
            { ForcePower::Heal, "heal" },
            { ForcePower::Speed, "speed" },
            { ForcePower::Sense, "sense" },
            { ForcePower::MindTrick, "mindtrick" },
            { ForcePower::Protect, "protect" },
            { ForcePower::Absorb, "absorb" },
            { ForcePower::Grip, "grip" },
            { ForcePower::Lightning, "lightning" },
            { ForcePower::Drain, "drain" },
            { ForcePower::Rage, "rage" },
            { ForcePower::SaberThrow, "saberthrow" },
        } };

        float levelOf(float mysticism, float first, float second)
        {
            if (mysticism >= sForceLevel3)
                return 3;
            if (mysticism >= second)
                return 2;
            return mysticism >= first ? 1 : 0;
        }
    }

    const std::vector<ForcePower>& allForcePowers()
    {
        static const std::vector<ForcePower> powers = [] {
            std::vector<ForcePower> result;
            for (const auto& [power, name] : sNames)
                result.push_back(power);
            return result;
        }();
        return powers;
    }

    ForcePower forcePowerFromName(std::string_view name)
    {
        for (const auto& [power, powerName] : sNames)
            if (powerName == name)
                return power;
        return ForcePower::None;
    }

    std::string_view forcePowerName(ForcePower power)
    {
        for (const auto& [p, name] : sNames)
            if (p == power)
                return name;
        return {};
    }

    bool isChannelledForcePower(ForcePower power)
    {
        return power == ForcePower::Grip || power == ForcePower::Lightning || power == ForcePower::Drain;
    }

    bool isHostileForcePower(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
            case ForcePower::Pull:
            case ForcePower::MindTrick:
            case ForcePower::Grip:
            case ForcePower::Lightning:
            case ForcePower::Drain:
                return true;
            default:
                return false;
        }
    }

    bool isForceBuff(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Speed:
            case ForcePower::Sense:
            case ForcePower::Protect:
            case ForcePower::Absorb:
            case ForcePower::Rage:
                return true;
            default:
                return false;
        }
    }

    bool needsSaber(ForcePower power)
    {
        return power == ForcePower::SaberThrow;
    }

    float maxForce(float willpower, float mysticism)
    {
        return 50.f + 0.5f * std::max(willpower, 0.f) + 0.5f * std::max(mysticism, 0.f);
    }

    float forceRegen(float willpower)
    {
        return 5.f + std::max(willpower, 0.f) / 10.f;
    }

    float forceRestoredByRest(float willpower, float seconds)
    {
        return forceRegen(willpower) * std::max(seconds, 0.f);
    }

    bool isBasicForcePower(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
            case ForcePower::Pull:
            case ForcePower::Jump:
            case ForcePower::Heal:
            case ForcePower::Speed:
            case ForcePower::Sense:
            case ForcePower::SaberThrow:
                return true;
            default:
                return false;
        }
    }

    int forcePowerLevel(ForcePower power, float mysticism)
    {
        if (power == ForcePower::None)
            return 0;
        if (isBasicForcePower(power))
            return static_cast<int>(levelOf(mysticism, -1.f, sForceLevel2Basic));
        return static_cast<int>(levelOf(mysticism, sForceLevelAdvanced, sForceLevel2Advanced));
    }

    int forcePowerLevel(ForcePower power, float mysticism, bool taught)
    {
        const int level = forcePowerLevel(power, mysticism);
        return (taught && power != ForcePower::None) ? std::max(level, 1) : level;
    }

    unsigned forcePowerBit(ForcePower power)
    {
        return power == ForcePower::None ? 0u : 1u << static_cast<unsigned>(power);
    }

    float forcePowerCost(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
            case ForcePower::Pull:
            case ForcePower::SaberThrow:
                return 20.f;
            case ForcePower::Jump:
                return 15.f;
            case ForcePower::Heal:
                return 35.f;
            case ForcePower::Speed:
            case ForcePower::MindTrick:
                return 25.f;
            case ForcePower::Sense:
            case ForcePower::Grip:
            case ForcePower::Lightning:
                return 10.f;
            case ForcePower::Protect:
            case ForcePower::Absorb:
                return 30.f;
            case ForcePower::Drain:
                return 5.f;
            case ForcePower::Rage:
                return 40.f;
            case ForcePower::None:
                break;
        }
        return 0.f;
    }

    float forceChannelCost(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Grip:
                return 8.f;
            case ForcePower::Lightning:
                return 12.f;
            case ForcePower::Drain:
                return 5.f;
            default:
                return 0.f;
        }
    }

    float forceChannelTime(ForcePower power, int level)
    {
        switch (power)
        {
            case ForcePower::Grip:
                return 1.f + level;
            case ForcePower::Lightning:
            case ForcePower::Drain:
                return 1.f + 0.5f * level;
            default:
                return 0.f;
        }
    }

    std::string forcePowerSequence(ForcePower power, Direction direction, int level)
    {
        switch (power)
        {
            case ForcePower::Push:
                return "BOTH_FORCEPUSH";
            case ForcePower::Pull:
                return "BOTH_FORCEPULL";
            case ForcePower::Heal:
                return "BOTH_FORCEHEAL_QUICK";
            case ForcePower::Jump:
                return forceJumpSequences(direction).mStart;
            case ForcePower::MindTrick:
                return "BOTH_MINDTRICK1";
            case ForcePower::Protect:
                return "BOTH_FORCE_PROTECT_FAST";
            case ForcePower::Absorb:
                return "BOTH_FORCE_ABSORB";
            case ForcePower::Rage:
                return "BOTH_FORCE_RAGE";
            case ForcePower::SaberThrow:
                return "BOTH_SABERTHROW1START";
            case ForcePower::Grip:
            case ForcePower::Lightning:
            case ForcePower::Drain:
                return forceChannelSequences(power, level).mStart;
            case ForcePower::Speed:
            case ForcePower::Sense:
            case ForcePower::None:
                break;
        }
        return {};
    }

    ForceChannelSequences forceChannelSequences(ForcePower power, int level)
    {
        switch (power)
        {
            case ForcePower::Grip:
                return { "BOTH_FORCEGRIP1", "BOTH_FORCEGRIP_HOLD", "BOTH_FORCEGRIP_RELEASE" };
            case ForcePower::Lightning:
                if (level >= 3)
                    return { "BOTH_FORCE_2HANDEDLIGHTNING_START", "BOTH_FORCE_2HANDEDLIGHTNING_HOLD",
                        "BOTH_FORCE_2HANDEDLIGHTNING_RELEASE" };
                return { "BOTH_FORCELIGHTNING_START", "BOTH_FORCELIGHTNING_HOLD", "BOTH_FORCELIGHTNING_RELEASE" };
            case ForcePower::Drain:
                return { "BOTH_FORCE_DRAIN_START", "BOTH_FORCE_DRAIN_HOLD", "BOTH_FORCE_DRAIN_RELEASE" };
            default:
                return {};
        }
    }

    JumpSequences forceJumpSequences(Direction direction)
    {
        std::string_view suffix;
        switch (direction)
        {
            case Direction::Back:
                suffix = "BACK";
                break;
            case Direction::Left:
                suffix = "LEFT";
                break;
            case Direction::Right:
                suffix = "RIGHT";
                break;
            case Direction::Up:
            case Direction::Forward:
                break;
        }
        const std::string s(suffix);
        return { "BOTH_FORCEJUMP" + s + "1", "BOTH_FORCEINAIR" + s + "1", "BOTH_FORCELAND" + s + "1" };
    }

    float forcePowerReleaseTime(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
            case ForcePower::Pull:
                return 0.25f;
            case ForcePower::Absorb:
                return 0.1f; // quick enough to meet a power already on its way
            case ForcePower::Heal:
            case ForcePower::MindTrick:
            case ForcePower::Protect:
            case ForcePower::Rage:
            case ForcePower::Grip:
            case ForcePower::Drain:
                return 0.3f;
            case ForcePower::Lightning:
                return 0.15f;
            case ForcePower::SaberThrow:
                return 0.45f;
            case ForcePower::Jump:
            case ForcePower::Speed:
            case ForcePower::Sense:
            case ForcePower::None:
                break;
        }
        return 0.f;
    }

    float forceReach(float mysticism)
    {
        return 300.f + 3.f * std::clamp(mysticism, 0.f, 100.f);
    }

    float forcePowerReach(ForcePower power, float mysticism, int level)
    {
        switch (power)
        {
            case ForcePower::Grip:
            case ForcePower::Drain:
                return 0.5f * forceReach(mysticism);
            case ForcePower::Lightning:
                return 0.6f * forceReach(mysticism);
            case ForcePower::SaberThrow:
                return 400.f + 200.f * level;
            default:
                return forceReach(mysticism);
        }
    }

    float forcePowerConeCos(ForcePower power, int level)
    {
        return power == ForcePower::Lightning && level >= 3 ? 0.5f : sForceConeCos;
    }

    bool forcePowerTakesAll(ForcePower power, int level)
    {
        switch (power)
        {
            case ForcePower::Push:
            case ForcePower::Pull:
            case ForcePower::Lightning:
                return level >= 2;
            case ForcePower::MindTrick:
                return level >= 3;
            default:
                return false;
        }
    }

    float forceKnockdownChance(float casterMysticism, float victimWillpower)
    {
        return std::clamp(0.5f + (casterMysticism - victimWillpower) / 100.f, 0.1f, 0.9f);
    }

    bool resistsPush(int victimLevel, int casterLevel)
    {
        return victimLevel > 0 && victimLevel >= casterLevel;
    }

    bool absorbs(int absorbLevel, int powerLevel)
    {
        return absorbLevel > 0 && absorbLevel >= powerLevel;
    }

    float absorbedForce(ForcePower power)
    {
        return 0.5f * forcePowerCost(power);
    }

    float forceShoveTime(ForcePower power, float distance)
    {
        if (power == ForcePower::Push)
            return sForceShoveTime;
        if (power == ForcePower::Pull)
            return std::clamp((distance - sForcePullStop) / sForceShoveSpeed, 0.f, sForceShoveTime);
        return 0.f;
    }

    float forceHealAmount(float mysticism)
    {
        return 10.f + 0.4f * std::clamp(mysticism, 0.f, 100.f);
    }

    WallVelocity forceJumpVelocity(Direction direction, float mysticism)
    {
        WallVelocity v;
        v.mUp = 450.f + 2.f * std::clamp(mysticism, 0.f, 100.f);
        constexpr float horizontal = 250.f;
        switch (direction)
        {
            case Direction::Forward:
                v.mForward = horizontal;
                break;
            case Direction::Back:
                v.mForward = -horizontal;
                break;
            case Direction::Left:
                v.mRight = -horizontal;
                break;
            case Direction::Right:
                v.mRight = horizontal;
                break;
            case Direction::Up:
                break;
        }
        return v;
    }

    float vaultAirTime()
    {
        constexpr float gravity = Constants::GravityConst * Constants::UnitsPerMeter;
        // The flight, the rest of the rise, and the fall from the top.
        const float height = sVaultUp * sForceJumpTime + sVaultUp * sVaultUp / (2.f * gravity);
        return sForceJumpTime + sVaultUp / gravity + std::sqrt(2.f * height / gravity);
    }

    WallVelocity vaultVelocity(float distance)
    {
        WallVelocity v;
        v.mUp = sVaultUp;
        v.mForward = std::max(distance, 0.f) / vaultAirTime();
        return v;
    }

    float forceGripDamage(int level)
    {
        return level >= 2 ? 8.f * (level - 1) : 0.f;
    }

    float forceLightningDamage(int level)
    {
        return level > 0 ? 6.f + 6.f * level : 0.f;
    }

    float afterShockResistance(float damage, float resistShock)
    {
        return std::max(0.f, damage * (1.f - resistShock / 100.f));
    }

    float forceDrainAmount(int level)
    {
        return level > 0 ? 4.f + 4.f * level : 0.f;
    }

    ForceEffect forceEffect(ForcePower power, int level)
    {
        ForceEffect effect;
        if (level <= 0)
            return effect;
        const float l = static_cast<float>(level);
        switch (power)
        {
            case ForcePower::Speed:
                effect.mParts = { { ForceMagicEffect::FortifySpeed, 30.f + 30.f * l } };
                effect.mDuration = 6.f + 2.f * l;
                break;
            case ForcePower::Sense:
                effect.mParts = { { ForceMagicEffect::NightEye, 20.f + 20.f * l },
                    { ForceMagicEffect::DetectAnimal, 100.f + 100.f * l } };
                effect.mDuration = 20.f + 10.f * l;
                break;
            case ForcePower::Protect:
                effect.mParts
                    = { { ForceMagicEffect::Shield, 10.f + 10.f * l }, { ForceMagicEffect::ResistShock, 20.f * l } };
                effect.mDuration = 10.f + 5.f * l;
                break;
            case ForcePower::Absorb:
                effect.mParts = { { ForceMagicEffect::SpellAbsorption, 15.f * l } };
                effect.mDuration = 10.f + 5.f * l;
                break;
            case ForcePower::Rage:
                effect.mParts = { { ForceMagicEffect::FortifyStrength, 10.f + 10.f * l },
                    { ForceMagicEffect::FortifySpeed, 10.f * l }, { ForceMagicEffect::FortifyAttack, 10.f * l } };
                effect.mDuration = 8.f + 4.f * l;
                break;
            case ForcePower::MindTrick:
                effect.mParts = { { ForceMagicEffect::Calm, 30.f + 30.f * l } };
                effect.mDuration = 5.f + 5.f * l;
                break;
            default:
                break;
        }
        return effect;
    }

    int absorbLevelFromMagnitude(float magnitude)
    {
        return std::clamp(static_cast<int>(magnitude / 15.f + 0.5f), 0, 3);
    }

    float mindTrickChance(float casterMysticism, float victimWillpower)
    {
        return std::clamp(0.6f + (casterMysticism - victimWillpower) / 100.f, 0.2f, 0.95f);
    }

    float saberThrowDamage(float weaponDamage, int level)
    {
        return std::max(weaponDamage, 0.f) * (0.5f + 0.25f * level);
    }

    float gripBreakChance(int pushLevel, int gripLevel)
    {
        if (pushLevel <= 0)
            return 0.f;
        const int below = gripLevel - pushLevel;
        return below <= 0 ? 1.f : below == 1 ? 0.5f : 0.25f;
    }

    bool aiUsesForce(float mysticism, bool ofASide, bool lightsaber, bool meleeDrawn)
    {
        if (ofASide || lightsaber)
            return true;
        return mysticism >= (meleeDrawn ? sAiForceSensitive : sAiForceAdept);
    }

    void setAiForcePowers(AiForceInput& input)
    {
        for (const ForcePower power : allForcePowers())
        {
            const auto i = static_cast<std::size_t>(power);
            input.mLevels[i] = forcePowerLevel(power, input.mMysticism);
            input.mCosts[i] = forcePowerCost(power);
        }
    }

    std::vector<AiForceOption> aiForceOptions(const AiForceInput& in, float frequency)
    {
        std::vector<AiForceOption> options;
        const float scale = std::max(frequency, 0.f) * aiSkillFactor(in.mMysticism);
        const auto level = [&](ForcePower power) { return in.mLevels[static_cast<std::size_t>(power)]; };
        const auto inReach = [&](ForcePower power) {
            return in.mDistance <= forcePowerReach(power, in.mMysticism, level(power));
        };
        const auto consider = [&](ForcePower power, float chance) {
            if (chance <= 0.f || scale <= 0.f || level(power) <= 0
                || in.mForce < in.mCosts[static_cast<std::size_t>(power)])
                return;
            if (isForceBuff(power) && (in.mActive & forcePowerBit(power)) != 0)
                return;
            // A target seen under absorb drinks the power in: not worth it.
            if (isHostileForcePower(power) && absorbs(in.mTargetAbsorb, level(power)))
                return;
            options.push_back({ power, chance * scale });
        };
        const bool crowded = in.mEnemies >= 2;
        const bool badlyHurt = in.mHealthFraction < 0.35f;
        const bool hurt = in.mHealthFraction < 0.6f;

        // Answer the target's own powers, then stay alive.
        consider(ForcePower::Absorb,
            in.mTargetCasting ? 0.5f : in.mTargetSinceHostile < sAiForceWary ? 0.15f : 0.f);
        consider(ForcePower::Heal, badlyHurt ? 0.4f : hurt ? 0.12f : 0.f);
        const bool drainable = (in.mRank < 0 || jediUsesRangedForce(in.mRank)) && in.mFacing && inReach(ForcePower::Drain);
        consider(ForcePower::Drain, drainable ? (badlyHurt ? 0.3f : hurt ? 0.12f : 0.04f) : 0.f);
        consider(ForcePower::Protect, (hurt ? 0.12f : 0.f) + (in.mTargetRanged ? 0.06f : 0.f));
        consider(ForcePower::Rage, hurt ? 0.1f : 0.04f);
        consider(ForcePower::Speed, in.mDistance > 400.f ? 0.1f : 0.02f);
        // A saber fighter's rank says which of the aimed powers it uses at all (Jedi Academy's grunt and
        // acrobat use none, its Force user and the high ranks all, its fencer only the throw).
        const bool ranged = in.mRank < 0 || jediUsesRangedForce(in.mRank);
        const bool pushes = in.mRank < 0 || jediPushesAttackers(in.mRank);
        const bool throws = in.mRank < 0 || jediThrowsSaber(in.mRank);
        if (in.mFacing)
        {
            const float pushReach = forcePowerReach(ForcePower::Push, in.mMysticism, level(ForcePower::Push));
            const bool close = in.mDistance <= 0.6f * pushReach;
            if (close && !in.mTargetDown && pushes)
                consider(ForcePower::Push,
                    0.1f + (in.mTargetSwinging ? 0.06f : 0.f)
                        + (crowded && forcePowerTakesAll(ForcePower::Push, level(ForcePower::Push)) ? 0.06f : 0.f));
            if (ranged && !close && inReach(ForcePower::Pull) && !in.mTargetDown)
                consider(ForcePower::Pull, in.mTargetRanged ? 0.2f : 0.1f);
            if (ranged && inReach(ForcePower::Grip) && !in.mTargetDown) // no grip on one who cannot even try to break it
                consider(ForcePower::Grip, 0.07f);
            if (ranged && inReach(ForcePower::Lightning))
                consider(ForcePower::Lightning, crowded ? 0.14f : 0.08f);
            if (!in.mTargetPlayer && !in.mTargetSaber && inReach(ForcePower::MindTrick))
                consider(ForcePower::MindTrick, (hurt ? 0.12f : 0.f) + (crowded ? 0.08f : 0.f));
            if (throws && in.mSaberDrawn && in.mDistance >= 250.f && inReach(ForcePower::SaberThrow))
                consider(ForcePower::SaberThrow, in.mTargetRanged ? 0.14f : 0.08f);
        }

        float total = 0.f;
        for (const AiForceOption& option : options)
            total += option.mChance;
        if (total > sAiForceMaxChance)
            for (AiForceOption& option : options)
                option.mChance *= sAiForceMaxChance / total;
        return options;
    }

    ForcePower chooseAiForcePower(const AiForceInput& input, float frequency)
    {
        float roll = input.mRoll;
        for (const AiForceOption& option : aiForceOptions(input, frequency))
        {
            if (roll < option.mChance)
                return option.mPower;
            roll -= option.mChance;
        }
        return ForcePower::None;
    }

    float aiGripBreakChance(float mysticism)
    {
        return 0.5f * aiSkillFactor(mysticism);
    }

    std::string forcePowerSound(ForcePower power)
    {
        switch (power)
        {
            case ForcePower::Push:
                return "sound/weapons/force/push.mp3";
            case ForcePower::Pull:
                return "sound/weapons/force/pull.mp3";
            case ForcePower::Jump:
                return "sound/weapons/force/jump.mp3";
            case ForcePower::Heal:
                return "sound/weapons/force/heal.wav";
            case ForcePower::Speed:
                return "sound/weapons/force/speed.mp3";
            case ForcePower::Sense:
                return "sound/weapons/force/see.mp3";
            case ForcePower::MindTrick:
                return "sound/weapons/force/distract.wav";
            case ForcePower::Protect:
                return "sound/weapons/force/protect.mp3";
            case ForcePower::Absorb:
                return "sound/weapons/force/absorb.mp3";
            case ForcePower::Grip:
                return "sound/weapons/force/grip.mp3";
            case ForcePower::Lightning:
                return "sound/weapons/force/lightning.mp3";
            case ForcePower::Drain:
                return "sound/weapons/force/drain.mp3";
            case ForcePower::Rage:
                return "sound/weapons/force/rage.mp3";
            case ForcePower::SaberThrow:
                return std::string(sSaberSpinSound);
            case ForcePower::None:
                break;
        }
        return {};
    }

    std::string lightningHitSound(int variant)
    {
        return "sound/weapons/force/lightninghit" + std::to_string(1 + std::clamp(variant, 0, 2)) + ".mp3";
    }
}
