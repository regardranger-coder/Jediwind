#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_FORCEEFFECTS_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_FORCEEFFECTS_H

#include "effectfile.hpp"
#include "lightningbolt.hpp"

#include <string_view>

namespace Jediwind::Effects
{
    // Jedi Academy's own effects for its Force powers, read from the user's install.
    inline constexpr std::string_view sForcePushBlurEffect = "effects/force/pushblur.efx"; ///< on the pushing hand
    inline constexpr std::string_view sForceTouchEffect = "effects/force/force_touch.efx"; ///< a mind trick's cast
    inline constexpr std::string_view sForceConfusionEffect = "effects/force/confusion.efx"; ///< a tricked mind
    inline constexpr std::string_view sForceRageEffect = "effects/force/rage2.efx"; ///< around a raging body
    inline constexpr std::string_view sForceLightningEffect = "effects/force/lightning.efx"; ///< its flash at the hand
    inline constexpr std::string_view sForceDrainHandEffect = "effects/force/drain_hand.efx";
    inline constexpr std::string_view sForceDrainHitEffect = "effects/mp/drainhit.efx";

    /// An effect names shaders, and a few of those draw an image of another
    /// name: puts the images' names in their place.
    void resolveForceShaders(EffectFile& effect);

    /// Force heal: a breath of soft blue mist drifting up around the body.
    /// Jediwind's own (asked for by the user); spawn one every
    /// `sForceHealMistInterval` seconds at the body's middle, axis up.
    EffectFile forceHealMistEffect();
    inline constexpr float sForceHealMistInterval = 0.1f;
    /// Seconds a heal goes on giving off mist.
    inline constexpr float sForceHealMistTime = 1.6f;

    /// Force drain's bolts: lightning in red.
    BoltColours forceDrainColours();
}

#endif
