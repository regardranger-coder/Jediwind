// jediwind-inspect: read-only diagnostics for Jediwind asset work.
//
//   jediwind-inspect [--data DIR]... [--bsa FILE]... [--jedi-academy DIR] COMMAND ARGS
//
//   gla  <vfs path>              skeleton, decode statistics, rigid-segment check
//   (gla|cfg|nif|glm|handaxes|blade|pose|ls|dump)  <vfs path> [substring]  animation.cfg sequences
//   nif  <vfs path>              Morrowind NIF node hierarchy with bind transforms
//   nifmesh <vfs path>           Morrowind NIF triangles in the model's space, one a line, after each shape's name
//   glm  <vfs path>              Ghoul2 mesh: surfaces, LOD0 geometry statistics, tags
//   handaxes <glm> [tag]         which hand-tag axis is the saber blade (default *r_hand)
//   blade <glm> <substring>      hand, blade tip and blade direction through matching sequences
//   ls   <substring>             VFS paths containing the substring
//   dump <vfs path> [offset] [n] n bytes (default 256) as hex, u32/i32 and f32 words
//
// Paths are VFS paths, e.g. jediacademy/models/players/_humanoid/_humanoid.gla
// or meshes/base_anim.nif. Nothing is written anywhere.

#include <components/files/conversion.hpp>
#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/jediwind/ghoul2/playback.hpp>
#include <components/jediwind/installation.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/nif/data.hpp>
#include <components/nif/niffile.hpp>
#include <components/nif/node.hpp>
#include <components/vfs/bsaarchive.hpp>
#include <components/vfs/filesystemarchive.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/recursivedirectoryiterator.hpp>

