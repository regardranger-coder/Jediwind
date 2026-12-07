// Retail retargeting validation: real Jedi Academy animation applied to real
// Morrowind skeletons. Requires both JEDIWIND_JA_BASE and JEDIWIND_MW_DATA
// (Morrowind "Data Files" directory containing Morrowind.bsa); skipped otherwise.

#include "fixtures.hpp"

#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/playback.hpp>
#include <components/jediwind/installation.hpp>
#include <components/jediwind/retarget/ghoul2source.hpp>
#include <components/jediwind/retarget/nifskeleton.hpp>
#include <components/nif/niffile.hpp>
#include <components/nif/node.hpp>
#include <components/vfs/bsaarchive.hpp>
#include <components/vfs/manager.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

namespace
{
    using namespace Jediwind;
    using namespace Jediwind::Retarget;

    std::vector<char> readFile(const VFS::Manager& vfs, std::string_view path)
    {
        auto stream = vfs.get(VFS::Path::Normalized(path));
        return std::vector<char>(std::istreambuf_iterator<char>(*stream), {});
    }

    Profile loadProfile(const std::string& name)
    {
        std::ifstream file(std::filesystem::path(JEDIWIND_PROFILE_DIR) / (name + ".jwprofile"));
        std::stringstream text;
        text << file.rdbuf();
        return Profile::parse(text.str());
    }

    double angleDegrees(osg::Vec3f a, osg::Vec3f b)
    {
        a.normalize();
        b.normalize();
        return osg::RadiansToDegrees(std::acos(std::clamp(static_cast<double>(a * b), -1.0, 1.0)));
    }

    class JediwindRetailRetarget : public ::testing::Test
    {
    protected:
        static void SetUpTestSuite()
        {
            const auto jaBase = resolveBaseDirectory(JediwindTest::retailBaseDirectory());
            const char* mwData = std::getenv("JEDIWIND_MW_DATA");
            if (!jaBase || !mwData)
                return;
            const std::filesystem::path bsa = std::filesystem::path(mwData) / "Morrowind.bsa";
            if (!std::filesystem::exists(bsa))
                return;

            sVfs = std::make_unique<VFS::Manager>();
            registerJediAcademyArchives(*sVfs, *jaBase);
            sVfs->addArchive(VFS::makeBsaArchive(bsa, nullptr));
            sVfs->buildIndex();

            const auto gla = readFile(*sVfs, "jediacademy/models/players/_humanoid/_humanoid.gla");
            sGla = Ghoul2::GlaFile::parse(BinaryView(gla.data(), gla.size()), "_humanoid.gla");
            const auto cfg = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
            sConfig = std::make_unique<Ghoul2::AnimationConfig>(
                Ghoul2::AnimationConfig::parse(std::string_view(cfg.data(), cfg.size())));
        }

        static void TearDownTestSuite()
        {
            sConfig.reset();
            sGla.reset();
            sVfs.reset();
        }

        void SetUp() override
        {
            if (!sVfs)
                GTEST_SKIP() << "JEDIWIND_JA_BASE and JEDIWIND_MW_DATA must both be set";
        }

        static Skeleton loadNifSkeleton(std::string_view path)
        {
            Nif::NIFFile file{ VFS::Path::Normalized(path) };
            Nif::Reader reader(file, nullptr);
            reader.parse(sVfs->get(VFS::Path::Normalized(path)));
            const Nif::FileView view(file);
            return skeletonFromNif(*dynamic_cast<const Nif::NiAVObject*>(view.getRoot(0)));
        }

        struct Chain
        {
            const char* mSourceJoint;
            const char* mSourceChild;
            const char* mTargetJoint;
            const char* mTargetChild;
        };

