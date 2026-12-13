#ifndef OPENMW_COMPONENTS_JEDIWIND_SABER_BLASTERMODEL_H
#define OPENMW_COMPONENTS_JEDIWIND_SABER_BLASTERMODEL_H

#include <components/jediwind/weapons/gun.hpp>

#include <osg/Matrixf>
#include <osg/Node>
#include <osg/Vec4f>
#include <osg/ref_ptr>

#include <functional>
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
    ///     meshes/jediwind/blasters/<gun>.jwblaster          a gun in a hand or in the world
    ///     meshes/jediwind/blasters/<gun>.view.jwblaster     the same gun as seen in first person
    ///     meshes/jediwind/blasters/bolt[.<colour>[-<length>-<width>]].jwblaster
    ///
    /// <gun> is one of Jedi Academy's guns (components/jediwind/weapons/gun.hpp):
    /// `pistol` (the Bryar), `rifle` (the E-11), `dl44`, `disruptor`,
    /// `bowcaster`, `repeater`, `demp2`, `flechette`, `rocket`, `concussion`,
    /// `tusken`. `bolt` is the shot in flight, in a blade colour name or
    /// "rrggbb" (red when none is given), its length and width in hundredths
    /// of a blaster bolt's. The ammunition as an item is a prop
    /// (components/jediwind/props/propmodel.hpp, kind "cell").
    ///
    /// A gun may also look like another game file's (a Starwind blaster), and fire as one of these:
    ///
    ///     meshes/jediwind/blasters/<gun>.<hold>/<mesh>.jwblaster
    ///     meshes/jediwind/blasters/<gun>.<hold>.view/<mesh>.jwblaster
    ///
    /// is the mesh `meshes/<mesh>.nif`, made to be held as <hold> says (GunMeshHold): "crossbow",
    /// "bow" or "flipped". It lies in the world as its file has it; in a hand and in first person
    /// it is turned by `gunMeshFrame`.
    inline constexpr std::string_view sBlasterModelExtension = "jwblaster";

    /// The node at a gun's muzzle (Jedi Academy's *flash tag), where its bolts start.
    inline constexpr std::string_view sMuzzleNodeName = "Jediwind Muzzle";

    /// What a blaster model is, as far as holding it goes: a gun held as a
    /// pistol, a gun held as a rifle, or a bolt.
    enum class BlasterModelKind
    {
        Pistol,
        Rifle,
        Bolt,
    };

    /// How a mesh made for Morrowind lies in its file, the hand at the origin.
    enum class GunMeshHold
    {
        Crossbow, ///< barrel near +Y, top -X: on the weapon bone, as a crossbow
        Bow, ///< barrel near +X, top +Y: on the left hand's bone, as a bow
        Flipped, ///< barrel near +Y, top -Z
    };

    struct BlasterModelName
    {
        BlasterModelKind mKind = BlasterModelKind::Pistol;
        std::optional<Weapons::Gun> mGun; ///< which gun; none for a bolt
        bool mView = false; ///< the gun as seen in first person
        std::string mColor; ///< a bolt's, lower case; empty: red
        float mLength = 1.f; ///< a bolt's, in a blaster bolt's
        float mWidth = 1.f;
        std::string mMesh; ///< the mesh it looks like ("meshes/....nif"); empty: the gun's own
        GunMeshHold mHold = GunMeshHold::Crossbow; ///< of that mesh
    };

    std::optional<BlasterModelKind> blasterModelKindFromName(std::string_view name);
    std::string_view blasterModelKindName(BlasterModelKind kind);

    /// Splits a normalized blaster model path; nullopt if it is not one.
    std::optional<BlasterModelName> parseBlasterModelPath(std::string_view normalizedPath);

    /// The kind a record's model (as stored: any case, either slash, with or
    /// without "meshes/") names, or nullopt if it is not a blaster model.
    std::optional<BlasterModelKind> blasterModelKind(std::string_view model);

    /// The gun a weapon record's model (as stored) names, or nullopt.
    std::optional<Weapons::Gun> blasterGun(std::string_view model);

    /// Whether a weapon record's model is one of the guns.
    bool isBlasterGunModel(std::string_view model);

    /// The model path (with "meshes/") of a bolt in flight of that colour and size.
    std::string blasterBoltModelPath(std::string_view color = {}, float length = 1.f, float width = 1.f);
    /// The bolt of one of a gun's ways of firing.
    std::string blasterBoltModelPath(const Weapons::FireMode& mode);
    /// A bolt of that way of firing at that charge (0..1), with its model.
    Weapons::Shot blasterShot(const Weapons::FireMode& mode, float charge = 0.f);
    /// The model path (with "meshes/") of a gun as seen in first person.
    std::string blasterViewModelPath(Weapons::Gun gun);

    /// The model path (with "meshes/") of the gun a weapon record's model names, as seen in first
    /// person; empty if it names none.
    std::string blasterViewModelPath(std::string_view model);

    /// The node whose matrix turns a gun with a mesh of another game file's into a gun's own axes
    /// (barrel +X, top +Z, the hand at the origin). Absent from Jedi Academy's guns, which are in them.
    inline constexpr std::string_view sGunFrameNodeName = "Jediwind Gun Frame";

    /// That turn for a mesh: `triangles` are its corners, three to a triangle. The hold gives it roughly;
    /// the barrel is then laid level along the direction most of the mesh's long edges share.
    osg::Matrixf gunMeshFrame(const std::vector<osg::Vec3f>& triangles, GunMeshHold hold);

    /// The muzzle of such a mesh in a gun's own axes: the middle of its foremost end.
    osg::Vec3f gunMeshMuzzle(const std::vector<osg::Vec3f>& triangles, const osg::Matrixf& frame);

    /// Jedi Academy engine paths of a gun's model as held, the first that exists is used.
    std::vector<std::string_view> blasterGunSources(Weapons::Gun gun);
    std::vector<std::string_view> blasterGunSources(BlasterModelKind kind);

    /// The turn about a gun model's up axis that brings its barrel, which
    /// ends at `muzzle` (the *flash tag, in the model), on to +X.
    osg::Matrixf blasterBarrelTurn(const osg::Vec3f& muzzle);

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
    osg::ref_ptr<osg::Node> buildBlasterBolt(const osg::Vec4f& color, float length = 1.f, float width = 1.f);

    /// The model named by a blaster model path; throws std::runtime_error if it
    /// is not one, or if the user's Jedi Academy install has no such gun.
    /// `loadMesh` loads a game mesh, for the guns that look like one; what it returns is changed.
    osg::ref_ptr<osg::Node> loadBlasterModel(std::string_view normalizedPath, const VFS::Manager& vfs,
        Resource::ImageManager& imageManager,
        const std::function<osg::ref_ptr<osg::Node>(std::string_view mesh)>& loadMesh);
}

#endif
