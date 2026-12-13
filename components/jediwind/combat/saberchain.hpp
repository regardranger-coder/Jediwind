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

    /// The swing Jedi Academy picks from the movement keys held when a swing is chosen (actor
    /// frame: `right` > 0 strafes right, `forward` > 0 moves forward; each -1..1). The swing
    /// travels toward the movement: forward is an overhead chop, right a left-to-right slash,
    /// forward-right a top-left to bottom-right diagonal, back-left a rising bottom-right to
    /// top-left one. Straight back chops overhead like forward. Nothing without movement.
    std::optional<Swing> swingForDirection(float right, float forward);

    /// Degrees between two blade positions as Jedi Academy counts them when it decides whether a
    /// swing carries on the momentum of the one before: 45 a step, from where the last swing
    /// ended to where the next starts, the shorter way round. 180 is the same swing again, 135 one
    /// of its neighbours, clockwise or counter-clockwise; less goes against the momentum.
    int momentumAngle(Quadrant end, Quadrant nextStart);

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

    /// How many swings a duellist (NPC) plans in one combo at most: strong 3, which is Jedi
    /// Academy's own limit, medium 5, the others 8. What really ends a chain is SaberChain's rules.
    unsigned chainLimit(SaberStyle style);

    /// How fast the move from one swing to the next plays. Jedi Academy hurries the fast style's
    /// to half its length and draws the strong style's out to one and a quarter; the other styles
    /// play it as it is, and so do all styles their starts, swings and returns.
    float transitionSpeed(SaberStyle style);

    /// One sequence the controller should play.
    struct ChainStep
    {
        std::string mSequence; ///< empty: keep holding the current pose
        bool mLoop = false; ///< loop (the stance) instead of holding the last frame
        float mSpeed = 1.f; ///< playback speed (transitionSpeed), on top of the fighter's own
        float mBlend = 0.f; ///< blend in from the pose on screen over this long, seconds (0: the usual time)
        bool mSettle = false; ///< blend fast at first, then settle (a blade thrown up in defence)
        float mCarry = 1.f; ///< how much of the motion under way runs on into it (0: something stopped the blade)
        float mRest = 0.f; ///< seconds in the stance before a held attack may start again
    };

    /// Jedi Academy's guards are still poses, so a parry is all in the blends (Jediwind design):
    /// the blade is thrown up into the guard, held there, and brought back down to the stance.
    inline constexpr float sGuardBlend = 0.18f;
    inline constexpr float sGuardTime = 0.45f; ///< from the parry to the way back
    inline constexpr float sGuardReturnBlend = 0.28f;
    /// A guard is held this long before the attack that answers it (Jedi Academy: 0.2 s, and
    /// 0.05 more at the best saber defence).
    inline constexpr float sRiposteTime = 0.25f;
    /// How long the blade rests in the stance when a chain has ended and attack is still held.
    inline constexpr float sChainRest = 0.1f;

    /// Jedi Academy's saber moves for one actor: what follows when the move under way has ended,
    /// from the keys held at that moment. (The rules are Jedi Academy's; the code is our own.)
    ///  - An attack from the stance: start, swing. Once started it is carried through, held or not.
    ///  - Attack held as a swing ends, with a direction: the next swing follows at once, through a
    ///    transition, or directly if the blade already is where it starts (right, left, right: a fan).
    ///  - Otherwise the blade returns to the stance. Attack held as the return ends, with a
    ///    direction, still belongs to the chain: a delayed attack, from where the return leaves the
    ///    blade, on the right.
    ///  - How far a chain goes depends on the style. Staff and dual: as long as you like. Fast and
    ///    medium: more and more likely to end from the sixth and the fourth swing on. Strong: three
    ///    swings, each starting one step from where the momentum of the last carries the blade, or
    ///    (second swing only) the same swing again. Returns end on the right, so the only delayed
    ///    attacks the strong style has are those toward the right.
    ///  - A chain that has ended rests in the stance a moment (sChainRest) and starts anew.
    class SaberChain
    {
    public:
        enum class Phase
        {
            Ready, ///< stance
            WindingUp, ///< start or transition playing: a swing follows whatever is held
            Attacking, ///< swing playing
            Bouncing, ///< thrown back from a blade or a guard
            Returning, ///< return to the ready pose playing
            Parrying, ///< guard pose held after a parry
        };

        /// A whole number between two others, both included.
        using Roll = std::function<int(int, int)>;

        /// `exists` says whether the animation library has a sequence. `roll` decides how long
        /// the fast and medium styles' chains last (none: they go on for ever).
        SaberChain(SaberStyle style, std::function<bool(std::string_view)> exists, Roll roll = {});

        Phase getPhase() const { return mPhase; }
        SaberStyle getStyle() const { return mStyle; }
        /// Swings in the current chain (0 at the ready pose).
        unsigned getChainLength() const { return mChainLength; }
        /// The swing wound up or played last.
        const Swing& getSwing() const { return mSwing; }
        /// This wind-up began in the stance: nothing has been swung yet.
        bool isOpening() const { return mPhase == Phase::WindingUp && mChainLength == 0; }
        /// Whether `next` may follow from here by the rules of the strong style's momentum and
        /// limit (always for the others, whose chains end by chance).
        bool follows(const Swing& next) const;

        /// The move under way has ended (or an attack is asked for in the stance): what comes next,
        /// from whether attack is held and the movement keys. An empty sequence keeps the pose on
        /// screen; check getPhase() for what has begun.
        ChainStep next(bool attack, float right, float forward);
        /// Back at the ready pose (or reset): loop the stance.
        ChainStep ready();

        /// The swing (or its return) met a blade or a guard: it springs back to where it started,
        /// and the chain goes on from there. Nothing happens outside a swing.
        ChainStep bounce();
        /// This actor parried a swing that started at `attackFrom` (attacker's frame): hold the
        /// guard pose until next(), which answers with a swing straight from the guard if attack is
        /// held, or ready(). Not while winding up or swinging (the attacker's own swing goes on).
        /// `knockAway` plays the knock-away for that guard instead of the pose,
        /// where the library has it. `givesWay`: so does what it interrupts,
        /// a wind-up or a swing that is spent (it has landed or met a blade).
        ChainStep parry(Quadrant attackFrom, bool knockAway = false, bool givesWay = false);

    private:
        bool has(const std::string& sequence) const { return !sequence.empty() && mExists(sequence); }
        int roll(int low, int high) const { return mRoll ? mRoll(low, high) : low; }
        /// Whether the chain ends here instead of going on to `next`.
        bool chainEnds(const Swing& next) const;
        ChainStep swing(const Swing& next); ///< at once, from where the blade is
        ChainStep transition(const Swing& next); ///< or at once if the blade is there already
        ChainStep giveBack(Quadrant from); ///< the return
        ChainStep rest(); ///< the stance, for a moment, with attack still held

        SaberStyle mStyle;
        std::function<bool(std::string_view)> mExists;
        Roll mRoll;
        Phase mPhase = Phase::Ready;
        Swing mSwing;
        Quadrant mBlade = Quadrant::Right; ///< where the move under way leaves the blade
        bool mKnockAway = false; ///< the guard held is a knock-away
        unsigned mChainLength = 0;
    };
}

#endif
