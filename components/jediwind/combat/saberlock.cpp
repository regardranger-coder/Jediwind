#include "saberlock.hpp"

#include <algorithm>

namespace Jediwind::Combat
{
    namespace
    {
        bool isHigh(Quadrant quadrant)
        {
            return quadrant == Quadrant::Top || quadrant == Quadrant::TopLeft || quadrant == Quadrant::TopRight;
        }

        std::string lockPrefix(SaberStyle own, SaberStyle other, LockKind kind)
        {
            const std::string_view ownFamily = lockFamily(own);
            const std::string_view otherFamily = lockFamily(other);
            if (ownFamily.empty() || otherFamily.empty())
                return {};
            std::string name = "BOTH_LK_";
            name += ownFamily;
            name += '_';
            name += otherFamily;
            name += kind == LockKind::Top ? "_T_" : "_S_";
            return name;
        }
    }

    LockKind lockKind(Quadrant firstFrom, Quadrant secondFrom, float apart)
    {
        return apart < sTopLockReach || isHigh(firstFrom) && isHigh(secondFrom) ? LockKind::Top : LockKind::Circle;
    }

    std::string_view lockFamily(SaberStyle style)
    {
        switch (style)
        {
            case SaberStyle::Fast:
            case SaberStyle::Medium:
            case SaberStyle::Strong:
                return "S";
            case SaberStyle::Staff:
                return "ST";
            case SaberStyle::Dual:
                return "DL";
            case SaberStyle::None:
                break;
        }
        return {};
    }

    std::string lockSequence(SaberStyle own, SaberStyle other, LockKind kind, bool second)
    {
        std::string name = lockPrefix(own, other, kind);
        if (name.empty())
            return name;
        const bool sameFamily = lockFamily(own) == lockFamily(other);
        return name + (second && sameFamily ? "L_2" : "L_1");
    }

    std::string lockBreakSequence(SaberStyle own, SaberStyle other, LockKind kind, bool won)
    {
        std::string name = lockPrefix(own, other, kind);
        if (name.empty())
            return name;
        return name + (won ? "SB_1_W" : "SB_1_L");
    }

    float lockPoseProgress(SaberStyle own, SaberStyle other, bool second, float advantage)
    {
        constexpr float range = 0.4f;
        const bool single = lockFamily(own) == "S";
        const bool winsAtStart = single && !(second && lockFamily(other) == "S");
        return 0.5f + range * std::clamp(advantage, -1.f, 1.f) * (winsAtStart ? -1.f : 1.f);
    }

    float lockPressRate(float skill)
    {
        return 2.5f + 2.f * std::clamp(skill, 0.f, 100.f) / 100.f;
    }

    float lockPower(float weaponSkill, float strength, float luck, float fatigueTerm)
    {
        return std::max(0.f, (weaponSkill + 0.2f * strength + 0.1f * luck) * std::clamp(fatigueTerm, 0.f, 1.f));
    }

    SaberLock::SaberLock(float firstPower, float secondPower)
    {
        const float total = firstPower + secondPower;
        mBias = total > 0.f ? (firstPower - secondPower) / total : 0.f;
    }

    void SaberLock::update(float dt, unsigned firstPresses, unsigned secondPresses)
    {
        if (mWinner)
            return;
        mTime += dt;
        mPosition += sDriftPerSecond * mBias * dt
            + sPushPerPress * (static_cast<float>(firstPresses) - static_cast<float>(secondPresses));
        mPosition = std::clamp(mPosition, -1.f, 1.f);
        mShown += (mPosition - mShown) * std::min(1.f, dt * sShownFollow);
        if (mPosition >= 1.f)
            mWinner = 0;
        else if (mPosition <= -1.f)
            mWinner = 1;
        else if (mTime >= sMaxTime)
        {
            if (mPosition != 0.f)
                mWinner = mPosition > 0.f ? 0 : 1;
            else
                mWinner = mBias < 0.f ? 1 : 0;
        }
    }
}
