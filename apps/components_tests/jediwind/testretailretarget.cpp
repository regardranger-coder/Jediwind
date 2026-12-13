// Retail retargeting validation: real Jedi Academy animation applied to real
// Morrowind skeletons. Requires both JEDIWIND_JA_BASE and JEDIWIND_MW_DATA
// (Morrowind "Data Files" directory containing Morrowind.bsa); skipped otherwise.

#include "fixtures.hpp"
#include <components/jediwind/combat/bladeclash.hpp>
#include <components/jediwind/combat/locomotion.hpp>
#include <components/jediwind/combat/reaction.hpp>
#include <components/jediwind/combat/saberlock.hpp>

#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/jediwind/ghoul2/glmskin.hpp>
#include <components/jediwind/ghoul2/playback.hpp>
#include <components/jediwind/installation.hpp>
#include <components/jediwind/retarget/ghoul2source.hpp>
#include <components/jediwind/retarget/nifskeleton.hpp>
#include <components/jediwind/retarget/scenedriver.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/nif/niffile.hpp>
#include <components/nif/node.hpp>
#include <components/sceneutil/skeleton.hpp>
#include <components/vfs/bsaarchive.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/recursivedirectoryiterator.hpp>

#include <gtest/gtest.h>

#include <osg/Transform>
#include <osgUtil/UpdateVisitor>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <span>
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

    // Every Jedi Academy flinch and death moves the head the way its side says
    // (Jedi Academy's models face -Y: +Y is back, +X the character's left).
    TEST_F(JediwindRetailRetarget, reactionsMoveAwayFromTheBlow)
    {
        using namespace Jediwind::Combat;
        const Skeleton source = skeletonFromGla(*sGla);
        const int cranium = *source.find("cranium");
        GlaSampler sampler;
        // The head's largest move from its first frame.
        const auto headMove = [&](std::string_view name) {
            const auto* sequence = sConfig->find(name);
            EXPECT_NE(sequence, nullptr) << name;
            if (!sequence)
                return osg::Vec3f();
            const osg::Vec3f start = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, 0))[cranium].translation();
            osg::Vec3f largest;
            for (int i = 1; i < sequence->mFrameCount; ++i)
            {
                const osg::Vec3f move
                    = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, i))[cranium].translation() - start;
                if (move.length2() > largest.length2())
                    largest = move;
            }
            return largest;
        };
        for (std::string_view name : deathSequences(HitSide::Front))
            EXPECT_GT(headMove(name).y(), 10.f) << name << " falls back";
        for (std::string_view name : deathSequences(HitSide::Back))
            EXPECT_LT(headMove(name).y(), -9.f) << name << " falls forward";
        for (std::string_view name : deathSequences(HitSide::Left))
            EXPECT_LT(headMove(name).x(), -5.f) << name << " falls to the right";
        for (std::string_view name : deathSequences(HitSide::Right))
            EXPECT_GT(headMove(name).x(), 5.f) << name << " falls to the left";
        for (std::string_view name : painSequences(HitSide::Right))
            EXPECT_GT(headMove(name).x(), 5.f) << name << " knocks the head left";
        for (std::string_view name : painSequences(HitSide::Back))
            EXPECT_LT(headMove(name).y(), -2.5f) << name << " throws the head forward";
        EXPECT_GT(headMove(painSequences(HitSide::Front)[0]).y(), 5.f);
        EXPECT_GT(headMove(painSequences(HitSide::Front)[1]).y(), 5.f);
        for (std::string_view name : painSequences(HitSide::Left))
            EXPECT_NE(sConfig->find(name), nullptr) << name;
    }

    TEST_F(JediwindRetailRetarget, plantedFootTravelsOppositeStrafeInput)
    {
        using namespace Jediwind::Combat;
        const auto source = skeletonFromGla(*sGla);
        const auto target = loadNifSkeleton("meshes/base_anim.nif");
        const Retargeter retargeter(loadProfile("humanoid"), source, target);
        const auto order = target.topologicalOrder();
        const int left = *target.find("Bip01 L Foot"), right = *target.find("Bip01 R Foot");
        GlaSampler sampler;
        for (auto gait : { Gait::Walk, Gait::Run })
            for (auto dir : { Direction::Left, Direction::Right })
            {
                const auto name = locomotionSequence(gait, dir, SaberStyle::None);
                const auto* clip = sConfig->find(name);
                ASSERT_NE(clip, nullptr);
                float travel = 0.f;
                osg::Vec3f prevL, prevR;
                for (int i = 0; i <= clip->mFrameCount; ++i)
                {
                    Pose pose{ target.mBindLocal };
                    retargeter.apply(sampler.sample(*sGla, Ghoul2::sampleSequence(*clip, i)), pose);
                    for (int b : order)
                        if (target.mParents[b] >= 0)
                            pose.mLocal[b] = pose.mLocal[target.mParents[b]] * pose.mLocal[b];
                    const auto l = pose.mLocal[left].translation(), r = pose.mLocal[right].translation();
                    if (i > 0)
                        travel += (l.z() + prevL.z() < r.z() + prevR.z()) ? l.x() - prevL.x() : r.x() - prevR.x();
                    prevL = l;
                    prevR = r;
                }
                EXPECT_GT(dir == Direction::Left ? travel : -travel, 0.f) << name << " planted foot X " << travel;
            }
    }

    TEST_F(JediwindRetailRetarget, beastRunDrivesLowerLegsAndPreservesDigitigradeProportions)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/base_animkna.nif");
        const Retargeter retargeter(loadProfile("beast"), source, target);
        EXPECT_TRUE(retargeter.getUnresolved().empty());

        const double worst = worstChainAngle(retargeter, source, target, sUpperBody, sSequences);
        RecordProperty("beast upper body worst angle", std::to_string(worst));
        EXPECT_LT(worst, 1.0);

        // Calves and feet rotate with the run and keep the beast limb lengths.
        GlaSampler sampler;
        const auto sourceModel = sampler.sample(*sGla, Ghoul2::sampleSequence(*sConfig->find("BOTH_RUN1"), 7.0));
        Pose pose{ target.mBindLocal };
        retargeter.apply(sourceModel, pose);
        for (const char* bone : { "Bip01 L Calf", "Bip01 R Calf", "Bip01 L Foot", "Bip01 R Foot" })
        {
            const int b = *target.find(bone);
            EXPECT_NE(pose.mLocal[b].mValues, target.mBindLocal[b].mValues) << bone;
            EXPECT_EQ(pose.mLocal[b].translation(), target.mBindLocal[b].translation()) << bone;
        }
        for (const char* bone : { "Bip01 L Toe0", "Bip01 R Toe0", "Bip01 Tail",
                 "Bip01 Tail1", "Bip01 Tail2", "Bip01 Tail3" })
        {
            const int b = *target.find(bone);
            for (std::size_t i = 0; i < 12; ++i)
                EXPECT_FLOAT_EQ(pose.mLocal[b].mValues[i], target.mBindLocal[b].mValues[i]) << bone;
        }
    }

    // Twist must not flip between frames: no driven bone may turn much further
    // in one frame than the Jedi Academy bone driving it (fast swings are real:
    // the staff spin BOTH_A7__L__R turns the source upper arm 121 deg in a frame).
    TEST_F(JediwindRetailRetarget, drivenBonesRotateSmoothlyBetweenFrames)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        const auto turn = [](const Matrix3x4& now, const Matrix3x4& before) {
            double angle = 0;
            osg::Vec3d axis;
            (rotationOnly(now) * rotationOnly(before).inverse()).toOsg().getRotate().getRotate(angle, axis);
            return osg::RadiansToDegrees(std::min(angle, 2 * osg::PI - angle));
        };
        for (const auto& [nif, profileName] : { std::pair{ "meshes/base_anim.nif", "humanoid" },
                 std::pair{ "meshes/base_animkna.nif", "beast" } })
        {
            const Skeleton target = loadNifSkeleton(nif);
            const Profile profile = loadProfile(profileName);
            const Retargeter retargeter(profile, source, target);
            std::vector<std::pair<int, int>> pairs; // (source, target)
            for (const auto& mapping : profile.mBones)
                if (const auto s = source.find(mapping.mSource), t = target.find(mapping.mTarget); s && t)
                    pairs.emplace_back(*s, *t);
            GlaSampler sampler;
            double worstExcess = 0;
            double worstTurn = 0;
            std::string worstWhere;
            for (const auto& name : sSequences)
            {
                const auto* sequence = sConfig->find(name);
                std::vector<Matrix3x4> previous, previousSource;
                for (int frame = 0; frame < sequence->mFrameCount; ++frame)
                {
                    const auto sample = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, frame));
                    std::vector<Matrix3x4> sourceModel(sample.begin(), sample.end());
                    Pose pose{ target.mBindLocal };
                    retargeter.apply(sourceModel, pose);
                    std::vector<Matrix3x4> model(target.mNames.size());
                    for (int b : target.topologicalOrder())
                        model[b] = target.mParents[b] < 0 ? pose.mLocal[b] : model[target.mParents[b]] * pose.mLocal[b];
                    if (!previous.empty())
                        for (const auto& [s, t] : pairs)
                        {
                            const double targetTurn = turn(model[t], previous[t]);
                            const double excess = targetTurn - turn(sourceModel[s], previousSource[s]);
                            worstTurn = std::max(worstTurn, targetTurn);
                            if (excess > worstExcess)
                            {
                                worstExcess = excess;
                                worstWhere = name + " frame " + std::to_string(frame) + " " + target.mNames[t];
                            }
                        }
                    previous = std::move(model);
                    previousSource = std::move(sourceModel);
                }
            }
            RecordProperty(std::string(nif) + " worst excess over source", std::to_string(worstExcess));
            std::cout << "  " << nif << ": largest per-frame turn " << worstTurn << " deg; worst excess over the source bone "
                      << worstExcess << " deg at " << worstWhere << "\n";
            EXPECT_LT(worstExcess, 20.0) << nif << " " << worstWhere;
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


    // Character meshes (milestone 7, reference model): every vertex of every
    // retail character on the shared humanoid skeleton decodes to one to four
    // bone influences that the surface lists, with weights that sum to one.
    TEST_F(JediwindRetailRetarget, characterMeshBoneWeightsDecode)
    {
        std::size_t meshes = 0;
        std::size_t vertices = 0;
        std::array<std::size_t, 5> byCount{};
        for (const auto& path : sVfs->getRecursiveDirectoryIterator("jediacademy/models/players/"))
        {
            if (!Misc::StringUtils::ciEndsWith(path.value(), "/model.glm"))
                continue;
            const auto bytes = readFile(*sVfs, path.value());
            const auto glm = Ghoul2::GlmFile::parse(BinaryView(bytes.data(), bytes.size()), path.value());
            if (glm.getHeader().mBoneCount != static_cast<int>(sGla->getBoneCount()))
                continue;
            ++meshes;
            for (const auto& surface : glm.getLods().at(0).mSurfaces)
                for (const auto& vertex : surface.mVertices)
                {
                    const auto influences = Ghoul2::decodeInfluences(vertex);
                    ASSERT_GE(influences.mCount, 1) << path.value();
                    ASSERT_LE(influences.mCount, 4) << path.value();
                    float sum = 0.f;
                    for (int i = 0; i < influences.mCount; ++i)
                    {
                        EXPECT_LT(influences.mSlots[i], static_cast<int>(surface.mBoneReferences.size()))
                            << path.value();
                        EXPECT_GE(influences.mWeights[i], 0.f);
                        sum += influences.mWeights[i];
                    }
                    EXPECT_NEAR(sum, 1.f, 1e-3f) << path.value();
                    ++byCount[influences.mCount];
                    ++vertices;
                }
            Ghoul2::SkinnedGlm skinned(glm, 0, {});
            EXPECT_LT(skinned.getMaxBone(), static_cast<int>(sGla->getBoneCount())) << path.value();
        }
        EXPECT_GT(meshes, 20u);
        // Most vertices of a jointed character blend two or more bones.
        EXPECT_GT(byCount[2] + byCount[3] + byCount[4], vertices / 4);
        std::cout << "character meshes " << meshes << ", vertices " << vertices << " by influence count "
                  << byCount[1] << "/" << byCount[2] << "/" << byCount[3] << "/" << byCount[4] << std::endl;
    }

    // Skinned by the animation library, Kyle stays in one piece through a run,
    // a swing and the saber stances: hardly an edge of the mesh stretches, as
    // they would with wrong bone slots or weights.
    TEST_F(JediwindRetailRetarget, skinnedCharacterMeshStaysWhole)
    {
        const auto bytes = readFile(*sVfs, "jediacademy/models/players/kyle/model.glm");
        const auto glm = Ghoul2::GlmFile::parse(BinaryView(bytes.data(), bytes.size()), "kyle/model.glm");
        Ghoul2::SkinnedGlm skinned(glm, 0, {});

        const auto edgeLengths = [&] {
            std::vector<float> lengths;
            for (unsigned c = 0; c < skinned.getNode()->getNumChildren(); ++c)
            {
                const auto* geometry = skinned.getNode()->getChild(c)->asGeometry();
                const auto* positions = static_cast<const osg::Vec3Array*>(geometry->getVertexArray());
                const auto* elements = geometry->getPrimitiveSet(0)->getDrawElements();
                for (unsigned i = 0; i + 2 < elements->getNumIndices(); i += 3)
                    for (int e = 0; e < 3; ++e)
                        lengths.push_back(
                            ((*positions)[elements->index(i + e)] - (*positions)[elements->index(i + (e + 1) % 3)])
                                .length());
            }
            return lengths;
        };

        std::vector<Matrix3x4> skinning(sGla->getBoneCount());
        skinned.update(skinning); // identity: the bind pose
        const std::vector<float> bind = edgeLengths();
        ASSERT_FALSE(bind.empty());

        GlaSampler sampler;
        for (const char* name : { "BOTH_RUN1", "BOTH_SABERSLOW_STANCE", "BOTH_SABERSTAFF_STANCE", "BOTH_A2_T__B_" })
        {
            const auto* sequence = sConfig->find(name);
            ASSERT_TRUE(sequence) << name;
            const auto model
                = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, sequence->mFrameCount * 0.5));
            for (std::size_t b = 0; b < skinning.size(); ++b)
                skinning[b] = model[b] * sGla->getBones()[b].mBasePoseInverse;
            skinned.update(skinning);
            const std::vector<float> posed = edgeLengths();
            ASSERT_EQ(posed.size(), bind.size());
            std::vector<float> stretch;
            for (std::size_t i = 0; i < bind.size(); ++i)
                if (bind[i] > 0.05f)
                    stretch.push_back(std::max(posed[i] / bind[i], bind[i] / std::max(posed[i], 1e-4f)));
            std::sort(stretch.begin(), stretch.end());
            const float p50 = stretch[stretch.size() / 2];
            const float p90 = stretch[stretch.size() * 9 / 10];
            const float p99 = stretch[stretch.size() * 99 / 100];
            const float worst = stretch.back();
            std::cout << name << ": edge stretch p50 " << p50 << ", p90 " << p90 << ", p99 " << p99 << ", worst "
                      << worst << std::endl;
            // Retail (correct decoding): p50 1.00, p90 1.15, p99 1.8-1.95, worst 4.5-5.5 (linear blending
            // pinches the inside of sharp bends). Ignoring the weights' high bits gives p90 1.7, p99 25.
            EXPECT_LT(p50, 1.02f) << name;
            EXPECT_LT(p90, 1.3f) << name;
            EXPECT_LT(p99, 2.5f) << name;
            EXPECT_LT(worst, 8.f) << name;
        }
    }

    // First person (xbase_anim.1st.nif): only the arms move; the body, the neck
    // and the head (which carries the camera) keep their pose. In every
    // fighting stance the weapon hand ends up in front of the eyes and inside
    // the view, whatever height the stance holds it at in third person.
    TEST_F(JediwindRetailRetarget, firstPersonDrivesOnlyTheArmsAndKeepsTheHandInView)
    {
        const Skeleton target = loadNifSkeleton("meshes/xbase_anim.1st.nif");
        auto library = std::make_shared<AnimationLibrary>();
        library->mGla = sGla;
        library->mConfig = std::make_shared<const Ghoul2::AnimationConfig>(*sConfig);
        library->mSource = skeletonFromGla(*sGla);
        const auto retargeter = std::make_shared<const Retargeter>(loadProfile("humanoid"), library->mSource, target);
        const auto head = target.find("Bip01 Head");
        const auto weaponBone = target.find(sTargetWeaponBone);
        ASSERT_TRUE(head);
        ASSERT_TRUE(weaponBone);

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
        const auto worldPosition = [&](int bone) {
            return osg::computeLocalToWorld(nodes[bone]->getParentalNodePaths(root.get())[0]).getTrans();
        };

        osg::ref_ptr<SceneDriver> driver = new SceneDriver(library, retargeter, findSceneBones(target, *root));
        driver->setFirstPerson(true, osg::Vec3f(-2.f, -10.f, 0.f), osg::DegreesToRadians(-25.f));
        ASSERT_TRUE(driver->isFirstPerson());
        const std::vector<char>& arms = driver->getArmMask();
        ASSERT_TRUE(arms[*weaponBone]);
        ASSERT_FALSE(arms[*head]);
        for (const char* name : { "BOTH_SABERFAST_STANCE", "BOTH_STAND2", "BOTH_SABERSLOW_STANCE",
                 "BOTH_SABERSTAFF_STANCE" })
        {
            driver->setStance(name);
            ASSERT_TRUE(driver->play(name, 1.f, true)) << name;
            for (int i = 0; i < 20; ++i)
            {
                driver->advance(0.1f);
                driver->applyToScene();
            }
            for (std::size_t b = 0; b < nodes.size(); ++b)
                if (!arms[b])
                    EXPECT_EQ(Matrix3x4::fromOsg(osg::Matrixf(nodes[b]->getMatrix())).mValues,
                        target.mBindLocal[b].mValues)
                        << name << " moved " << target.mNames[b];
            // Actor axes: +Y forward, +Z up.
            const osg::Vec3f hand = worldPosition(*weaponBone) - worldPosition(*head);
            EXPECT_GT(hand.y(), 15.f) << name;
            EXPECT_LT(std::abs(osg::RadiansToDegrees(std::atan2(hand.x(), hand.y()))), 45.f) << name;
            const float elevation = osg::RadiansToDegrees(std::atan2(hand.z(), hand.y()));
            EXPECT_GT(elevation, -40.f) << name;
            EXPECT_LT(elevation, 25.f) << name; // half the vertical view is about 30 degrees
        }
    }

    // The driver turns the weapon (hung below "Weapon Bone" through the aim
    // node) so that its +Y follows the Jedi Academy blade: +Z of
    // rhang_tag_bone, converted to Morrowind axes. In the strong stance Jedi
    // Academy holds the blade straight up. Fading out restores identity.
    TEST_F(JediwindRetailRetarget, sceneDriverAimsWeaponAlongJediAcademyBlade)
    {
        const Skeleton target = loadNifSkeleton("meshes/base_anim.nif");
        auto library = std::make_shared<AnimationLibrary>();
        library->mGla = sGla;
        library->mConfig = std::make_shared<const Ghoul2::AnimationConfig>(*sConfig);
        library->mSource = skeletonFromGla(*sGla);
        const auto retargeter = std::make_shared<const Retargeter>(loadProfile("humanoid"), library->mSource, target);
        const auto weaponBone = target.find(sTargetWeaponBone);
        ASSERT_TRUE(weaponBone);
        const auto saberBone = library->mSource.find(sSourceSaberBone);
        ASSERT_TRUE(saberBone);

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
        osg::ref_ptr<osg::MatrixTransform> aim = new osg::MatrixTransform;
        aim->setName(std::string(sWeaponAimNodeName));
        nodes[*weaponBone]->addChild(aim);

        const auto weaponAxis = [&] {
            const osg::Matrix toRoot = osg::computeLocalToWorld(aim->getParentalNodePaths(root.get())[0]);
            osg::Vec3f axis = osg::Matrix::transform3x3(osg::Vec3f(0, 1, 0), toRoot);
            axis.normalize();
            return axis;
        };

        osg::ref_ptr<SceneDriver> driver = new SceneDriver(library, retargeter, findSceneBones(target, *root));
        for (const char* name : { "BOTH_SABERSLOW_STANCE", "BOTH_SABERSTAFF_STANCE", "BOTH_STAND2" })
        {
            ASSERT_TRUE(driver->play(name, 1.f, true)) << name;
            driver->advance(1.f);
            driver->applyToScene();

            Ghoul2::AnimationSequence looping = *sConfig->find(name);
            looping.mLoopFrame = std::max(looping.mLoopFrame, 0);
            Ghoul2::SequencePlayer player(looping);
            player.advance(1.f);
            GlaSampler sampler;
            const Matrix3x4 saber = sampler.sample(*sGla, player.current())[*saberBone];
            osg::Vec3f blade
                = retargeter->toTargetDirection(saber.transformPoint(osg::Vec3f(0, 0, 1)) - saber.translation());
            blade.normalize();
            EXPECT_LT(angleDegrees(weaponAxis(), blade), 0.5) << name;
            if (std::string_view(name) == "BOTH_SABERSLOW_STANCE")
                EXPECT_GT(weaponAxis().z(), 0.99f) << "strong stance holds the blade upright";
        }

        // A saber lock's meeting point: the blade turns in the hand to pass through it, wherever
        // the actor stands, and returns to the pose's own aim once let go.
        {
            osg::ref_ptr<osg::MatrixTransform> world = new osg::MatrixTransform(osg::Matrix::scale(1.1, 1.1, 1.1)
                * osg::Matrix::rotate(2.0, osg::Vec3d(0, 0, 1)) * osg::Matrix::translate(500, -300, 40));
            world->addChild(root);
            root->addUpdateCallback(driver);
            // The stance, standing still while time goes on.
            ASSERT_TRUE(driver->play("BOTH_STAND2", 0.f, true));
            driver->skipFade();
            driver->applyToScene();
            const osg::Matrix bone = osg::computeLocalToWorld(nodes[*weaponBone]->getParentalNodePaths()[0]);
            const osg::Vec3f before = osg::Matrix::transform3x3(
                osg::Vec3f(0, 1, 0), osg::computeLocalToWorld(aim->getParentalNodePaths()[0]));
            const osg::Vec3f point = bone.getTrans() + before * 40.f + osg::Vec3f(10, 8, 0);
            osgUtil::UpdateVisitor update;
            const auto axisNow = [&] {
                return osg::Vec3f(osg::Matrix::transform3x3(
                    osg::Vec3f(0, 1, 0), osg::computeLocalToWorld(aim->getParentalNodePaths()[0])));
            };
            driver->setWeaponTarget(point, 0.6f);
            world->accept(update);
            EXPECT_LT(angleDegrees(before, axisNow()), 0.1) << "it eases in";
            // (Playback stands still: the stance is as it was.)
            driver->play("BOTH_STAND2", 0.f, true);
            driver->skipFade();
            driver->advance(0.5f);
            world->accept(update);
            const osg::Vec3f axis = osg::Matrix::transform3x3(
                osg::Vec3f(0, 1, 0), osg::computeLocalToWorld(aim->getParentalNodePaths()[0]));
            EXPECT_GT(angleDegrees(before, axis), 5.0);
            EXPECT_LT(angleDegrees(axis, point - osg::Vec3f(bone.getTrans())), 0.1);
            driver->clearWeaponTarget();
            world->accept(update);
            EXPECT_LT(angleDegrees(before, osg::Matrix::transform3x3(osg::Vec3f(0, 1, 0),
                                               osg::computeLocalToWorld(aim->getParentalNodePaths()[0]))),
                0.1);
        }

        // A move played once ends, also if its animation is one that goes round (the two-saber twirl).
        ASSERT_TRUE(driver->play("BOTH_SPINATTACK6", 1.f, false, true));
        driver->advance(driver->sequenceDuration("BOTH_SPINATTACK6") * 0.9f);
        EXPECT_FALSE(driver->isSequenceFinished());
        driver->advance(0.5f);
        EXPECT_TRUE(driver->isSequenceFinished());

        driver->stop();
        driver->advance(1.f);
        driver->applyToScene();
        EXPECT_TRUE(aim->getMatrix().isIdentity());
    }

    // Procedural swing motion: a variation bends the swing a little, the weighted blade lags
    // and settles, and neither touches the legs or a swing that asks for nothing.
    TEST_F(JediwindRetailRetarget, sceneDriverBendsSwingsProcedurally)
    {
        const Skeleton target = loadNifSkeleton("meshes/base_anim.nif");
        auto library = std::make_shared<AnimationLibrary>();
        library->mGla = sGla;
        library->mConfig = std::make_shared<const Ghoul2::AnimationConfig>(*sConfig);
        library->mSource = skeletonFromGla(*sGla);
        const auto retargeter = std::make_shared<const Retargeter>(loadProfile("humanoid"), library->mSource, target);
        const auto weaponBone = target.find(sTargetWeaponBone);
        const auto calf = target.find("Bip01 L Calf");
        const auto pelvis = target.find("Bip01 Pelvis");
        const auto hand = target.find("Bip01 R Hand");
        ASSERT_TRUE(weaponBone && calf && pelvis && hand);
        const std::string swing = "BOTH_A3__L__R"; // the strong style's left to right slash
        ASSERT_NE(sConfig->find(swing), nullptr);

        struct Run
        {
            std::vector<osg::Vec3f> mBlade; ///< the weapon's axis in model space, per frame
            std::vector<float> mLag; ///< the weighted blade's offset, radians, per frame
            osg::Matrix mCalf, mPelvis; ///< at the middle of the swing
            osg::Vec3f mHand; ///< model space, at the middle
            float mRestLag = 0.f; ///< a second after the swing ended
        };
        const auto run = [&](const Combat::SwingVariation* variation, const Combat::BladeWeight* weight,
                             const osg::Vec3f& knock = osg::Vec3f(), float viewPitch = 0.f) {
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
            osg::ref_ptr<osg::MatrixTransform> aim = new osg::MatrixTransform;
            aim->setName(std::string(sWeaponAimNodeName));
            nodes[*weaponBone]->addChild(aim);
            osg::ref_ptr<SceneDriver> driver = new SceneDriver(library, retargeter, findSceneBones(target, *root));

            Run result;
            // From the stance, as in a fight; the blade is at rest when the swing starts.
            EXPECT_TRUE(driver->play("BOTH_SABERSLOW_STANCE", 1.f, true));
            if (variation != nullptr || weight != nullptr)
                driver->setSwingMotion(Combat::SwingVariation{}, weight ? *weight : Combat::BladeWeight{});
            for (int i = 0; i < 60; ++i)
            {
                driver->advance(1.f / 60.f);
                driver->applyToScene();
            }
            EXPECT_TRUE(driver->play(swing, 1.f, false, true));
            driver->setViewPitch(viewPitch);
            if (variation != nullptr || weight != nullptr)
                driver->setSwingMotion(variation ? *variation : Combat::SwingVariation{},
                    weight ? *weight : Combat::BladeWeight{});
            const int frames = static_cast<int>(std::ceil(driver->sequenceDuration(swing) * 60.f));
            for (int i = 0; i < frames + 60; ++i)
            {
                if (i == frames / 3)
                    driver->strikeBlade(knock, Combat::recoilSpring(Combat::SaberStyle::Strong));
                driver->advance(1.f / 60.f);
                driver->applyToScene();
                if (i >= frames)
                    continue;
                const osg::Matrix toRoot = osg::computeLocalToWorld(aim->getParentalNodePaths(root.get())[0]);
                osg::Vec3f axis = osg::Matrix::transform3x3(osg::Vec3f(0, 1, 0), toRoot);
                axis.normalize();
                result.mBlade.push_back(axis);
                double angle = 0;
                osg::Vec3d lagAxis;
                driver->getBladeLag().getRotate(angle, lagAxis);
                result.mLag.push_back(static_cast<float>(std::abs(angle > osg::PI ? angle - 2 * osg::PI : angle)));
                if (i == frames / 2)
                {
                    result.mCalf = nodes[*calf]->getMatrix();
                    result.mPelvis = nodes[*pelvis]->getMatrix();
                    result.mHand
                        = osg::computeLocalToWorld(nodes[*hand]->getParentalNodePaths(root.get())[0]).getTrans();
                }
            }
            double angle = 0;
            osg::Vec3d lagAxis;
            driver->getBladeLag().getRotate(angle, lagAxis);
            result.mRestLag = static_cast<float>(std::abs(angle > osg::PI ? angle - 2 * osg::PI : angle));
            return result;
        };
        const auto mostApart = [](const Run& a, const Run& b) {
            double most = 0;
            for (std::size_t i = 0; i < a.mBlade.size() && i < b.mBlade.size(); ++i)
                most = std::max(most, angleDegrees(a.mBlade[i], b.mBlade[i]));
            return most;
        };

        const Run plain = run(nullptr, nullptr);
        ASSERT_GT(plain.mBlade.size(), 6u);

        // Asking for nothing changes nothing.
        const Combat::SwingVariation noVariation;
        const Combat::BladeWeight noWeight;
        // (Equal directions measure up to 0.035 degrees apart in single precision.)
        EXPECT_LT(mostApart(plain, run(&noVariation, &noWeight)), 0.05);

        // A variation: the blade's path differs by some degrees, never wildly, and two
        // different rolls give two different swings. The legs are as they were.
        const std::array<float, 6> high{ 1.f, 0.9f, 0.2f, 0.8f, 0.1f, 0.5f };
        const std::array<float, 6> low{ 0.f, 0.2f, 0.9f, 0.1f, 0.8f, 0.5f };
        const Combat::SwingVariation one = Combat::rollSwingVariation(Combat::SaberStyle::Strong, high, 1.f, 1.f);
        const Combat::SwingVariation other = Combat::rollSwingVariation(Combat::SaberStyle::Strong, low, 1.f, 1.f);
        const Run varied = run(&one, nullptr);
        const Run variedOther = run(&other, nullptr);
        EXPECT_GT(mostApart(plain, varied), 4.0);
        EXPECT_LT(mostApart(plain, varied), 30.0);
        EXPECT_GT(mostApart(varied, variedOther), 6.0);
        EXPECT_GT((varied.mHand - plain.mHand).length(), 1.f) << "the hand goes with the blade";
        for (int i = 0; i < 16; ++i)
        {
            EXPECT_NEAR(varied.mCalf.ptr()[i], plain.mCalf.ptr()[i], 1e-5);
            EXPECT_NEAR(varied.mPelvis.ptr()[i], plain.mPelvis.ptr()[i], 1e-5);
        }

        // A blade with weight: it strays from the authored path during the swing, never past
        // its most (the wrist's share on top), and has settled a second after the end.
        const Combat::BladeWeight weight = Combat::bladeWeight(Combat::SaberStyle::Strong, 1.f, 1.f);
        const Run weighted = run(nullptr, &weight);
        const float mostLag = *std::max_element(weighted.mLag.begin(), weighted.mLag.end());
        EXPECT_GT(mostLag, 3.f * osg::PIf / 180.f);
        EXPECT_LE(mostLag, weight.mMaxAngle);
        EXPECT_GT(mostApart(plain, weighted), 3.0);
        EXPECT_LT(mostApart(plain, weighted), osg::RadiansToDegrees(weight.mMaxAngle * (1.f + weight.mWristShare)) + 1.0);
        EXPECT_LT(weighted.mRestLag, 0.005f);
        for (int i = 0; i < 16; ++i)
            EXPECT_NEAR(weighted.mCalf.ptr()[i], plain.mCalf.ptr()[i], 1e-5);
        // A knock in mid-swing: nothing before it, then the blade turns the way it was knocked.
        const osg::Vec3f spin(0, 0, 8.f);
        const Run knocked = run(nullptr, nullptr, spin);
        const std::size_t at = knocked.mBlade.size() / 3;
        for (std::size_t i = 0; i < at; ++i)
            EXPECT_LT(angleDegrees(knocked.mBlade[i], plain.mBlade[i]), 0.05);
        EXPECT_GT(mostApart(plain, knocked), 5.0);
        EXPECT_LT(mostApart(plain, knocked), 35.0);
        const std::size_t soon = std::min(at + 3, knocked.mBlade.size() - 1);
        EXPECT_GT((plain.mBlade[soon] ^ knocked.mBlade[soon]) * spin, 0.f);
        for (int i = 0; i < 16; ++i)
            EXPECT_NEAR(knocked.mCalf.ptr()[i], plain.mCalf.ptr()[i], 1e-5);
        // The view carries the swing: looking down it goes lower, looking up higher, the legs stay.
        const Run down = run(nullptr, nullptr, osg::Vec3f(), 0.5f);
        const Run up = run(nullptr, nullptr, osg::Vec3f(), -0.5f);
        EXPECT_LT(down.mHand.z(), plain.mHand.z() - 3.f);
        EXPECT_GT(up.mHand.z(), plain.mHand.z() + 3.f);
        EXPECT_GT(mostApart(down, up), 35.0); // a radian between them, 57 degrees at most
        EXPECT_LT(mostApart(down, up), 60.0);
        for (int i = 0; i < 16; ++i)
        {
            EXPECT_NEAR(down.mCalf.ptr()[i], plain.mCalf.ptr()[i], 1e-5);
            EXPECT_NEAR(down.mPelvis.ptr()[i], plain.mPelvis.ptr()[i], 1e-5);
        }
        std::cout << "a view half a radian down and up: the hand at " << down.mHand.z() << ", " << plain.mHand.z()
                  << " and " << up.mHand.z() << ", the blades " << mostApart(down, up) << " degrees apart\n";
        std::cout << "a knock of 8 radians a second turns the blade up to " << mostApart(plain, knocked)
                  << " degrees\n";
        std::cout << "swing motion on " << swing << ": variation up to " << mostApart(plain, varied)
                  << " degrees, weight up to " << mostApart(plain, weighted) << " degrees (lag "
                  << osg::RadiansToDegrees(mostLag) << ")\n";
    }

    // Transitions: one sequence takes over from another without the body stopping dead or
    // jumping. Plays what the game plays in a fight, at 60 frames a second, and looks at how
    // abruptly the weapon hand and the blade's tip change their speed where sequences meet.
    TEST_F(JediwindRetailRetarget, sceneDriverCarriesMotionThroughTransitions)
    {
        const Skeleton target = loadNifSkeleton("meshes/base_anim.nif");
        auto library = std::make_shared<AnimationLibrary>();
        library->mGla = sGla;
        library->mConfig = std::make_shared<const Ghoul2::AnimationConfig>(*sConfig);
        library->mSource = skeletonFromGla(*sGla);
        const auto retargeter = std::make_shared<const Retargeter>(loadProfile("humanoid"), library->mSource, target);
        const auto weaponBone = target.find(sTargetWeaponBone);
        const auto hand = target.find("Bip01 R Hand");
        const auto foot = target.find("Bip01 L Foot");
        ASSERT_TRUE(weaponBone && hand && foot);
        constexpr float dt = 1.f / 60.f;

        struct Rig
        {
            osg::ref_ptr<osg::Group> mRoot = new osg::Group;
            std::vector<osg::ref_ptr<osg::MatrixTransform>> mNodes;
            osg::ref_ptr<osg::MatrixTransform> mAim = new osg::MatrixTransform;
            osg::ref_ptr<SceneDriver> mDriver;

            osg::Vec3f at(const osg::Node& node, const osg::Vec3f& point = {}) const
            {
                return point * osg::computeLocalToWorld(node.getParentalNodePaths(mRoot.get())[0]);
            }
        };
        const auto makeRig = [&] {
            Rig rig;
            for (std::size_t b = 0; b < target.mNames.size(); ++b)
            {
                osg::ref_ptr<osg::MatrixTransform> node = new osg::MatrixTransform(target.mBindLocal[b].toOsg());
                node->setName(target.mNames[b]);
                const int parent = target.mParents[b];
                (parent < 0 ? rig.mRoot.get() : static_cast<osg::Group*>(rig.mNodes[parent].get()))->addChild(node);
                rig.mNodes.push_back(node);
            }
            rig.mAim->setName(std::string(sWeaponAimNodeName));
            rig.mNodes[*weaponBone]->addChild(rig.mAim);
            rig.mDriver = new SceneDriver(library, retargeter, findSceneBones(target, *rig.mRoot));
            return rig;
        };

        struct Step
        {
            std::string mSequence;
            float mMaxTime = 0.f;
            float mCut = 1.f; ///< the share of it that plays before the next takes over
            bool mLoop = false;
            float mBlend = 0.f;
        };
        const auto fight = [](const std::string& set, const std::string& ready, const std::string& stance, float start,
                               float transition, float back) {
            return std::vector<Step>{ { stance, 0.f, 0.5f, true }, { "BOTH_S" + ready + "_S" + ready + "__L", start },
                { "BOTH_A" + set + "__L__R" }, { "BOTH_T" + set + "__R_T_", transition }, { "BOTH_A" + set + "_T__B_" },
                { "BOTH_T" + set + "_BR_TL", transition }, { "BOTH_A" + set + "_TL_BR", 0.f, 0.5f },
                { "BOTH_T" + set + "_BR_TL", transition, 0.6f }, { "BOTH_A" + set + "_TL_BR" },
                { "BOTH_R" + set + "_BR_S" + ready, back, 0.7f }, { stance, 0.f, 0.5f, true } };
        };
        struct Style
        {
            const char* mName;
            Combat::SaberStyle mStyle;
            std::vector<Step> mSteps;
            double mMostTip; ///< with a frozen start of every blend: 713, 418, 467, 450
        };
        const std::vector<Style> styles{
            { "fast", Combat::SaberStyle::Fast, fight("1", "1", "BOTH_SABERFAST_STANCE", 0.14f, 0.16f, 0.3f), 600 },
            { "medium", Combat::SaberStyle::Medium, fight("2", "1", "BOTH_STAND2", 0.16f, 0.2f, 0.4f), 280 },
            { "strong", Combat::SaberStyle::Strong, fight("3", "1", "BOTH_SABERSLOW_STANCE", 0.24f, 0.3f, 0.6f), 310 },
            { "staff", Combat::SaberStyle::Staff, fight("7", "7", "BOTH_SABERSTAFF_STANCE", 0.14f, 0.16f, 0.3f), 410 },
        };
        for (const Style& style : styles)
        {
            Rig rig = makeRig();
            std::vector<osg::Vec3f> tips, hands;
            std::vector<std::size_t> joins;
            std::vector<std::string> names;
            for (const Step& step : style.mSteps)
            {
                const float length = rig.mDriver->sequenceDuration(step.mSequence);
                ASSERT_GT(length, 0.f) << step.mSequence;
                const float speed = step.mMaxTime > 0.f ? std::max(1.f, length / step.mMaxTime) : 1.f;
                ASSERT_TRUE(rig.mDriver->play(step.mSequence, speed, step.mLoop, !step.mLoop, step.mBlend));
                rig.mDriver->setSwingMotion({}, Combat::bladeWeight(style.mStyle, 1.f, 1.f));
                joins.push_back(tips.size());
                names.push_back(step.mSequence);
                // (Morrowind takes two frames to release a swing whose lead-in is over.)
                const float stop = step.mLoop ? 0.8f : length / speed * step.mCut;
                int wait = step.mMaxTime > 0.f && step.mCut >= 1.f && step.mSequence[5] != 'R' ? 2 : 0;
                for (float t = 0.f; t < stop + 1.f; t += dt)
                {
                    rig.mDriver->advance(dt);
                    rig.mDriver->applyToScene();
                    tips.push_back(rig.at(*rig.mAim, osg::Vec3f(0, 50, 0)));
                    hands.push_back(rig.at(*rig.mNodes[*hand]));
                    const bool over = step.mLoop || step.mCut < 1.f ? t + dt >= stop : rig.mDriver->isSequenceFinished();
                    if (over && wait-- <= 0)
                        break;
                }
            }
            // The change of velocity from one frame to the next, in units per second.
            const auto change = [&](const std::vector<osg::Vec3f>& path, std::size_t i) {
                return ((path[i + 1] - path[i]) - (path[i] - path[i - 1])).length() / dt;
            };
            double tipJoin = 0, handJoin = 0, tipAll = 0, handAll = 0;
            std::cout << "  " << style.mName << ":";
            for (std::size_t j = 1; j < joins.size(); ++j)
            {
                const std::size_t i = joins[j] - 1; // the last frame of the sequence before
                const float before = (hands[i] - hands[i - 1]).length() / dt;
                const float after = (hands[i + 1] - hands[i]).length() / dt;
                tipJoin += change(tips, i);
                handJoin += change(hands, i);
                std::cout << ' ' << names[j].substr(5) << ' ' << int(before) << "->" << int(after) << " ("
                          << int(change(hands, i)) << ")";
            }
            for (std::size_t i = 1; i + 1 < tips.size(); ++i)
            {
                tipAll += std::pow(change(tips, i), 2);
                handAll += std::pow(change(hands, i), 2);
            }
            tipJoin /= joins.size() - 1;
            handJoin /= joins.size() - 1;
            tipAll = std::sqrt(tipAll / (tips.size() - 2));
            handAll = std::sqrt(handAll / (tips.size() - 2));
            std::cout << "\n    velocity change where sequences meet: hand " << handJoin << ", tip " << tipJoin
                      << "; RMS over the fight: hand " << handAll << ", tip " << tipAll << "\n";
            EXPECT_LT(tipJoin, style.mMostTip) << style.mName;
        }

        // Movement keys changed faster than the gaits cross: the feet never jump.
        {
            Rig rig = makeRig();
            rig.mDriver->setBaseUpperBody(true);
            float steady = 0.f, worst = 0.f;
            osg::Vec3f before;
            int frame = 0;
            const auto run = [&](const char* sequence, int frames, bool quick) {
                ASSERT_TRUE(rig.mDriver->playBase(sequence)) << sequence;
                for (int i = 0; i < frames; ++i, ++frame)
                {
                    rig.mDriver->advance(dt);
                    rig.mDriver->applyToScene();
                    const osg::Vec3f now = rig.at(*rig.mNodes[*foot]);
                    if (frame > 30)
                        (quick ? worst : steady) = std::max(quick ? worst : steady, (now - before).length());
                    before = now;
                }
            };
            run("BOTH_RUN1", 120, false);
            for (int i = 0; i < 6; ++i)
                for (const char* sequence : { "BOTH_RUNBACK1", "BOTH_WALK1", "BOTH_STAND1", "BOTH_RUN1" })
                    run(sequence, 4, true);
            std::cout << "  foot per frame: " << steady << " running, " << worst << " with gaits interrupted\n";
            EXPECT_LT(worst, steady * 2.f);
        }
    }

    // The blade never jumps in one frame: gait to gait, a swing started and ended on the move, and
    // swing to swing in first person. At 240 frames a second one frame is a short way for
    // anything that really moves.
    TEST_F(JediwindRetailRetarget, sceneDriverNeverSnapsTheBlade)
    {
        auto library = std::make_shared<AnimationLibrary>();
        library->mGla = sGla;
        library->mConfig = std::make_shared<const Ghoul2::AnimationConfig>(*sConfig);
        library->mSource = skeletonFromGla(*sGla);
        for (const bool firstPerson : { false, true })
        {
            const Skeleton target = loadNifSkeleton(firstPerson ? "meshes/xbase_anim.1st.nif" : "meshes/xbase_anim.nif");
            const auto retargeter = std::make_shared<const Retargeter>(loadProfile("humanoid"), library->mSource, target);
            const auto weaponBone = target.find(sTargetWeaponBone);
            const auto head = target.find("Bip01 Head");
            const auto neck = target.find("Bip01 Neck");
            ASSERT_TRUE(weaponBone && head && neck);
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
            osg::ref_ptr<osg::MatrixTransform> aim = new osg::MatrixTransform;
            aim->setName(std::string(sWeaponAimNodeName));
            nodes[*weaponBone]->addChild(aim);
            osg::ref_ptr<SceneDriver> driver = new SceneDriver(library, retargeter, findSceneBones(target, *root));
            driver->setFirstPerson(firstPerson, osg::Vec3f(-2, -10, 0), -0.43f);
            driver->setStance("BOTH_STAND2");
            driver->setViewTurn(osg::Quat());

            constexpr float dt = 1.f / 240.f;
            osg::Vec3f before, beforeThat;
            int frame = 0;
            int settle = 0; ///< frames not judged
            std::vector<std::pair<osg::MatrixTransform*, osg::Matrix>> native; ///< as Morrowind's animation writes it
            float worst = 0.f;
            std::string where = "start";
            const auto run = [&](const std::string& name, int frames) {
                for (int i = 0; i < frames; ++i, ++frame)
                {
                    for (const auto& [node, local] : native)
                        node->setMatrix(local);
                    driver->advance(dt);
                    driver->applyToScene();
                    osg::Vec3f now = osg::Vec3f(0, 70, 0)
                        * osg::computeLocalToWorld(aim->getParentalNodePaths(root.get())[0]);
                    if (firstPerson) // as seen: from the head, where the camera is (it turns by itself)
                        now -= osg::computeLocalToWorld(nodes[*head]->getParentalNodePaths(root.get())[0]).getTrans();
                    // A jump: further than the frame before went on to.
                    const float jump = (now - before - (before - beforeThat)).length();
                    if (settle > 0)
                        --settle;
                    else if (frame > 240 && jump > worst)
                    {
                        worst = jump;
                        where = name + " frame " + std::to_string(i);
                    }
                    beforeThat = before;
                    before = now;
                }
            };
            const auto gait = [&](const char* name, int frames) {
                ASSERT_TRUE(driver->playBase(name)) << name;
                run(name, frames);
            };
            const auto play = [&](const char* name, int frames, float speed = 1.f, bool loop = false) {
                ASSERT_TRUE(driver->play(name, speed, loop, !loop)) << name;
                run(name, frames);
            };
            if (firstPerson)
                play("BOTH_STAND2", 300, 1.f, true);
            else
            {
                gait("BOTH_STAND2", 300);
                for (const char* name : { "BOTH_WALK2", "BOTH_STRAFE_LEFT1", "BOTH_RUN2", "BOTH_RUNBACK2",
                         "BOTH_TURNSTAND2", "BOTH_RUNSTRAFE_RIGHT1", "BOTH_STAND2", "BOTH_RUN2" })
                {
                    gait(name, 60);
                    gait("BOTH_WALK2", 9); // cut off in the middle of its blend
                }
                driver->setUpperBodyOnly(true);
            }
            play("BOTH_S1_S1__L", 38, 1.25f);
            play("BOTH_A2__L__R", 80);
            play("BOTH_T2__R_T_", 4, 1.17f);
            // Morrowind's own attack starts underneath: what is not driven here jumps. The weapon
            // bone's turn is made up for at once, also in the middle of a blend.
            nodes[*weaponBone]->setMatrix(osg::Matrix::rotate(0.9, osg::Vec3f(1, 0, 0)) * nodes[*weaponBone]->getMatrix());
            if (firstPerson)
                nodes[*neck]->setMatrix(osg::Matrix::rotate(0.2, osg::Vec3f(1, 0, 0)) * nodes[*neck]->getMatrix());
            run("BOTH_T2__R_T_ with the native pose changed", 44);
            play("BOTH_A2_T__B_", 60);
            play("BOTH_T2_BL_TR", 50, 1.67f);
            play("BOTH_A2_TR_BL", 70);
            // Out to Morrowind's own animation and back in, with a swing at once. However the
            // arm is held there, the swing may pass its far side while it still fades in.
            for (int turn = 0; turn < 8; ++turn)
            {
                driver->stop();
                run("stop", 120);
                const osg::Quat by(turn * osg::PI_4, osg::Vec3f(1, 0, 0));
                native.clear();
                for (const char* name : { "Bip01 R UpperArm", "Bip01 R Forearm", "Bip01 R Hand" })
                {
                    const int b = target.find(name).value();
                    native.emplace_back(nodes[b].get(), osg::Matrix::rotate(by) * osg::Matrix(target.mBindLocal[b].toOsg()));
                }
                // The jolt itself is this test's doing, not the driver's.
                settle = 3;
                run("native arm", 10);
                const std::string at = " from the native arm turned " + std::to_string(turn * 45);
                for (const char* name : { "BOTH_R2_TL_S1", "BOTH_S1_S1__L", "BOTH_A2__L__R" })
                {
                    ASSERT_TRUE(driver->play(name, 1.14f, false, true)) << name;
                    run(name + at, std::string_view(name) == "BOTH_R2_TL_S1" ? 12 : 38);
                }
            }
            std::cout << "  " << (firstPerson ? "first" : "third") << " person: largest jump of the tip in 1/240 s "
                      << worst << " units, at " << where << "\n";
            EXPECT_LT(worst, 12.f) << where;
        }
    }

    TEST(JediwindWeaponAim, turnsWeaponAxisOntoBladeInBoneFrame)
    {
        // Weapon bone turned 90 degrees about Z: its local +Y is model -X.
        const Matrix3x4 bone = Matrix3x4::fromOsg(osg::Matrixf::rotate(osg::PI_2f, osg::Vec3f(0, 0, 1))
            * osg::Matrixf::translate(osg::Vec3f(5, 6, 7)));
        for (const osg::Vec3f blade : { osg::Vec3f(0, 0, 1), osg::Vec3f(1, 0, 0), osg::Vec3f(-1, 0, 0),
                 osg::Vec3f(0.f, 0.6f, -0.8f) })
        {
            const osg::Quat q = weaponAimRotation(bone, blade * 3.f); // length does not matter
            const osg::Vec3f local = q * osg::Vec3f(0, 1, 0);
            const osg::Vec3f model = bone.transformPoint(local) - bone.translation();
            EXPECT_LT(angleDegrees(model, blade), 0.01) << blade.x() << " " << blade.y() << " " << blade.z();
        }
        EXPECT_TRUE(weaponAimRotation(bone, osg::Vec3f()).zeroRotation());
    }
    TEST(JediwindWeaponAim, aGunTakesItsBarrelAsWellAsItsGripLine)
    {
        const Matrix3x4 bone = Matrix3x4::fromOsg(osg::Matrixf::rotate(osg::PI_2f, osg::Vec3f(0, 0, 1))
            * osg::Matrixf::translate(osg::Vec3f(5, 6, 7)));
        const auto inModel = [&](const osg::Quat& q, const osg::Vec3f& axis) {
            return bone.transformPoint(q * axis) - bone.translation();
        };
        // Grip line up, barrel ahead: both land exactly.
        osg::Quat q = weaponAimFrame(bone, osg::Vec3f(0, 0, 2), osg::Vec3f(0, 3, 0));
        EXPECT_LT(angleDegrees(inModel(q, osg::Vec3f(0, 1, 0)), osg::Vec3f(0, 0, 1)), 0.01);
        EXPECT_LT(angleDegrees(inModel(q, osg::Vec3f(1, 0, 0)), osg::Vec3f(0, 1, 0)), 0.01);
        // A barrel not square to the grip: the grip line wins, the barrel comes as near as it can.
        q = weaponAimFrame(bone, osg::Vec3f(0, 0, 1), osg::Vec3f(0.f, 1.f, 0.5f));
        EXPECT_LT(angleDegrees(inModel(q, osg::Vec3f(0, 1, 0)), osg::Vec3f(0, 0, 1)), 0.01);
        EXPECT_LT(angleDegrees(inModel(q, osg::Vec3f(1, 0, 0)), osg::Vec3f(0, 1, 0)), 0.01);
        // No barrel to speak of (along the grip): the plain turn of the grip line.
        q = weaponAimFrame(bone, osg::Vec3f(0, 0, 1), osg::Vec3f(0, 0, 4));
        EXPECT_LT(angleDegrees(inModel(q, osg::Vec3f(0, 1, 0)), osg::Vec3f(0, 0, 1)), 0.01);
        EXPECT_TRUE(weaponAimFrame(bone, osg::Vec3f(), osg::Vec3f(0, 1, 0)).zeroRotation());
    }
    // Combo steps hold their last frame instead of fading to native, and a
    // swing while walking drives only the upper body: legs, pelvis and root
    // keep their native pose.
    TEST_F(JediwindRetailRetarget, sceneDriverHoldsLastFrameAndMasksLowerBody)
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
        osg::ref_ptr<SceneDriver> driver = new SceneDriver(library, retargeter, findSceneBones(target, *root));
        EXPECT_TRUE(driver->hasSequence("BOTH_A1_T__B_"));
        EXPECT_FALSE(driver->hasSequence("NO_SUCH_SEQUENCE"));

        const auto lower = [&](std::string_view name) { return driver->getLowerBodyMask()[*target.find(name)] != 0; };
        EXPECT_TRUE(lower("Bip01 Pelvis"));
        EXPECT_TRUE(lower("Bip01 R Thigh"));
        EXPECT_TRUE(lower("Bip01 L Foot"));
        EXPECT_FALSE(lower("Bip01 Spine"));
        EXPECT_FALSE(lower("Bip01 R UpperArm"));
        EXPECT_FALSE(lower("Bip01 Head"));

        // Hold: the swing ends and keeps its last frame at full weight.
        ASSERT_TRUE(driver->play("BOTH_A1_T__B_", 1.f, false, true));
        for (int i = 0; i < 40; ++i)
            driver->advance(0.05f);
        EXPECT_TRUE(driver->isSequenceFinished());
        EXPECT_TRUE(driver->isPlaying());
        EXPECT_FLOAT_EQ(driver->getWeight(), 1.f);
        EXPECT_EQ(driver->getSequenceName(), "BOTH_A1_T__B_");

        // Without hold the same swing fades out.
        ASSERT_TRUE(driver->play("BOTH_A1_T__B_"));
        for (int i = 0; i < 40; ++i)
            driver->advance(0.05f);
        EXPECT_FALSE(driver->isActive());

        // Upper body only: after the fade the legs keep the native pose, the
        // arms follow Jedi Academy.
        ASSERT_TRUE(driver->play("BOTH_A1_T__B_", 1.f, false, true));
        driver->setUpperBodyOnly(true);
        for (int i = 0; i < 10; ++i)
            driver->advance(0.05f);
        EXPECT_FLOAT_EQ(driver->getLowerBodyWeight(), 0.f);
        const osg::Matrix nativeThigh(0, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 1, 2, 3, 1);
        const int thigh = *target.find("Bip01 R Thigh");
        const int arm = *target.find("Bip01 R UpperArm");
        nodes[thigh]->setMatrix(nativeThigh);
        const osg::Matrix armBefore = nodes[arm]->getMatrix();
        driver->applyToScene();
        EXPECT_EQ(nodes[thigh]->getMatrix(), nativeThigh);
        EXPECT_NE(nodes[arm]->getMatrix(), armBefore);

        driver->setUpperBodyOnly(false);
        for (int i = 0; i < 10; ++i)
            driver->advance(0.05f);
        EXPECT_FLOAT_EQ(driver->getLowerBodyWeight(), 1.f);
        driver->applyToScene();
        EXPECT_NE(nodes[thigh]->getMatrix(), nativeThigh);

        // A moving fighter keeps the same Jedi Academy leg pose when a saber
        // swing takes over the upper body, even over a different native pose.
        driver->stop();
        ASSERT_TRUE(driver->playBase("BOTH_RUN2"));
        driver->advance(1.f);
        driver->applyToScene();
        const osg::Matrix runningThigh = nodes[thigh]->getMatrix();
        ASSERT_NE(runningThigh, nativeThigh);
        ASSERT_TRUE(driver->playBase("BOTH_RUN2", 0.f));
        driver->setUpperBodyOnly(true);
        ASSERT_TRUE(driver->play("BOTH_A1_T__B_", 1.f, false, true));
        driver->advance(1.f);
        nodes[thigh]->setMatrix(nativeThigh);
        driver->applyToScene();
        EXPECT_EQ(nodes[thigh]->getMatrix(), runningThigh);
        EXPECT_GT(driver->groundSpeed("BOTH_RUN2"), 0.f);
        ASSERT_TRUE(driver->playBase("BOTH_LAND1", 1.f, false));
        EXPECT_FALSE(driver->isBaseFinished());
        driver->advance(2.f);
        EXPECT_TRUE(driver->isBaseFinished());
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
    // Jedi Academy has no toe joint to aim at; humanoid feet copy the source
    // foot's rotation change (needs the parent-relative GLA reading: read as
    // absolute, the decoded feet hardly moved).
    TEST_F(JediwindRetailRetarget, humanoidFeetFollowSourceFoot)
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
                const auto sourceModel = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, frame));
                for (const auto& [foot, talus] : { std::pair{ "Bip01 R Foot", "rtalus" }, std::pair{ "Bip01 L Foot", "ltalus" } })
                {
                    const int b = *target.find(foot);
                    const int s = *source.find(talus);
                    const Matrix3x4 targetChange
                        = rotationOnly(model[b]) * rotationOnly(target.mBindModel[b]).inverse();
                    const Matrix3x4 sourceChange
                        = rotationOnly(sourceModel[s]) * rotationOnly(source.mBindModel[s]).inverse();
                    // Source and target face opposite ways (basis: 180 deg about Z).
                    osg::Quat basis;
                    basis.makeRotate(osg::PI, osg::Vec3d(0, 0, 1));
                    for (const osg::Vec3f axis : { osg::Vec3f(1, 0, 0), osg::Vec3f(0, 1, 0), osg::Vec3f(0, 0, 1) })
                        worst = std::max(worst,
                            angleDegrees(targetChange.transformPoint(axis),
                                basis * sourceChange.transformPoint(basis.inverse() * axis)));
                }
            }
        }
        RecordProperty("worst foot difference from source", std::to_string(worst));
        EXPECT_LT(worst, 0.5);
    }
}



