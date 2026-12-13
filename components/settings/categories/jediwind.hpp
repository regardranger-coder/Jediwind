#ifndef OPENMW_COMPONENTS_SETTINGS_CATEGORIES_JEDIWIND_H
#define OPENMW_COMPONENTS_SETTINGS_CATEGORIES_JEDIWIND_H

#include <components/settings/sanitizerimpl.hpp>
#include <components/settings/settingvalue.hpp>

namespace Settings
{
    struct JediwindCategory : WithIndex
    {
        using WithIndex::WithIndex;

        /// Melee weapons use Jedi Academy saber animation (stance and swings) in place
        /// of Morrowind's attack animation, with a saber style per weapon type.
        SettingValue<bool> mMeleeAsSabers{ mIndex, "Jediwind", "melee weapons as sabers" };
        /// Drawn bows and crossbows are held and fired with Jedi Academy's blaster
        /// animation (upper body; bows as pistols, crossbows as rifles). For
        /// settings where ranged weapons are blasters, such as Starwind.
        SettingValue<bool> mRangedAsBlasters{ mIndex, "Jediwind", "ranged weapons as blasters" };
        /// People who carry a bow or crossbow carry a blaster in its place (never a
        /// bow a quest looks for). Not where ranged weapons are blasters already.
        SettingValue<bool> mBlastersForArchers{ mIndex, "Jediwind", "blasters for archers" };
        /// Humanoid actors walk, run, strafe, turn, crouch, swim and fall with Jedi
        /// Academy's movement animation in place of Morrowind's (third person).
        SettingValue<bool> mJediAcademyMovement{ mIndex, "Jediwind", "jedi academy movement" };
        /// Humanoid actors flinch, fall and die with Jedi Academy's animation, by the
        /// side the blow came from, in place of Morrowind's (third person).
        SettingValue<bool> mJediAcademyReactions{ mIndex, "Jediwind", "jedi academy reactions" };
        /// A body that dies with Jedi Academy's animation also falls by itself: the
        /// animation starts the fall, then the body drops, lies on what is under it and
        /// stops at walls (Jedi Academy's `broadsword`).
        SettingValue<bool> mRagdollDeaths{ mIndex, "Jediwind", "ragdoll deaths" };
        /// NPCs with a saber duel the Jedi Academy way when in reach of their target:
        /// they circle, step back out of a combo, back off to recover and roll clear
        /// of swings and thrown sabers (components/jediwind/combat/duel.hpp).
        SettingValue<bool> mJediAcademyDuelAi{ mIndex, "Jediwind", "jedi academy duel ai" };
        /// How often NPCs use Force powers in a fight: 0 never, 1 as designed, 2 twice as often.
        SettingValue<float> mNpcForcePowers{ mIndex, "Jediwind", "npc force powers", makeClampSanitizerFloat(0, 2) };
        /// Fade time between native and Jedi Academy animation, in seconds.
        SettingValue<float> mBlendTime{ mIndex, "Jediwind", "blend time", makeClampSanitizerFloat(0.f, 2.f) };
        /// Time one Jedi Academy layer takes to cross into another (a gait into the
        /// next, the legs between a full-body sequence and the movement loop), in seconds.
        SettingValue<float> mMovementBlendTime{ mIndex, "Jediwind", "movement blend time",
            makeClampSanitizerFloat(0.f, 1.f) };
        /// Time a Jedi Academy sequence takes to blend in from the pose the one before it
        /// left (swing to chain transition, swing to return, return to stance), in seconds.
        SettingValue<float> mSequenceBlendTime{ mIndex, "Jediwind", "sequence blend time",
            makeClampSanitizerFloat(0.f, 1.f) };
        /// Jediwind's own interface look (dark panels, light lines, cut corners, new colours
        /// and main menu) in place of Morrowind's. Takes effect on the next start.
        /// A lit blade leaves a short trail behind it when it moves (Jedi Academy's
        /// gfx/effects/sabers/blurglow and blurcore, so a trail mod changes its look).
        SettingValue<bool> mSaberTrails{ mIndex, "Jediwind", "saber trails" };
        /// Attack held with a movement key held: swings flow on, one into the next.
        /// Off, each swing of a held attack needs a new direction.
        SettingValue<bool> mHeldAttackFlows{ mIndex, "Jediwind", "held attack flows" };
        /// Procedural swing motion in third person (components/jediwind/combat/swingmotion.hpp):
        /// how much each saber swing differs from its sequence, and how heavy the blade is. 0: off.
        SettingValue<float> mSwingVariation{ mIndex, "Jediwind", "swing variation", makeClampSanitizerFloat(0.f, 2.f) };
        SettingValue<float> mBladeWeight{ mIndex, "Jediwind", "blade weight", makeClampSanitizerFloat(0.f, 2.f) };
        /// How hard what a blade meets (a blade, a shield, a body, a wall) knocks it aside. 0: not at all.
        SettingValue<float> mBladeContact{ mIndex, "Jediwind", "blade contact", makeClampSanitizerFloat(0.f, 2.f) };
        /// Brightness and size of the flare where two sabers meet (0: none).
        SettingValue<float> mClashFlareStrength{ mIndex, "Jediwind", "clash flare strength",
            makeClampSanitizerFloat(0.f, 2.f) };
        /// A lit blade lights what is around it in its colour.
        SettingValue<bool> mSaberLight{ mIndex, "Jediwind", "saber light" };
        /// A lit blade touching the world throws sparks and leaves a glowing burn mark
        /// (Jedi Academy's cg_saberEntMarks).
        SettingValue<bool> mSaberWallMarks{ mIndex, "Jediwind", "saber wall marks" };
        /// A lit blade that cuts someone leaves a burned slash on their skin, clothes or
        /// armour: it glows, sizzles and smokes, moves with them and cools to a scorch.
        SettingValue<bool> mSaberBodyMarks{ mIndex, "Jediwind", "saber body marks" };
        SettingValue<bool> mInterfaceTheme{ mIndex, "Jediwind", "interface theme" };
        /// Under the theme, play the logo film (video/jediwind_logo.mp4) before the main menu.
        SettingValue<bool> mLogoFilm{ mIndex, "Jediwind", "logo film" };
        SettingValue<bool> mJediAcademyControls{ mIndex, "Jediwind", "jedi academy controls" };
        /// Jediwind's own HUD (scripts/jediwind/hud.lua and hotbar.lua): the engine
        /// hides its health, magicka and fatigue bars and weapon and spell boxes and
        /// moves the minimap to the top right. Takes effect on the next start.
        SettingValue<bool> mJediwindHud{ mIndex, "Jediwind", "jediwind hud" };
        /// The side the interface theme and HUD are drawn in: light (bronze and gold)
        /// or dark (black iron and ember red). Changed live from the Jediwind settings page.
        SettingValue<std::string> mInterfaceSide{ mIndex, "Jediwind", "interface side",
            makeEnumSanitizerString({ "light", "dark" }) };
    };
}

#endif