#include <osg/BoundingBox>
#include <osg/Matrixf>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <sstream>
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

    int inspectGlm(const VFS::Manager& vfs, const std::string& path)
    {
        using namespace Jediwind::Ghoul2;
        const auto bytes = readAll(vfs, path);
        const GlmFile glm = GlmFile::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), path);
        const auto& header = glm.getHeader();
        std::cout << "GLM " << path << "\n  name: " << header.mName << "\n  anim: " << header.mAnimName
                  << "\n  bones: " << header.mBoneCount << " LODs: " << glm.getLods().size()
                  << " surfaces: " << glm.getSurfaceInfo().size() << "\n";
        for (std::size_t s = 0; s < glm.getSurfaceInfo().size(); ++s)
        {
            const auto& info = glm.getSurfaceInfo()[s];
            const auto& geometry = glm.getLods().front().mSurfaces[s];
            osg::BoundingBox box;
            float worstNormal = 0.f;
            osg::Vec2f uvMin(1e9f, 1e9f), uvMax(-1e9f, -1e9f);
            for (const auto& v : geometry.mVertices)
            {
                box.expandBy(v.mPosition);
                worstNormal = std::max(worstNormal, std::abs(v.mNormal.length() - 1.f));
                uvMin = osg::Vec2f(std::min(uvMin.x(), v.mTexCoord.x()), std::min(uvMin.y(), v.mTexCoord.y()));
                uvMax = osg::Vec2f(std::max(uvMax.x(), v.mTexCoord.x()), std::max(uvMax.y(), v.mTexCoord.y()));
            }
            std::cout << "  " << s << " " << info.mName << " flags=" << info.mFlags << " parent=" << info.mParent
                      << " shader=" << info.mShader << "\n    LOD0 verts=" << geometry.mVertices.size()
                      << " tris=" << geometry.mTriangles.size() << " bones=" << geometry.mBoneReferences.size()
                      << " |n|-1 max=" << worstNormal;
            if (!geometry.mVertices.empty())
            {
                std::cout << " bounds ";
                printVec(box._min);
                std::cout << "..";
                printVec(box._max);
                std::cout << " uv (" << uvMin.x() << "," << uvMin.y() << ")..(" << uvMax.x() << "," << uvMax.y() << ")";
            }
            std::cout << "\n";
            if (info.isTag())
            {
                for (const auto& v : geometry.mVertices)
                {
                    std::cout << "    tag vertex ";
                    printVec(v.mPosition);
                    std::cout << "\n";
                }
                for (const auto& t : geometry.mTriangles)
                    std::cout << "    tag triangle " << t[0] << " " << t[1] << " " << t[2] << "\n";
            }
        }
        return 0;
    }

    int listPaths(const VFS::Manager& vfs, const std::string& filter)
    {
        std::size_t count = 0;
        for (const auto& path : vfs.getRecursiveDirectoryIterator())
            if (Misc::StringUtils::ciFind(path.value(), filter) != std::string::npos)
            {
                std::cout << path.value() << "\n";
                ++count;
            }
        std::cout << count << " paths\n";
        return 0;
    }

    // Raw view for format work: 16 bytes per line as hex, the same bytes as four
    // little-endian 32-bit words (integer/float) and printable ASCII. Prints to
    // the console only; nothing is written to disk.
    int dumpBytes(const VFS::Manager& vfs, const std::string& path, std::size_t offset, std::size_t count)
    {
        const auto bytes = readAll(vfs, path);
        std::cout << path << ": " << bytes.size() << " bytes\n";
        const std::size_t end = std::min(bytes.size(), offset + count);
        for (std::size_t line = offset; line < end; line += 16)
        {
            std::cout << std::setw(8) << std::setfill('0') << std::hex << line << std::dec << std::setfill(' ') << "  ";
            for (std::size_t k = 0; k < 16; ++k)
                if (line + k < end)
                    std::cout << std::setw(2) << std::setfill('0') << std::hex
                              << static_cast<unsigned>(static_cast<unsigned char>(bytes[line + k])) << std::dec
                              << std::setfill(' ') << " ";
                else
                    std::cout << "   ";
            std::cout << " |";
            for (std::size_t w = 0; w + 4 <= 16 && line + w + 4 <= end; w += 4)
            {
                std::uint32_t u;
                float f;
                std::memcpy(&u, bytes.data() + line + w, 4);
                std::memcpy(&f, bytes.data() + line + w, 4);
                std::cout << " " << static_cast<std::int32_t>(u) << "/" << std::setprecision(4) << std::defaultfloat
                          << f;
            }
            std::cout << " |";
            for (std::size_t k = 0; k < 16 && line + k < end; ++k)
            {
                const char c = bytes[line + k];
                std::cout << (c >= 32 && c < 127 ? c : '.');
            }
            std::cout << "\n";
        }
        return 0;
    }

    void printNifNode(const Nif::NiAVObject* node, const osg::Matrixf& parentWorld, int depth)
    {
        const osg::Matrixf world = node->mTransform.toMatrix() * parentWorld;
        std::cout << std::string(depth * 2, ' ') << node->mName << " [" << node->mRecordName << "] local=";
        printVec(node->mTransform.mTranslation);
        std::cout << " world=";
        printVec(world.getTrans());
        if (const auto* shape = dynamic_cast<const Nif::NiGeometry*>(node); shape && !shape->mData.empty())
        {
            osg::BoundingBox box;
            for (const auto& v : shape->mData->mVertices)
                box.expandBy(v);
            std::cout << " verts=" << shape->mData->mVertices.size() << " bounds ";
            printVec(box._min);
            std::cout << "..";
            printVec(box._max);
        }
        std::cout << "\n";
        if (const auto* group = dynamic_cast<const Nif::NiNode*>(node))
            for (const auto& child : group->mChildren)
                if (!child.empty())
                    printNifNode(child.getPtr(), world, depth + 1);
    }

    void printNifTriangles(const Nif::NiAVObject* node, const osg::Matrixf& parentWorld)
    {
        const osg::Matrixf world = node->mTransform.toMatrix() * parentWorld;
        if (node->isHidden())
            return;
        std::cout << "node " << node->mName << ' ' << world.getTrans().x() << ' ' << world.getTrans().y() << ' '
                  << world.getTrans().z() << "\n";
        if (const auto* shape = dynamic_cast<const Nif::NiGeometry*>(node); shape && !shape->mData.empty())
            if (const auto* data = dynamic_cast<const Nif::NiTriShapeData*>(shape->mData.getPtr()))
                for (std::size_t i = 0; i + 2 < data->mTriangles.size(); i += 3)
                {
                    std::cout << "t";
                    for (std::size_t k = 0; k < 3; ++k)
                    {
                        const osg::Vec3f v = data->mVertices.at(data->mTriangles[i + k]) * world;
                        std::cout << ' ' << v.x() << ' ' << v.y() << ' ' << v.z();
                    }
                    std::cout << "\n";
                }
        if (const auto* group = dynamic_cast<const Nif::NiNode*>(node))
            for (const auto& child : group->mChildren)
                if (!child.empty())
                    printNifTriangles(child.getPtr(), world);
    }

    int inspectNif(const VFS::Manager& vfs, const std::string& path, bool triangles = false)
    {
        Nif::NIFFile file{ VFS::Path::Normalized(path) };
        Nif::Reader reader(file, nullptr);
        reader.parse(vfs.get(VFS::Path::Normalized(path)));
        const Nif::FileView view(file);
        for (std::size_t i = 0; i < view.numRoots(); ++i)
            if (const auto* root = dynamic_cast<const Nif::NiAVObject*>(view.getRoot(i)))
            {
                if (triangles)
                    printNifTriangles(root, osg::Matrixf());
                else
                    printNifNode(root, osg::Matrixf(), 0);
            }
        return 0;
    }
}

