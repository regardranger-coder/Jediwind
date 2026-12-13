// Retail validation. These tests read the user's own Jedi Academy installation
// and are skipped unless JEDIWIND_JA_BASE names its "GameData/base" directory
// (or the installation root). No retail data is stored in the repository.

#include "fixtures.hpp"

#include <components/jediwind/combat/saberchain.hpp>
#include <components/jediwind/combat/saberlock.hpp>
#include <components/jediwind/combat/specialmove.hpp>
#include <components/jediwind/combat/acrobatics.hpp>
#include <components/jediwind/combat/force.hpp>
#include <components/jediwind/combat/locomotion.hpp>
#include <components/jediwind/combat/saberstyle.hpp>
#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/glafile.hpp>
#include <components/jediwind/ghoul2/glmfile.hpp>
#include <components/jediwind/ghoul2/glmheader.hpp>
#include <components/jediwind/ghoul2/playback.hpp>
#include <components/jediwind/effects/effectloader.hpp>
#include <components/jediwind/installation.hpp>
#include <components/jediwind/saber/blastermodel.hpp>
#include <components/jediwind/weapons/viewweapon.hpp>
#include <components/jediwind/weapons/weapondata.hpp>
#include <components/jediwind/weapons/md3file.hpp>
#include <components/jediwind/saber/saberdefinition.hpp>
#include <components/jediwind/saber/saberloader.hpp>
#include <components/jediwind/saber/sabermodel.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/misc/strings/algorithm.hpp>
#include <components/vfs/manager.hpp>
#include <components/vfs/recursivedirectoryiterator.hpp>

#include <osg/NodeVisitor>
#include <osg/Texture2D>

#include <gtest/gtest.h>

#include <algorithm>
#include <iterator>

namespace
{
    using namespace Jediwind::Ghoul2;

    std::vector<char> readFile(const VFS::Manager& vfs, std::string_view path)
    {
        auto stream = vfs.get(VFS::Path::Normalized(path));
        return std::vector<char>(std::istreambuf_iterator<char>(*stream), {});
    }

