#ifndef OPENMW_COMPONENTS_JEDIWIND_COMBAT_SABERCHAIN_H
#define OPENMW_COMPONENTS_JEDIWIND_COMBAT_SABERCHAIN_H

#include "saberstyle.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Jediwind::Combat
{
    /// Where the blade is, seen from the attacker (Jedi Academy names these
    /// positions with two characters: "T_", "TR", "_R", "BR", "B_", "BL", "_L", "TL").
    enum class Quadrant
    {
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left,
        TopLeft,
    };

    /// The two-character token Jedi Academy sequence names use for a quadrant.
    std::string_view quadrantToken(Quadrant quadrant);

    /// The same place seen by someone facing the swinger: left and right swap.
    Quadrant mirrored(Quadrant quadrant);

    /// Where a defender guards against a swing that starts at `attackFrom`
    /// (attacker's frame): the mirrored start. Jedi Academy has guard poses
    /// only for the top and the four corners, so a horizontal slash is met
    /// high on its side and the (unused) bottom low on the left.
    Quadrant parryQuadrant(Quadrant attackFrom);

    /// One saber swing: the blade travels from one quadrant to another. Jedi
    /// Academy has seven per style: top to bottom, the four diagonals and the
    /// two horizontals (nothing starts at the bottom).
    struct Swing
    {
        Quadrant mFrom = Quadrant::Top;
        Quadrant mTo = Quadrant::Bottom;

        bool operator==(const Swing&) const = default;
    };

    /// Chooses the swing from the attacker's movement input (actor frame:
    /// `right` > 0 strafes right, `forward` > 0 moves forward; each -1..1).
    /// Moving toward a side swings toward that side: forward is an overhead
    /// chop, right a left-to-right slash, forward-right a top-left to
    /// bottom-right diagonal, back-left a rising bottom-right to top-left one.
    /// Straight back alternates the two rising diagonals by `slashIndex`.
    /// Without movement the Morrowind attack type decides: chop is overhead,
    /// thrust rises from the bottom right, slashes alternate left/right.
    Swing swingForDirection(float right, float forward, SwingKind fallback, unsigned slashIndex);

    /// The swing that follows `last` in a held attack, so a held direction flows
    /// instead of repeating one swing: the direction's own swing, or, when that
    /// was the last one, the same cut back the other way (the blade is already
    /// there). An overhead chop has no way back; a forward diagonal follows it,
    /// its side alternating with `slashIndex`.
    Swing flowSwing(const Swing& last, float right, float forward, SwingKind fallback, unsigned slashIndex);

    /// The third of three side slashes that alternate (left, right, left or right, left, right) is
    /// the combo's finisher, as in Jedi Academy: in place of a third flat cut the blade comes round
    /// over the head and down to the side it was going (left: top right to bottom left). `last` and
    /// `beforeLast` are the two swings before `next`, if recent. Any other `next` comes back as it is.
    Swing comboSwing(const std::optional<Swing>& beforeLast, const std::optional<Swing>& last, const Swing& next);

    /// Sequence names for a style (empty for SaberStyle::None).
    std::string attackSequence(SaberStyle style, Swing swing); ///< BOTH_A<n>_<from>_<to>
    std::string startSequence(SaberStyle style, Quadrant to); ///< ready pose -> swing start
    std::string returnSequence(SaberStyle style, Quadrant from); ///< swing end -> ready pose
    std::string transitionSequence(SaberStyle style, Quadrant from, Quadrant to); ///< BOTH_T<n>_<from>_<to>
    /// BOTH_B<n>_<at>___: a blade stopped mid-swing springs back to where the
    /// swing started (`at`, the swing's start quadrant).
    std::string bounceSequence(SaberStyle style, Quadrant at);
    /// BOTH_P<r>_S<r>_<guard>: guard pose covering `guard` (defender's frame);
    /// r is 7 for the staff, 1 for the single-blade styles.
    std::string parrySequence(SaberStyle style, Quadrant guard);
    /// BOTH_K<r>_S<r>_<guard>: a knock-away, the parry that beats the attacker's
    /// blade aside instead of just stopping it (Jedi Academy has them for the
    /// same guards as the parries, and for the bottom).
    std::string knockAwaySequence(SaberStyle style, Quadrant guard);
    /// BOTH_H<r>_S<r>_<at>: the attacker's blade thrown back from where its swing
    /// started (`at`, the swing's start quadrant) by a knock-away; a stagger. Jedi
    /// Academy has none for the sides: a slash from the left or right staggers
    /// high on that side.
    std::string brokenParrySequence(SaberStyle style, Quadrant at);
    /// Playback speed of the stagger (Jediwind design): the retail single-blade
    /// ones run 1.2 s, too long to stand helpless in a duel.
    inline constexpr float sBrokenParrySpeed = 1.6f;

    /// How many swings can follow each other before the attacker must return
    /// to the ready pose. Jediwind design values: fast and staff 8, medium 5,
    /// strong 3.
    unsigned chainLimit(SaberStyle style);

    /// The longest the moves between swings may take at normal swing speed, in
    /// seconds (Jediwind design; they play faster to fit). Jedi Academy's own
    /// run up to 0.4 s (starts), 0.67 s (transitions) and 1.1 s (returns), too
    /// slow for a blade that never seems to stop. Heavier styles get longer.
    float startTimeLimit(SaberStyle style);
    float transitionTimeLimit(SaberStyle style);
    float returnTimeLimit(SaberStyle style);

    /// One sequence the controller should play.
    struct ChainStep
    {
        std::string mSequence; ///< empty: keep holding the current pose
        bool mLoop = false; ///< loop (the stance) instead of holding the last frame
        float mMaxTime = 0.f; ///< play faster if it would take longer than this, seconds (0: as it is)
        float mBlend = 0.f; ///< blend in from the pose on screen over this long, seconds (0: the usual time)
        bool mSettle = false; ///< blend fast at first, then settle (a blade thrown up in defence)
        float mCarry = 1.f; ///< how much of the motion under way runs on into it (0: something stopped the blade)
    };

    /// Jedi Academy's guards are still poses, so a parry is all in the blends (Jediwind design):
    /// the blade is thrown up into the guard, held there, and brought back down to the stance.
    inline constexpr float sGuardBlend = 0.18f;
    inline constexpr float sGuardTime = 0.45f; ///< from the parry to the way back
    inline constexpr float sGuardReturnBlend = 0.28f;
    /// The pause between two attacks of the player (Jediwind design; 0.22 s until 2026-12-12).
    inline constexpr float sPlayerAttackPause = 0.1f;
    /// The player's pause after a parry, in which the guard can be seen before the next attack.
    inline constexpr float sPlayerGuardPause = 0.22f;

    /// The player's pause between attacks. An attack pressed during it is not lost: it comes when
    /// the pause is over, even if the button has been let go by then.
    class AttackPause
    {
    public:
        /// Starts the pause; `queued`: the next attack is already asked for.
        void start(bool queued = false, float seconds = sPlayerAttackPause);
        /// Once a frame. Whether an attack is wanted now, given whether the button is down.
        bool update(float dt, bool held);
        /// The attack update() asked for has begun.
        void attackStarted() { mQueued = false; }
        /// Forgets the pause and any attack waiting for it.
        void clear();
        bool isWaiting() const { return mLeft > 0.f; }
        bool isQueued() const { return mQueued; }

    private:
        static constexpr float sQueueLapse = 0.4f; ///< a press that could not be used this long after the pause lapses
        float mLeft = 0.f;
        float mAge = 0.f;
        bool mQueued = false;
        bool mHeld = false;
    };

    /// Combo state machine for one actor. It turns Morrowind's attack phases
    /// (wind up, release, finish) into Jedi Academy start, attack, chain
    /// transition and return sequences. A wind-up that arrives while a swing
    /// is still finishing or returning chains into the next swing through a
    /// transition, up to chainLimit() swings.
    class SaberChain
    {
    public:
        enum class Phase
        {
            Ready, ///< stance
            WindingUp, ///< start or transition playing/held, waiting for release
            Attacking, ///< swing playing/held
            Returning, ///< return to the ready pose playing
            Parrying, ///< guard pose held after a parry
        };

        /// `exists` says whether the animation library has a sequence; missing
        /// transitions fall back to start sequences.
        SaberChain(SaberStyle style, std::function<bool(std::string_view)> exists);

        Phase getPhase() const { return mPhase; }
        SaberStyle getStyle() const { return mStyle; }
        /// A swing that ends now may chain straight into another (the style's
        /// chain limit is not reached yet).
        bool canChain() const;

        /// Swings in the current chain (0 at the ready pose).
        unsigned getChainLength() const { return mChainLength; }
        /// The swing wound up or played last.
        const Swing& getSwing() const { return mSwing; }

        /// Morrowind began winding up an attack that will become `next`. `restarts`: it finishes a
        /// combo (comboSwing), so the chain limit counts from it anew and the next combo can follow.
        ChainStep windUp(Swing next, bool restarts = false);
        /// Morrowind released the attack: play the swing that was wound up.
        ChainStep release();
        /// The swing finished without a follow-up: return to the ready pose.
        ChainStep finishSwing();
        /// Back at the ready pose (or reset): loop the stance.
        ChainStep ready();

        /// The swing (or its return) was parried: the blade springs back to where the swing
        /// started, which becomes the end that returns and chains continue
        /// from. Nothing happens outside a swing.
        ChainStep bounce();
        /// This actor parried a swing that started at `attackFrom` (attacker's
        /// frame): hold the guard pose until ready() or the next wind-up. Not
        /// while winding up or swinging (the attacker's own swing goes on).
        /// `knockAway` plays the knock-away for that guard instead of the pose,
        /// where the library has it. `givesWay`: so does what it interrupts,
        /// a wind-up or a swing that is spent (it has landed or met a blade).
        ChainStep parry(Quadrant attackFrom, bool knockAway = false, bool givesWay = false);

    private:
        bool has(const std::string& sequence) const { return !sequence.empty() && mExists(sequence); }

        SaberStyle mStyle;
        std::function<bool(std::string_view)> mExists;
        Phase mPhase = Phase::Ready;
        Swing mSwing;
        unsigned mChainLength = 0;
    };
}

#endif
