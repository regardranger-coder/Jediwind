#include "blastermodel.hpp"

#include "saberloader.hpp"
#include "sabermodel.hpp"

#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/jediwind/ghoul2/glmscene.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include <osg/MatrixTransform>
#include <osg/Texture2D>

#include <algorithm>
#include <array>
#include <iterator>
#include <stdexcept>

namespace Jediwind::Saber
{
    namespace
    {
        constexpr std::string_view sModelDirectory = "meshes/jediwind/blasters/";
        constexpr std::array<BlasterModelKind, 3> sKinds{ BlasterModelKind::Pistol, BlasterModelKind::Rifle,
            BlasterModelKind::Bolt };

        /// A bolt's length and thickness against a saber blade's, Jedi Academy units.
        constexpr float sBoltLength = 26.f;
        constexpr float sBoltThickness = 0.55f;
    }

    std::string_view blasterModelKindName(BlasterModelKind kind)
    {
        switch (kind)
        {
            case BlasterModelKind::Rifle:
                return "rifle";
            case BlasterModelKind::Bolt:
                return "bolt";
            case BlasterModelKind::Pistol:
                break;
        }
        return "pistol";
    }

    std::optional<BlasterModelKind> blasterModelKindFromName(std::string_view name)
    {
        for (BlasterModelKind kind : sKinds)
            if (Misc::StringUtils::ciEqual(name, blasterModelKindName(kind)))
                return kind;
        return std::nullopt;
    }

    std::optional<BlasterModelName> parseBlasterModelPath(std::string_view normalizedPath)
    {
        if (!Misc::StringUtils::ciStartsWith(normalizedPath, sModelDirectory))
            return std::nullopt;
        std::string_view name = normalizedPath.substr(sModelDirectory.size());
        const std::string suffix = "." + std::string(sBlasterModelExtension);
        if (!Misc::StringUtils::ciEndsWith(name, suffix) || name.find('/') != std::string_view::npos)
            return std::nullopt;
        name.remove_suffix(suffix.size());
        BlasterModelName result;
        const std::size_t dot = name.find('.');
        const std::optional<BlasterModelKind> kind = blasterModelKindFromName(name.substr(0, dot));
        if (!kind)
            return std::nullopt;
        result.mKind = *kind;
        if (dot != std::string_view::npos)
        {
            const std::string_view colour = name.substr(dot + 1);
            if (colour.empty() || colour.find('.') != std::string_view::npos)
                return std::nullopt;
            result.mColor = Misc::StringUtils::lowerCase(colour);
        }
        return result;
    }

    std::optional<BlasterModelKind> blasterModelKind(std::string_view model)
    {
        if (!Misc::StringUtils::ciEndsWith(model, "." + std::string(sBlasterModelExtension)))
            return std::nullopt;
        std::string path = Misc::StringUtils::lowerCase(model);
        std::replace(path.begin(), path.end(), '\\', '/');
        constexpr std::string_view meshes = "meshes/";
        if (!path.starts_with(meshes))
            path.insert(0, meshes);
        const std::optional<BlasterModelName> name = parseBlasterModelPath(path);
        if (!name)
            return std::nullopt;
        return name->mKind;
    }

    bool isBlasterGunModel(std::string_view model)
    {
        const std::optional<BlasterModelKind> kind = blasterModelKind(model);
        return kind && *kind != BlasterModelKind::Bolt;
    }

    std::string blasterBoltModelPath(std::string_view color)
    {
        std::string path(sModelDirectory);
        path += blasterModelKindName(BlasterModelKind::Bolt);
        if (!color.empty())
        {
            path += '.';
            path += Misc::StringUtils::lowerCase(color);
        }
        path += '.';
        path += sBlasterModelExtension;
        return path;
    }

    std::vector<std::string_view> blasterGunSources(BlasterModelKind kind)
    {
        switch (kind)
        {
            case BlasterModelKind::Pistol:
                return { "models/weapons2/briar_pistol/briar_pistol_w.glm",
                    "models/weapons2/blaster_pistol/blaster_pistol_w.glm" };
            case BlasterModelKind::Rifle:
                return { "models/weapons2/blaster_r/blaster_w.glm" };
            case BlasterModelKind::Bolt:
                break;
        }
        return {};
    }