namespace
{
    // Which axis of a character's hand tag is the saber blade. The tag triangle
    // gives an orthonormal frame (a = first->second vertex, b = first->third
    // made orthogonal to a, n = a x b). For each signed axis the blade
    // direction is printed at the first and last frame of swings whose names
    // say where the blade is (T_ top, B_ bottom, _L left, _R right), in
    // character terms (JA characters face -Y, +X is their left).
    int inspectHandAxes(const VFS::Manager& vfs, const std::string& path, const std::string& tagName)
    {
        using namespace Jediwind::Ghoul2;
        const auto glmBytes = readAll(vfs, path);
        const GlmFile glm = GlmFile::parse(Jediwind::BinaryView(glmBytes.data(), glmBytes.size()), path);
        const std::string glaPath = "jediacademy/models/players/_humanoid/_humanoid.gla";
        const auto glaBytes = readAll(vfs, glaPath);
        const auto gla = GlaFile::parse(Jediwind::BinaryView(glaBytes.data(), glaBytes.size()), glaPath);
        const auto cfgText = readAll(vfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(cfgText.data(), cfgText.size()));

        const int tag = glm.findSurface(tagName);
        if (tag < 0)
            throw std::runtime_error("no surface " + tagName);
        const auto& surface = glm.getLods()[0].mSurfaces[tag];
        for (int ref : surface.mBoneReferences)
            std::cout << tagName << " bone reference " << ref << " = " << gla->getBones().at(ref).mName << "\n";
        if (surface.mBoneReferences.size() != 1)
            throw std::runtime_error("expected a tag weighted to one bone");
        const int hand = surface.mBoneReferences[0];

        const osg::Vec3f v0 = surface.mVertices[0].mPosition;
        osg::Vec3f a = surface.mVertices[1].mPosition - v0;
        a.normalize();
        osg::Vec3f b = surface.mVertices[2].mPosition - v0;
        b -= a * (a * b);
        b.normalize();
        const osg::Vec3f n = a ^ b;
        const Matrix3x4& base = gla->getBones()[hand].mBasePose;
        std::cout << "tag origin to bone bind position: " << (v0 - base.translation()).length() << "\n";
        {
            const Matrix3x4 inverse = base.inverse();
            for (const auto& [label, axis] : { std::pair{ "a", a }, std::pair{ "b", b }, std::pair{ "n", n } })
            {
                const osg::Vec3f local = inverse.transformPoint(axis) - inverse.translation();
                std::cout << "  " << label << " in bone space: " << local.x() << " " << local.y() << " " << local.z()
                          << "\n";
            }
        }

        auto rotate = [](const Matrix3x4& m, const osg::Vec3f& v) { return m.transformPoint(v) - m.translation(); };
        const Matrix3x4 baseInverse = base.inverse();
        const std::pair<const char*, osg::Vec3f> candidates[]
            = { { "+a", a }, { "-a", -a }, { "+b", b }, { "-b", -b }, { "+n", n }, { "-n", -n } };
        std::vector<BoneTransform> skin(gla->getBones().size());
        std::vector<Matrix3x4> model(gla->getBones().size());
        std::cout << std::fixed << std::setprecision(2);
        for (const char* name : { "BOTH_STAND2", "BOTH_A2_T__B_", "BOTH_A2__L__R", "BOTH_A2__R__L", "BOTH_A2_BL_TR",
                 "BOTH_A2_TL_BR", "BOTH_SABERSTAFF_STANCE", "BOTH_SABERFAST_STANCE", "BOTH_SABERSLOW_STANCE" })
        {
            const AnimationSequence* sequence = config.find(name);
            if (!sequence)
                continue;
            for (int frame : { 0, sequence->mFrameCount - 1 })
            {
                const FrameSample sample = sampleSequence(*sequence, frame);
                gla->sampleSkin(sample.mFrameA, sample.mFrameB, sample.mBlend, skin);
                gla->toModelSpace(skin, model);
                std::cout << name << (frame == 0 ? " first" : " last") << "\n";
                for (const auto& [label, axis] : candidates)
                {
                    const osg::Vec3f d = rotate(model[hand], rotate(baseInverse, axis));
                    std::cout << "    " << label << "  fwd " << std::setw(5) << -d.y() << "  left " << std::setw(5)
                              << d.x() << "  up " << std::setw(5) << d.z() << "\n";
                }
            }
        }
        return 0;
    }

