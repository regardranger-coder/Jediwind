#include "jediwindanimation.hpp"

#include <components/debug/debuglog.hpp>
#include <components/jediwind/binaryview.hpp>
#include <components/jediwind/retarget/ghoul2source.hpp>
#include <components/jediwind/retarget/nifskeleton.hpp>
#include <components/nif/niffile.hpp>
#include <components/nif/node.hpp>
#include <components/resource/niffilemanager.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/pathutil.hpp>

#include <osg/Group>
#include <osg/Math>

#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <map>
#include <mutex>

namespace MWRender::Jediwind
{
    namespace
    {
        using namespace ::Jediwind;
        using namespace ::Jediwind::Retarget;

        constexpr std::string_view sGlaPath = "jediacademy/models/players/_humanoid/_humanoid.gla";
        constexpr std::string_view sConfigPath = "jediacademy/models/players/_humanoid/animation.cfg";

        std::vector<char> readAll(const VFS::Manager& vfs, std::string_view path)
        {
            auto stream = vfs.get(VFS::Path::Normalized(path));
            return std::vector<char>(std::istreambuf_iterator<char>(*stream), {});
        }

        struct Cache
        {
            std::mutex mMutex;
            const VFS::Manager* mVfs = nullptr;
            bool mLibraryTried = false;
            std::shared_ptr<const AnimationLibrary> mLibrary;
            std::map<std::string, std::shared_ptr<const Retargeter>> mRetargeters; ///< "profile|model"
            std::map<std::string, bool> mFailed;
        };

        Cache& getCache()
        {
            static Cache cache;
            return cache;
        }

        std::shared_ptr<const AnimationLibrary> loadLibrary(const VFS::Manager& vfs)
        {
            if (!vfs.exists(VFS::Path::Normalized(sGlaPath)) || !vfs.exists(VFS::Path::Normalized(sConfigPath)))
            {
                Log(Debug::Warning) << "Jediwind: Jedi Academy animation data is not mounted (set jedi-academy= in "
                                       "openmw.cfg); Jedi Academy animation is disabled";
                return nullptr;
            }
            auto library = std::make_shared<AnimationLibrary>();
            const auto gla = readAll(vfs, sGlaPath);
            library->mGla = Ghoul2::GlaFile::parse(BinaryView(gla.data(), gla.size()), std::string(sGlaPath));
            const auto cfg = readAll(vfs, sConfigPath);
            library->mConfig = std::make_shared<const Ghoul2::AnimationConfig>(
                Ghoul2::AnimationConfig::parse(std::string_view(cfg.data(), cfg.size())));
            library->mSource = skeletonFromGla(*library->mGla);
            Log(Debug::Info) << "Jediwind: loaded " << sGlaPath << " (" << library->mGla->getFrameCount()
                             << " frames) and " << library->mConfig->getSequences().size() << " sequences";
            return library;
        }

        Profile loadProfile(const VFS::Manager& vfs, std::string_view name)
        {
            const std::string path = "jediwind/retarget/" + std::string(name) + ".jwprofile";
            const auto text = readAll(vfs, path);
            return Profile::parse(std::string_view(text.data(), text.size()));
        }

        Skeleton loadBindSkeleton(Resource::ResourceSystem& resourceSystem, const std::string& model)
        {
            const Nif::NIFFilePtr file = resourceSystem.getNifFileManager()->get(VFS::Path::Normalized(model));
            const Nif::FileView view(*file);
            if (view.numRoots() == 0)
                throw std::runtime_error("skeleton model has no root");
            const auto* root = dynamic_cast<const Nif::NiAVObject*>(view.getRoot(0));
            if (!root)
                throw std::runtime_error("skeleton model root is not a scene node");
            return skeletonFromNif(*root);
        }
    }

    osg::ref_ptr<SceneDriver> createDriver(
        Resource::ResourceSystem& resourceSystem, const std::string& skeletonModel, osg::Group& root)
    {
        Cache& cache = getCache();
        std::lock_guard lock(cache.mMutex);
        const VFS::Manager& vfs = *resourceSystem.getVFS();
        if (cache.mVfs != &vfs)
        {
            cache.mVfs = &vfs;
            cache.mLibraryTried = false;
            cache.mLibrary.reset();
            cache.mRetargeters.clear();
            cache.mFailed.clear();
        }
        if (!cache.mLibraryTried)
        {
            cache.mLibraryTried = true;
            try
            {
                cache.mLibrary = loadLibrary(vfs);
            }
            catch (const std::exception& e)
            {
                Log(Debug::Error) << "Jediwind: failed to load Jedi Academy animation library: " << e.what();
            }
        }
        if (!cache.mLibrary)
            return nullptr;

        if (cache.mFailed.contains(skeletonModel))
            return nullptr;
        try
        {
            Skeleton target = loadBindSkeleton(resourceSystem, skeletonModel);
            // Beast skeletons (digitigrade legs, tail) get their own profile so
            // they are not forced into human leg proportions.
            const std::string profileName = target.find("Bip01 Tail") ? "beast" : "humanoid";
            const std::string key = profileName + "|" + skeletonModel;
            auto& retargeter = cache.mRetargeters[key];
            if (!retargeter)
            {
                const Profile profile = loadProfile(vfs, profileName);
                // The profile's ground sequence: root heights count from where it stands.
                GlaSampler sampler;
                std::span<const Matrix3x4> groundPose;
                if (!profile.mGroundSequence.empty())
                {
                    if (const auto* ground = cache.mLibrary->mConfig->find(profile.mGroundSequence))
                        groundPose = sampler.sample(*cache.mLibrary->mGla, Ghoul2::sampleSequence(*ground, 0.0));
                    else
                        Log(Debug::Warning) << "Jediwind: ground sequence " << profile.mGroundSequence
                                            << " not found";
                }
                retargeter = std::make_shared<const Retargeter>(profile, cache.mLibrary->mSource, target, groundPose);
                Log(Debug::Info) << "Jediwind: bound profile '" << profileName << "' to " << skeletonModel << " ("
                                 << retargeter->drivenBones().size() << " driven bones, "
                                 << retargeter->getUnresolved().size() << " unresolved, ground "
                                 << retargeter->getSourceGroundShift() << ")";
                for (const auto& missing : retargeter->getUnresolved())
                    Log(Debug::Verbose) << "Jediwind:   unresolved " << missing;
            }
            auto nodes = findSceneBones(retargeter->getTarget(), root);
            return new SceneDriver(cache.mLibrary, retargeter, std::move(nodes));
        }
        catch (const std::exception& e)
        {
            Log(Debug::Error) << "Jediwind: cannot retarget onto " << skeletonModel << ": " << e.what();
            cache.mFailed[skeletonModel] = true;
            return nullptr;
        }
    }

    FirstPersonArms firstPersonArms()
    {
        FirstPersonArms arms{ osg::Vec3f(-2.f, -10.f, 0.f), osg::DegreesToRadians(-25.f) };
        if (const char* value = std::getenv("JEDIWIND_FP_ARMS"))
        {
            float x, y, z, elevation;
            if (std::sscanf(value, "%f %f %f %f", &x, &y, &z, &elevation) == 4)
                arms = { osg::Vec3f(x, y, z), osg::DegreesToRadians(elevation) };
        }
        return arms;
    }
}