namespace
{
    // Visual check of the decoded Jedi Academy motion, independent of Morrowind:
    // writes one SVG per sequence with stick figures of the JA source skeleton
    // (top row) and the retargeted Morrowind skeleton (bottom row), each frame
    // drawn from the front and from the side. Only runs when
    // JEDIWIND_STICK_DIR names an output directory.
    std::string stickSide(const std::string& name)
    {
        const std::string n = Misc::StringUtils::lowerCase(name);
        if (n.find("bip01 r ") != std::string::npos)
            return "#d22";
        if (n.find("bip01 l ") != std::string::npos)
            return "#22d";
        if (n.rfind("lower_", 0) == 0)
            return "#222";
        if (n[0] == 'r' && n != "root")
            return "#d22";
        if (n[0] == 'l')
            return "#22d";
        return "#222";
    }

    void drawFigure(std::ostream& out, const Skeleton& skeleton, const std::vector<osg::Vec3f>& joints, float x0,
        float y0, float scale, float centreX, float centreY, float floorZ)
    {
        for (int view = 0; view < 2; ++view)
        {
            const float panelX = x0 + view * 150.f + 75.f;
            out << "<rect x='" << x0 + view * 150.f + 2 << "' y='" << y0 + 2
                << "' width='146' height='256' fill='none' stroke='#ccc'/>\n";
            for (std::size_t b = 0; b < joints.size(); ++b)
            {
                const int p = skeleton.mParents[b];
                if (p < 0)
                    continue;
                const auto project = [&](const osg::Vec3f& v) {
                    // view 0: front (x across), view 1: side (forward = +y to the right)
                    const float across = view == 0 ? -(v.x() - centreX) : (v.y() - centreY);
                    return osg::Vec2f(panelX + across * scale, y0 + 250.f - (v.z() - floorZ) * scale);
                };
                const osg::Vec2f a = project(joints[p]);
                const osg::Vec2f c = project(joints[b]);
                out << "<line x1='" << a.x() << "' y1='" << a.y() << "' x2='" << c.x() << "' y2='" << c.y()
                    << "' stroke='" << stickSide(skeleton.mNames[b]) << "' stroke-width='2'/>\n";
            }
        }
    }

