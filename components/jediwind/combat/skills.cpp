#include "skills.hpp"

#include <algorithm>
#include <cmath>

namespace Jediwind::Combat
{
    float swingSpeed(float weaponSpeed, float weaponSkill, float fatigueTerm)
    {
        const float weaponTerm
            = std::clamp(std::sqrt(std::max(weaponSpeed, 0.f) / sReferenceWeaponSpeed), 0.8f, 1.15f);
        // 0.9 at skill 0, 1 at 50, 1.15 at 100: a beginner is a little slow, never sluggish.
        const float skill = std::clamp(weaponSkill, 0.f, 100.f);
        const float skillTerm = skill <= 50.f ? 0.9f + 0.1f * skill / 50.f : 1.f + 0.15f * (skill - 50.f) / 50.f;
        // Morrowind fighters are short of breath most of the time (running drains fatigue):
        // exhaustion costs up to 8%, not the 16% it did.
        const float fatigueMult = std::clamp(0.8f + 0.16f * fatigueTerm, 0.92f, 1.f);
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