        /// Max angle (degrees) between target and source limb directions over
        /// every frame of the given sequences.
        static double worstChainAngle(const Retargeter& retargeter, const Skeleton& source, const Skeleton& target,
            const std::vector<Chain>& chains, const std::vector<std::string>& sequences)
        {
            osg::Quat basis;
            basis.makeRotate(osg::PI, osg::Vec3d(0, 0, 1));
            GlaSampler sampler;
            double worst = 0;
            for (const auto& name : sequences)
            {
                const auto* sequence = sConfig->find(name);
                EXPECT_NE(sequence, nullptr) << name;
                if (!sequence)
                    continue;
                for (int frame = 0; frame < sequence->mFrameCount; ++frame)
                {
                    const auto sourceModel = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, frame));
                    Pose pose{ target.mBindLocal };
                    retargeter.apply(sourceModel, pose);
                    std::vector<Matrix3x4> model(target.mNames.size());
                    for (int b : target.topologicalOrder())
                        model[b] = target.mParents[b] < 0 ? pose.mLocal[b] : model[target.mParents[b]] * pose.mLocal[b];

                    for (const auto& c : chains)
                    {
                        const osg::Vec3f sourceDir = basis
                            * (sourceModel[*source.find(c.mSourceChild)].translation()
                                - sourceModel[*source.find(c.mSourceJoint)].translation());
                        const osg::Vec3f targetDir = model[*target.find(c.mTargetChild)].translation()
                            - model[*target.find(c.mTargetJoint)].translation();
                        const double angle = angleDegrees(sourceDir, targetDir);
                        if (angle > 1.0 && std::getenv("JEDIWIND_DEBUG_RETARGET"))
                            std::cout << "  " << name << " frame " << frame << " " << c.mTargetJoint << ": "
                                      << angle << " deg\n";
                        worst = std::max(worst, angle);
                    }
                }
            }
            return worst;
        }

        static inline const std::vector<std::string> sSequences = { "BOTH_STAND1", "BOTH_WALK1", "BOTH_RUN1",
            "BOTH_SABERFAST_STANCE", "BOTH_A1_T__B_", "BOTH_A2_T__B_", "BOTH_ROLL_F", "BOTH_FORCEJUMP1" };

        static inline const std::vector<Chain> sUpperBody = { { "lower_lumbar", "upper_lumbar", "Bip01 Spine",
                                                                  "Bip01 Spine1" },
            { "upper_lumbar", "thoracic", "Bip01 Spine1", "Bip01 Spine2" },
            { "rhumerus", "rradius", "Bip01 R UpperArm", "Bip01 R Forearm" },
            { "rradius", "rhand", "Bip01 R Forearm", "Bip01 R Hand" },
            { "lhumerus", "lradius", "Bip01 L UpperArm", "Bip01 L Forearm" },
            { "lradius", "lhand", "Bip01 L Forearm", "Bip01 L Hand" } };

        static inline const std::vector<Chain> sLegs = { { "lfemurYZ", "ltibia", "Bip01 L Thigh", "Bip01 L Calf" },
            { "ltibia", "ltalus", "Bip01 L Calf", "Bip01 L Foot" },
            { "rfemurYZ", "rtibia", "Bip01 R Thigh", "Bip01 R Calf" },
            { "rtibia", "rtalus", "Bip01 R Calf", "Bip01 R Foot" } };

        static inline std::unique_ptr<VFS::Manager> sVfs;
        static inline std::shared_ptr<const Ghoul2::GlaFile> sGla;
        static inline std::unique_ptr<Ghoul2::AnimationConfig> sConfig;
    };

    TEST_F(JediwindRetailRetarget, humanoidMaleAndFemaleLimbsFollowJediAcademyAnimation)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        for (const char* nif : { "meshes/base_anim.nif", "meshes/base_anim_female.nif" })
        {
            const Skeleton target = loadNifSkeleton(nif);
            const Retargeter retargeter(loadProfile("humanoid"), source, target);
            EXPECT_TRUE(retargeter.getUnresolved().empty()) << nif;

            std::vector<Chain> chains = sUpperBody;
            chains.insert(chains.end(), sLegs.begin(), sLegs.end());
            const double worst = worstChainAngle(retargeter, source, target, chains, sSequences);
            RecordProperty(std::string(nif) + " worst angle", std::to_string(worst));
            EXPECT_LT(worst, 1.0) << nif;
        }
    }

    TEST_F(JediwindRetailRetarget, beastUpperBodyFollowsWhileLegsAndTailStayNative)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/base_animkna.nif");
        const Retargeter retargeter(loadProfile("beast"), source, target);
        EXPECT_TRUE(retargeter.getUnresolved().empty());

        const double worst = worstChainAngle(retargeter, source, target, sUpperBody, sSequences);
        RecordProperty("beast upper body worst angle", std::to_string(worst));
        EXPECT_LT(worst, 1.0);

        // Digitigrade legs, toes and tail are not reshaped.
        GlaSampler sampler;
        const auto sourceModel = sampler.sample(*sGla, Ghoul2::sampleSequence(*sConfig->find("BOTH_RUN1"), 7.0));
        Pose pose{ target.mBindLocal };
        retargeter.apply(sourceModel, pose);
        for (const char* bone : { "Bip01 L Calf", "Bip01 L Foot", "Bip01 L Toe0", "Bip01 R Calf", "Bip01 Tail",
                 "Bip01 Tail1", "Bip01 Tail2", "Bip01 Tail3" })
        {
            const int b = *target.find(bone);
            for (std::size_t i = 0; i < 12; ++i)
                EXPECT_FLOAT_EQ(pose.mLocal[b].mValues[i], target.mBindLocal[b].mValues[i]) << bone;
        }
    }

    TEST_F(JediwindRetailRetarget, attachmentNodesStayParentedToAnimatedHands)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/base_anim.nif");
        const Retargeter retargeter(loadProfile("humanoid"), source, target);
        GlaSampler sampler;
        const auto sourceModel
            = sampler.sample(*sGla, Ghoul2::sampleSequence(*sConfig->find("BOTH_A1_T__B_"), 3.0));
        Pose pose{ target.mBindLocal };
        retargeter.apply(sourceModel, pose);
        // Weapon Bone, Shield Bone and body-part nodes are not driven: their
        // local transforms are untouched so equipment follows the hand.
        for (const char* node : { "Weapon Bone", "Shield Bone", "Right Hand", "Chest", "Head" })
        {
            const int b = *target.find(node);
            for (std::size_t i = 0; i < 12; ++i)
                EXPECT_FLOAT_EQ(pose.mLocal[b].mValues[i], target.mBindLocal[b].mValues[i]) << node;
        }
    }
}