    // Every death ends lying down on Morrowind's skeletons: the pelvis well below
    // its standing height, the lowest joint near the floor.
    TEST_F(JediwindRetailRetarget, deathsEndLyingDown)
    {
        using namespace Jediwind::Combat;
        const Skeleton source = skeletonFromGla(*sGla);
        GlaSampler sampler;
        for (const auto& [mesh, profile] : { std::pair{ "meshes/xbase_anim.nif", "humanoid" },
                 std::pair{ "meshes/xbase_animkna.nif", "beast" } })
        {
            const Skeleton target = loadNifSkeleton(mesh);
            const Retargeter retargeter(loadProfile(profile), source, target);
            const int pelvis = *target.find("Bip01 Pelvis");
            const float standing = target.mBindModel[pelvis].translation().z();
            for (HitSide side : { HitSide::Front, HitSide::Back, HitSide::Left, HitSide::Right })
                for (std::string_view name : deathSequences(side))
                {
                    const auto* sequence = sConfig->find(name);
                    ASSERT_NE(sequence, nullptr) << name;
                    Pose pose{ target.mBindLocal };
                    retargeter.apply(
                        sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, float(sequence->mFrameCount - 1))), pose);
                    std::vector<Matrix3x4> model(target.mNames.size());
                    float lowest = 1e9f;
                    for (int b : target.topologicalOrder())
                    {
                        model[b] = target.mParents[b] < 0 ? pose.mLocal[b] : model[target.mParents[b]] * pose.mLocal[b];
                        lowest = std::min(lowest, model[b].translation().z());
                    }
                    const float height = model[pelvis].translation().z();
                    std::cout << profile << " " << name << ": pelvis " << height << " of " << standing << ", lowest "
                              << lowest << std::endl;
                    EXPECT_LT(height, standing * 0.4f) << profile << " " << name;
                    EXPECT_LT(lowest, 15.f) << profile << " " << name;
                }
        }
    }

    // The body falls by itself where it can be seen to: it starts with the death's
    // animation, lets go of it, and comes to rest lying down, clearly elsewhere.
    TEST_F(JediwindRetailRetarget, ragdollDeathsLeaveTheAnimation)
    {
        using namespace Jediwind::Combat;
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/xbase_anim.nif");
        const Profile profile = loadProfile("humanoid");
        const auto* stand = sConfig->find(profile.mGroundSequence);
        ASSERT_NE(stand, nullptr);
        GlaSampler standSampler;
        const Retargeter retargeter(
            profile, source, target, standSampler.sample(*sGla, Ghoul2::sampleSequence(*stand, 0.f)));
        const auto bones = findRagdollBones(target);
        ASSERT_TRUE(bones.has_value());
        const float standing = target.mBindModel[bones->mPelvis].translation().z();
        GlaSampler sampler;
        Ragdoll::World world;
        world.mHeightAt = [](float, float) { return 0.f; };
        const auto pointBones = std::array{ bones->mPelvis, bones->mNeck, bones->mArms[0][1], bones->mArms[1][1],
            bones->mArms[0][2], bones->mArms[1][2], bones->mLegs[0][1], bones->mLegs[1][1], bones->mLegs[0][2],
            bones->mLegs[1][2] };
        const auto modelOf = [&](const std::vector<Matrix3x4>& local) {
            std::vector<Matrix3x4> model(local.size());
            for (int b : bones->mOrder)
                model[b] = target.mParents[b] < 0 ? local[b] : model[target.mParents[b]] * local[b];
            return model;
        };
        for (HitSide side : { HitSide::Front, HitSide::Back, HitSide::Left, HitSide::Right })
            for (std::string_view name : deathSequences(side))
            {
                const auto* sequence = sConfig->find(name);
                ASSERT_NE(sequence, nullptr) << name;
                Ragdoll ragdoll(target, *bones);
                ragdoll.push(side == HitSide::Front ? osg::Vec3f(0, -70, 0)
                        : side == HitSide::Back     ? osg::Vec3f(0, 70, 0)
                        : side == HitSide::Left     ? osg::Vec3f(70, 0, 0)
                                                    : osg::Vec3f(-70, 0, 0));
                const float length = (sequence->mFrameCount - 1) / sequence->framesPerSecond();
                float alone = -1.f, apart = 0.f, rest = -1.f, peak = 0.f, animationPeak = 0.f;
                for (float time = 0.f; time < length + 8.f && rest < 0.f; time += 1.f / 60.f)
                {
                    const float progress = std::min(1.f, time / length);
                    Pose pose{ target.mBindLocal };
                    retargeter.apply(sampler.sample(*sGla,
                                         Ghoul2::sampleSequence(*sequence, progress * (sequence->mFrameCount - 1))),
                        pose);
                    const auto before = modelOf(pose.mLocal);
                    ragdoll.fall(pose.mLocal, 1.f / 60.f, world);
                    const auto after = modelOf(pose.mLocal);
                    peak = std::max(peak, after[bones->mPelvis].translation().z());
                    animationPeak = std::max(animationPeak, before[bones->mPelvis].translation().z());
                    apart = 0.f;
                    for (int b : pointBones)
                        apart += (after[b].translation() - before[b].translation()).length() / pointBones.size();
                    if (time <= 0.1f)
                        EXPECT_LT(apart, 5.f) << name; // the blow lands as animated (a fast start is trailed a little)
                    if (alone < 0.f && ragdoll.getLead() <= 0.f)
                        alone = time;
                    if (ragdoll.isAsleep())
                        rest = time;
                }
                float highest = 0.f;
                for (const osg::Vec3f& point : ragdoll.getPoints())
                    highest = std::max(highest, point.z());
                std::cout << name << ": " << length << " s, alone from " << alone << " s, at rest at " << rest << " s, "
                          << apart << " from the animation, highest point " << highest << ", hips rose to " << peak
                          << " (animation " << animationPeak << ")" << std::endl;
                const auto lies = ragdoll.getPoints();
                for (int side = 0; side < 2; ++side)
                {
                    const Jediwind::Combat::BladeSegment trunk{ lies[Ragdoll::Pelvis], lies[Ragdoll::Chest] };
                    EXPECT_GT(segmentDistance({ lies[Ragdoll::ElbowL + side], lies[Ragdoll::HandL + side] }, trunk),
                        standing * 0.11f) << name << " arm in the body";
                    EXPECT_GT(segmentDistance({ lies[Ragdoll::KneeL + side], lies[Ragdoll::FootL + side] }, trunk),
                        standing * 0.11f) << name << " leg in the body";
                }
                EXPECT_GE(alone, 0.f) << name;
                EXPECT_LT(alone, 1.5f) << name;
                EXPECT_GE(rest, 0.f) << name;
                EXPECT_LT(rest - alone, 5.f) << name; // it settles, and is not just cut off
                EXPECT_GT(apart, 8.f) << name;
                EXPECT_LT(highest, standing * 0.6f) << name << [&] {
                    std::ostringstream out;
                    for (const osg::Vec3f& point : ragdoll.getPoints())
                        out << " (" << point.x() << " " << point.y() << " " << point.z() << ")";
                    return out.str();
                }();
                EXPECT_LT(peak, animationPeak + 12.f) << name; // thrown no higher than animated

                // Picked up, swung and dropped over a hump, it settles again with no leg in the air.
                Pose last{ target.mBindLocal };
                retargeter.apply(
                    sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, sequence->mFrameCount - 1.f)), last);
                Ragdoll::World hump;
                hump.mHeightAt = [](float x, float y) { return -(x * x + y * y) / 900.f; };
                for (int way = 0; way < 6; ++way)
                {
                    Ragdoll dropped = ragdoll;
                    const osg::Vec3f aside(std::sin(way * 1.05f), std::cos(way * 1.05f), 0.f);
                    std::vector<Matrix3x4> local;
                    for (int frame = 0; frame < 120; ++frame)
                    {
                        const osg::Vec3f place = aside * (frame < 70 ? -60.f : -60.f + (frame - 70) * 1.2f)
                            + osg::Vec3f(0.f, 0.f, standing * 1.6f);
                        local = last.mLocal;
                        dropped.hold(&place);
                        dropped.update(local, 1.f / 60.f, 0.f, hump);
                    }
                    dropped.hold(nullptr);
                    float settled = 0.f;
                    for (; settled < 7.f && !dropped.isAsleep(); settled += 1.f / 60.f)
                    {
                        local = last.mLocal;
                        dropped.update(local, 1.f / 60.f, 0.f, hump);
                    }
                    float top = 0.f;
                    int which = 0;
                    for (int p = 0; p < Ragdoll::PointCount; ++p)
                    {
                        const osg::Vec3f& point = dropped.getPoints()[p];
                        const float above = point.z() - hump.mHeightAt(point.x(), point.y());
                        if (above > top)
                        {
                            top = above;
                            which = p;
                        }
                    }
                    EXPECT_LT(settled, 5.f) << name << " dropped " << way << ", highest " << top << " point " << which;
                    EXPECT_LT(top, standing * 0.65f) << name << " dropped " << way << ", at rest after " << settled << " s, point " << which;
                }
            }
    }

    TEST_F(JediwindRetailRetarget, writesStickFigures)
    {
        const char* dir = std::getenv("JEDIWIND_STICK_DIR");
        if (!dir || !*dir)
            GTEST_SKIP() << "JEDIWIND_STICK_DIR not set";
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/xbase_anim.nif");
        const Retargeter retargeter(loadProfile("humanoid"), source, target);
        osg::Quat basis;
        basis.makeRotate(osg::PI, osg::Vec3d(0, 0, 1)); // JA faces -Y, Morrowind +Y
        const auto height = [](const std::vector<Matrix3x4>& model) {
            float lo = 1e9f, hi = -1e9f;
            for (const auto& m : model)
            {
                lo = std::min(lo, m.translation().z());
                hi = std::max(hi, m.translation().z());
            }
            return std::pair{ lo, hi - lo };
        };
        const auto [sourceFloor, sourceHeight] = height(source.mBindModel);
        const auto [targetFloor, targetHeight] = height(target.mBindModel);
        const int pelvisSource = *source.find("pelvis");
        const int pelvisTarget = *target.find("Bip01 Pelvis");
        GlaSampler sampler;
        constexpr int columns = 8;
        for (const char* name : { "BOTH_RUN1", "BOTH_WALK1", "BOTH_SABERFAST_STANCE", "BOTH_STAND2", "BOTH_A1_T__B_",
                 "BOTH_A2__L__R", "BOTH_A3__R__L", "BOTH_A7_BR_TL", "BOTH_FORCEJUMP1" })
        {
            const auto* sequence = sConfig->find(name);
            ASSERT_NE(sequence, nullptr) << name;
            std::ofstream out(std::string(dir) + "/stick-" + name + ".svg");
            out << "<svg xmlns='http://www.w3.org/2000/svg' width='" << columns * 300 << "' height='560'>\n"
                << "<rect width='100%' height='100%' fill='white'/>\n"
                << "<text x='6' y='16' font-family='Arial' font-size='14'>" << name << " (" << sequence->mFrameCount
                << " frames): top = Jedi Academy source, bottom = Morrowind; each frame front | side; red = right, blue = left</text>\n";
            for (int column = 0; column < columns; ++column)
            {
                const float position
                    = sequence->mFrameCount <= 1 ? 0.f : column * (sequence->mFrameCount - 1) / float(columns - 1);
                const auto sourceModel = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, position));
                std::vector<osg::Vec3f> sourceJoints(sourceModel.size());
                for (std::size_t b = 0; b < sourceModel.size(); ++b)
                    sourceJoints[b] = basis * sourceModel[b].translation();
                const osg::Vec3f sourcePelvis = sourceJoints[pelvisSource];
                drawFigure(out, source, sourceJoints, column * 300.f, 24.f, 220.f / sourceHeight, sourcePelvis.x(),
                    sourcePelvis.y(), sourceFloor); // rotation about Z keeps heights

                Pose pose{ target.mBindLocal };
                retargeter.apply(sourceModel, pose);
                std::vector<Matrix3x4> model(target.mNames.size());
                for (int b : target.topologicalOrder())
                    model[b] = target.mParents[b] < 0 ? pose.mLocal[b] : model[target.mParents[b]] * pose.mLocal[b];
                std::vector<osg::Vec3f> targetJoints(model.size());
                for (std::size_t b = 0; b < model.size(); ++b)
                    targetJoints[b] = model[b].translation();
                const osg::Vec3f targetPelvis = targetJoints[pelvisTarget];
                drawFigure(out, target, targetJoints, column * 300.f, 290.f, 220.f / targetHeight, targetPelvis.x(),
                    targetPelvis.y(), targetFloor);
                out << "<text x='" << column * 300 + 6 << "' y='" << 286 << "' font-family='Arial' font-size='11'>frame "
                    << position << "</text>\n";
            }
            out << "</svg>\n";
        }
    }
}

