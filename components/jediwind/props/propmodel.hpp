#ifndef OPENMW_COMPONENTS_JEDIWIND_PROPS_PROPMODEL_H
#define OPENMW_COMPONENTS_JEDIWIND_PROPS_PROPMODEL_H

#include <osg/Node>
#include <osg/Vec4f>
#include <osg/ref_ptr>

#include <optional>
#include <string>
#include <string_view>

namespace Jediwind::Props
{
    /// Small items of Jediwind's own whose models are made in code, so that no
    /// mesh file is shipped. An item record names one instead of a mesh file:
    ///
    ///     meshes/jediwind/props/<kind>[.<rrggbb>].jwprop
    ///
    /// for example `jediwind/props/crystal.40a0ff.jwprop` in a miscellaneous
    /// item's record. The colour is the prop's glow; each kind has its own
    /// when none is given.
    inline constexpr std::string_view sPropModelExtension = "jwprop";

    enum class PropKind
    {
        /// A holocron of the light side: a cube of light in a lattice frame.
        HolocronCube,
        /// A holocron of the dark side: a four-sided pyramid in a banded frame.
        HolocronPyramid,
        /// A saber crystal: a six-sided shard, pointed at both ends.
        Crystal,
        /// A focusing lens: a ring of metal round a disc of light.
        Lens,
        /// A blaster's power cell: a small metal case with a strip of light.
        PowerCell,
    };

    struct PropModelName
    {
        PropKind mKind = PropKind::Crystal;
        osg::Vec4f mColor{ 1.f, 1.f, 1.f, 1.f };
    };

    /// The kind named "holocron_cube", "holocron_pyramid", "crystal", "lens" or "cell" (any case).
    std::optional<PropKind> propKindFromName(std::string_view name);
    std::string_view propKindName(PropKind kind);
    /// A kind's glow when its model path names none.
    osg::Vec4f defaultPropColor(PropKind kind);

    /// Whether a record's model (as stored) is a prop model path.
    bool isPropModel(std::string_view model);

    /// Splits a normalized prop model path; nullopt if it is not one (another
    /// directory or extension, an unknown kind, a colour that is not six hex digits).
    std::optional<PropModelName> parsePropModelPath(std::string_view normalizedPath);

    /// The prop in Morrowind units, resting on the ground at its origin: a few
    /// lit metal parts and an unlit glowing body in the prop's colour.
    osg::ref_ptr<osg::Node> buildPropModel(const PropModelName& name);

    /// buildPropModel for a model path; throws std::runtime_error if it is not one.
    osg::ref_ptr<osg::Node> loadPropModel(std::string_view normalizedPath);
}

#endif
