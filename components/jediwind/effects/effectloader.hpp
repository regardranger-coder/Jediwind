#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_EFFECTLOADER_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_EFFECTLOADER_H

#include "effectfile.hpp"
#include "effectinstance.hpp"
#include "effectshader.hpp"

#include <map>
#include <optional>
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

namespace Jediwind::Effects
{
    /// The Jedi Academy clash effect, overridden by any mounted mod archive
    /// that ships its own copy.
    inline constexpr std::string_view sSaberClashEffect = "effects/saber/saber_clash.efx";

    /// Parses a Jedi Academy effect (`path` as the game names it, e.g.
    /// "effects/saber/saber_clash.efx", found under `jediacademy/`);
    /// nullopt when it is not in the VFS. Parse issues are logged. The effects
    /// it plays in turn (Primitive::mPlayFx) are loaded with it.
    std::optional<EffectFile> loadEffectFile(const VFS::Manager& vfs, std::string_view path);

    /// Resolves effect shader names to image files under `jediacademy/`
    /// (the name as given, then .jpg, .tga, .png); missing ones give null.
    EffectTextureLoader makeEffectTextureLoader(const VFS::Manager& vfs, Resource::ImageManager& imageManager);

    /// Keeps what `load` gave for each name, so that an effect played many times
    /// does not send its images to the graphics card anew every time.
    class EffectTextureCache
    {
    public:
        osg::ref_ptr<osg::Texture2D> get(std::string_view shader, const EffectTextureLoader& load);

    private:
        std::map<std::string, osg::ref_ptr<osg::Texture2D>, std::less<>> mTextures;
    };

    /// A Jedi Academy sound path resolved in the VFS (.wav and .mp3 tried),
    /// or empty.
    std::string findEffectSound(const VFS::Manager& vfs, std::string_view path);
}

#endif