namespace
{
    // Standing saber stances keep the feet on the floor (regression: drawn
    // weapons sank actors waist-deep). The retail GLA bind pose stands about
    // 27 units above the floor of the animations; the profile's ground line
    // makes root heights count from the animations' floor instead.
    TEST_F(JediwindRetailRetarget, standingStancesKeepFeetOnTheFloor)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/xbase_anim.nif");
        const Profile profile = loadProfile("humanoid");
        ASSERT_EQ(profile.mGroundSequence, "BOTH_STAND1");
        GlaSampler groundSampler;
        const auto groundPose
            = groundSampler.sample(*sGla, Ghoul2::sampleSequence(*sConfig->find(profile.mGroundSequence), 0.f));
        const Retargeter retargeter(profile, source, target, groundPose);
        EXPECT_LT(retargeter.getSourceGroundShift(), -20.f);
        EXPECT_GT(retargeter.getSourceGroundShift(), -35.f);

        const auto lowest = [](const Skeleton& skeleton, std::span<const Matrix3x4> model,
                                std::initializer_list<const char*> bones) {
            float z = 1e9f;
            for (const char* bone : bones)
                z = std::min(z, model[*skeleton.find(bone)].translation().z());
            return z;
        };
        const std::initializer_list<const char*> targetFeet
            = { "Bip01 L Foot", "Bip01 R Foot", "Bip01 L Toe0", "Bip01 R Toe0" };
        const float targetBindFloor = lowest(target, target.mBindModel, targetFeet);
        GlaSampler sampler;
        for (const char* name :
            { "BOTH_STAND1", "BOTH_STAND2", "BOTH_SABERFAST_STANCE", "BOTH_SABERSLOW_STANCE", "BOTH_SABERSTAFF_STANCE" })
        {
            const auto* sequence = sConfig->find(name);
            ASSERT_NE(sequence, nullptr) << name;
            const auto sourceModel = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, 0.f));
            Pose pose{ target.mBindLocal };
            retargeter.apply(sourceModel, pose);
            std::vector<Matrix3x4> model(target.mNames.size());
            for (int b : target.topologicalOrder())
                model[b] = target.mParents[b] < 0 ? pose.mLocal[b] : model[target.mParents[b]] * pose.mLocal[b];
            // Morrowind units: the character is about 130 tall.
            EXPECT_NEAR(lowest(target, model, targetFeet), targetBindFloor, 4.f) << name;
        }
    }
}

