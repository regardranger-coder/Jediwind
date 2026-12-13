#include "saberchain.hpp"

#include <algorithm>
#include <cmath>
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

    Swing swingForDirection(float right, float forward, SwingKind fallback, unsigned slashIndex)
    {
        constexpr float deadZone = 0.3f;
        const int x = right > deadZone ? 1 : (right < -deadZone ? -1 : 0);
        const int y = forward > deadZone ? 1 : (forward < -deadZone ? -1 : 0);
        using Q = Quadrant;
        if (y > 0 && x == 0)
            return { Q::Top, Q::Bottom };
        if (y > 0 && x > 0)
            return { Q::TopLeft, Q::BottomRight };
        if (y > 0 && x < 0)
            return { Q::TopRight, Q::BottomLeft };
        if (y == 0 && x > 0)
            return { Q::Left, Q::Right };
        if (y == 0 && x < 0)
            return { Q::Right, Q::Left };
        if (y < 0 && x > 0)
            return { Q::BottomLeft, Q::TopRight };
        if (y < 0 && x < 0)
            return { Q::BottomRight, Q::TopLeft };
        if (y < 0)
            return (slashIndex % 2) ? Swing{ Q::BottomLeft, Q::TopRight } : Swing{ Q::BottomRight, Q::TopLeft };
        switch (fallback)
        {
            case SwingKind::Chop:
                return { Q::Top, Q::Bottom };
            case SwingKind::Thrust:
                return { Q::BottomRight, Q::TopLeft };
            case SwingKind::Slash:
                break;
        }
        return (slashIndex % 2) ? Swing{ Q::Right, Q::Left } : Swing{ Q::Left, Q::Right };
    }

    Swing flowSwing(const Swing& last, float right, float forward, SwingKind fallback, unsigned slashIndex)
    {
        using Q = Quadrant;
        const Swing next = swingForDirection(right, forward, fallback, slashIndex);
        if (next != last)
            return next;
        if (next.mTo == Q::Bottom) // nothing starts at the bottom
            return (slashIndex % 2) ? Swing{ Q::TopRight, Q::BottomLeft } : Swing{ Q::TopLeft, Q::BottomRight };
        return { next.mTo, next.mFrom };
    }

    Swing comboSwing(const std::optional<Swing>& beforeLast, const std::optional<Swing>& last, const Swing& next)
    {
        using Q = Quadrant;
        const bool slash = next == Swing{ Q::Right, Q::Left } || next == Swing{ Q::Left, Q::Right };
        if (!slash || !beforeLast || !last || *beforeLast != next || *last != Swing{ next.mTo, next.mFrom })
            return next;
        return next.mTo == Q::Left ? Swing{ Q::TopRight, Q::BottomLeft } : Swing{ Q::TopLeft, Q::BottomRight };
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

    namespace
    {
        float byStyle(SaberStyle style, float light, float medium, float strong)
        {
            switch (style)
            {
                case SaberStyle::Strong:
                    return strong;
                case SaberStyle::Medium:
                    return medium;
                case SaberStyle::Fast:
                case SaberStyle::Staff:
                case SaberStyle::Dual:
                case SaberStyle::None:
                    break;
            }
            return light;
        }
    }

    float startTimeLimit(SaberStyle style)
    {
        return byStyle(style, 0.14f, 0.16f, 0.24f);
    }

    float transitionTimeLimit(SaberStyle style)
    {
        return byStyle(style, 0.16f, 0.2f, 0.3f);
    }

    float returnTimeLimit(SaberStyle style)
    {
        return byStyle(style, 0.3f, 0.4f, 0.6f);
    }

    void AttackPause::start(bool queued, float seconds)
    {
        mLeft = std::max(mLeft, seconds);
        mQueued = mQueued || queued;
        mAge = 0.f;
    }

    bool AttackPause::update(float dt, bool held)
    {
        const bool pressed = held && !mHeld;
        mHeld = held;
        if (mLeft > 0.f)
        {
            mQueued = mQueued || pressed;
            mLeft = std::max(0.f, mLeft - dt);
            if (mLeft > 0.f)
                return false;
            mAge = 0.f;
        }
        else if (mQueued && (mAge += dt) > sQueueLapse)
            mQueued = false;
        return held || mQueued;
    }

    void AttackPause::clear()
    {
        mLeft = 0.f;
        mQueued = false;
    }

    SaberChain::SaberChain(SaberStyle style, std::function<bool(std::string_view)> exists)
        : mStyle(style)
        , mExists(std::move(exists))
    {
    }

    ChainStep SaberChain::windUp(Swing next, bool restarts)
    {
        const bool afterSwing = mPhase == Phase::Attacking || mPhase == Phase::Returning;
        const bool chaining = afterSwing && mChainLength > 0 && mChainLength < chainLimit(mStyle);
        const Quadrant end = mSwing.mTo;
        const bool wasAttacking = mPhase == Phase::Attacking;
        mSwing = next;
        mPhase = Phase::WindingUp;
        if (chaining)
        {
            mChainLength = restarts ? 1 : mChainLength + 1;
            // The blade already rests where the next swing starts.
            if (wasAttacking && end == next.mFrom)
                return {};
            if (std::string t = transitionSequence(mStyle, end, next.mFrom); has(t))
                return { std::move(t), false, transitionTimeLimit(mStyle) };
            // Nothing leaves the bottom: an overhead chop ends there, so use
            // the neighbouring bottom corners instead.
            if (end == Quadrant::Bottom)
                for (Quadrant corner : { Quadrant::BottomLeft, Quadrant::BottomRight })
                {
                    if (corner == next.mFrom)
                        return {};
                    if (std::string t = transitionSequence(mStyle, corner, next.mFrom); has(t))
                        return { std::move(t), false, transitionTimeLimit(mStyle) };
                }
        }
        else
            mChainLength = 1;
        if (std::string s = startSequence(mStyle, next.mFrom); has(s))
            return { std::move(s), false, startTimeLimit(mStyle) };
        return {};
    }

    bool SaberChain::canChain() const
    {
        return mChainLength > 0 && mChainLength < chainLimit(mStyle);
    }

    ChainStep SaberChain::release()
    {
        if (mPhase == Phase::Ready)
            mChainLength = 1;
        mPhase = Phase::Attacking;
        return { attackSequence(mStyle, mSwing), false };
    }

    ChainStep SaberChain::finishSwing()
    {
        if (mPhase != Phase::Attacking)
            return ready();
        if (std::string r = returnSequence(mStyle, mSwing.mTo); has(r))
        {
            mPhase = Phase::Returning;
            return { std::move(r), false, returnTimeLimit(mStyle) };
        }
        return ready();
    }

    ChainStep SaberChain::ready()
    {
        const float blend = mPhase == Phase::Parrying ? sGuardReturnBlend : 0.f;
        mPhase = Phase::Ready;
        mChainLength = 0;
        return { std::string(stanceSequence(mStyle)), true, 0.f, blend };
    }

    ChainStep SaberChain::bounce()
    {
        // Morrowind's hit can land after a short Jedi Academy swing has already
        // turned into its return; the bounce cuts that return short.
        if (mPhase != Phase::Attacking && mPhase != Phase::Returning)
            return {};
        mPhase = Phase::Attacking;
        mSwing.mTo = mSwing.mFrom;
        if (std::string b = bounceSequence(mStyle, mSwing.mFrom); has(b))
            return { std::move(b), false, 0.f, 0.f, false, 0.f }; // the contact stopped the blade
        return {};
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
        mChainLength = 0;
        return { std::move(p), false, 0.f, moves ? 0.f : sGuardBlend, !moves };
    }
}