    // The pose of sequences named exactly `name` (or, with a trailing *, starting with it): model-space joint
    // positions at the first and last frame, in character terms (fwd, left, up).
    int inspectPose(const VFS::Manager& vfs, const std::string& path, std::string name)
    {
        using namespace Jediwind::Ghoul2;
        const auto glaBytes = readAll(vfs, path);
        const auto gla = GlaFile::parse(Jediwind::BinaryView(glaBytes.data(), glaBytes.size()), path);
        const std::string cfgPath = path.substr(0, path.find_last_of('/') + 1) + "animation.cfg";
        const auto cfgText = readAll(vfs, cfgPath);
        const auto config = AnimationConfig::parse(std::string_view(cfgText.data(), cfgText.size()));
        const bool prefix = !name.empty() && name.back() == '*';
        if (prefix)
            name.pop_back();
        std::vector<BoneTransform> skin(gla->getBones().size());
        std::vector<Matrix3x4> model(gla->getBones().size());
        std::cout << std::fixed << std::setprecision(1);
        for (const auto& sequence : config.getSequences())
        {
            if (prefix ? sequence.mName.rfind(name, 0) != 0 : sequence.mName != name)
                continue;
            const int last = std::max(0, sequence.mFrameCount - 1);
            for (int frame : { 0, last })
            {
                const FrameSample sample = sampleSequence(sequence, frame);
                gla->sampleSkin(sample.mFrameA, sample.mFrameB, sample.mBlend, skin);
                gla->toModelSpace(skin, model);
                std::cout << sequence.mName << " frame " << frame << ": joint fwd left up\n";
                for (std::size_t bone = 0; bone < model.size(); ++bone)
                {
                    const osg::Vec3f p = model[bone].transformPoint(
                        gla->getBones()[bone].mBasePose.inverse().transformPoint(gla->getBones()[bone].mBasePose.translation()));
                    std::cout << "  " << std::left << std::setw(16) << gla->getBones()[bone].mName << std::right
                              << std::setw(7) << -p.y() << std::setw(7) << p.x() << std::setw(7) << p.z() << "\n";
                }
                if (last == 0)
                    break;
            }
        }
        return 0;
    }

