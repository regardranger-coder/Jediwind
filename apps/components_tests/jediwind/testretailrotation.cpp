// Retail diagnostic: do decoded GLA bone rotations agree with the motion of
// the joints they are supposed to carry? Requires JEDIWIND_JA_BASE.

#include "fixtures.hpp"

#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/playback.hpp>
#include <components/jediwind/installation.hpp>
#include <components/jediwind/retarget/ghoul2source.hpp>
#include <components/vfs/manager.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <iterator>

namespace
{
    using namespace Jediwind;
    using namespace Jediwind::Retarget;

    double angleBetween(osg::Vec3f a, osg::Vec3f b)
    {
        a.normalize();
        b.normalize();
        return osg::RadiansToDegrees(std::acos(std::clamp(static_cast<double>(a * b), -1.0, 1.0)));
    }

    TEST(JediwindRetailRotation, boneRotationConventionAgainstJointPositions)
    {
        const auto base = resolveBaseDirectory(JediwindTest::retailBaseDirectory());
        if (!base)
            GTEST_SKIP() << "JEDIWIND_JA_BASE not set";
        VFS::Manager vfs;
        registerJediAcademyArchives(vfs, *base);
        vfs.buildIndex();
        const auto read = [&](std::string_view path) {
            auto stream = vfs.get(VFS::Path::Normalized(path));
            return std::vector<char>(std::istreambuf_iterator<char>(*stream), {});
        };
        const auto glaBytes = read("jediacademy/models/players/_humanoid/_humanoid.gla");
        const auto gla = Ghoul2::GlaFile::parse(BinaryView(glaBytes.data(), glaBytes.size()), "_humanoid.gla");
        const auto cfgBytes = read("jediacademy/models/players/_humanoid/animation.cfg");
        const auto cfg = Ghoul2::AnimationConfig::parse(std::string_view(cfgBytes.data(), cfgBytes.size()));
        const Skeleton source = skeletonFromGla(*gla);

        struct Pair
        {
            const char* mBone;
            const char* mFrom;
            const char* mTo;
        };
        const std::vector<Pair> pairs = { { "rhumerus", "rhumerus", "rradius" }, { "rradius", "rradius", "rhand" },
            { "lhumerus", "lhumerus", "lradius" }, { "rfemurYZ", "rfemurYZ", "rtibia" },
            { "rtibia", "rtibia", "rtalus" }, { "cranium", "cranium", "ceyebrow" }, { "face", "reye", "leye" },
            { "cranium", "reye", "leye" }, { "thoracic", "thoracic", "cervical" } };

        using Convention = std::function<Matrix3x4(const Matrix3x4& model, const Matrix3x4& bind)>;
        const std::vector<std::pair<const char*, Convention>> conventions = {
            { "model*bind^-1", [](const Matrix3x4& m, const Matrix3x4& b) {
                 return rotationOnly(m) * rotationOnly(b).inverse();
             } },
            { "(model*bind^-1)^T", [](const Matrix3x4& m, const Matrix3x4& b) {
                 return (rotationOnly(m) * rotationOnly(b).inverse()).inverse();
             } },
            { "bind^-1*model", [](const Matrix3x4& m, const Matrix3x4& b) {
                 return rotationOnly(b).inverse() * rotationOnly(m);
             } },
            { "model^T*bind", [](const Matrix3x4& m, const Matrix3x4& b) {
                 return rotationOnly(m).inverse() * rotationOnly(b);
             } },
        };

        GlaSampler sampler;
        for (const auto& [name, convention] : conventions)
        {
            std::cout << "convention " << name << "\n";
            for (const auto& p : pairs)
            {
                const int b = *source.find(p.mBone);
                const int f = *source.find(p.mFrom);
                const int t = *source.find(p.mTo);
                const osg::Vec3f bindDir = source.mBindModel[t].translation() - source.mBindModel[f].translation();
                std::vector<double> errors;
                for (const char* seqName : { "BOTH_SABERFAST_STANCE", "BOTH_A1_T__B_", "BOTH_RUN1" })
                {
                    const auto* seq = cfg.find(seqName);
                    for (int frame = 0; frame < seq->mFrameCount; ++frame)
                    {
                        const auto model = sampler.sample(*gla, Ghoul2::sampleSequence(*seq, frame));
                        const osg::Vec3f nowDir = model[t].translation() - model[f].translation();
                        const Matrix3x4 delta = convention(model[b], source.mBindModel[b]);
                        errors.push_back(angleBetween(delta.transformPoint(bindDir), nowDir));
                    }
                }
                std::sort(errors.begin(), errors.end());
                std::cout << "  " << p.mBone << " (" << p.mFrom << "->" << p.mTo
                          << "): median " << errors[errors.size() / 2] << " max " << errors.back() << " deg\n";
            }
        }
    }
}
