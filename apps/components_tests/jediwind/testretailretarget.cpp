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
#include <components/jediwind/retarget/scenedriver.hpp>
#include <components/nif/niffile.hpp>
#include <components/nif/node.hpp>
#include <components/sceneutil/skeleton.hpp>
#include <components/vfs/bsaarchive.hpp>
#include <components/vfs/manager.hpp>

#include <gtest/gtest.h>

#include <osgUtil/UpdateVisitor>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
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
            "BOTH_SABERFAST_STANCE", "BOTH_A1_T__B_", "BOTH_A2_T__B_", "BOTH_ROLL_F", "BOTH_FORCEJUMP1",
            // the other melee saber styles (stances and a swing each)
            "BOTH_STAND2", "BOTH_SABERSLOW_STANCE", "BOTH_SABERSTAFF_STANCE", "BOTH_A2__L__R", "BOTH_A3_T__B_",
            "BOTH_A3__R__L", "BOTH_A7__L__R", "BOTH_A7_BR_TL" };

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

    // Position-based twist references must not flip between frames: the
    // largest per-frame rotation of any driven bone stays in a plausible range.
    TEST_F(JediwindRetailRetarget, drivenBonesRotateSmoothlyBetweenFrames)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        for (const auto& [nif, profile] : { std::pair{ "meshes/base_anim.nif", "humanoid" },
                 std::pair{ "meshes/base_animkna.nif", "beast" } })
        {
            const Skeleton target = loadNifSkeleton(nif);
            const Retargeter retargeter(loadProfile(profile), source, target);
            GlaSampler sampler;
            double worst = 0; // the rotation closest to (or furthest over) its limit
            double worstLimit = 60.0;
            std::string worstWhere;
            // Strong-style swings move faster than the 60 deg flip guard: in
            // BOTH_A3__R__L the source left hand itself turns 89 deg between
            // frames 4 and 5 (measured on joint positions) as it takes the hilt.
            const auto limitFor = [](const std::string& name) { return name.starts_with("BOTH_A3_") ? 95.0 : 60.0; };
            for (const auto& name : sSequences)
            {
                const auto* sequence = sConfig->find(name);
                std::vector<Matrix3x4> previous;
                for (int frame = 0; frame < sequence->mFrameCount; ++frame)
                {
                    Pose pose{ target.mBindLocal };
                    retargeter.apply(sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, frame)), pose);
                    std::vector<Matrix3x4> model(target.mNames.size());
                    for (int b : target.topologicalOrder())
                        model[b] = target.mParents[b] < 0 ? pose.mLocal[b] : model[target.mParents[b]] * pose.mLocal[b];
                    if (!previous.empty())
                        for (int b : retargeter.drivenBones())
                        {
                            double angle = 0;
                            osg::Vec3d axis;
                            const Matrix3x4 change = rotationOnly(model[b]) * rotationOnly(previous[b]).inverse();
                            change.toOsg().getRotate().getRotate(angle, axis);
                            angle = osg::RadiansToDegrees(std::min(angle, 2 * osg::PI - angle));
                            if (angle - limitFor(name) > worst - worstLimit)
                            {
                                worst = angle;
                                worstLimit = limitFor(name);
                                worstWhere = name + " frame " + std::to_string(frame) + " " + target.mNames[b];
                            }
                        }
                    previous = std::move(model);
                }
            }
            RecordProperty(std::string(nif) + " worst per-frame rotation", std::to_string(worst));
            std::cout << "  " << nif << ": worst per-frame rotation " << worst << " deg (limit " << worstLimit << ") at " << worstWhere << "\n";
            EXPECT_LT(worst, worstLimit) << nif << " " << worstWhere;
        }
    }

    // The per-actor scene driver writes exactly the retargeted pose into an
    // OSG node tree, does not drift when nothing resets the nodes, and
    // restores the bind pose after fading out.
    TEST_F(JediwindRetailRetarget, sceneDriverWritesRetargetedPoseIntoNodes)
    {
        const Skeleton target = loadNifSkeleton("meshes/base_anim.nif");
        auto library = std::make_shared<AnimationLibrary>();
        library->mGla = sGla;
        library->mConfig = std::make_shared<const Ghoul2::AnimationConfig>(*sConfig);
        library->mSource = skeletonFromGla(*sGla);
        const auto retargeter = std::make_shared<const Retargeter>(loadProfile("humanoid"), library->mSource, target);

        osg::ref_ptr<osg::Group> root = new osg::Group;
        std::vector<osg::ref_ptr<osg::MatrixTransform>> nodes;
        for (std::size_t b = 0; b < target.mNames.size(); ++b)
        {
            osg::ref_ptr<osg::MatrixTransform> node = new osg::MatrixTransform(target.mBindLocal[b].toOsg());
            node->setName(target.mNames[b]);
            const int parent = target.mParents[b];
            (parent < 0 ? root.get() : static_cast<osg::Group*>(nodes[parent].get()))->addChild(node);
            nodes.push_back(node);
        }

        const auto found = findSceneBones(target, *root);
        for (std::size_t b = 0; b < found.size(); ++b)
            ASSERT_EQ(found[b], nodes[b].get()) << target.mNames[b];

        osg::ref_ptr<SceneDriver> driver = new SceneDriver(library, retargeter, found);
        EXPECT_FALSE(driver->play("NO_SUCH_SEQUENCE"));
        ASSERT_TRUE(driver->play("both_saberfast_stance", 1.f, true)); // case-insensitive
        driver->advance(1.f);
        EXPECT_FLOAT_EQ(driver->getWeight(), 1.f);
        EXPECT_EQ(driver->getSequenceName(), "BOTH_SABERFAST_STANCE");
        driver->applyToScene();

        Ghoul2::AnimationSequence looping = *sConfig->find("BOTH_SABERFAST_STANCE");
        looping.mLoopFrame = std::max(looping.mLoopFrame, 0);
        Ghoul2::SequencePlayer player(looping);
        player.advance(1.f);
        GlaSampler sampler;
        Pose expected{ target.mBindLocal };
        retargeter->apply(sampler.sample(*sGla, player.current()), expected);

        const auto checkNodes = [&](const Pose& pose) {
            for (int b : retargeter->drivenBones())
            {
                const Matrix3x4 actual = Matrix3x4::fromOsg(osg::Matrixf(nodes[b]->getMatrix()));
                for (std::size_t i = 0; i < 12; ++i)
                    EXPECT_NEAR(actual.mValues[i], pose.mLocal[b].mValues[i], 1e-4f) << target.mNames[b];
            }
        };
        checkNodes(expected);

        // No native controller resets these nodes: applying again must not
        // feed the previous output back in (root height would accumulate).
        driver->applyToScene();
        driver->applyToScene();
        checkNodes(expected);

        driver->stop();
        driver->advance(1.f);
        EXPECT_FALSE(driver->isActive());
        driver->applyToScene();
        checkNodes(Pose{ target.mBindLocal });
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


namespace
{
    // Skinned meshes request this frame's bone matrices during the update
    // traversal, before the driver (an update callback on the skeleton root)
    // writes its pose. The driver must invalidate them, or skinned bodies and
    // clothes draw the native pose while rigid parts (heads) draw the new one.
    TEST_F(JediwindRetailRetarget, sceneDriverRefreshesSkinningMatricesAfterWriting)
    {
        const Skeleton target = loadNifSkeleton("meshes/base_anim.nif");
        auto library = std::make_shared<AnimationLibrary>();
        library->mGla = sGla;
        library->mConfig = std::make_shared<const Ghoul2::AnimationConfig>(*sConfig);
        library->mSource = skeletonFromGla(*sGla);
        const auto retargeter = std::make_shared<const Retargeter>(loadProfile("humanoid"), library->mSource, target);

        osg::ref_ptr<SceneUtil::Skeleton> root = new SceneUtil::Skeleton;
        std::vector<osg::ref_ptr<osg::MatrixTransform>> nodes;
        for (std::size_t b = 0; b < target.mNames.size(); ++b)
        {
            osg::ref_ptr<osg::MatrixTransform> node = new osg::MatrixTransform(target.mBindLocal[b].toOsg());
            node->setName(target.mNames[b]);
            const int parent = target.mParents[b];
            (parent < 0 ? static_cast<osg::Group*>(root.get()) : static_cast<osg::Group*>(nodes[parent].get()))
                ->addChild(node);
            nodes.push_back(node);
        }
        SceneUtil::Bone* spine = root->getBone("Bip01 Spine2");
        ASSERT_NE(spine, nullptr);

        osg::ref_ptr<SceneDriver> driver = new SceneDriver(library, retargeter, findSceneBones(target, *root));
        root->addUpdateCallback(driver);
        ASSERT_TRUE(driver->play("BOTH_SABERFAST_STANCE", 1.f, true));
        driver->advance(1.f);

        constexpr unsigned frame = 7;
        root->updateBoneMatrices(frame); // what a skinned mesh does mid-traversal
        const osg::Matrixf before = spine->mMatrixInSkeletonSpace;
        osgUtil::UpdateVisitor update;
        update.setTraversalNumber(frame);
        root->accept(update);
        root->updateBoneMatrices(frame); // what the cull pass does in the same frame

        const osg::Matrix live = osg::computeLocalToWorld(nodes[*target.find("Bip01 Spine2")]->getParentalNodePaths(root.get()).at(0));
        EXPECT_NE(before, spine->mMatrixInSkeletonSpace) << "the stance must move the upper spine";
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                EXPECT_NEAR(spine->mMatrixInSkeletonSpace(r, c), live(r, c), 1e-3) << r << "," << c;
    }
}

namespace
{
    // Jedi Academy has no toe joint; humanoid feet use "level" so they stay
    // flat (rotation about vertical only) whatever the pelvis does.
    TEST_F(JediwindRetailRetarget, humanoidFeetStayLevel)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/xbase_anim.nif");
        const Retargeter retargeter(loadProfile("humanoid"), source, target);
        GlaSampler sampler;
        double worst = 0;
        for (const char* name : { "BOTH_SABERFAST_STANCE", "BOTH_A1_T__B_", "BOTH_RUN1", "BOTH_ROLL_F", "BOTH_STAND2",
                 "BOTH_SABERSLOW_STANCE", "BOTH_SABERSTAFF_STANCE", "BOTH_A3_T__B_", "BOTH_A7__L__R" })
        {
            const auto* sequence = sConfig->find(name);
            ASSERT_NE(sequence, nullptr) << name;
            for (int frame = 0; frame < sequence->mFrameCount; ++frame)
            {
                Pose pose{ target.mBindLocal };
                retargeter.apply(sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, frame)), pose);
                std::vector<Matrix3x4> model(target.mNames.size());
                for (int b : target.topologicalOrder())
                    model[b] = target.mParents[b] < 0 ? pose.mLocal[b] : model[target.mParents[b]] * pose.mLocal[b];
                for (const char* foot : { "Bip01 R Foot", "Bip01 L Foot" })
                {
                    const int b = *target.find(foot);
                    const Matrix3x4 change
                        = rotationOnly(model[b]) * rotationOnly(target.mBindModel[b]).inverse();
                    worst = std::max(worst, angleDegrees(change.transformPoint({ 0, 0, 1 }), { 0, 0, 1 }));
                }
            }
        }
        RecordProperty("worst foot tilt", std::to_string(worst));
        EXPECT_LT(worst, 0.1);
    }
}


