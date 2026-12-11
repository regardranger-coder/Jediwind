#include "saberloader.hpp"

#include "sabermodel.hpp"

#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>
#include <components/vfs/recursivedirectoryiterator.hpp>

#include <osg/Texture2D>

#include <iterator>
#include <stdexcept>

namespace Jediwind::Saber
{
    namespace
    {
        constexpr std::string_view sModelDirectory = "meshes/jediwind/sabers/";
        constexpr std::string_view sDefinitionDirectory = "jediacademy/ext_data/sabers/";

        std::vector<char> readAll(const VFS::Manager& vfs, std::string_view path)
        {
            const Files::IStreamPtr stream = vfs.get(VFS::Path::Normalized(path));
            return std::vector<char>(std::istreambuf_iterator<char>(*stream), std::istreambuf_iterator<char>());
        }
    }

    bool isSaberModel(std::string_view model)
    {
        return Misc::StringUtils::ciEndsWith(model, "." + std::string(sSaberModelExtension))
            && model.size() > sSaberModelExtension.size() + 1;
    }

    std::optional<SaberModelName> parseSaberModelPath(std::string_view normalizedPath)
    {
        if (!Misc::StringUtils::ciStartsWith(normalizedPath, sModelDirectory))
            return std::nullopt;
        std::string_view name = normalizedPath.substr(sModelDirectory.size());
        const std::string suffix = "." + std::string(sSaberModelExtension);
        if (!Misc::StringUtils::ciEndsWith(name, suffix) || name.find('/') != std::string_view::npos)
            return std::nullopt;
        name.remove_suffix(suffix.size());
        SaberModelName result;
        constexpr std::string_view unstableSuffix = ".unstable";
        if (Misc::StringUtils::ciEndsWith(name, unstableSuffix))
        {
            name.remove_suffix(unstableSuffix.size());
            result.mUnstable = true;
        }
        const std::size_t dot = name.find('.');
        result.mSaber = Misc::StringUtils::lowerCase(name.substr(0, dot));
        if (dot != std::string_view::npos)
            result.mColor = Misc::StringUtils::lowerCase(name.substr(dot + 1));
        if (result.mSaber.empty())
            return std::nullopt;
        return result;
    }

    std::vector<std::string> jediAcademyCandidates(std::string_view path, const std::vector<std::string_view>& extensions)
    {
        std::vector<std::string> result;
        if (path.empty() || path.front() == '[')
            return result;
        const std::string base = VFS::Path::normalizeFilename("jediacademy/" + std::string(path));
        result.push_back(base);
        const std::size_t slash = base.find_last_of('/');
        const std::size_t dot = base.find_last_of('.');
        const std::string stem
            = dot != std::string::npos && (slash == std::string::npos || dot > slash) ? base.substr(0, dot) : base;
        for (std::string_view extension : extensions)
        {
            std::string candidate = stem + std::string(extension);
            if (candidate != base)
                result.push_back(std::move(candidate));
        }
        return result;
    }

    std::string findJediAcademyFile(
        const VFS::Manager& vfs, std::string_view path, const std::vector<std::string_view>& extensions)
    {
        for (const std::string& candidate : jediAcademyCandidates(path, extensions))
            if (vfs.exists(VFS::Path::Normalized(candidate)))
                return candidate;
        return {};
    }

    SaberSounds findSaberSounds(const VFS::Manager& vfs, const SaberDefinition& definition)
    {
        const std::vector<std::string_view> audio{ ".wav", ".mp3" };
        return { findJediAcademyFile(vfs, definition.soundOn(), audio),
            findJediAcademyFile(vfs, definition.soundLoop(), audio),
            findJediAcademyFile(vfs, definition.soundOff(), audio) };
    }

    std::optional<SaberDefinition> findSaberDefinition(const VFS::Manager& vfs, std::string_view name)
    {
        const std::string wanted = Misc::StringUtils::lowerCase(name);
        for (const auto& path : vfs.getRecursiveDirectoryIterator(sDefinitionDirectory))
        {
            if (!Misc::StringUtils::ciEndsWith(path.value(), ".sab"))
                continue;
            const std::vector<char> text = readAll(vfs, path.value());
            for (SaberDefinition& definition : parseSaberDefinitions(std::string_view(text.data(), text.size())))
                if (definition.mName == wanted)
                    return std::move(definition);
        }
        return std::nullopt;
    }

    osg::ref_ptr<osg::Node> loadSaberModel(
        std::string_view normalizedPath, const VFS::Manager& vfs, Resource::ImageManager& imageManager)
    {
        const auto name = parseSaberModelPath(normalizedPath);
        if (!name)
            throw std::runtime_error("not a saber model path: " + std::string(normalizedPath));
        const auto definition = findSaberDefinition(vfs, name->mSaber);
        if (!definition)
            throw std::runtime_error("no Jedi Academy saber definition named '" + name->mSaber + "'");
        const std::string hiltPath = findJediAcademyFile(vfs, definition->model(), {});
        if (hiltPath.empty())
            throw std::runtime_error(
                "saber '" + name->mSaber + "': hilt model '" + std::string(definition->model()) + "' not found");
        const std::vector<char> bytes = readAll(vfs, hiltPath);
        const Ghoul2::GlmFile hilt = Ghoul2::GlmFile::parse(BinaryView(bytes.data(), bytes.size()), hiltPath);

        const Ghoul2::GlmTextureLoader loadTexture = [&](std::string_view shader) -> osg::ref_ptr<osg::Texture2D> {
            const std::string file = findJediAcademyFile(vfs, shader, { ".tga", ".jpg", ".png" });
            if (file.empty())
                return nullptr;
            osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(imageManager.getImage(VFS::Path::Normalized(file)));
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::REPEAT);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::REPEAT);
            return texture;
        };
        osg::ref_ptr<osg::Group> model = buildSaberModel(*definition, hilt, loadTexture, name->mColor, name->mUnstable);
        model->setName(std::string(normalizedPath));
        return model;
    }
}
