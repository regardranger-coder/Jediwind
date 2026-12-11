#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_SKILLS_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_SKILLS_H

namespace Jediwind::Combat
{
    /// How fast saber swings play (Jediwind design), as a playback speed:
    /// 1 for a lightsaber (Morrowind speed 1.5, `sReferenceWeaponSpeed`) at
    /// skill 50 and full fatigue. The weapon's Morrowind speed counts relative
    /// to the saber, as the square root of the ratio clamped to 0.8 - 1.15: a
    /// speed-1 longsword swings at 0.82, a speed-2.5 dagger at 1.15. Weapon
    /// skill gives 0.9 (skill 0) through 1 (skill 50) to 1.15 (skill 100).
    /// Morrowind's fatigue term (0.75 exhausted to 1.25 fresh with the default
    /// settings) slows an exhausted fighter by up to 8%.
    inline constexpr float sReferenceWeaponSpeed = 1.5f;
    inline constexpr float sSwingSpeedMin = 0.7f;
    inline constexpr float sSwingSpeedMax = 1.4f;
    float swingSpeed(float weaponSpeed, float weaponSkill, float fatigueTerm);

    /// Jedi Academy moves that train a Morrowind skill when the player makes them.
    enum class TrainedMove
    {
        Flip,
        Aerial,
        Roll,
        WallMove,
        KickHit,
        ForcePower,
    };

    enum class TrainedSkill
    {
        Acrobatics,
        HandToHand,
        Mysticism,
    };

    /// The skill a move trains (Jediwind design): acrobatic moves train
    /// Acrobatics, a kick that lands trains Hand-to-hand, a Force power
    /// trains Mysticism.
    TrainedSkill trainedSkill(TrainedMove move);

    /// The extra factor for Morrowind's skill gain (Jediwind design), on top
    /// of the use's own gain (a jump for Acrobatics, a hit for Hand-to-hand):
    /// harder moves teach more. A roll 0.5, a flip or a kick 1, an aerial 1.5,
    /// a wall move 2, a Force power 1.
    float trainingFactor(TrainedMove move);
}

#endif