    std::string_view blasterFireSound(BlasterModelKind kind)
    {
        return kind == BlasterModelKind::Rifle ? "sound/weapons/blaster/fire" : "sound/weapons/bryar/fire";
    }

    osg::ref_ptr<osg::Node> buildBlasterBolt(const osg::Vec4f& color)
    {
        // A short, thin saber blade (a white core in a glow of the colour), turned to lie along
        // +Y about the origin: where Morrowind's projectiles point.
        osg::ref_ptr<osg::MatrixTransform> root = new osg::MatrixTransform;
        root->setName("Jediwind Blaster Bolt");
        root->setMatrix(osg::Matrixf::translate(0.f, 0.f, -sBoltLength * 0.5f)
            * osg::Matrixf::scale(sBoltThickness, sBoltThickness, 1.f)
            * osg::Matrixf::rotate(-osg::PI_2f, osg::Vec3f(1, 0, 0))
            * osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * sJediAcademyToMorrowind));
        root->addChild(buildBlade(sBoltLength, color));
        return root;
    }

    osg::ref_ptr<osg::Node> loadBlasterModel(
        std::string_view normalizedPath, const VFS::Manager& vfs, Resource::ImageManager& imageManager)
    {
        const std::optional<BlasterModelName> name = parseBlasterModelPath(normalizedPath);
        if (!name)
            throw std::runtime_error("not a blaster model path: " + std::string(normalizedPath));
        if (name->mKind == BlasterModelKind::Bolt)
        {
            osg::ref_ptr<osg::Node> bolt
                = buildBlasterBolt(bladeColor(name->mColor.empty() ? std::string_view("red") : std::string_view(name->mColor)));
            osg::ref_ptr<osg::Group> group = new osg::Group;
            group->setName(std::string(normalizedPath));
            group->addChild(bolt);
            return group;
        }

        std::string glmPath;
        for (std::string_view source : blasterGunSources(name->mKind))
        {
            glmPath = findJediAcademyFile(vfs, source, {});
            if (!glmPath.empty())
                break;
        }
        if (glmPath.empty())
            throw std::runtime_error("blaster '" + std::string(blasterModelKindName(name->mKind))
                + "': no model in the Jedi Academy install");
        const Files::IStreamPtr stream = vfs.get(VFS::Path::Normalized(glmPath));
        const std::vector<char> bytes{ std::istreambuf_iterator<char>(*stream), std::istreambuf_iterator<char>() };
        const Ghoul2::GlmFile glm = Ghoul2::GlmFile::parse(BinaryView(bytes.data(), bytes.size()), glmPath);

        const Ghoul2::GlmTextureLoader loadTexture = [&](std::string_view shader) -> osg::ref_ptr<osg::Texture2D> {
            const std::string file = findJediAcademyFile(vfs, shader, { ".tga", ".jpg", ".png" });
            if (file.empty())
                return nullptr;
            osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(imageManager.getImage(VFS::Path::Normalized(file)));
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::REPEAT);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::REPEAT);
            return texture;
        };

        // Jedi Academy's guns lie along -Y with +Z up and the grip at the origin. Turned a
        // quarter about that up axis, the barrel points where the blaster poses aim once they
        // have turned the weapon in the hand (Combat::blasterGripPitch); checked in game.
        osg::ref_ptr<osg::MatrixTransform> root = new osg::MatrixTransform;
        root->setName("Jediwind Blaster");
        root->setMatrix(osg::Matrixf::rotate(osg::PI_2f, osg::Vec3f(0, 0, 1))
            * osg::Matrixf::scale(osg::Vec3f(1, 1, 1) * sJediAcademyToMorrowind));
        root->addChild(Ghoul2::buildRigidGlm(glm, 0, loadTexture));
        if (const int flash = glm.findSurface("*flash"); flash >= 0)
        {
            osg::ref_ptr<osg::MatrixTransform> muzzle = new osg::MatrixTransform;
            muzzle->setName(std::string(sMuzzleNodeName));
            muzzle->setMatrix(osg::Matrixf::translate(bladeFrame(glm.getTag(flash)).getTrans()));
            root->addChild(muzzle);
        }
        osg::ref_ptr<osg::Group> group = new osg::Group;
        group->setName(std::string(normalizedPath));
        group->addChild(root);
        return group;
    }
}