namespace
{
    // The knockdown sequences end lying on the ground and get-ups end standing
    // (Jediwind plays them for Morrowind knockdowns). Prints which way each
    // falls (source pelvis travel; JA faces -Y) and whether it ends face up.
    TEST_F(JediwindRetailRetarget, knockdownsEndLyingAndGetUpsStanding)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        const int pelvis = *source.find("pelvis");
        const int cranium = *source.find("cranium");
        const int thoracic = *source.find("thoracic");
        const int lhumerus = *source.find("lhumerus");
        const int rhumerus = *source.find("rhumerus");
        GlaSampler sampler;
        const auto at = [&](const char* name, bool last) {
            const auto* sequence = sConfig->find(name);
            EXPECT_NE(sequence, nullptr) << name;
            const float position = last ? float(sequence->mFrameCount - 1) : 0.f;
            const auto model = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, position));
            return std::vector<Matrix3x4>(model.begin(), model.end());
        };
        const float standingHead = at("BOTH_STAND1", false)[cranium].translation().z();
        for (int n = 1; n <= 5; ++n)
        {
            const std::string down = "BOTH_KNOCKDOWN" + std::to_string(n);
            const std::string up = "BOTH_GETUP" + std::to_string(n);
            const auto first = at(down.c_str(), false);
            const auto lying = at(down.c_str(), true);
            const auto risen = at(up.c_str(), true);
            const osg::Vec3f travel = lying[pelvis].translation() - first[pelvis].translation();
            // Chest normal: across the shoulders crossed with up the spine.
            const osg::Vec3f across = lying[lhumerus].translation() - lying[rhumerus].translation();
            const osg::Vec3f spine = lying[cranium].translation() - lying[thoracic].translation();
            const osg::Vec3f chest = across ^ spine;
            std::cout << down << ": pelvis travel (" << travel.x() << ", " << travel.y() << "), head "
                      << lying[cranium].translation().z() << ", chest z " << chest.z() << "; " << up << " head "
                      << risen[cranium].translation().z() << " (standing " << standingHead << ")\n";
            EXPECT_LT(lying[cranium].translation().z(), standingHead - 30.f) << down;
            EXPECT_GT(risen[cranium].translation().z(), standingHead - 15.f) << up;
            // Jediwind plays 2 and 4 for blows from the front (they end face up),
            // 3 and 5 for blows from behind (face down).
            if (n == 2 || n == 4)
                EXPECT_GT(chest.z(), 40.f) << down;
            if (n == 3 || n == 5)
                EXPECT_LT(chest.z(), -40.f) << down;
        }
    }
}

