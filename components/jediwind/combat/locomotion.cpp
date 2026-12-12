#include "locomotion.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    std::string_view locomotionSequence(Gait gait, Direction direction, SaberStyle style)
    {
        const bool staff = style == SaberStyle::Staff;
        const bool dual = style == SaberStyle::Dual;
        const bool saber = style != SaberStyle::None && !staff && !dual;
        switch (gait)
        {
            case Gait::Stand:
                return style == SaberStyle::None ? "BOTH_STAND1" : stanceSequence(style);
            case Gait::Turn:
                return style == SaberStyle::None ? "BOTH_TURNSTAND1" : "BOTH_TURNSTAND2";
            case Gait::Walk:
            case Gait::Run:
            {
                const bool run = gait == Gait::Run;
                switch (direction)
                {
                    case Direction::Up:
                        return locomotionSequence(Gait::Stand, direction, style);
                    case Direction::Forward:
                        if (staff)
                            return run ? "BOTH_RUN_STAFF" : "BOTH_WALK_STAFF";
                        if (dual)
                            return run ? "BOTH_RUN_DUAL" : "BOTH_WALK_DUAL";
                        if (saber)
                            return run ? "BOTH_RUN2" : "BOTH_WALK2";
                        return run ? "BOTH_RUN1" : "BOTH_WALK1";
                    case Direction::Back:
                        if (staff)
                            return run ? "BOTH_RUNBACK_STAFF" : "BOTH_WALKBACK_STAFF";
                        if (dual)
                            return run ? "BOTH_RUNBACK_DUAL" : "BOTH_WALKBACK_DUAL";
                        if (saber)
                            return run ? "BOTH_RUNBACK2" : "BOTH_WALKBACK2";
                        return run ? "BOTH_RUNBACK1" : "BOTH_WALKBACK1";
                    case Direction::Left:
                        // The retail RUNSTRAFE_LEFT1 plants the foot in the wrong
                        // direction on the target rig. The left sidestep tracks
                        // correctly and its playback rate already follows travel speed.
                        return "BOTH_STRAFE_LEFT1";
                    case Direction::Right:
                        return run ? "BOTH_RUNSTRAFE_RIGHT1" : "BOTH_STRAFE_RIGHT1";
                }
                break;
            }
            case Gait::Sneak:
                switch (direction)
                {
                    case Direction::Up:
                        return "BOTH_CROUCH1IDLE";
                    case Direction::Back:
                        return "BOTH_CROUCH1WALKBACK";
                    case Direction::Forward:
                    case Direction::Left:
                    case Direction::Right:
                        return "BOTH_CROUCH1WALK";
                }
                break;
            case Gait::Swim:
                return direction == Direction::Up ? "BOTH_SWIM_IDLE1" : "BOTH_SWIMFORWARD";
            case Gait::Fall:
                switch (direction)
                {
                    case Direction::Up:
                    case Direction::Forward:
                        return "BOTH_INAIR1";
                    case Direction::Back:
                        return "BOTH_INAIRBACK1";
                    case Direction::Left:
                        return "BOTH_INAIRLEFT1";
                    case Direction::Right:
                        return "BOTH_INAIRRIGHT1";
                }
                break;
        }
        return "BOTH_STAND1";
    }

    LocomotionHeading locomotionHeading(Gait gait, float right, float forward, Direction previous)
    {
        if (gait != Gait::Walk && gait != Gait::Run && gait != Gait::Sneak && gait != Gait::Swim)
            return {};
        if (right * right + forward * forward < 1e-6f)
            return {};
        constexpr float pi = 3.14159265f;
        constexpr float degrees = pi / 180.f;
        // The travel's bearing: 0 straight ahead, positive to the right.
        const float bearing = std::atan2(right, forward);
        if (gait == Gait::Swim)
        {
            if (std::abs(bearing) <= 63.f * degrees)
                return { Direction::Forward, 0.f };
            if (std::abs(bearing) >= 117.f * degrees)
                return { Direction::Back, 0.f };
            return { bearing > 0.f ? Direction::Right : Direction::Left, 0.f };
        }
        const bool sneak = gait == Gait::Sneak;
        // Half the width of the forward loop's sector, and of the backward loop's about straight back.
        const float half = (sneak ? 90.f : 60.f) * degrees;
        const auto within = [&](Direction direction, float margin) {
            switch (direction)
            {
                case Direction::Forward:
                    return std::abs(bearing) <= half + margin;
                case Direction::Back:
                    return std::abs(bearing) >= pi - half - margin;
                case Direction::Right:
                    return !sneak && bearing >= half - margin && bearing <= pi - half + margin;
                case Direction::Left:
                    return !sneak && -bearing >= half - margin && -bearing <= pi - half + margin;
                case Direction::Up:
                    break;
            }
            return false;
        };
        Direction direction = previous;
        if (!within(previous, 8.f * degrees))
        {
            direction = Direction::Forward;
            for (Direction candidate : { Direction::Forward, Direction::Back, Direction::Right, Direction::Left })
                if (within(candidate, 0.f))
                {
                    direction = candidate;
                    break;
                }
        }
        float yaw = 0.f;
        switch (direction)
        {
            case Direction::Forward:
                yaw = -bearing;
                break;
            case Direction::Back:
                yaw = bearing > 0.f ? pi - bearing : -pi - bearing;
                break;
            case Direction::Right:
                yaw = pi / 2.f - bearing;
                break;
            case Direction::Left:
                yaw = -pi / 2.f - bearing;
                break;
            case Direction::Up:
                break;
        }
        const float limit = sneak ? sMaxSneakLegsYaw : sMaxLegsYaw;
        return { direction, std::clamp(yaw, -limit, limit) };
    }

    bool locomotionTravels(Gait gait, Direction direction)
    {
        if (direction == Direction::Up)
            return false;
        return gait == Gait::Walk || gait == Gait::Run || gait == Gait::Sneak || gait == Gait::Swim;
    }

    float locomotionPlaybackSpeed(float actorSpeed, float animationSpeed)
    {
        if (!(actorSpeed > 0.f) || !(animationSpeed > 0.f))
            return 1.f;
        return std::clamp(actorSpeed / animationSpeed, 0.25f, 4.f);
    }
}
