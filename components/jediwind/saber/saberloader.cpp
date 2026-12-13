#include "saberloader.hpp"

#include "sabermodel.hpp"

#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>
#include <components/vfs/recursivedirectoryiterator.hpp>

#include <osg/Texture2D>

#include <algorithm>
#include <cctype>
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

        /// The frames of an unstable blade's ragged edge, from a mounted unstable blade mod
        /// (UnstableRedBlade's images); empty when the user has none.
        std::vector<osg::ref_ptr<osg::Texture2D>> findFrayTextures(
            const VFS::Manager& vfs, Resource::ImageManager& imageManager)
        {
            std::vector<osg::ref_ptr<osg::Texture2D>> result;
            for (int i = 1; i <= 8; ++i)
            {
                const std::string file = findJediAcademyFile(
                    vfs, "gfx/effects/sabers/unstable/unstable_line" + std::to_string(i) + ".jpg", { ".tga", ".png" });
                if (file.empty())
                    break;
                osg::ref_ptr<osg::Texture2D> texture
                    = new osg::Texture2D(imageManager.getImage(VFS::Path::Normalized(file)));
                texture->setWrap(osg::Texture::WRAP_S, osg::Texture::CLAMP_TO_EDGE);
                texture->setWrap(osg::Texture::WRAP_T, osg::Texture::CLAMP_TO_EDGE);
                result.push_back(std::move(texture));
            }
            return result;
        }
    }

    bool isSaberModel(std::string_view model)
    {
        return Misc::StringUtils::ciEndsWith(model, "." + std::string(sSaberModelExtension))
            && model.size() > sSaberModelExtension.size() + 1;
    }

    bool isHiltMesh(std::string_view saber)
    {
        return saber.find('/') != std::string_view::npos;
    }

    std::optional<SaberModelName> parseSaberModelPath(std::string_view normalizedPath)
    {
        if (!Misc::StringUtils::ciStartsWith(normalizedPath, sModelDirectory))
            return std::nullopt;
        std::string_view name = normalizedPath.substr(sModelDirectory.size());
        const std::string suffix = "." + std::string(sSaberModelExtension);
        if (!Misc::StringUtils::ciEndsWith(name, suffix))
            return std::nullopt;
        name.remove_suffix(suffix.size());
        SaberModelName result;
        // The last part may be "unstable" or "unstable-rrggbb" (the arcs' colour).
        const std::size_t lastDot = name.rfind('.');
        if (lastDot != std::string_view::npos)
        {
            const std::string_view last = name.substr(lastDot + 1);
            constexpr std::string_view unstable = "unstable";
            const auto isHex = [](std::string_view s) {
                return s.size() == 6 && std::all_of(s.begin(), s.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
            };
            if (Misc::StringUtils::ciEqual(last, unstable))
                result.mUnstable = true;
            else if (Misc::StringUtils::ciStartsWith(last, std::string(unstable) + "-") && isHex(last.substr(unstable.size() + 1)))
            {
                result.mUnstable = true;
                result.mArcColor = Misc::StringUtils::lowerCase(last.substr(unstable.size() + 1));
            }
            if (result.mUnstable)
                name.remove_suffix(last.size() + 1);
        }
        // Then the blade's form, if any.
        if (const std::size_t formDot = name.rfind('.'); formDot != std::string_view::npos)
        {
            if (const std::optional<BladeForm> form = bladeFormFromName(name.substr(formDot + 1)))
            {
                result.mForm = *form;
                name.remove_suffix(name.size() - formDot);
            }
        }
        const std::size_t dot = name.find('.');
        result.mSaber = Misc::StringUtils::lowerCase(name.substr(0, dot));
        if (dot != std::string_view::npos)
            result.mColor = Misc::StringUtils::lowerCase(name.substr(dot + 1));
        if (result.mSaber.empty() || result.mSaber.front() == '/' || result.mSaber.back() == '/'
            || result.mSaber.find("//") != std::string::npos || result.mColor.find('/') != std::string::npos)
            return std::nullopt;
        return result;
    }

    bool isEverydaySaberModel(std::string_view model)
    {
        if (!isSaberModel(model))
            return false;
        if (const std::size_t slash = model.find_last_of("/\\"); slash != std::string_view::npos)
            model.remove_prefix(slash + 1);
        const auto name = parseSaberModelPath(std::string(sModelDirectory) + std::string(model));
        return name
            && (name->mForm == BladeForm::Heavy || name->mForm == BladeForm::Light || name->mForm == BladeForm::Mixed);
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

    const SwordHiltSaber* findSwordHiltSaber(std::string_view name)
    {
        // Jediwind's own. The Daedric Hatesaber: a blood-red gladius on the Daedric
        // longsword's handle; the hateblade is its one longer, broader original.
        static constexpr SwordHiltSaber sabers[] = {
            { "hatesaber", "meshes/w/w_longsword_daedric.nif", 30.f, 1.75f, "c00808" },
            { "hateblade", "meshes/w/w_longsword_daedric.nif", 34.f, 2.05f, "a00012" },
            // The Ayleid Moonsaber: a curved blade of moonlight on the silver longsword's handle.
            { "moonsaber", "meshes/w/w_longsword_silver.nif", 34.f, 1.35f, "bcd8ff", BladeShape::Crescent },
            // The Dwarven Phaseblade: a half-there amber bar on the Dwemer shortsword's handle.
            { "phaseblade", "meshes/w/w_dwemer_shortsword.nif", 30.f, 1.5f, "ffb030", BladeShape::Phase },
            // The Great Houses' sabers: beams on the swords their people carry. Hlaalu's
            // duelling needle, Redoran's heavy blade, Telvanni's wizard-made one.
            { "hlaalusaber", "meshes/w/w_saber.nif", 36.f, 0.f, "ffc61a", BladeShape::Beam, BladeForm::Rapier },
            { "redoransaber", "meshes/w/w_shortsword_chitin.nif", 36.f, 0.f, "ff4a12", BladeShape::Beam,
                BladeForm::Broad },
            { "telvannisaber", "meshes/w/w_shortsword_ebony.nif", 36.f, 0.f, "8a3cff", BladeShape::Beam },
            // Indoril's orthodox blue blade, and Dres's short green one.
            { "indorilsaber", "meshes/w/w_longsword_ebony.nif", 36.f, 0.f, "3c8cff", BladeShape::Beam },
            { "dressaber", "meshes/w/w_saber_iron.nif", 36.f, 0.f, "37d67a", BladeShape::Beam, BladeForm::Shoto },
        };
        for (const SwordHiltSaber& saber : sabers)
            if (Misc::StringUtils::ciEqual(saber.mName, name))
                return &saber;
        return nullptr;
    }

    std::optional<SaberDefinition> findSaberDefinition(const VFS::Manager& vfs, std::string_view name)
    {
        const std::string wanted = Misc::StringUtils::lowerCase(name);
        if (findSwordHiltSaber(name) != nullptr || isHiltMesh(name))
        {
            std::optional<SaberDefinition> definition = findSaberDefinition(vfs, "single_1");
            if (definition)
                definition->mName = wanted;
            return definition;
        }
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

    osg::ref_ptr<osg::Node> loadSaberModel(std::string_view normalizedPath, const VFS::Manager& vfs,
        Resource::ImageManager& imageManager, const MeshLoader& loadMesh)
    {
        const auto name = parseSaberModelPath(normalizedPath);
        if (!name)
            throw std::runtime_error("not a saber model path: " + std::string(normalizedPath));
        if (const SwordHiltSaber* sword = findSwordHiltSaber(name->mSaber))
        {
            if (!loadMesh)
                throw std::runtime_error("saber '" + name->mSaber + "' needs a Morrowind mesh loader");
            BladeLook look = bladeLook(
                name->mColor.empty() ? sword->mDefaultColor : std::string_view(name->mColor), name->mUnstable,
                name->mArcColor);
            look.mShape = sword->mShape;
            if (look.mShape == BladeShape::Beam)
                look.mForm = name->mForm != BladeForm::Standard ? name->mForm : sword->mForm;
            else
            {
                look.mVoidCore = false;
                look.mHalfWidth = sword->mBladeHalfWidth;
            }
            osg::ref_ptr<osg::Group> model
                = buildSwordHiltSaberModel(loadMesh(sword->mSwordMesh), sword->mBladeLength, look);
            model->setName(std::string(normalizedPath));
            return model;
        }
        if (isHiltMesh(name->mSaber))
        {
            if (!loadMesh)
                throw std::runtime_error("saber '" + name->mSaber + "' needs a Morrowind mesh loader");
            BladeLook look = bladeLook(
                name->mColor.empty() ? std::string_view("blue") : std::string_view(name->mColor), name->mUnstable, name->mArcColor);
            look.mForm = name->mForm;
            if (name->mUnstable)
                look.mFray = findFrayTextures(vfs, imageManager);
            osg::ref_ptr<osg::Group> model
                = buildMeshHiltSaberModel(loadMesh("meshes/" + name->mSaber + ".nif"), look);
            model->setName(std::string(normalizedPath));
            return model;
        }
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
        std::vector<osg::ref_ptr<osg::Texture2D>> fray;
        if (name->mUnstable)
            fray = findFrayTextures(vfs, imageManager);
        osg::ref_ptr<osg::Group> model = buildSaberModel(
            *definition, hilt, loadTexture, name->mColor, name->mUnstable, name->mArcColor, name->mForm, fray);
        model->setName(std::string(normalizedPath));
        return model;
    }
}
