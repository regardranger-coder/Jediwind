// jediwind-inspect: read-only diagnostics for Jediwind asset work.
//
//   jediwind-inspect [--data DIR]... [--bsa FILE]... [--jedi-academy DIR] COMMAND ARGS
//
//   gla  <vfs path>              skeleton, decode statistics, rigid-segment check
//   cfg  <vfs path> [substring]  animation.cfg sequences
//   nif  <vfs path>              Morrowind NIF node hierarchy with bind transforms
//
// Paths are VFS paths, e.g. jediacademy/models/players/_humanoid/_humanoid.gla
// or meshes/base_anim.nif. Nothing is written anywhere.

#include <components/files/conversion.hpp>
#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/installation.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/nif/niffile.hpp>
#include <components/nif/node.hpp>
#include <components/vfs/bsaarchive.hpp>
#include <components/vfs/filesystemarchive.hpp>
#include <components/vfs/manager.hpp>

#include <osg/Matrixf>

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
    std::vector<char> readAll(const VFS::Manager& vfs, std::string_view path)
    {
        auto stream = vfs.get(VFS::Path::Normalized(path));
        return std::vector<char>(std::istreambuf_iterator<char>(*stream), {});
    }

    void printVec(const osg::Vec3f& v)
    {
        std::cout << std::fixed << std::setprecision(2) << "(" << v.x() << ", " << v.y() << ", " << v.z() << ")";
    }

    int inspectGla(const VFS::Manager& vfs, const std::string& path)
    {
        using namespace Jediwind::Ghoul2;
        const auto bytes = readAll(vfs, path);
        const auto gla = GlaFile::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), path);
        const auto& bones = gla->getBones();
        std::cout << "GLA " << path << "\n  internal name: " << gla->getInternalName() << "\n  scale: "
                  << gla->getScale() << "\n  frames: " << gla->getFrameCount() << "\n  bones: " << bones.size()
                  << "\n  pool entries: " << gla->getStats().mPoolEntries
                  << "\n  max |quat norm - 1|: " << gla->getStats().mMaxQuaternionNormError
                  << "\n  max |BasePose*Inverse - I|: " << gla->getStats().mMaxBasePoseInverseError << "\n";
        for (std::size_t i = 0; i < bones.size(); ++i)
        {
            std::cout << "  " << std::setw(3) << i << " " << std::left << std::setw(20) << bones[i].mName << std::right
                      << " parent=" << std::setw(3) << bones[i].mParent << " flags=" << bones[i].mFlags << " bind=";
            printVec(bones[i].mBasePose.translation());
            std::cout << "\n";
        }

        // Rigid-segment check across every frame (see docs/jediwind/formats.md).
        std::vector<BoneTransform> skin(bones.size());
        std::vector<Matrix3x4> model(bones.size());
        std::vector<double> maxError(bones.size(), 0.0);
        for (std::size_t frame = 0; frame < gla->getFrameCount(); ++frame)
        {
            gla->sampleSkin(frame, frame, 0.f, skin);
            gla->toModelSpace(skin, model);
            for (std::size_t b = 0; b < bones.size(); ++b)
            {
                const int p = bones[b].mParent;
                if (p < 0)
                    continue;
                const float bind = (bones[b].mBasePose.translation() - bones[p].mBasePose.translation()).length();
                const float now = (model[b].translation() - model[p].translation()).length();
                maxError[b] = std::max(maxError[b], static_cast<double>(std::abs(now - bind)));
            }
        }
        std::cout << "  segment length deviation from bind pose (max over all frames):\n";
        for (std::size_t b = 0; b < bones.size(); ++b)
            if (bones[b].mParent >= 0)
                std::cout << "    " << std::left << std::setw(20) << bones[b].mName << std::right << " "
                          << std::setprecision(3) << maxError[b] << "\n";
        return 0;
    }

    int inspectCfg(const VFS::Manager& vfs, const std::string& path, const std::string& filter)
    {
        const auto text = readAll(vfs, path);
        const auto config = Jediwind::Ghoul2::AnimationConfig::parse(std::string_view(text.data(), text.size()));
        for (const auto& s : config.getSequences())
            if (filter.empty() || Misc::StringUtils::ciFind(s.mName, filter) != std::string::npos)
                std::cout << std::left << std::setw(32) << s.mName << std::right << std::setw(7) << s.mFirstFrame
                          << std::setw(5) << s.mFrameCount << std::setw(4) << s.mLoopFrame << std::setw(5)
                          << s.mFrameSpeed << "  " << std::setprecision(3) << s.durationSeconds() << "s"
                          << (s.reversed() ? " reverse" : "") << (s.loops() ? " loop" : "") << "\n";
        std::cout << config.getSequences().size() << " sequences, " << config.getIssues().size() << " issues\n";
        for (const auto& issue : config.getIssues())
            std::cout << "  line " << issue.mLine << ": " << issue.mMessage << "\n";
        return 0;
    }

    void printNifNode(const Nif::NiAVObject* node, const osg::Matrixf& parentWorld, int depth)
    {
        const osg::Matrixf world = node->mTransform.toMatrix() * parentWorld;
        std::cout << std::string(depth * 2, ' ') << node->mName << " [" << node->mRecordName << "] local=";
        printVec(node->mTransform.mTranslation);
        std::cout << " world=";
        printVec(world.getTrans());
        std::cout << "\n";
        if (const auto* group = dynamic_cast<const Nif::NiNode*>(node))
            for (const auto& child : group->mChildren)
                if (!child.empty())
                    printNifNode(child.getPtr(), world, depth + 1);
    }

    int inspectNif(const VFS::Manager& vfs, const std::string& path)
    {
        Nif::NIFFile file{ VFS::Path::Normalized(path) };
        Nif::Reader reader(file, nullptr);
        reader.parse(vfs.get(VFS::Path::Normalized(path)));
        const Nif::FileView view(file);
        for (std::size_t i = 0; i < view.numRoots(); ++i)
            if (const auto* root = dynamic_cast<const Nif::NiAVObject*>(view.getRoot(i)))
                printNifNode(root, osg::Matrixf(), 0);
        return 0;
    }
}

