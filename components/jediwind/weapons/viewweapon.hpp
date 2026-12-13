#ifndef OPENMW_COMPONENTS_JEDIWIND_WEAPONS_VIEWWEAPON_H
#define OPENMW_COMPONENTS_JEDIWIND_WEAPONS_VIEWWEAPON_H

#include "md3file.hpp"
#include "weapondata.hpp"

#include <components/jediwind/ghoul2/glmscene.hpp>

#include <osg/Group>
#include <osg/ref_ptr>

#include <string>
#include <string_view>

namespace VFS
{
    class Manager;
}

namespace Resource
{
    class ImageManager;
}

namespace Jediwind::Weapons
{
    /// The guns as the user's Jedi Academy install has them: gun.hpp's rules
    /// with what ext_data/weapons.dat gives. Read once and kept; the rules as
    /// they stand when the install has no weapons.dat.
    const GunData& installedGun(Gun gun, const VFS::Manager& vfs);

    /// The node at the muzzle of a gun seen in first person (its tag_flash).
    inline constexpr std::string_view sViewMuzzleNodeName = "Jediwind View Muzzle";

    /// One frame of an MD3 model as geometry, in the model's own space.
    osg::ref_ptr<osg::Group> buildMd3(const Md3File& model, std::size_t frame, const Ghoul2::GlmTextureLoader& loadTexture);

    /// The Jedi Academy paths that go with a first-person weapon model
    /// "models/weapons2/x/x.md3": "x_hand.md3", which places it in view, and
    /// its barrels "x_barrel.md3", "x_barrel2.md3", ...
    std::string viewHandPath(std::string_view viewModel);
    std::string viewBarrelPath(std::string_view viewModel, int index);

    /// Where a gun rests in view when its model has no "_hand" file: Jedi
    /// Academy units ahead of, to the left of and above the eye.
    inline const osg::Vec3f sDefaultViewPlace(12.f, -5.f, -9.f);

    /// The same for a gun that looks like a game mesh (Saber::GunMeshHold), its hand there.
    inline osg::Vec3f gunMeshViewPlace(GunGrip grip)
    {
        return grip == GunGrip::Pistol ? osg::Vec3f(14.f, -5.f, -7.f) : osg::Vec3f(12.f, -5.f, -7.f);
    }

    /// A gun as it is seen in first person, in Jedi Academy's view space: the
    /// eye at the origin, looking along +X, with +Y to the left and +Z up, in
    /// Jedi Academy units. The gun with its barrels, placed by its "_hand"
    /// model, and a node at its muzzle. Throws std::runtime_error when the
    /// install has no such model.
    osg::ref_ptr<osg::Group> loadViewWeapon(Gun gun, const VFS::Manager& vfs, Resource::ImageManager& imageManager);
}

#endif