namespace
{
    // Where the hands end up, not only which way each bone points: limb
    // directions can all match while the hands land elsewhere, because the
    // two skeletons' proportions differ (shoulder width, arm length against
    // the torso). Hands are measured from between the shoulders, in arm
    // lengths, so characters of any size compare, over every BOTH_ sequence.
    // JEDIWIND_DEBUG_RETARGET=1 prints the 25 worst sequences, =frames every
    // frame (with the head joint's place).
    // A saber lock as MWMechanics::Actors runs it, on every pair of retail poses: whoever is
    // winning, the fighters find a distance and a turn of the wrist at which the blades touch.
    TEST_F(JediwindRetailRetarget, lockedBladesTouchThroughoutTheStruggle)
    {
        using namespace Jediwind::Combat;
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/base_anim.nif");
        const Retargeter retargeter(loadProfile("humanoid"), source, target);
        const bool print = std::getenv("JEDIWIND_DEBUG_RETARGET") != nullptr;
        GlaSampler sampler;
        constexpr float length = 80.f;
        // One fighter's blade: +Y is ahead. A staff has one on either side of the hand.
        const auto hold = [&](SaberStyle style, const std::string& name, float progress) {
            const auto* sequence = sConfig->find(name);
            if (sequence == nullptr)
                throw std::runtime_error("no sequence " + name);
            const auto m = sampler.sample(
                *sGla, Ghoul2::sampleSequence(*sequence, progress * static_cast<float>(sequence->mFrameCount - 1)));
            Pose pose{ target.mBindLocal };
            retargeter.apply(m, pose);
            std::vector<Matrix3x4> model(target.mNames.size());
            for (int bone : target.topologicalOrder())
                model[bone] = target.mParents[bone] < 0 ? pose.mLocal[bone]
                                                        : model[target.mParents[bone]] * pose.mLocal[bone];
            const Matrix3x4& hilt = m[*source.find("rhang_tag_bone")];
            osg::Vec3f along
                = retargeter.toTargetDirection(hilt.transformPoint(osg::Vec3f(0, 0, 1)) - hilt.translation());
            along.normalize();
            const osg::Vec3f hand = model[*target.find("Weapon Bone")].translation();
            const float behind = style == SaberStyle::Staff ? length : 0.f;
            return HeldBlade{ { hand - along * behind, hand + along * length }, hand };
        };
        // The other fighter: turned round, `apart` ahead.
        const auto opposite = [](const HeldBlade& held, float apart) {
            const auto place = [&](const osg::Vec3f& v) { return osg::Vec3f(-v.x(), apart - v.y(), v.z()); };
            return HeldBlade{ { place(held.mBlade.mBase), place(held.mBlade.mTip) }, place(held.mHand) };
        };
        const auto turned = [](const HeldBlade& held, const osg::Vec3f& at, float most) {
            const osg::Vec3f along = held.mBlade.mTip - held.mHand;
            const osg::Quat turn = turnToward(along, at - held.mHand, most);
            return BladeSegment{
                held.mHand + turn * (held.mBlade.mBase - held.mHand), held.mHand + turn * along };
        };
        constexpr float wrist = 0.6f; // sJediwindLockWrist
        for (const auto& [own, other] : { std::pair{ SaberStyle::Medium, SaberStyle::Strong },
                 std::pair{ SaberStyle::Staff, SaberStyle::Staff }, std::pair{ SaberStyle::Medium, SaberStyle::Staff },
                 std::pair{ SaberStyle::Staff, SaberStyle::Fast } })
            for (const LockKind kind : { LockKind::Top, LockKind::Circle })
            {
                const std::string first = lockSequence(own, other, kind, false);
                const std::string second = lockSequence(other, own, kind, true);
                float worst = 0.f;
                float worstUnturned = 0.f;
                float nearest = 1000.f;
                float furthest = 0.f;
                for (int step = -10; step <= 10; ++step)
                {
                    const float advantage = static_cast<float>(step) / 10.f;
                    const HeldBlade a = hold(own, first, lockPoseProgress(own, other, false, advantage));
                    const HeldBlade still = hold(other, second, lockPoseProgress(other, own, true, -advantage));
                    const float apart = crossingShift(
                        a.mBlade, opposite(still, 0.f).mBlade, osg::Vec3f(0, 1, 0), 62.f, 150.f);
                    const HeldBlade b = opposite(still, apart);
                    const osg::Vec3f at = meetingPoint(a, b);
                    worstUnturned = std::max(worstUnturned, segmentDistance(a.mBlade, b.mBlade));
                    worst = std::max(worst, segmentDistance(turned(a, at, wrist), turned(b, at, wrist)));
                    nearest = std::min(nearest, apart);
                    furthest = std::max(furthest, apart);
                }
                if (print)
                    std::cout << first << " / " << second << ": " << nearest << " to " << furthest
                              << " apart, gap up to " << worstUnturned << ", " << worst << " after the wrists\n";
                EXPECT_LT(worst, 2.f) << first << " / " << second;
            }
    }

