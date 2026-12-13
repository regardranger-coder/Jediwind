#include "saberchain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace Jediwind::Combat
{
    namespace
    {
        // Jedi Academy numbers its saber sets; styles 1-3 share the ready pose
        // of set 1, the staff has its own (set 7).
        int setNumber(SaberStyle style)
        {
            switch (style)
            {
                case SaberStyle::Fast:
                    return 1;
                case SaberStyle::Medium:
                    return 2;
                case SaberStyle::Strong:
                    return 3;
                case SaberStyle::Staff:
                    return 7;
                case SaberStyle::Dual:
                    return 6;
                case SaberStyle::None:
                    break;
            }
            return 0;
        }

        int readyNumber(SaberStyle style)
        {
            return style == SaberStyle::Staff ? 7 : style == SaberStyle::Dual ? 6 : 1;
        }

        std::string prefix(char kind, int number)
        {
            std::string name = "BOTH_";
            name += kind;
            name += std::to_string(number);
            name += '_';
            return name;
        }
    }

    std::string_view quadrantToken(Quadrant quadrant)
    {
        switch (quadrant)
        {
            case Quadrant::Top:
                return "T_";
            case Quadrant::TopRight:
                return "TR";
            case Quadrant::Right:
                return "_R";
            case Quadrant::BottomRight:
                return "BR";
            case Quadrant::Bottom:
                return "B_";
            case Quadrant::BottomLeft:
                return "BL";
            case Quadrant::Left:
                return "_L";
            case Quadrant::TopLeft:
                return "TL";
        }
        return "T_";
    }

    Quadrant mirrored(Quadrant quadrant)
    {
        switch (quadrant)
        {
            case Quadrant::TopRight:
                return Quadrant::TopLeft;
            case Quadrant::Right:
                return Quadrant::Left;
            case Quadrant::BottomRight:
                return Quadrant::BottomLeft;
            case Quadrant::BottomLeft:
                return Quadrant::BottomRight;
            case Quadrant::Left:
                return Quadrant::Right;
            case Quadrant::TopLeft:
                return Quadrant::TopRight;
            case Quadrant::Top:
            case Quadrant::Bottom:
                break;
        }
        return quadrant;
    }

    Quadrant parryQuadrant(Quadrant attackFrom)
    {
        switch (const Quadrant guard = mirrored(attackFrom))
        {
            case Quadrant::Left:
                return Quadrant::TopLeft;
            case Quadrant::Right:
                return Quadrant::TopRight;
            case Quadrant::Bottom:
                return Quadrant::BottomLeft;
            default:
                return guard;
        }
    }

    std::optional<Swing> swingForDirection(float right, float forward)
    {
        constexpr float deadZone = 0.3f;
        const int x = right > deadZone ? 1 : (right < -deadZone ? -1 : 0);
        const int y = forward > deadZone ? 1 : (forward < -deadZone ? -1 : 0);
        using Q = Quadrant;
        if (x > 0)
            return y > 0 ? Swing{ Q::TopLeft, Q::BottomRight }
                : y < 0  ? Swing{ Q::BottomLeft, Q::TopRight }
                         : Swing{ Q::Left, Q::Right };
        if (x < 0)
            return y > 0 ? Swing{ Q::TopRight, Q::BottomLeft }
                : y < 0  ? Swing{ Q::BottomRight, Q::TopLeft }
                         : Swing{ Q::Right, Q::Left };
        if (y != 0)
            return Swing{ Q::Top, Q::Bottom };
        return std::nullopt;
    }

    int momentumAngle(Quadrant end, Quadrant nextStart)
    {
        // The quadrants are declared in clockwise order. The strong style cares only about how
        // near to opposite the two are, so the way round does not matter.
        const int steps = std::abs(static_cast<int>(end) - static_cast<int>(nextStart));
        return 45 * std::min(steps, 8 - steps);
    }

    std::string attackSequence(SaberStyle style, Swing swing)
    {
        const int set = setNumber(style);
        if (set == 0)
            return {};
        std::string name = prefix('A', set);
        name += quadrantToken(swing.mFrom);
        name += '_';
        name += quadrantToken(swing.mTo);
        return name;
    }

    std::string startSequence(SaberStyle style, Quadrant to)
    {
        if (setNumber(style) == 0)
            return {};
        const int ready = readyNumber(style);
        std::string name = prefix('S', ready);
        name += 'S';
        name += std::to_string(ready);
        name += '_';
        name += quadrantToken(to);
        return name;
    }

    std::string returnSequence(SaberStyle style, Quadrant from)
    {
        const int set = setNumber(style);
        if (set == 0)
            return {};
        std::string name = prefix('R', set);
        name += quadrantToken(from);
        name += "_S";
        name += std::to_string(readyNumber(style));
        return name;
    }

    std::string transitionSequence(SaberStyle style, Quadrant from, Quadrant to)
    {
        const int set = setNumber(style);
        if (set == 0)
            return {};
        std::string name = prefix('T', set);
        name += quadrantToken(from);
        name += '_';
        name += quadrantToken(to);
        return name;
    }

    std::string bounceSequence(SaberStyle style, Quadrant at)
    {
        const int set = setNumber(style);
        if (set == 0)
            return {};
        std::string name = prefix('B', set);
        name += quadrantToken(at);
        name += "___";
        return name;
    }

    std::string parrySequence(SaberStyle style, Quadrant guard)
    {
        if (setNumber(style) == 0)
            return {};
        const int ready = readyNumber(style);
        std::string name = prefix('P', ready);
        name += 'S';
        name += std::to_string(ready);
        name += '_';
        name += quadrantToken(guard);
        return name;
    }

    std::string knockAwaySequence(SaberStyle style, Quadrant guard)
    {
        if (setNumber(style) == 0)
            return {};
        const int ready = readyNumber(style);
        std::string name = prefix('K', ready);
        name += 'S';
        name += std::to_string(ready);
        name += '_';
        name += quadrantToken(guard);
        return name;
    }

    std::string brokenParrySequence(SaberStyle style, Quadrant at)
    {
        if (setNumber(style) == 0)
            return {};
        if (at == Quadrant::Left)
            at = Quadrant::TopLeft;
        else if (at == Quadrant::Right)
            at = Quadrant::TopRight;
        const int ready = readyNumber(style);
        std::string name = prefix('H', ready);
        name += 'S';
        name += std::to_string(ready);
        name += '_';
        name += quadrantToken(at);
        return name;
    }

    unsigned chainLimit(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
            case SaberStyle::Staff:
            case SaberStyle::Dual:
                return 8;
            case SaberStyle::Medium:
                return 5;
            case SaberStyle::Strong:
                return 3;
            case SaberStyle::None:
                break;
        }
        return 0;
    }

    float transitionSpeed(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
                return 2.f;
            case SaberStyle::Strong:
                return 0.8f;
            default:
                return 1.f;
        }
    }

    SaberChain::SaberChain(SaberStyle style, std::function<bool(std::string_view)> exists, Roll roll)
        : mStyle(style)
        , mExists(std::move(exists))
        , mRoll(std::move(roll))
    {
    }

    bool SaberChain::follows(const Swing& next) const
    {
        if (mStyle != SaberStyle::Strong || mChainLength == 0)
            return true;
        const int angle = momentumAngle(mBlade, next.mFrom);
        if (angle < 135)
            return false; // against the momentum
        // The same swing again only as the second; the third must move on a step.
        return mChainLength < (angle == 180 ? 2u : 3u);
    }

    bool SaberChain::chainEnds(const Swing& next) const
    {
        const int length = static_cast<int>(mChainLength);
        switch (mStyle)
        {
            case SaberStyle::Strong:
                return !follows(next);
            case SaberStyle::Fast:
            case SaberStyle::Medium:
            {
                if (!mRoll)
                    return false;
                // The overhead chop tires nobody in the fast style.
                const int tolerance = mStyle == SaberStyle::Fast ? 5 : 3;
                if (next.mFrom != Quadrant::Top && length >= tolerance && roll(1, length) > tolerance)
                    return true;
                return mStyle == SaberStyle::Medium && length > 2 && length > roll(2, 5);
            }
            case SaberStyle::Staff:
            case SaberStyle::Dual:
            case SaberStyle::None:
                break;
        }
        return false;
    }

    ChainStep SaberChain::swing(const Swing& next)
    {
        mSwing = next;
        mBlade = next.mTo;
        mPhase = Phase::Attacking;
        ++mChainLength;
        return { attackSequence(mStyle, next) };
    }

    ChainStep SaberChain::transition(const Swing& next)
    {
        if (mBlade == next.mFrom)
            return swing(next);
        // No move leaves the bottom, where an overhead chop ends: from the corner across from where
        // the blade is going.
        Quadrant from = mBlade;
        if (from == Quadrant::Bottom)
            from = next.mFrom == Quadrant::BottomRight ? Quadrant::BottomLeft : Quadrant::BottomRight;
        std::string move = transitionSequence(mStyle, from, next.mFrom);
        if (!has(move))
            return swing(next);
        mSwing = next;
        mBlade = next.mFrom;
        mPhase = Phase::WindingUp;
        return { std::move(move), false, transitionSpeed(mStyle) };
    }

    ChainStep SaberChain::giveBack(Quadrant from)
    {
        // A blade thrown back to the top comes down on the right.
        std::string back = returnSequence(mStyle, from == Quadrant::Top ? Quadrant::TopRight : from);
        if (!has(back))
            return ready();
        mPhase = Phase::Returning;
        mBlade = Quadrant::Right;
        return { std::move(back) };
    }

    ChainStep SaberChain::rest()
    {
        ChainStep step = ready();
        step.mRest = sChainRest;
        return step;
    }

    ChainStep SaberChain::next(bool attack, float right, float forward)
    {
        const std::optional<Swing> asked = swingForDirection(right, forward);
        switch (mPhase)
        {
            case Phase::Ready:
            {
                if (!attack)
                    return {};
                mSwing = asked.value_or(Swing{ Quadrant::Top, Quadrant::Bottom });
                mChainLength = 0;
                std::string start = startSequence(mStyle, mSwing.mFrom);
                if (!has(start))
                    return swing(mSwing);
                mPhase = Phase::WindingUp;
                mBlade = mSwing.mFrom;
                return { std::move(start) };
            }
            case Phase::WindingUp:
                return swing(mSwing);
            case Phase::Attacking:
                if (!attack || !asked || chainEnds(*asked))
                    return giveBack(mBlade);
                return transition(*asked);
            case Phase::Returning:
                if (!attack || !asked)
                    return ready(); // held with no direction: a new chop from the stance
                if (chainEnds(*asked))
                    return rest();
                return transition(*asked);
            case Phase::Bouncing:
            {
                if (!attack)
                    return giveBack(mBlade);
                // Not the swing that was just stopped: with it, or with no direction, the blade goes
                // round to the other side.
                const bool same = !asked || asked->mFrom == mBlade;
                Swing other{};
                using Q = Quadrant;
                switch (mBlade)
                {
                    case Q::TopRight:
                        other = { Q::TopLeft, Q::BottomRight };
                        break;
                    case Q::Right:
                        other = { Q::Left, Q::Right };
                        break;
                    case Q::BottomRight:
                    case Q::TopLeft:
                    case Q::BottomLeft:
                        other = { Q::TopRight, Q::BottomLeft };
                        break;
                    case Q::Left:
                        other = { Q::Right, Q::Left };
                        break;
                    case Q::Top:
                    case Q::Bottom:
                        other = { Q::BottomLeft, Q::TopRight };
                        break;
                }
                // Unaimed, the strong style's weight seldom goes round again.
                const bool ends = mStyle == SaberStyle::Strong && !asked
                    ? static_cast<int>(mChainLength) > roll(0, 1)
                    : chainEnds(asked.value_or(other));
                if (ends)
                    return giveBack(mBlade);
                return same ? transition(other) : swing(*asked);
            }
            case Phase::Parrying:
            {
                if (!attack)
                    return ready();
                if (mKnockAway)
                    return transition(asked.value_or(Swing{ Quadrant::Top, Quadrant::Bottom }));
                // Straight from the guard, from the side the blade is on.
                using Q = Quadrant;
                switch (mBlade)
                {
                    case Q::TopRight:
                        return swing({ Q::TopLeft, Q::BottomRight });
                    case Q::TopLeft:
                        return swing({ Q::TopRight, Q::BottomLeft });
                    case Q::BottomRight:
                        return swing({ Q::BottomLeft, Q::TopRight });
                    case Q::BottomLeft:
                        return swing({ Q::BottomRight, Q::TopLeft });
                    default:
                        return swing({ Q::Top, Q::Bottom });
                }
            }
        }
        return {};
    }

    ChainStep SaberChain::ready()
    {
        const float blend = mPhase == Phase::Parrying ? sGuardReturnBlend : 0.f;
        mPhase = Phase::Ready;
        mBlade = Quadrant::Right;
        mKnockAway = false;
        mChainLength = 0;
        return { std::string(stanceSequence(mStyle)), true, 1.f, blend };
    }

    ChainStep SaberChain::bounce()
    {
        // A short swing may have turned into its return before its hit is judged; the bounce then
        // cuts that return short.
        if (mPhase != Phase::Attacking && mPhase != Phase::Returning)
            return {};
        mBlade = mSwing.mFrom;
        std::string back = bounceSequence(mStyle, mSwing.mFrom);
        if (!has(back))
            return giveBack(mBlade);
        mPhase = Phase::Bouncing;
        return { std::move(back), false, 1.f, 0.f, false, 0.f }; // the contact stopped the blade
    }

    ChainStep SaberChain::parry(Quadrant attackFrom, bool knockAway, bool givesWay)
    {
        if ((mPhase == Phase::WindingUp || mPhase == Phase::Attacking) && !givesWay)
            return {};
        std::string p = parrySequence(mStyle, parryQuadrant(attackFrom));
        bool moves = false; // the knock-away is a move of its own, the guard a still pose
        if (knockAway)
            if (std::string k = knockAwaySequence(mStyle, parryQuadrant(attackFrom)); has(k))
            {
                p = std::move(k);
                moves = true;
            }
        if (!has(p))
            return {};
        mPhase = Phase::Parrying;
        mBlade = parryQuadrant(attackFrom);
        mKnockAway = moves;
        mChainLength = 0;
        return { std::move(p), false, 1.f, moves ? 0.f : sGuardBlend, !moves };
    }
}
