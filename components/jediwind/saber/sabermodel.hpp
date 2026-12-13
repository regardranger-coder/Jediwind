#ifndef OPENMW_COMPONENTS_JEDIWIND_SABER_SABERMODEL_H
#define OPENMW_COMPONENTS_JEDIWIND_SABER_SABERMODEL_H

#include "saberdefinition.hpp"

#include <components/jediwind/effects/lightningbolt.hpp>
#include <components/jediwind/ghoul2/glmscene.hpp>

#include <osg/Group>
#include <osg/MatrixTransform>
#include <osg/Texture2D>
#include <osg/Vec4f>

#include <optional>
#include <string_view>
#include <vector>

namespace Jediwind::Saber
{
    /// Jedi Academy world units to Morrowind units (pelvis height 35.6 vs 76.4).
    constexpr float sJediAcademyToMorrowind = 2.15f;

    /// Node names in a saber model. Blades are built hidden (node mask 0): the
    /// owner shows them while the saber is ignited and scales each blade's
    /// extent node along its local Z (0 = retracted, 1 = full length).
    inline constexpr std::string_view sSaberNodeName = "Jediwind Saber";
    inline constexpr std::string_view sBladeNodeName = "Jediwind Blade";
    inline constexpr std::string_view sBladeExtentNodeName = "Jediwind Blade Extent";
    /// Under each blade, beside its extent node (so not stretched with it), hidden
    /// until the owner shows them: a flare at the emitter and a spark the owner
    /// moves along the blade, for ignition and retraction (Jediwind's own effect).
    inline constexpr std::string_view sBladeFlareNodeName = "Jediwind Blade Flare";
    inline constexpr std::string_view sBladeSparkNodeName = "Jediwind Blade Spark";

    /// The blade colour drawn as a black core in a white glow (Jediwind's own).
    inline constexpr std::string_view sVoidBladeColor = "void";

    /// RGB(A) of a Jedi Academy colour name (red, orange, yellow, green, blue,
    /// purple), "void" (its white glow), or six hex digits "rrggbb" for any
    /// colour; anything else, "random" included, gives blue.
    osg::Vec4f bladeColor(std::string_view name);

    /// Whether a colour name is the void blade's (any case).
    bool isVoidBladeColor(std::string_view name);

    /// The colours of an unstable blade's arcs: red-orange when `arcColor` is
    /// empty, else that colour (a name or "rrggbb", as bladeColor) in a glow
    /// with a whiter core.
    Effects::BoltColours crackleColours(std::string_view arcColor);

    /// A blade's form: Jedi Academy's round beam, or one of Jediwind's own flat
    /// blades. Gladius: waisted and long-pointed, a black heart in a burning
    /// edge (the Daedric Hatesaber). Crescent: a slender, gently curved sabre
    /// of pale light (the Ayleid Moonsaber). Phase: a square-shouldered,
    /// chisel-ended bar that is half there, see-through round a bright
    /// filament (the Dwarven Phaseblade).
    enum class BladeShape
    {
        Beam,
        Gladius,
        Crescent,
        Phase,
    };

    /// A beam blade's proportions (the focusing lens of a saber, Jediwind's own):
    /// the standard blade, a long thin needle, a thick heavy blade or a short one;
    /// and the three blade classes of the sabers that stand in for Morrowind's own
    /// weapons. Heavy: a thick white-hot core in a dense, wide glow. Light: a thin
    /// core in the blade's own colour, nearly no white. Mixed: a white filament
    /// inside a sheath of coloured light.
    enum class BladeForm
    {
        Standard,
        Rapier,
        Broad,
        Shoto,
        Heavy,
        Light,
        Mixed,
    };

    /// The form named "rapier", "broad", "shoto", "heavy", "light" or "mixed" (any case); nullopt for any other name.
    std::optional<BladeForm> bladeFormFromName(std::string_view name);
    std::string_view bladeFormName(BladeForm form);
    /// A form's blade length and thickness as multiples of the standard blade's.
    float bladeFormLength(BladeForm form);
    float bladeFormWidth(BladeForm form);