    class JediwindRetail : public ::testing::Test
    {
    protected:
        static void SetUpTestSuite()
        {
            const auto configured = JediwindTest::retailBaseDirectory();
            const auto base = Jediwind::resolveBaseDirectory(configured);
            if (!base)
                return;
            sVfs = std::make_unique<VFS::Manager>();
            Jediwind::registerJediAcademyArchives(*sVfs, *base);
            sVfs->buildIndex();
            const auto bytes = readFile(*sVfs, sHumanoidGla);
            sHumanoid = GlaFile::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), std::string(sHumanoidGla));
        }

        static void TearDownTestSuite()
        {
            sHumanoid.reset();
            sVfs.reset();
        }

        void SetUp() override
        {
            if (!sVfs)
                GTEST_SKIP() << "JEDIWIND_JA_BASE is not set to a Jedi Academy installation";
        }

        static constexpr std::string_view sHumanoidGla = "jediacademy/models/players/_humanoid/_humanoid.gla";
        static inline std::unique_ptr<VFS::Manager> sVfs;
        static inline std::shared_ptr<const GlaFile> sHumanoid;
    };

    TEST_F(JediwindRetail, humanoidSkeletonDecodes)
    {
        EXPECT_EQ(sHumanoid->getBoneCount(), 53u);
        EXPECT_EQ(sHumanoid->getFrameCount(), 21376u);
        EXPECT_EQ(sHumanoid->getStats().mPoolEntries, 599570u);
        EXPECT_LT(sHumanoid->getStats().mMaxBasePoseInverseError, 1e-4);
        EXPECT_LT(sHumanoid->getStats().mMaxQuaternionNormError, 5e-3);
        for (const char* bone : { "model_root", "pelvis", "Motion", "lower_lumbar", "thoracic", "cranium", "rhumerus",
                 "rradius", "rhand", "rhang_tag_bone", "lhang_tag_bone", "lfemurYZ", "ltibia", "ltalus" })
            EXPECT_TRUE(sHumanoid->findBone(bone)) << bone;
    }

    TEST_F(JediwindRetail, animationConfigMatchesLibrary)
    {
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        EXPECT_EQ(config.getSequences().size(), 1417u); // as stated in the file's header comment
        EXPECT_TRUE(config.getIssues().empty());
        EXPECT_TRUE(config.validateAgainst(sHumanoid->getFrameCount()).empty());
        for (const char* name : { "BOTH_STAND1", "BOTH_WALK1", "BOTH_RUN1", "BOTH_SABERFAST_STANCE",
                 "BOTH_A1_T__B_", "BOTH_ROLL_F", "BOTH_FORCEJUMP1" })
            EXPECT_NE(config.find(name), nullptr) << name;
        std::size_t reversed = 0;
        for (const auto& s : config.getSequences())
            reversed += s.reversed();
        EXPECT_EQ(reversed, 141u);
    }

    TEST_F(JediwindRetail, everyMovementSequenceHasPlayableFrames)
    {
        using namespace Jediwind::Combat;
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        for (auto style : { SaberStyle::None, SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            for (auto gait : { Gait::Stand, Gait::Turn, Gait::Walk, Gait::Run, Gait::Sneak, Gait::Swim, Gait::Fall })
                for (auto dir : { Direction::Up, Direction::Forward, Direction::Back, Direction::Left, Direction::Right })
                {
                    const auto name = locomotionSequence(gait, dir, style);
                    const auto* seq = config.find(name);
                    ASSERT_NE(seq, nullptr) << name;
                    EXPECT_GT(seq->mFrameCount, 0) << name;
                    EXPECT_GT(seq->framesPerSecond(), 0.f) << name;
                }
    }

    // Every sequence the melee-as-saber mapping can ask for exists in the retail file.
    TEST_F(JediwindRetail, saberStyleSequencesExist)
    {
        using namespace Jediwind::Combat;
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
        {
            EXPECT_NE(config.find(stanceSequence(style)), nullptr) << stanceSequence(style);
            for (SwingKind kind : { SwingKind::Chop, SwingKind::Thrust, SwingKind::Slash })
                for (unsigned slash : { 0u, 1u })
                {
                    const std::string name = swingSequence(style, kind, slash);
                    EXPECT_NE(config.find(name), nullptr) << name;
                }
        }
    }

    // Every start, attack and return the combo chain can ask for exists, and
    // every chain from any swing into any other finds a transition (or needs
    // none): no chained swing falls back to a start from the ready pose.
    TEST_F(JediwindRetail, saberChainSequencesExist)
    {
        using namespace Jediwind::Combat;
        using Q = Quadrant;
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        const auto exists = [&](std::string_view name) { return config.find(name) != nullptr; };
        const Swing swings[] = { { Q::Top, Q::Bottom }, { Q::TopLeft, Q::BottomRight }, { Q::TopRight, Q::BottomLeft },
            { Q::BottomLeft, Q::TopRight }, { Q::BottomRight, Q::TopLeft }, { Q::Left, Q::Right },
            { Q::Right, Q::Left } };
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
        {
            for (const Swing& swing : swings)
            {
                EXPECT_TRUE(exists(attackSequence(style, swing))) << attackSequence(style, swing);
                EXPECT_TRUE(exists(startSequence(style, swing.mFrom))) << startSequence(style, swing.mFrom);
                EXPECT_TRUE(exists(returnSequence(style, swing.mTo))) << returnSequence(style, swing.mTo);
            }
            for (const Swing& first : swings)
                for (const Swing& second : swings)
                {
                    // As the chain goes from one to the other, straight on and after a return.
                    for (Q from : { first.mTo, Q::Right })
                    {
                        if (from == second.mFrom)
                            continue;
                        if (from == Q::Bottom)
                            from = second.mFrom == Q::BottomRight ? Q::BottomLeft : Q::BottomRight;
                        EXPECT_TRUE(exists(transitionSequence(style, from, second.mFrom)))
                            << transitionSequence(style, from, second.mFrom);
                    }
                }
        }
    }

    // Every bounce a parried swing can ask for and every guard pose a parry
    // can ask for exists, for all four styles.
    TEST_F(JediwindRetail, saberParrySequencesExist)
    {
        using namespace Jediwind::Combat;
        using Q = Quadrant;
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        const Q starts[] = { Q::Top, Q::TopLeft, Q::TopRight, Q::BottomLeft, Q::BottomRight, Q::Left, Q::Right };
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            for (Q from : starts)
            {
                EXPECT_NE(config.find(bounceSequence(style, from)), nullptr) << bounceSequence(style, from);
                const std::string guard = parrySequence(style, parryQuadrant(from));
                EXPECT_NE(config.find(guard), nullptr) << guard;
            }
    }

    // Every saber lock pose and break the controller can ask for exists.
    TEST_F(JediwindRetail, saberLockSequencesExist)
    {
        using namespace Jediwind::Combat;
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        const SaberStyle styles[] = { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual };
        for (SaberStyle own : styles)
            for (SaberStyle other : styles)
                for (LockKind kind : { LockKind::Top, LockKind::Circle })
                {
                    for (bool second : { false, true })
                        EXPECT_NE(config.find(lockSequence(own, other, kind, second)), nullptr)
                            << lockSequence(own, other, kind, second);
                    for (bool won : { false, true })
                        EXPECT_NE(config.find(lockBreakSequence(own, other, kind, won)), nullptr)
                            << lockBreakSequence(own, other, kind, won);
                }
    }

    // Every special move sequence the controller can ask for exists.
    TEST_F(JediwindRetail, specialMoveSequencesExist)
    {
        using namespace Jediwind::Combat;
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        std::size_t found = 0;
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            for (SpecialMove move :
                { SpecialMove::Lunge, SpecialMove::Twirl, SpecialMove::BackAttack, SpecialMove::Kata,
                    SpecialMove::StabDown, SpecialMove::RollStab })
            {
                const std::string sequence = specialSequence(style, move);
                if (sequence.empty())
                    continue;
                EXPECT_NE(config.find(sequence), nullptr) << sequence;
                ++found;
            }
        EXPECT_EQ(found, 25u); // the single blades lunge; two sabers and the staff twirl
    }

    TEST_F(JediwindRetail, acrobaticsSequencesExist)
    {
        using namespace Jediwind::Combat;
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        std::vector<std::string> names;
        for (Direction direction :
            { Direction::Up, Direction::Forward, Direction::Back, Direction::Left, Direction::Right })
            for (bool flip : { false, true })
            {
                const JumpSequences jump = jumpSequences(direction, flip);
                names.insert(names.end(), { jump.mStart, jump.mInAir, jump.mLand });
            }
        for (Direction direction : { Direction::Forward, Direction::Back, Direction::Left, Direction::Right })
            for (bool inAir : { false, true })
                names.push_back(kickSequence(direction, inAir));
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            names.push_back(jumpAttackSequence(style));
        for (Direction direction : { Direction::Forward, Direction::Back, Direction::Left, Direction::Right })
        {
            names.push_back(rollSequence(direction, 0.f));
            names.push_back(rollSequence(direction, 100.f));
            names.push_back(hopSequence(direction));
            for (const char* knockdown : { "BOTH_KNOCKDOWN2", "BOTH_KNOCKDOWN3" })
                names.push_back(getUpRollSequence(knockdown, direction));
        }
        for (Direction direction : { Direction::Left, Direction::Right })
        {
            names.push_back(aerialSequence(direction));
            names.push_back(butterflySequence(direction));
        }
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            for (int x = -1; x <= 1; ++x)
                for (int y = -1; y <= 1; ++y)
                    if (const std::string air = airAttackSequence(style, x, y); !air.empty())
                        names.push_back(air);
        for (WallMove move : { WallMove::RunLeft, WallMove::RunRight, WallMove::FlipBack, WallMove::FlipOffLeft,
                 WallMove::FlipOffRight, WallMove::FlipAsideLeft, WallMove::FlipAsideRight, WallMove::RunUp,
                 WallMove::RunUpFlip, WallMove::RunUpOver, WallMove::GrabAhead, WallMove::GrabBack, WallMove::GrabLeft,
                 WallMove::GrabRight, WallMove::LongJump })
            names.push_back(wallMoveSequence(move));
        names.emplace_back(sLongJumpAttackSequence);
        names.emplace_back(sLongJumpLandSequence);
        for (const char* knockdown : { "BOTH_KNOCKDOWN4", "BOTH_KNOCKDOWN5" })
            for (unsigned variant = 0; variant < 6; ++variant)
                names.push_back(springUpSequence(knockdown, variant));
        for (KickKind kind : { KickKind::HiltBash, KickKind::Split, KickKind::FrontBack, KickKind::Spin })
            names.push_back(kickKindSequence(kind));
        names.push_back(specialSequence(SaberStyle::Dual, SpecialMove::Twirl));
        names.push_back(specialSequence(SaberStyle::Staff, SpecialMove::Twirl));
        for (bool crouched : { false, true })
            for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
                names.push_back(specialSequence(style, SpecialMove::BackAttack, crouched));
        names.push_back(specialSequence(SaberStyle::Dual, SpecialMove::StrikeSides));
        names.push_back(specialSequence(SaberStyle::Dual, SpecialMove::StrikeFrontBack));
        names.push_back(specialSequence(SaberStyle::Fast, SpecialMove::PullAttack));
        names.push_back(specialSequence(SaberStyle::Strong, SpecialMove::PullAttack));
        // Knock-aways for every guard a parry takes, and the staggers for every swing start.
        for (SaberStyle style : { SaberStyle::Fast, SaberStyle::Medium, SaberStyle::Strong, SaberStyle::Staff, SaberStyle::Dual })
            for (Quadrant from : { Quadrant::Top, Quadrant::TopRight, Quadrant::Right, Quadrant::BottomRight,
                     Quadrant::Bottom, Quadrant::BottomLeft, Quadrant::Left, Quadrant::TopLeft })
            {
                names.push_back(knockAwaySequence(style, parryQuadrant(from)));
                names.push_back(brokenParrySequence(style, from));
            }
        for (const std::string& name : names)
        {
            ASSERT_FALSE(name.empty());
            EXPECT_NE(config.find(name), nullptr) << name;
        }
    }

    TEST_F(JediwindRetail, forcePowerSequencesExist)
    {
        using namespace Jediwind::Combat;
        const auto text = readFile(*sVfs, "jediacademy/models/players/_humanoid/animation.cfg");
        const auto config = AnimationConfig::parse(std::string_view(text.data(), text.size()));
        std::vector<std::string> names{ std::string(sSaberCatchSequence), std::string(sResistPushSequence),
            std::string(sGrippedSequence) };
        for (ForcePower power : allForcePowers())
            for (int level = 1; level <= 3; ++level)
            {
                const std::string start = forcePowerSequence(power, Direction::Up, level);
                if (!start.empty())
                    names.push_back(start);
                const ForceChannelSequences channel = forceChannelSequences(power, level);
                if (!channel.mHold.empty())
                    names.insert(names.end(), { channel.mStart, channel.mHold, channel.mRelease });
            }
        for (Direction direction :
            { Direction::Up, Direction::Forward, Direction::Back, Direction::Left, Direction::Right })
        {
            const JumpSequences jump = forceJumpSequences(direction);
            names.insert(names.end(), { jump.mStart, jump.mInAir, jump.mLand });
            EXPECT_EQ(forcePowerSequence(ForcePower::Jump, direction), jump.mStart);
        }
        for (const std::string& name : names)
        {
            ASSERT_FALSE(name.empty());
            EXPECT_NE(config.find(name), nullptr) << name;
        }
        std::vector<std::string> sounds{ std::string(sNoForceSound), std::string(sDrainedSound),
            std::string(sAbsorbHitSound), std::string(sSaberSpinSound) };
        for (int variant = 0; variant < 3; ++variant)
            sounds.push_back(lightningHitSound(variant));
        for (ForcePower power : allForcePowers())
            sounds.push_back(forcePowerSound(power));
        for (const std::string& sound : sounds)
            EXPECT_FALSE(Jediwind::Saber::findJediAcademyFile(*sVfs, sound, { ".wav", ".mp3" }).empty()) << sound;
    }

    // Jedi Academy's guns: each one's block in weapons.dat, its model in a hand (with the muzzle
    // its bolts start at), its first-person model with the tags that place it, its barrels, and
    // every sound and effect of both ways of firing.
    TEST_F(JediwindRetail, everyGunIsInTheInstall)
    {
        using namespace Jediwind::Saber;
        using namespace Jediwind::Weapons;
        const auto text = readFile(*sVfs, findJediAcademyFile(*sVfs, sWeaponDataPath, {}));
        std::vector<WeaponDataIssue> issues;
        const std::vector<WeaponBlock> blocks = parseWeaponData(std::string_view(text.data(), text.size()), &issues);
        EXPECT_TRUE(issues.empty()) << (issues.empty() ? "" : issues.front().mMessage);
        const auto hasSound = [&](std::string_view sound) {
            return !findJediAcademyFile(*sVfs, sound, { ".wav", ".mp3" }).empty();
        };
        const auto hasFile = [&](std::string_view path) { return !findJediAcademyFile(*sVfs, path, {}).empty(); };
        const auto md3 = [&](const std::string& path) {
            const auto bytes = readFile(*sVfs, findJediAcademyFile(*sVfs, path, {}));
            return Md3File::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), path);
        };
        for (const GunSpec& spec : gunSpecs())
        {
            SCOPED_TRACE(std::string(spec.mName));
            const WeaponBlock* block = findWeaponBlock(blocks, spec.mWeaponType);
            ASSERT_NE(block, nullptr);
            EXPECT_GT(block->fireTime(false).value_or(0.f), 0.f);
            const GunData& data = installedGun(spec.mGun, *sVfs);
            EXPECT_FLOAT_EQ(data.mSpec.mPrimary.mFireTime, block->fireTime(false).value_or(0.f));

            // In a hand: Ghoul2, with the muzzle.
            const std::vector<std::string_view> sources = blasterGunSources(spec.mGun);
            ASSERT_FALSE(sources.empty());
            bool found = false;
            for (std::string_view source : sources)
            {
                const std::string path = findJediAcademyFile(*sVfs, source, {});
                if (path.empty())
                    continue;
                found = true;
                const auto bytes = readFile(*sVfs, path);
                const GlmFile glm = GlmFile::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), path);
                EXPECT_GE(glm.findSurface("*flash"), 0) << source;
                break;
            }
            EXPECT_TRUE(found);

            // In view: the model, the hand that places it, its barrels.
            ASSERT_TRUE(hasFile(data.mViewModel)) << data.mViewModel;
            const Md3File view = md3(data.mViewModel);
            EXPECT_FALSE(view.surfaces().empty());
            EXPECT_NE(view.findTag("tag_flash", 0), nullptr);
            const std::string hand = viewHandPath(data.mViewModel);
            if (hasFile(hand))
                EXPECT_NE(md3(hand).findTag("tag_weapon", 0), nullptr) << hand;
            for (int i = 0; i < data.mBarrels; ++i)
                EXPECT_TRUE(hasFile(viewBarrelPath(data.mViewModel, i))) << viewBarrelPath(data.mViewModel, i);

            if (!data.mSelectSound.empty())
                EXPECT_TRUE(hasSound(data.mSelectSound)) << data.mSelectSound;
            for (bool alt : { false, true })
            {
                const FireMode& mode = data.mode(alt);
                EXPECT_TRUE(hasSound(mode.mFireSound)) << mode.mFireSound;
                if (!mode.mHitSound.empty())
                    EXPECT_TRUE(hasSound(mode.mHitSound)) << mode.mHitSound;
                if (!data.muzzleEffect(alt).empty())
                    EXPECT_TRUE(hasFile(data.muzzleEffect(alt))) << data.muzzleEffect(alt);
                EXPECT_TRUE(hasFile(mode.mWallEffect)) << mode.mWallEffect;
                if (!mode.mFleshEffect.empty())
                    EXPECT_TRUE(hasFile(mode.mFleshEffect)) << mode.mFleshEffect;
            }
        }
        EXPECT_TRUE(hasSound(sEmptySound));
        for (std::string_view charge : { "sound/weapons/bryar/altcharge", "sound/weapons/bowcaster/altcharge",
                 "sound/weapons/disruptor/altcharge", "sound/weapons/demp2/altcharge" })
            EXPECT_TRUE(hasSound(charge)) << charge;
    }

    // Blasters: the guns, with the muzzle tag their bolts start at, and every sound and effect.
    TEST_F(JediwindRetail, blasterGunsSoundsAndEffectsExist)
    {
        using namespace Jediwind::Saber;
        for (BlasterModelKind kind : { BlasterModelKind::Pistol, BlasterModelKind::Rifle })
        {
            for (std::string_view source : blasterGunSources(kind))
            {
                const std::string path = findJediAcademyFile(*sVfs, source, {});
                ASSERT_FALSE(path.empty()) << source;
                const auto bytes = readFile(*sVfs, path);
                const GlmFile glm = GlmFile::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), path);
                EXPECT_GE(glm.findSurface("*flash"), 0) << source;
            }
            EXPECT_FALSE(findJediAcademyFile(*sVfs, blasterFireSound(kind), { ".wav", ".mp3" }).empty());
        }
        EXPECT_FALSE(findJediAcademyFile(*sVfs, sBlasterHitWallSound, { ".wav", ".mp3" }).empty());
        for (int i = 1; i <= sBlasterReflectSoundCount; ++i)
            EXPECT_FALSE(findJediAcademyFile(
                             *sVfs, std::string(sBlasterReflectSound) + std::to_string(i), { ".wav", ".mp3" })
                             .empty())
                << i;
        for (std::string_view effect : { sBlasterMuzzleEffect, sBlasterWallEffect, sBlasterFleshEffect, sBlasterDeflectEffect })
            EXPECT_FALSE(findJediAcademyFile(*sVfs, effect, {}).empty()) << effect;
        // The saber's sound on something solid cut out of the air.
        for (int i = 1; i <= 3; ++i)
            EXPECT_FALSE(findJediAcademyFile(
                             *sVfs, "sound/weapons/saber/saberhitwall" + std::to_string(i), { ".wav", ".mp3" })
                             .empty());
    }

    // The decisive check for the transform convention: rigid limb segments
    // must keep their length in every frame if (and only if) the decoded
    // transform is applied as  model = C * BasePose.
    TEST_F(JediwindRetail, rigidSegmentsKeepTheirLengthOverAllFrames)
    {
        const auto& bones = sHumanoid->getBones();
        std::vector<std::pair<int, int>> segments;
        for (const char* child : { "upper_lumbar", "thoracic", "cervical", "cranium", "ltibia", "ltalus", "rtibia",
                 "rtalus", "lfemurX", "rfemurX" })
        {
            const int c = *sHumanoid->findBone(child);
            segments.emplace_back(bones[c].mParent, c);
        }

        std::vector<BoneTransform> skin(bones.size());
        std::vector<Matrix3x4> model(bones.size());
        std::vector<double> errors;
        for (std::size_t frame = 0; frame < sHumanoid->getFrameCount(); ++frame)
        {
            sHumanoid->sampleSkin(frame, frame, 0.f, skin);
            sHumanoid->toModelSpace(skin, model);
            for (const auto& [p, c] : segments)
            {
                const float bind = (bones[c].mBasePose.translation() - bones[p].mBasePose.translation()).length();
                const float now = (model[c].translation() - model[p].translation()).length();
                errors.push_back(std::abs(now - bind));
            }
        }
        std::sort(errors.begin(), errors.end());
        const double median = errors[errors.size() / 2];
        const double p99 = errors[errors.size() * 99 / 100];
        const double worst = errors.back();
        RecordProperty("median", std::to_string(median));
        RecordProperty("p99", std::to_string(p99));
        RecordProperty("max", std::to_string(worst));
        // Segment lengths are 5-14 units; wrong conventions give errors of 6-30 units.
        EXPECT_LT(median, 0.05);
        EXPECT_LT(p99, 0.25);
        EXPECT_LT(worst, 3.0);
    }

    TEST_F(JediwindRetail, characterMeshesResolveSharedSkeletonsFromHeaders)
    {
        std::size_t characters = 0;
        std::size_t sharedHumanoid = 0;
        for (const auto& path : sVfs->getRecursiveDirectoryIterator("jediacademy/models/players/"))
        {
            if (!Misc::StringUtils::ciEndsWith(path.value(), "/model.glm"))
                continue;
            const auto bytes = readFile(*sVfs, path.value());
            const auto header = GlmHeader::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), path.value());
            const auto gla = resolveGlaReference(header.mAnimName, "jediacademy/");
            ASSERT_TRUE(gla) << path.value();
            EXPECT_TRUE(sVfs->exists(VFS::Path::Normalized(*gla))) << path.value() << " -> " << *gla;
            ++characters;
            if (*gla == sHumanoidGla)
            {
                ++sharedHumanoid;
                EXPECT_EQ(header.mBoneCount, 53) << path.value();
            }
        }
        EXPECT_GT(characters, 50u);
        EXPECT_GT(sharedHumanoid, characters / 2); // most meshes live elsewhere than the GLA they use
    }

    // Every retail saber definition parses, and each one with a hilt loads end
    // to end the way the engine loads a lightsaber item: hilt, textures from
    // the install, one hidden blade per blade the definition asks for, and
    // sounds that resolve (retail names .wav files that ship as .mp3).
    TEST_F(JediwindRetail, everySaberDefinitionLoads)
    {
        using namespace Jediwind::Saber;
        Resource::ImageManager images(sVfs.get(), 0.0);
        std::size_t definitions = 0;
        std::size_t loaded = 0;
        std::size_t decodedTextures = 0;
        std::size_t placeholders = 0;
        std::size_t missingHilts = 0;
        std::size_t textures = 0;
        for (const auto& path : sVfs->getRecursiveDirectoryIterator("jediacademy/ext_data/sabers/"))
        {
            if (!Misc::StringUtils::ciEndsWith(path.value(), ".sab"))
                continue;
            const auto text = readFile(*sVfs, path.value());
            std::vector<SaberParseIssue> issues;
            const auto sabers = parseSaberDefinitions(std::string_view(text.data(), text.size()), &issues);
            for (const auto& issue : issues)
                ADD_FAILURE() << path.value() << ":" << issue.mLine << ": " << issue.mMessage;
            for (const SaberDefinition& saber : sabers)
            {
                ++definitions;
                // Retail quirks: "empty" is the no-weapon placeholder (length
                // 0, hilt noweap.glm); SABER_SITH_SWORD draws no blade by
                // design and its hilt has no *blade tag; "yoda" names a hilt
                // that the retail archives do not contain.
                if (saber.bladeLength(0) <= 0.f)
                {
                    ++placeholders;
                    continue;
                }
                if (findJediAcademyFile(*sVfs, saber.model(), {}).empty())
                {
                    std::cout << saber.mName << ": hilt " << saber.model() << " is not in the install\n";
                    ++missingHilts;
                    continue;
                }
                const int expectedBlades = saber.type() == "SABER_SITH_SWORD" ? 0 : saber.bladeCount();
                const std::string model = "meshes/jediwind/sabers/" + saber.mName + ".jwsaber";
                osg::ref_ptr<osg::Node> node;
                try
                {
                    node = loadSaberModel(model, *sVfs, images);
                }
                catch (const std::exception& e)
                {
                    ADD_FAILURE() << saber.mName << ": " << e.what();
                    continue;
                }
                ++loaded;
                const auto blades = findBlades(*node);
                EXPECT_EQ(static_cast<int>(blades.size()), expectedBlades) << saber.mName;
                for (const auto* blade : blades)
                    EXPECT_EQ(blade->getNodeMask(), 0u) << saber.mName;

                const SaberSounds sounds = findSaberSounds(*sVfs, saber);
                if (!saber.soundLoop().empty())
                    EXPECT_FALSE(sounds.mLoop.empty()) << saber.mName << " " << saber.soundLoop();
                if (!saber.soundOn().empty())
                    EXPECT_FALSE(sounds.mOn.empty()) << saber.mName << " " << saber.soundOn();

                struct TextureCounter : osg::NodeVisitor
                {
                    TextureCounter(const osg::Image* warning)
                        : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
                        , mWarning(warning)
                    {
                    }
                    void apply(osg::Drawable& drawable) override
                    {
                        const osg::StateSet* state = drawable.getStateSet();
                        if (!state)
                            return;
                        const auto* texture = dynamic_cast<const osg::Texture2D*>(
                            state->getTextureAttribute(0, osg::StateAttribute::TEXTURE));
                        if (!texture)
                            return;
                        ++mTextures;
                        if (texture->getImage() && texture->getImage() != mWarning)
                            ++mDecoded;
                    }
                    const osg::Image* mWarning;
                    std::size_t mTextures = 0;
                    std::size_t mDecoded = 0;
                } counter(images.getWarningImage());
                node->accept(counter);
                EXPECT_GT(counter.mTextures, 0u) << saber.mName;
                textures += counter.mTextures;
                decodedTextures += counter.mDecoded;
            }
        }
        std::cout << definitions << " saber definitions, " << loaded << " loaded, " << placeholders << " placeholder, "
                  << missingHilts << " with a missing hilt, " << textures << " hilt textures ("
                  << decodedTextures << " decoded here)\n";
        EXPECT_GE(loaded, 15u);
        EXPECT_LE(missingHilts, 1u);
    }

    // Full geometry decode of every retail mesh: every surface of every LOD
    // passes the structural checks, normals are unit length (apart from a few
    // exact zeros in character models), triangle indices
    // are in range (checked by the parser) and texture coordinates stay near
    // 0..1. Hilts additionally have a *blade1 tag along their long (z) axis.
    TEST_F(JediwindRetail, glmGeometryDecodesForAllHiltsAndCharacters)
    {
        using Jediwind::Ghoul2::GlmFile;
        std::size_t hilts = 0;
        std::size_t characters = 0;
        std::size_t vertices = 0;
        std::size_t zeroNormals = 0;
        for (const auto& path : sVfs->getRecursiveDirectoryIterator("jediacademy/models/"))
        {
            const std::string& name = path.value();
            if (!Misc::StringUtils::ciEndsWith(name, ".glm"))
                continue;
            const bool hilt = name.find("/weapons2/saber") != std::string::npos;
            const bool character = Misc::StringUtils::ciEndsWith(name, "/model.glm");
            if (!hilt && !character)
                continue;
            const auto bytes = readFile(*sVfs, name);
            const GlmFile glm = GlmFile::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), name);
            ASSERT_EQ(glm.getLods().size(), static_cast<std::size_t>(glm.getHeader().mLodCount)) << name;
            float worstNormal = 0.f;
            float worstTexCoord = 0.f;
            for (const auto& lod : glm.getLods())
                for (std::size_t s = 0; s < lod.mSurfaces.size(); ++s)
                {
                    if (glm.getSurfaceInfo()[s].mFlags != 0)
                        continue; // tags and other special surfaces carry no real normals
                    for (const auto& v : lod.mSurfaces[s].mVertices)
                    {
                        // A few retail character vertices store an exact zero
                        // normal (authoring leftovers at ordinary positions);
                        // every other normal must be unit length.
                        if (v.mNormal == osg::Vec3f())
                            ++zeroNormals;
                        else
                            worstNormal = std::max(worstNormal, std::abs(v.mNormal.length() - 1.f));
                        for (float c : { v.mTexCoord.x(), v.mTexCoord.y() })
                            worstTexCoord = std::max(worstTexCoord, std::max(-c, c - 1.f));
                        ++vertices;
                    }
                }
            EXPECT_LT(worstNormal, 0.01f) << name;
            EXPECT_LT(worstTexCoord, 2.f) << name; // tiling allowed, garbage not
            if (hilt)
            {
                ++hilts;
                const int blade = glm.findSurface("*blade1");
                ASSERT_GE(blade, 0) << name;
                const auto tag = glm.getTag(blade);
                EXPECT_NEAR(std::abs(tag.mAxis.z()), 1.f, 0.01f) << name;
            }
            else
                ++characters;
        }
        EXPECT_GE(hilts, 15u);
        EXPECT_GT(characters, 50u);
        EXPECT_GT(vertices, 100000u);
        EXPECT_LT(zeroNormals * 1000, vertices) << zeroNormals << " zero normals"; // under 0.1%
        std::cout << hilts << " hilts, " << characters << " character models, " << vertices << " vertices, "
                  << zeroNormals << " zero normals\n";
    }

    TEST_F(JediwindRetail, saberHiltsUseTheDefaultSkeletonSentinel)
    {
        std::size_t hilts = 0;
        for (const auto& path : sVfs->getRecursiveDirectoryIterator("jediacademy/models/weapons2/"))
        {
            if (!Misc::StringUtils::ciEndsWith(path.value(), ".glm")
                || path.value().find("/saber") == std::string_view::npos)
                continue;
            const auto bytes = readFile(*sVfs, path.value());
            const auto header = GlmHeader::parse(Jediwind::BinaryView(bytes.data(), bytes.size()), path.value());
            EXPECT_EQ(header.mAnimName, "*default") << path.value();
            EXPECT_FALSE(resolveGlaReference(header.mAnimName, "jediacademy/"));
            ++hilts;
        }
        EXPECT_GE(hilts, 15u);
    }

    TEST_F(JediwindRetail, saberClashEffectLoadsAndEveryEffectFileParses)
    {
        using namespace Jediwind::Effects;
        const std::optional<EffectFile> clash = loadEffectFile(*sVfs, sSaberClashEffect);
        ASSERT_TRUE(clash.has_value());
        std::size_t drawn = 0;
        for (const Primitive& primitive : clash->mPrimitives)
        {
            if (primitive.mType != PrimitiveType::Particle && primitive.mType != PrimitiveType::Tail)
                continue;
            ++drawn;
            for (const std::string& shader : primitive.mShaders)
                EXPECT_FALSE(Jediwind::Saber::findJediAcademyFile(*sVfs, shader, { ".jpg", ".tga", ".png" }).empty())
                    << shader;
        }
        EXPECT_GE(drawn, 2u);
        const std::string sound = pickSound(*clash, 0.f);
        ASSERT_FALSE(sound.empty());
        EXPECT_FALSE(findEffectSound(*sVfs, sound).empty()) << sound;

        // The reader never gives up on a file: every retail effect yields its blocks.
        std::size_t files = 0;
        std::size_t primitives = 0;
        for (const auto& path : sVfs->getRecursiveDirectoryIterator("jediacademy/effects/"))
        {
            if (!path.value().ends_with(".efx"))
                continue;
            const std::vector<char> bytes = readFile(*sVfs, path.value());
            primitives += parseEffectFile(std::string_view(bytes.data(), bytes.size())).mPrimitives.size();
            ++files;
        }
        EXPECT_GE(files, 100u);
        EXPECT_GE(primitives, files);
    }
}
