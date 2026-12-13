#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_SPECIALMOVE_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_SPECIALMOVE_H

#include "saberstyle.hpp"

#include <string>
#include <string_view>

namespace Jediwind::Combat
{
    /// Jedi Academy saber special moves that stay on the ground. Jump attacks
    /// (Death From Above, flips, butterflies) wait for acrobatics.
    enum class SpecialMove
    {
        None,
        Lunge, ///< fast style: a low lunge forward with a rising thrust
        BackAttack, ///< a reverse stab at an enemy behind
        Kata, ///< each style's long multi-strike flourish
        StabDown, ///< a downward stab at an enemy lying on the ground
        JumpAttack, ///< an attack begun in the air (acrobatics.hpp: jumpAttackSequence)
        Kick, ///< a kick (acrobatics.hpp); hits with the foot, not the blade
        RollStab, ///< an attack during a roll: the roll ends in a rising stab (BOTH_ROLL_STAB)
        StrikeSides, ///< two sabers: a cut to either side at once, with an enemy on both
        StrikeFrontBack, ///< two sabers: ahead and behind at once, with an enemy on both
        Twirl, ///< two sabers or the staff whirled in front of the body: their move where the fast style lunges
        PullAttack, ///< a single saber: run through, or cut, someone the Force is pulling in
    };

    /// A special move asked for by name (the player's kata and kick keys, Lua's
    /// types.Actor.requestJediwindSpecial): "kata", "lunge", "twirl", "backstab",
    /// "kick" (the staff's); None for any other name.
    SpecialMove specialMoveFromName(std::string_view name);

    /// What the attacker is doing and what is around it when an attack begins.
    struct SpecialInput
    {
        bool mSneaking = false;
        bool mAltAttack = false; ///< the alternate attack pressed with attack (Jedi Academy's kata input)
        float mRight = 0.f; ///< movement input, -1..1
        float mForward = 0.f; ///< movement input, -1..1
        bool mEnemyBehind = false; ///< a hostile actor close behind
        bool mEnemyAhead = false; ///< a hostile actor within sSurroundReach in front, and so on
        bool mEnemyLeft = false;
        bool mEnemyRight = false;
        bool mDownedEnemyAhead = false; ///< a hostile actor knocked down close in front
        float mFatigue = 0.f; ///< current fatigue points
        float mSkill = 50.f; ///< weapon skill, 0..100 (the AI's chances scale with it)
    };

    /// How near enemies on two sides must be for a move that strikes both.
    inline constexpr float sSurroundReach = 150.f;

    /// The player's special move for an attack that begins, or goes on from
    /// another, with `input`: Jedi Academy's controls. Straight forward at a
    /// downed enemy, a stab down; crouching forward with the fast style, a
    /// lunge, and with two sabers or the staff, the twirl; straight back with an enemy behind, a back attack; with
    /// two sabers and an enemy on either side, or in front and behind, a strike at
    /// both; the alternate attack with attack, the style's kata. None if the
    /// attacker lacks the fatigue for it.
    SpecialMove chooseSpecialMove(SaberStyle style, const SpecialInput& input);

    /// An AI attacker's special move. AI never sneaks, so the stab down and
    /// back attack follow the situation alone; otherwise `roll` (0..1) gives a
    /// fast-style lunge 25% of the time at 100 to 250 units from its target
    /// (the medium and strong styles lunge too from weapon skill 50, up to 8%
    /// at 100), else a kata 8% of the time, and the twirl another 8% with two sabers or the
    /// staff within sTwirlReach. Those chances are at skill 50; they scale by `aiSkillFactor` (half at 0, 1.5 times at 100).
    SpecialMove chooseAiSpecialMove(
        SaberStyle style, const SpecialInput& input, float distanceToTarget, float roll);

    /// How an NPC's weapon skill scales its chance of a special move: 0.5 at
    /// skill 0, 1 at 50, 1.5 at 100 and above.
    float aiSkillFactor(float skill);

    /// The Jedi Academy sequence of a move for a style (empty if none). `crouched`
    /// makes the medium and strong styles' and two sabers' back attack a low one.
    std::string specialSequence(SaberStyle style, SpecialMove move, bool crouched = false);

    /// How near its target an NPC twirls.
    inline constexpr float sTwirlReach = 150.f;

    /// The staff's kata can be rolled out of: between these many seconds before its end
    /// (Jedi Academy's times), holding a direction rolls that way.
    inline constexpr float sKataRollFrom = 0.7f;
    inline constexpr float sKataRollUntil = 0.25f;
    /// Whether the move of this style may end in a roll now, `left` seconds before its end.
    bool specialRollsOut(SaberStyle style, SpecialMove move, float left);

    /// Fatigue spent on the move (Jediwind design; Jedi Academy spends Force).
    float specialFatigueCost(SpecialMove move);

    /// Forward speed the move carries the attacker at, `elapsed` seconds in
    /// (Morrowind units per second): the lunge, the roll stab, and the staff's kata, which
    /// walks into its enemy for the first 1.25 s.
    float specialForwardSpeed(SaberStyle style, SpecialMove move, float elapsed);

    /// Seconds before the move's blade can hit the same actor again: a kata
    /// and a twirl strike repeatedly, the others hit each actor once.
    float specialRehitDelay(SpecialMove move);

    /// Seconds into the move before its blade can hit at all: a kata winds
    /// up first, so a blade that starts inside an enemy does not strike at once.
    float specialFirstHitDelay(SpecialMove move);
}

#endif
