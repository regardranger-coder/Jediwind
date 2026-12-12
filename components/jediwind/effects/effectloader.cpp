#include "effectloader.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/saber/saberloader.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include <iterator>

namespace Jediwind::Effects
{
    std::optional<EffectFile> loadEffectFile(const VFS::Manager& vfs, std::string_view path)
    {
        const std::string file = Saber::findJediAcademyFile(vfs, path, {});
        if (file.empty())
            return std::nullopt;
        const Files::IStreamPtr stream = vfs.get(VFS::Path::Normalized(file));
        const std::string text((std::istreambuf_iterator<char>(*stream)), std::istreambuf_iterator<char>());
        std::vector<EffectParseIssue> issues;
        EffectFile effect = parseEffectFile(text, &issues);
        for (const EffectParseIssue& issue : issues)
            Log(Debug::Verbose) << "Jediwind: " << file << " line " << issue.mLine << ": " << issue.mMessage;
        Log(Debug::Info) << "Jediwind: loaded effect " << file << " (" << effect.mPrimitives.size() << " primitives)";
        return effect;
    }

    EffectTextureLoader makeEffectTextureLoader(const VFS::Manager& vfs, Resource::ImageManager& imageManager)
    {
        return [&vfs, &imageManager](std::string_view shader) -> osg::ref_ptr<osg::Texture2D> {
            const std::string file = Saber::findJediAcademyFile(vfs, shader, { ".jpg", ".tga", ".png" });
            if (file.empty())
            {
                Log(Debug::Warning) << "Jediwind: effect texture '" << shader << "' not found";
                return nullptr;
            }
            osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(imageManager.getImage(VFS::Path::Normalized(file)));
            texture->setResizeNonPowerOfTwoHint(false); // some are 48x48
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
            return texture;
        };
    }

    std::string findEffectSound(const VFS::Manager& vfs, std::string_view path)
    {
        return Saber::findJediAcademyFile(vfs, path, { ".wav", ".mp3" });
    }
}