int main(int argc, char** argv)
{
    std::vector<std::string> args(argv + 1, argv + argc);
    VFS::Manager vfs;
    std::vector<std::filesystem::path> dataDirs;
    std::vector<std::filesystem::path> bsas;
    std::filesystem::path jediAcademy;

    std::size_t i = 0;
    for (; i + 1 < args.size() && args[i].rfind("--", 0) == 0; i += 2)
    {
        const auto value = Files::pathFromUnicodeString(args[i + 1]);
        if (args[i] == "--data")
            dataDirs.push_back(value);
        else if (args[i] == "--bsa")
            bsas.push_back(value);
        else if (args[i] == "--jedi-academy")
            jediAcademy = value;
        else
        {
            std::cerr << "unknown option " << args[i] << "\n";
            return 2;
        }
    }
    if (i + 1 >= args.size())
    {
        std::cerr << "usage: jediwind-inspect [--data DIR]... [--bsa FILE]... [--jedi-academy DIR] "
                     "(gla|cfg|nif) VFS_PATH [FILTER]\n";
        return 2;
    }

    try
    {
        if (!jediAcademy.empty())
        {
            const auto base = Jediwind::resolveBaseDirectory(jediAcademy);
            if (!base)
                throw std::runtime_error("no Jedi Academy PK3 archives under " + Files::pathToUnicodeString(jediAcademy));
            Jediwind::registerJediAcademyArchives(vfs, *base);
        }
        for (const auto& bsa : bsas)
            vfs.addArchive(VFS::makeBsaArchive(bsa, nullptr));
        for (const auto& dir : dataDirs)
            vfs.addArchive(std::make_unique<VFS::FileSystemArchive>(dir));
        vfs.buildIndex();

        const std::string& command = args[i];
        const std::string& path = args[i + 1];
        const std::string filter = i + 2 < args.size() ? args[i + 2] : std::string();
        if (command == "gla")
            return inspectGla(vfs, path);
        if (command == "cfg")
            return inspectCfg(vfs, path, filter);
        if (command == "nif")
            return inspectNif(vfs, path);
        std::cerr << "unknown command " << command << "\n";
        return 2;
    }
    catch (const std::exception& e)
    {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
}
