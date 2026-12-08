#include "skills.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    float swingSpeed(float weaponSpeed, float weaponSkill, float fatigueTerm)
    {
        const float weaponTerm
            = std::clamp(std::sqrt(std::max(weaponSpeed, 0.f) / sReferenceWeaponSpeed), 0.8f, 1.15f);
        const float skillTerm = 0.85f + 0.3f * std::clamp(weaponSkill, 0.f, 100.f) / 100.f;
        const float fatigueMult = std::clamp(0.6f + 0.32f * fatigueTerm, 0.84f, 1.f);
        return std::clamp(weaponTerm * skillTerm * fatigueMult, sSwingSpeedMin, sSwingSpeedMax);
    }

    TrainedSkill trainedSkill(TrainedMove move)
    {
        if (move == TrainedMove::KickHit)
            return TrainedSkill::HandToHand;
        if (move == TrainedMove::ForcePower)
            return TrainedSkill::Mysticism;
        return TrainedSkill::Acrobatics;
    }

    float trainingFactor(TrainedMove move)
    {
        switch (move)
        {
            case TrainedMove::Roll:
                return 0.5f;
            case TrainedMove::Aerial:
                return 1.5f;
            case TrainedMove::WallMove:
                return 2.f;
            case TrainedMove::Flip:
            case TrainedMove::KickHit:
            case TrainedMove::ForcePower:
                break;
        }
        return 1.f;
    }
}
