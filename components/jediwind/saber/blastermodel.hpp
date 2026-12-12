#ifndef OPENMW_COMPONENTS_JEDIWIND_SABER_BLASTERMODEL_H
#define OPENMW_COMPONENTS_JEDIWIND_SABER_BLASTERMODEL_H

#include <osg/Node>
#include <osg/Vec4f>
#include <osg/ref_ptr>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace VFS
{
    class Manager;
}

namespace Resource
{
    class ImageManager;
}

namespace Jediwind::Saber
{
    /// Blasters are items of Jediwind's own whose models come from the user's
    /// Jedi Academy install (the guns) or are made in code (their bolts and
    /// power cells), so that no mesh file is shipped. A record names one
    /// instead of a mesh file:
    ///
    ///     meshes/jediwind/blasters/<kind>[.<colour>].jwblaster
    ///
    /// `pistol` and `rifle` are weapons (Jedi Academy's DL-44 and E-11);
    /// `bolt` is the shot in flight, in a blade colour name or "rrggbb" (red
    /// when none is given). The ammunition as an item is a prop
    /// (components/jediwind/props/propmodel.hpp, kind "cell").
    inline constexpr std::string_view sBlasterModelExtension = "jwblaster";

    /// The node at a gun's muzzle (Jedi Academy's *flash tag), where its bolts start.
    inline constexpr std::string_view sMuzzleNodeName = "Jediwind Muzzle";

    enum class BlasterModelKind
    {
        Pistol,
        Rifle,
        Bolt,
    };

    struct BlasterModelName
    {
        BlasterModelKind mKind = BlasterModelKind::Pistol;
        std::string mColor; ///< lower case; empty: red
    };

    std::optional<BlasterModelKind> blasterModelKindFromName(std::string_view name);
    std::string_view blasterModelKindName(BlasterModelKind kind);

    /// Splits a normalized blaster model path; nullopt if it is not one.
    std::optional<BlasterModelName> parseBlasterModelPath(std::string_view normalizedPath);

    /// The kind a record's model (as stored: any case, either slash, with or
    /// without "meshes/") names, or nullopt if it is not a blaster model.
    std::optional<BlasterModelKind> blasterModelKind(std::string_view model);

    /// Whether a weapon record's model is one of the guns (a pistol or rifle).
    bool isBlasterGunModel(std::string_view model);

    /// The model path (with "meshes/") of a bolt in flight of that colour.
    std::string blasterBoltModelPath(std::string_view color = {});

    /// Jedi Academy engine paths of a gun's model, the first that exists is used.
    std::vector<std::string_view> blasterGunSources(BlasterModelKind kind);

    /// Jedi Academy engine paths (without extension) of a gun's firing sound and
    /// of a bolt's sounds when it hits a wall, a body, or is turned by a saber.
    std::string_view blasterFireSound(BlasterModelKind kind);
    inline constexpr std::string_view sBlasterHitWallSound = "sound/weapons/blaster/hit_wall";
    inline constexpr std::string_view sBlasterReflectSound = "sound/weapons/blaster/reflect"; // 1..3
    inline constexpr int sBlasterReflectSoundCount = 3;
    /// Jedi Academy's effect files for a shot leaving the muzzle, hitting the world or a body, and being turned.
    inline constexpr std::string_view sBlasterMuzzleEffect = "effects/blaster/muzzle_flash.efx";
    inline constexpr std::string_view sBlasterWallEffect = "effects/blaster/wall_impact.efx";
    inline constexpr std::string_view sBlasterFleshEffect = "effects/blaster/flesh_impact.efx";
    inline constexpr std::string_view sBlasterDeflectEffect = "effects/blaster/deflect.efx";

    /// A bolt of light along +Y, centred on the origin, Morrowind units.
    osg::ref_ptr<osg::Node> buildBlasterBolt(const osg::Vec4f& color);

    /// The model named by a blaster model path; throws std::runtime_error if it
    /// is not one, or if the user's Jedi Academy install has no such gun.
    osg::ref_ptr<osg::Node> loadBlasterModel(
        std::string_view normalizedPath, const VFS::Manager& vfs, Resource::ImageManager& imageManager);
}

#endif
