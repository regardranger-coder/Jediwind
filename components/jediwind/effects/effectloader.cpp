#include "effectloader.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/saber/saberloader.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include <iterator>

namespace Jediwind::Effects
{
    namespace
    {
        std::optional<EffectFile> loadNested(const VFS::Manager& vfs, std::string_view path, int depth);

        /// Loads the effects that `effect` plays. An effect that plays itself ends at some depth.
        void loadPlayed(const VFS::Manager& vfs, EffectFile& effect, int depth)
        {
            constexpr int deepest = 3;
            if (depth >= deepest)
                return;
            for (Primitive& primitive : effect.mPrimitives)
                for (const std::string& name : primitive.mPlayFx)
                {
                    const bool whole = name.find('.') != std::string::npos;
                    if (std::optional<EffectFile> played
                        = loadNested(vfs, whole ? name : "effects/" + name + ".efx", depth + 1))
                        primitive.mEffects.push_back(std::make_shared<const EffectFile>(std::move(*played)));
                }
        }
    }

    std::optional<EffectFile> loadEffectFile(const VFS::Manager& vfs, std::string_view path)
    {
        return loadNested(vfs, path, 0);
    }

    namespace
    {
        std::optional<EffectFile> loadNested(const VFS::Manager& vfs, std::string_view path, int depth)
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
            loadPlayed(vfs, effect, depth);
            return effect;
        }
    }

    osg::ref_ptr<osg::Texture2D> EffectTextureCache::get(std::string_view shader, const EffectTextureLoader& load)
    {
        const auto found = mTextures.find(shader);
        if (found != mTextures.end())
            return found->second;
        return mTextures.emplace(std::string(shader), load(shader)).first->second;
    }

    EffectTextureLoader makeEffectTextureLoader(const VFS::Manager& vfs, Resource::ImageManager& imageManager)
    {
        return [&vfs, &imageManager](std::string_view shader) -> osg::ref_ptr<osg::Texture2D> {
            if (shader == "$whiteimage")
            {
                osg::ref_ptr<osg::Image> white = new osg::Image;
                white->allocateImage(1, 1, 1, GL_RGB, GL_UNSIGNED_BYTE);
                white->setColor(osg::Vec4(1, 1, 1, 1), 0, 0);
                return new osg::Texture2D(white);
            }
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
