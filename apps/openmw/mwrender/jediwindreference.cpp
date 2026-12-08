#include "jediwindreference.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/binaryview.hpp>
#include <components/jediwind/retarget/ghoul2source.hpp>
#include <components/jediwind/saber/saberloader.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/resource/scenemanager.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include <components/misc/strings/lower.hpp>

#include <cstdlib>
#include <map>
#include <iterator>

namespace MWRender
{
    namespace
    {
        // Beside the actor, to its right, clear of a swinging blade.
        const osg::Vec3f sOffset(90.f, 0.f, 0.f);

        std::vector<char> readAll(const VFS::Manager& vfs, const std::string& path)
        {
            auto stream = vfs.get(VFS::Path::Normalized(path));
            return std::vector<char>(std::istreambuf_iterator<char>(*stream), {});
        }
    }

    std::string JediwindReference::requestedModel()
    {
        const char* value = std::getenv("JEDIWIND_REFERENCE_MODEL");
        if (!value || !*value || std::string_view(value) == "0")
            return {};
        if (std::string_view(value) == "1")
            return "models/players/kyle/model.glm";
        return value;
    }

    std::unique_ptr<JediwindReference> JediwindReference::create(
        Resource::ResourceSystem& resourceSystem, const std::string& model, osg::Group& parent)
    {
        const VFS::Manager& vfs = *resourceSystem.getVFS();
        try
        {
            const std::string path = ::Jediwind::Saber::findJediAcademyFile(vfs, model, {});
            if (path.empty())
                throw std::runtime_error("not found");
            const std::vector<char> bytes = readAll(vfs, path);
            const auto glm = ::Jediwind::Ghoul2::GlmFile::parse(::Jediwind::BinaryView(bytes.data(), bytes.size()), path);
            // The default skin beside the mesh names each surface's texture, or "*off".
            std::map<std::string, std::string> skin;
            const std::size_t slash = path.find_last_of('/');
            const std::string skinPath = path.substr(0, slash + 1) + "model_default.skin";
            if (vfs.exists(VFS::Path::Normalized(skinPath)))
            {
                const std::vector<char> text = readAll(vfs, skinPath);
                skin = ::Jediwind::Ghoul2::parseSkin(std::string_view(text.data(), text.size()));
            }
            const auto skinned = [&](const ::Jediwind::Ghoul2::GlmSurfaceInfo& surface) -> std::string {
                const auto it = skin.find(Misc::StringUtils::lowerCase(surface.mName));
                return it != skin.end() ? it->second : surface.mShader;
            };
            Resource::ImageManager& images = *resourceSystem.getImageManager();
            const ::Jediwind::Ghoul2::GlmSurfaceTextureLoader loadTexture
                = [&](const ::Jediwind::Ghoul2::GlmSurfaceInfo& surface) -> osg::ref_ptr<osg::Texture2D> {
                const std::string shader = skinned(surface);
                const std::string file = ::Jediwind::Saber::findJediAcademyFile(vfs, shader, { ".tga", ".jpg", ".png" });
                if (file.empty())
                {
                    Log(Debug::Warning) << "Jediwind: reference model texture '" << shader << "' for surface '"
                                        << surface.mName << "' not found";
                    return nullptr;
                }
                osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(images.getImage(VFS::Path::Normalized(file)));
                texture->setWrap(osg::Texture::WRAP_S, osg::Texture::REPEAT);
                texture->setWrap(osg::Texture::WRAP_T, osg::Texture::REPEAT);
                return texture;
            };
            // Hidden: what the skin switches off, and the caps that close the cuts where a
            // dismembered limb would come off.
            // JEDIWIND_REFERENCE_HIDE: surfaces to hide, comma-separated. By default the mouth
            // and eye interior ("head_eyes_mouth"), which pokes out through the closed lips
            // (known limitation, cause not found).
            const char* hideList = std::getenv("JEDIWIND_REFERENCE_HIDE");
            const std::string hidden
                = "," + Misc::StringUtils::lowerCase(hideList ? hideList : "head_eyes_mouth") + ",";
            const auto visible = [&](const ::Jediwind::Ghoul2::GlmSurfaceInfo& surface) {
                return skinned(surface) != "*off" && !Misc::StringUtils::ciEndsWith(surface.mName, "_off")
                    && surface.mName.find("_cap_") == std::string::npos
                    && hidden.find("," + Misc::StringUtils::lowerCase(surface.mName) + ",") == std::string::npos;
            };
            std::unique_ptr<JediwindReference> reference(new JediwindReference);
            reference->mSkin = std::make_unique<::Jediwind::Ghoul2::SkinnedGlm>(glm, 0, loadTexture, visible);
            reference->mNode = new osg::MatrixTransform(osg::Matrix::translate(sOffset));
            reference->mNode->setName("Jediwind Reference Model");
            reference->mNode->setDataVariance(osg::Object::DYNAMIC);
            reference->mNode->addChild(reference->mSkin->getNode());
            reference->mNode->setNodeMask(0);
            resourceSystem.getSceneManager()->recreateShaders(reference->mNode);
            parent.addChild(reference->mNode);
            reference->mParent = &parent;
            Log(Debug::Info) << "Jediwind: reference model " << path << " (" << glm.getSurfaceInfo().size()
                             << " surfaces)";
            return reference;
        }
        catch (const std::exception& e)
        {
            Log(Debug::Error) << "Jediwind: cannot load reference model '" << model << "': " << e.what();
            return nullptr;
        }
    }

