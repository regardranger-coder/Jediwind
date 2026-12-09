#include "locomotion.hpp"

#include <algorithm>

namespace Jediwind::Combat
{
    std::string_view locomotionSequence(Gait gait, Direction direction, SaberStyle style)
    {
        const bool staff = style == SaberStyle::Staff;
        const bool saber = style != SaberStyle::None && !staff;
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
                        if (saber)
                            return run ? "BOTH_RUN2" : "BOTH_WALK2";
                        return run ? "BOTH_RUN1" : "BOTH_WALK1";
                    case Direction::Back:
                        if (staff)
                            return run ? "BOTH_RUNBACK_STAFF" : "BOTH_WALKBACK_STAFF";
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
