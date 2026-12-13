#include "deflect.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    float deflectArc(SaberStyle style)
    {
        return style == SaberStyle::Dual || style == SaberStyle::Staff ? -0.35f : 0.f;
    }

    bool canDeflect(const DeflectInput& input)
    {
        return input.mSaberReady && !input.mHelpless && input.mStyle != SaberStyle::None
            && input.mFacing >= deflectArc(input.mStyle);
    }

    int deflectChance(const DeflectInput& input)
    {
        if (!canDeflect(input))
            return 0;
        float chance = 75.f + 0.25f * static_cast<float>(std::clamp(input.mSkill, 0, 100));
        if (input.mStyle == SaberStyle::Dual || input.mStyle == SaberStyle::Staff)
            chance += 10.f;
        if (input.mAttacking)
            chance *= 0.5f;
        if (input.mFatigue < 0.25f)
            chance *= 0.6f;
        return std::clamp(static_cast<int>(std::lround(chance)), 5, 100);
    }

    float deflectSpread(int skill)
    {
        const float t = static_cast<float>(std::clamp(skill, 0, 100)) / 100.f;
        return 0.6f + (0.03f - 0.6f) * t;
    }

    osg::Vec3f deflectDirection(const osg::Vec3f& toShooter, float spread, float roll1, float roll2)
    {
        osg::Vec3f forward = toShooter;
        if (forward.normalize() < 1e-6f)
            forward = osg::Vec3f(0.f, 1.f, 0.f);
        osg::Vec3f side = forward ^ (std::abs(forward.z()) < 0.9f ? osg::Vec3f(0, 0, 1) : osg::Vec3f(1, 0, 0));
        side.normalize();
        const osg::Vec3f up = side ^ forward;
        // Even over the cone's cap.
        const float angle = std::max(0.f, spread) * std::sqrt(std::clamp(roll1, 0.f, 1.f));
        const float turn = 6.2831853f * roll2;
        osg::Vec3f result
            = forward * std::cos(angle) + (side * std::cos(turn) + up * std::sin(turn)) * std::sin(angle);
        result.normalize();
        return result;
    }

    float deflectPoseHold(int skill)
    {
        const float s = static_cast<float>(std::clamp(skill, 0, 100));
        // 0.3 s at 0, 0.15 s at 60, 0.05 s at 100: two straight runs through those three.
        return s <= 60.f ? 0.3f - 0.15f * s / 60.f : 0.15f - 0.1f * (s - 60.f) / 40.f;
    }

    osg::Vec3f deflectArrival(const osg::Vec3f& toShot, const osg::Vec3f& velocity)
    {
        osg::Vec3f direction = velocity;
        if (direction.normalize() < 1e-6f)
            return toShot;
        // The foot of the perpendicular from the defender's middle onto the shot's line.
        return toShot - direction * (toShot * direction);
    }

    bool deflectPoseWanted(const osg::Vec3f& toShot, const osg::Vec3f& velocity, const osg::Vec3f& forward,
        SaberStyle style)
    {
        if (style == SaberStyle::None || toShot.length2() > sDeflectPoseRange * sDeflectPoseRange)
            return false;
        if (toShot * velocity >= 0.f) // going away, or still
            return false;
        if (deflectArrival(toShot, velocity).length2() > sDeflectPoseNear * sDeflectPoseNear)
            return false;
        osg::Vec3f from(toShot.x(), toShot.y(), 0.f);
        const float facing = from.normalize() > 1e-4f ? forward * from : 1.f;
        return facing >= deflectArc(style);
    }

    Quadrant deflectGuardFrom(float side, float height)
    {
        constexpr float centre = 0.2f;
        const bool high = height >= 0.5f;
        Quadrant onDefender; // where on the defender's own body the blade must go
        if (side > centre)
            onDefender = high ? Quadrant::TopRight : Quadrant::BottomRight;
        else if (side < -centre)
            onDefender = high ? Quadrant::TopLeft : Quadrant::BottomLeft;
        else if (high)
            onDefender = Quadrant::Top;
        else
            onDefender = side >= 0.f ? Quadrant::BottomRight : Quadrant::BottomLeft;
        // A swing from the attacker's right arrives on the defender's left.
        return mirrored(onDefender);
    }
}