    TEST_F(JediwindRetailRetarget, handsReachWhereJediAcademyHandsAre)
    {
        const Skeleton source = skeletonFromGla(*sGla);
        const Skeleton target = loadNifSkeleton("meshes/base_anim.nif");
        const Retargeter retargeter(loadProfile("humanoid"), source, target);
        osg::Quat basis;
        basis.makeRotate(osg::PI, osg::Vec3d(0, 0, 1));
        const bool print = std::getenv("JEDIWIND_DEBUG_RETARGET") != nullptr;

        const auto at = [](std::span<const Matrix3x4> model, const Skeleton& skeleton, const char* name) {
            return osg::Vec3f(model[*skeleton.find(name)].translation());
        };
        const auto armLength = [&](std::span<const Matrix3x4> model, const Skeleton& s, const char* upper,
                                   const char* fore, const char* hand) {
            return (at(model, s, fore) - at(model, s, upper)).length() + (at(model, s, hand) - at(model, s, fore)).length();
        };
        const float sourceArm = armLength(source.mBindModel, source, "rhumerus", "rradius", "rhand");
        const float targetArm = armLength(target.mBindModel, target, "Bip01 R UpperArm", "Bip01 R Forearm", "Bip01 R Hand");
        const auto proportions = [&](std::span<const Matrix3x4> m, const Skeleton& s, const char* lShoulder,
                                     const char* rShoulder, const char* neck, const char* pelvis, float arm) {
            return std::pair{ (at(m, s, lShoulder) - at(m, s, rShoulder)).length() / arm,
                (at(m, s, neck) - at(m, s, pelvis)).length() / arm };
        };
        const auto [sourceShoulders, sourceTorso]
            = proportions(source.mBindModel, source, "lhumerus", "rhumerus", "cervical", "pelvis", sourceArm);
        const auto [targetShoulders, targetTorso] = proportions(
            target.mBindModel, target, "Bip01 L UpperArm", "Bip01 R UpperArm", "Bip01 Neck", "Bip01 Pelvis", targetArm);
        if (print)
            std::cout << "arm " << sourceArm << " / " << targetArm << "; shoulders " << sourceShoulders << " / "
                      << targetShoulders << " arm lengths; neck above pelvis " << sourceTorso << " / " << targetTorso
                      << " arm lengths (source / target)\n";

        const std::vector<Chain> chains = { { "rclavical", "rhumerus", "Bip01 R Clavicle", "Bip01 R UpperArm" },
            { "lclavical", "lhumerus", "Bip01 L Clavicle", "Bip01 L UpperArm" },
            { "thoracic", "cervical", "Bip01 Spine2", "Bip01 Neck" },
            { "cervical", "cranium", "Bip01 Neck", "Bip01 Head" } };

        GlaSampler sampler;
        double worstHand = 0;
        double worstFromNeck = 0;
        double worstShoulders = 0;
        double sumNeck = 0, sumShoulders = 0, sumHand = 0;
        long samples = 0;
        std::string worstShouldersAt, worstNeckAt;
        std::vector<std::pair<double, std::string>> bySequence;
        const char* debug = std::getenv("JEDIWIND_DEBUG_RETARGET");
        const bool printFrames = debug != nullptr && std::string_view(debug) == "frames";
        for (const Ghoul2::AnimationSequence& entry : sConfig->getSequences())
        {
            // Every two-handed (BOTH_) sequence: saber moves, stances, acrobatics, reactions.
            if (!entry.mName.starts_with("BOTH_") || entry.mFrameCount <= 0)
                continue;
            const auto* sequence = &entry;
            const std::string& name = entry.mName;
            double worstHere = 0;
            for (int frame = 0; frame < sequence->mFrameCount; ++frame)
            {
                const auto sourceModel = sampler.sample(*sGla, Ghoul2::sampleSequence(*sequence, frame));
                Pose pose{ target.mBindLocal };
                retargeter.apply(sourceModel, pose);
                std::vector<Matrix3x4> model(target.mNames.size());
                for (int b : target.topologicalOrder())
                    model[b] = target.mParents[b] < 0 ? pose.mLocal[b] : model[target.mParents[b]] * pose.mLocal[b];

                std::ostringstream line;
                line << name << " " << frame << ":";
                for (const Chain& c : chains)
                {
                    const osg::Vec3f s = basis * (at(sourceModel, source, c.mSourceChild) - at(sourceModel, source, c.mSourceJoint));
                    const osg::Vec3f t = at(model, target, c.mTargetChild) - at(model, target, c.mTargetJoint);
                    line << " " << c.mTargetJoint << " " << std::lround(angleDegrees(s, t));
                }
                for (const auto& [sourceHand, targetHand] :
                    { std::pair{ "rhand", "Bip01 R Hand" }, std::pair{ "lhand", "Bip01 L Hand" } })
                {
                    // From between the shoulders: where the arms hang from.
                    const osg::Vec3f sourceShouldersAt
                        = (at(sourceModel, source, "rhumerus") + at(sourceModel, source, "lhumerus")) * 0.5f;
                    const osg::Vec3f targetShouldersAt
                        = (at(model, target, "Bip01 R UpperArm") + at(model, target, "Bip01 L UpperArm")) * 0.5f;
                    const osg::Vec3f s = basis * (at(sourceModel, source, sourceHand) - sourceShouldersAt) / sourceArm;
                    const osg::Vec3f t = (at(model, target, targetHand) - targetShouldersAt) / targetArm;
                    // From the neck: the hands against the head and the torso, as the eye sees them.
                    const osg::Vec3f sn
                        = basis * (at(sourceModel, source, sourceHand) - at(sourceModel, source, "cervical")) / sourceArm;
                    const osg::Vec3f tn = (at(model, target, targetHand) - at(model, target, "Bip01 Neck")) / targetArm;
                    if ((sn - tn).length() > worstFromNeck)
                        worstNeckAt = name + " " + std::to_string(frame);
                    worstFromNeck = std::max(worstFromNeck, static_cast<double>((sn - tn).length()));
                    sumNeck += (sn - tn).length();
                    ++samples;
                    if (std::string_view(sourceHand) == "rhand")
                    {
                        const osg::Vec3f sh = basis * (at(sourceModel, source, "cranium") - sourceShouldersAt) / sourceArm;
                        const osg::Vec3f th = (at(model, target, "Bip01 Head") - targetShouldersAt) / targetArm;
                        if (std::abs(sh.z() - th.z()) > worstShoulders)
                            worstShouldersAt = name + " " + std::to_string(frame);
                        worstShoulders = std::max(worstShoulders, static_cast<double>(std::abs(sh.z() - th.z())));
                        sumShoulders += std::abs(sh.z() - th.z());
                        line << " | head src(" << std::lround(sh.x() * 100) << "," << std::lround(sh.y() * 100) << ","
                             << std::lround(sh.z() * 100) << ") tgt(" << std::lround(th.x() * 100) << ","
                             << std::lround(th.y() * 100) << "," << std::lround(th.z() * 100) << ")";
                    }
                    const double error = (s - t).length();
                    sumHand += error;
                    worstHand = std::max(worstHand, error);
                    worstHere = std::max(worstHere, error);
                    line << " | " << targetHand << " src(" << std::lround(s.x() * 100) << "," << std::lround(s.y() * 100)
                         << "," << std::lround(s.z() * 100) << ") tgt(" << std::lround(t.x() * 100) << ","
                         << std::lround(t.y() * 100) << "," << std::lround(t.z() * 100) << ") err "
                         << std::lround(error * 100);
                }
                if (printFrames)
                    std::cout << line.str() << "\n";
            }
            bySequence.emplace_back(worstHere, name);
        }
        std::sort(bySequence.rbegin(), bySequence.rend());
        if (print)
            for (std::size_t i = 0; i < std::min<std::size_t>(25, bySequence.size()); ++i)
                std::cout << bySequence[i].second << " worst " << bySequence[i].first << "\n";
        RecordProperty("worst hand error (arm lengths)", std::to_string(worstHand));
        if (print)
            std::cout << "worst: hands from the shoulders " << worstHand << ", from the neck " << worstFromNeck
                      << ", head height above the shoulders " << worstShoulders << " arm lengths\n"
                      << "mean: hands from the shoulders " << sumHand / samples << ", from the neck " << sumNeck / samples
                      << ", head height " << 2 * sumShoulders / samples << "; worst neck at " << worstNeckAt
                      << ", worst head at " << worstShouldersAt << "\n";
        // Measured 2026-12-08: hands 0.16 at worst from the shoulders (staff transitions).
        // See retargeting.md.
        EXPECT_LT(worstHand, 0.2);
        // Aimed collarbones (level, like Jedi Academy's) lifted Morrowind shoulders: the head
        // sat 0.09 arm lengths lower against them on average, the hands 0.14 off from the neck.
        // Keeping the Morrowind slope (orient): 0.02 and 0.08; the worst single frames are
        // acrobatics (0.16 and 0.26).
        EXPECT_LT(sumNeck / samples, 0.1);
        EXPECT_LT(2 * sumShoulders / samples, 0.04);
        EXPECT_LT(worstFromNeck, 0.3);
        EXPECT_LT(worstShoulders, 0.2);
    }
}