    /// How a blade looks.
    struct BladeLook
    {
        osg::Vec4f mColor{ 0.15f, 0.4f, 1.f, 1.f }; ///< the glow's
        bool mVoidCore = false; ///< a black core, drawn over its glow
        bool mUnstable = false; ///< crackling arcs
        Effects::BoltColours mArc = crackleColours({});
        BladeShape mShape = BladeShape::Beam;
        float mHalfWidth = 1.8f; ///< of a gladius at its widest, Jedi Academy units (local X; it is thin along Y)
        BladeForm mForm = BladeForm::Standard; ///< a beam's proportions (a gladius has its own)
        /// Frames of a ragged edge burning round an unstable beam (white on black, the blade's
        /// point at the image's top), from a Jedi Academy saber mod the user mounted; empty: none.
        std::vector<osg::ref_ptr<osg::Texture2D>> mFray;
    };

    /// The look of a blade of that colour name, unstable or not, with arcs of `arcColor`.
    BladeLook bladeLook(std::string_view colorName, bool unstable = false, std::string_view arcColor = {});

    /// A blade along local +Z from the origin, `length` long: an opaque white
    /// core (black for a void blade) and an additive coloured glow, both unlit.
    osg::ref_ptr<osg::Node> buildBlade(float length, const BladeLook& look);
    osg::ref_ptr<osg::Node> buildBlade(float length, const osg::Vec4f& color, bool unstable = false);

    /// Frame of a hilt's blade tag: local +Z along the blade, origin at the
    /// emitter (hilt units).
    osg::Matrixf bladeFrame(const Ghoul2::GlmTag& tag);

    /// Saber in Morrowind weapon convention: the hilt's +Z (blade direction)
    /// becomes +Y, the grip stays at the origin, and Jedi Academy units are
    /// scaled to Morrowind units. One hidden blade per `*blade<n>` tag, up to
    /// the definition's blade count. `colorOverride` replaces the
    /// definition's colours when not empty. Unstable blades add branching arcs
    /// of `arcColor` (empty: red-orange).
    osg::ref_ptr<osg::Group> buildSaberModel(const SaberDefinition& definition, const Ghoul2::GlmFile& hilt,
        const Ghoul2::GlmTextureLoader& loadTexture, std::string_view colorOverride, bool unstable = false,
        std::string_view arcColor = {}, BladeForm form = BladeForm::Standard,
        const std::vector<osg::ref_ptr<osg::Texture2D>>& fray = {});

    /// A saber on a Morrowind sword's handle (Jediwind's own: the Daedric
    /// Hatesaber). `sword` is that sword's loaded mesh, in Morrowind weapon
    /// convention (grip at the origin, blade along +Y); its steel blade, the
    /// drawable reaching furthest along +Y (and any pieces end to end
    /// below it, beyond the grip), is taken off and one hidden blade
    /// of `bladeLength` (Jedi Academy units) and `look` is set where it began.
    /// Throws if the mesh has no drawables.
    osg::ref_ptr<osg::Group> buildSwordHiltSaberModel(
        osg::ref_ptr<osg::Node> sword, float bladeLength, const BladeLook& look);

    /// A saber on another mod's lightsaber mesh (Starwind's): `mesh` is that
    /// saber as its author made it, lit, in Morrowind weapon convention. What
    /// is blade in it (everything that reaches further from the grip than a
    /// hilt does) and the flat sprites of its glow are taken off, and hidden
    /// blades of `look` are put where they were, as long as they were: one
    /// along +Y, and for a double-bladed saber a second along -Y from the
    /// hilt's other end. A pike's haft reaches as far back as a second blade
    /// would but has no blade drawn there, and stays. Throws if the mesh has no blade
    /// or no hilt.
    osg::ref_ptr<osg::Group> buildMeshHiltSaberModel(osg::ref_ptr<osg::Node> mesh, const BladeLook& look);

    /// The blade nodes of a saber model (or any subgraph), in blade order.
    std::vector<osg::MatrixTransform*> findBlades(osg::Node& root);
    /// A blade's flare or spark node (sBladeFlareNodeName, sBladeSparkNodeName); null if it has none.
    osg::MatrixTransform* findBladeChild(osg::MatrixTransform& blade, std::string_view name);
    /// A soft round glow of `radius` (crossed quads, additive) in `color` with a white-hot centre.
    osg::ref_ptr<osg::Node> buildFlare(float radius, const osg::Vec4f& color);

    /// The colour of a blade node's glow (white when it has none).
    osg::Vec4f findBladeColor(osg::Node& blade);
    /// The full length of a blade node's core along its local +Z (its own
    /// units, before the extent scale), or 0.
    float findBladeLength(osg::Node& blade);

    /// A lit blade in world space: emitter to tip, and its colour.
    struct LitBlade
    {
        osg::Vec3f mBase;
        osg::Vec3f mTip;
        osg::Vec4f mColor;
    };
}

#endif