    // Per-frame track of joints through one sequence: `SEQUENCE:bone,bone` (bones
    // default to the feet and the weapon hand). For each frame, its time and each
    // joint's position relative to the pelvis (forward, left, up) with its
    // horizontal reach, so the moment a kick or a thrust is at full stretch can be read off.
    int inspectTrack(const VFS::Manager& vfs, const std::string& path, const std::string& spec)
    {
        using namespace Jediwind::Ghoul2;
        const auto glaBytes = readAll(vfs, path);
        const auto gla = GlaFile::parse(Jediwind::BinaryView(glaBytes.data(), glaBytes.size()), path);
        const std::string cfgPath = path.substr(0, path.find_last_of('/') + 1) + "animation.cfg";
        const auto cfgText = readAll(vfs, cfgPath);
        const auto config = AnimationConfig::parse(std::string_view(cfgText.data(), cfgText.size()));
        const std::size_t colon = spec.find(':');
        const std::string name = spec.substr(0, colon);
        std::vector<std::string> wanted;
        if (colon != std::string::npos)
        {
            std::stringstream list(spec.substr(colon + 1));
            for (std::string bone; std::getline(list, bone, ',');)
                if (!bone.empty())
                    wanted.push_back(bone);
        }
        if (wanted.empty())
            wanted = { "ltalus", "rtalus", "rhand" };
        const auto indexOf = [&](const std::string& bone) {
            for (std::size_t i = 0; i < gla->getBones().size(); ++i)
                if (gla->getBones()[i].mName == bone)
                    return static_cast<int>(i);
            throw std::runtime_error("no bone '" + bone + "' in " + path);
        };
        const int pelvis = indexOf("pelvis");
        std::vector<int> bones;
        for (const std::string& bone : wanted)
            bones.push_back(indexOf(bone));
        const AnimationSequence* sequence = config.find(name);
        if (sequence == nullptr)
            throw std::runtime_error("no sequence '" + name + "' in " + cfgPath);
        std::vector<BoneTransform> skin(gla->getBones().size());
        std::vector<Matrix3x4> model(gla->getBones().size());
        const auto joint = [&](int bone) {
            return model[bone].transformPoint(
                gla->getBones()[bone].mBasePose.inverse().transformPoint(gla->getBones()[bone].mBasePose.translation()));
        };
        std::cout << std::fixed << std::setprecision(1) << sequence->mName << ": frame time, then per joint fwd left up reach\n";
        for (int frame = 0; frame < sequence->mFrameCount; ++frame)
        {
            const FrameSample sample = sampleSequence(*sequence, frame);
            gla->sampleSkin(sample.mFrameA, sample.mFrameB, sample.mBlend, skin);
            gla->toModelSpace(skin, model);
            const osg::Vec3f hip = joint(pelvis);
            std::cout << std::setw(3) << frame << std::setw(6) << std::setprecision(2)
                      << frame / std::max(sequence->framesPerSecond(), 1.f) << std::setprecision(1) << "  hip z"
                      << std::setw(6) << hip.z();
            for (std::size_t i = 0; i < bones.size(); ++i)
            {
                const osg::Vec3f p = joint(bones[i]) - hip;
                std::cout << " | " << wanted[i] << std::setw(7) << -p.y() << std::setw(7) << p.x() << std::setw(7)
                          << p.z() << std::setw(6) << std::sqrt(p.x() * p.x() + p.y() * p.y());
            }
            std::cout << "\n";
        }
        return 0;
    }