    JediwindReference::~JediwindReference()
    {
        osg::ref_ptr<osg::Group> parent;
        if (mParent.lock(parent))
            parent->removeChild(mNode);
    }

    void JediwindReference::update(const ::Jediwind::Retarget::SceneDriver* driver)
    {
        if (!driver)
        {
            mNode->setNodeMask(0);
            return;
        }
        const auto pose = driver->getSourcePose();
        const auto& bones = driver->getLibrary().mGla->getBones();
        if (!driver->isActive() || pose.size() != bones.size()
            || mSkin->getMaxBone() >= static_cast<int>(pose.size()))
        {
            mNode->setNodeMask(0);
            return;
        }
        if (!mFaceReady)
        {
            mFaceReady = true;
            mFace.assign(bones.size(), 0);
            for (std::size_t b = 0; b < bones.size(); ++b)
                if (Misc::StringUtils::ciEqual(bones[b].mName, "cranium"))
                    mCranium = static_cast<int>(b);
            const auto* face = driver->getLibrary().mConfig->find("FACE_ALERT");
            if (mCranium >= 0 && face)
            {
                ::Jediwind::Retarget::GlaSampler sampler;
                const auto neutral
                    = sampler.sample(*driver->getLibrary().mGla, ::Jediwind::Ghoul2::sampleSequence(*face, 0.0));
                const ::Jediwind::Ghoul2::Matrix3x4 toCranium = neutral[mCranium].inverse();
                mFaceRelative.resize(bones.size());
                // The face bones by name: they do not all hang below the cranium.
                for (std::size_t b = 0; b < bones.size(); ++b)
                {
                    const std::string name = Misc::StringUtils::lowerCase(bones[b].mName);
                    if (name == "jaw" || name.find("lip") != std::string::npos || name.find("eye") != std::string::npos
                        || name.find("brow") != std::string::npos)
                    {
                        mFace[b] = 1;
                        mFaceRelative[b] = toCranium * neutral[b];
                        Log(Debug::Verbose) << "Jediwind: reference model face bone " << bones[b].mName << " (parent "
                                            << (bones[b].mParent >= 0 ? bones[bones[b].mParent].mName : "-") << ")";
                    }
                }
            }
        }
        const ::Jediwind::Ghoul2::Matrix3x4 placement = driver->getRetargeter().sourceToTargetPlacement();
        mSkinning.resize(pose.size());
        for (std::size_t b = 0; b < pose.size(); ++b)
        {
            const ::Jediwind::Ghoul2::Matrix3x4 model = mFace[b] ? pose[mCranium] * mFaceRelative[b] : pose[b];
            mSkinning[b] = placement * model * bones[b].mBasePoseInverse;
        }
        mSkin->update(mSkinning);
        mNode->setNodeMask(~0u);
    }
}
