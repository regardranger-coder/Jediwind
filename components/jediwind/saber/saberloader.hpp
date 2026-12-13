#ifndef OPENMW_COMPONENTS_JEDIWIND_SABER_SABERLOADER_H
#define OPENMW_COMPONENTS_JEDIWIND_SABER_SABERLOADER_H

#include "saberdefinition.hpp"
#include "sabermodel.hpp"

#include <osg/Node>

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
    /// Item models name a Jedi Academy saber definition instead of a mesh file:
    ///
    ///     meshes/jediwind/sabers/<saber>[.<colour>][.<form>][.unstable[-<rrggbb>]].jwsaber
    ///
    /// for example `jediwind/sabers/single_1.green.jwsaber` in a weapon record.
    /// The colour may be "void" (a black core in a white glow); the form is
    /// "rapier", "broad", "shoto", or one of the blade classes "heavy", "light"
    /// and "mixed" (bladeFormFromName; so named with no colour
    /// before it, the saber keeps its definition's colour); an unstable blade's
    /// arcs take the colour after "unstable-", else red-orange.
    ///
    /// A <saber> with a directory in it is no definition but another mod's
    /// lightsaber mesh (Starwind's), whose hilt the saber keeps:
    /// `jediwind/sabers/lg/weapon/l_bl_cl.blue.jwsaber` is
    /// `meshes/lg/weapon/l_bl_cl.nif` with Jediwind's blade for its own.
    inline constexpr std::string_view sSaberModelExtension = "jwsaber";

    struct SaberModelName
    {
        std::string mSaber; ///< definition name or hilt mesh (without "meshes/" and ".nif"), lower case
        std::string mColor; ///< empty: the definition's own colour
        bool mUnstable = false;
        std::string mArcColor; ///< "rrggbb", lower case; empty: red-orange
        BladeForm mForm = BladeForm::Standard;
    };

    /// Whether a saber's name is a hilt mesh of another mod's, not a definition.
    bool isHiltMesh(std::string_view saber);

    /// Splits a normalized saber model path; nullopt if it is not one.
    std::optional<SaberModelName> parseSaberModelPath(std::string_view normalizedPath);

    /// Whether a weapon record's model (as stored, any case, with or without
    /// "meshes/", either slash) is a saber definition: a lightsaber.
    bool isSaberModel(std::string_view model);

    /// Whether such a model is an everyday saber: one of the blade classes (heavy,
    /// light, mixed) that stand in for Morrowind's own weapons. Anyone may carry
    /// one; unlike a Jedi's or Sith's it does not mark its bearer as a Force user.
    bool isEverydaySaberModel(std::string_view model);

    /// `path` (a Jedi Academy engine path such as "sound/weapons/saber/saberon.wav")
    /// under `jediacademy/`, as given and then with each of `extensions` in
    /// place of its own, normalized. Retail data often names one extension and
    /// ships another.
    std::vector<std::string> jediAcademyCandidates(std::string_view path, const std::vector<std::string_view>& extensions);

    /// First candidate that exists in the VFS, or empty.
    std::string findJediAcademyFile(
        const VFS::Manager& vfs, std::string_view path, const std::vector<std::string_view>& extensions);

    /// Sound files of a saber, resolved in the VFS (empty when missing).
    struct SaberSounds
    {
        std::string mOn;
        std::string mLoop;
        std::string mOff;
    };
    SaberSounds findSaberSounds(const VFS::Manager& vfs, const SaberDefinition& definition);

    /// The definition named `name` from jediacademy/ext_data/sabers/*.sab. A
    /// sword hilt saber (findSwordHiltSaber) has none of its own: it gets
    /// `single_1`'s under its own name, for the sounds. So does a hilt mesh.
    std::optional<SaberDefinition> findSaberDefinition(const VFS::Manager& vfs, std::string_view name);

    /// A saber of Jediwind's own on a Morrowind sword's handle, named like a
    /// Jedi Academy definition in a saber model path
    /// (`jediwind/sabers/hatesaber.<rrggbb>.unstable-<rrggbb>.jwsaber`): the
    /// sword's mesh comes from the user's Morrowind data, its steel blade is
    /// taken off and a blade of the path's colours is put there: one of the
    /// flat shapes, or a beam (the Great Houses' sabers) of the form named
    /// here unless the path names another.
    struct SwordHiltSaber
    {
        std::string_view mName; ///< lower case
        std::string_view mSwordMesh; ///< VFS path of the Morrowind sword
        float mBladeLength; ///< Jedi Academy units (a beam's before its form stretches it)
        float mBladeHalfWidth; ///< of a flat blade at its widest, Jedi Academy units
        std::string_view mDefaultColor; ///< the blade's when the path names none
        BladeShape mShape = BladeShape::Gladius;
        BladeForm mForm = BladeForm::Standard; ///< a beam's
    };

    /// The sword hilt saber of that definition name (any case), or null.
    const SwordHiltSaber* findSwordHiltSaber(std::string_view name);

    /// Loads a Morrowind mesh by VFS path (a new, unshared scene each call).
    using MeshLoader = std::function<osg::ref_ptr<osg::Node>(std::string_view)>;

    /// Builds the scene of a `.jwsaber` model path (hilt from the user's Jedi
    /// Academy install, or for a sword hilt saber or a hilt mesh from `loadMesh`; hidden
    /// blades). Throws if the definition or hilt is missing or malformed.
    osg::ref_ptr<osg::Node> loadSaberModel(std::string_view normalizedPath, const VFS::Manager& vfs,
        Resource::ImageManager& imageManager, const MeshLoader& loadMesh = {});
}

#endif