    // Where the saber is during sequences whose names contain `filter`: for the
    // first, middle and last frame, the hand-tag position, the blade tip 40
    // units along the blade (+Z of the tag's bone) and the blade direction, in
    // character terms (fwd, left, up; JA characters face -Y, +X is their left).
    int inspectBlade(const VFS::Manager& vfs, const std::string& path, const std::string& filter)
    {
        using namespace Jediwind::Ghoul2;
        const auto glmBytes = readAll(vfs, path);
        const GlmFile glm = GlmFile::parse(Jediwind::BinaryView(glmBytes.data(), glmBytes.size()), path);
        const std::string glaPath = "jediacademy/models/players/_humanoid/_humanoid.gla";
        const auto glaBytes = readAll(vfs, glaPath);
        const auto gla = GlaFile::parse(Jediwind::BinaryView(glaBytes.data(), glaBytes.size()), glaPath);
        const auto cfgText = readAll(vfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(cfgText.data(), cfgText.size()));

        const int tag = glm.findSurface("*r_hand");
        if (tag < 0)
            throw std::runtime_error("no surface *r_hand");
        const auto& surface = glm.getLods()[0].mSurfaces[tag];
        if (surface.mBoneReferences.size() != 1)
            throw std::runtime_error("expected a tag weighted to one bone");
        const int hand = surface.mBoneReferences[0];
        const Matrix3x4 baseInverse = gla->getBones()[hand].mBasePose.inverse();
        const osg::Vec3f tagOrigin = baseInverse.transformPoint(surface.mVertices[0].mPosition);

        std::vector<BoneTransform> skin(gla->getBones().size());
        std::vector<Matrix3x4> model(gla->getBones().size());
        auto print = [](const char* label, const osg::Vec3f& v) {
            std::cout << "  " << label << " " << std::setw(6) << -v.y() << " " << std::setw(6) << v.x() << " "
                      << std::setw(6) << v.z();
        };
        std::cout << std::fixed << std::setprecision(1);
        std::cout << "sequence frame: hand fwd left up / tip fwd left up / blade fwd left up\n";
        for (const auto& sequence : config.getSequences())
        {
            if (sequence.mName.find(filter) == std::string::npos)
                continue;
            const int last = std::max(0, sequence.mFrameCount - 1);
            for (int frame : { 0, last / 2, last })
            {
                const FrameSample sample = sampleSequence(sequence, frame);
                gla->sampleSkin(sample.mFrameA, sample.mFrameB, sample.mBlend, skin);
                gla->toModelSpace(skin, model);
                const osg::Vec3f position = model[hand].transformPoint(tagOrigin);
                osg::Vec3f blade = model[hand].transformPoint(osg::Vec3f(0, 0, 1)) - model[hand].translation();
                blade.normalize();
                std::cout << std::left << std::setw(26) << sequence.mName << std::right << std::setw(3) << frame;
                print("hand", position);
                print("tip", position + blade * 40.f);
                print("dir", blade);
                std::cout << "\n";
            }
        }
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
                     "(gla|cfg|nif|nifmesh|glm|handaxes|blade|pose|track|ls|dump) VFS_PATH [FILTER|OFFSET [COUNT]]\n";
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
        if (command == "nifmesh")
            return inspectNif(vfs, path, true);
        if (command == "glm")
            return inspectGlm(vfs, path);
        if (command == "blade")
            return inspectBlade(vfs, path, filter);
        if (command == "pose")
            return inspectPose(vfs, path, filter);
        if (command == "track")
            return inspectTrack(vfs, path, filter);
        if (command == "handaxes")
            return inspectHandAxes(vfs, path, filter.empty() ? std::string("*r_hand") : filter);
        if (command == "ls")
            return listPaths(vfs, path);
        if (command == "dump")
            return dumpBytes(vfs, path, filter.empty() ? 0 : std::stoul(filter, nullptr, 0),
                i + 3 < args.size() ? std::stoul(args[i + 3], nullptr, 0) : 256);
        std::cerr << "unknown command " << command << "\n";
        return 2;
    }
    catch (const std::exception& e)
    {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
}
