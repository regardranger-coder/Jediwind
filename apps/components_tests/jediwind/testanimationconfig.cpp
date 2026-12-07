#include <components/jediwind/ghoul2/animationconfig.hpp>
#include <components/jediwind/ghoul2/playback.hpp>

#include <gtest/gtest.h>

namespace
{
    using namespace Jediwind::Ghoul2;

    constexpr std::string_view sConfig = "// w:/game/base/models/players/_humanoid/animation.cfg\r\n"
                                         "//\r\n"
                                         "// Format:  enum, targetFrame, frameCount, loopFrame, frameSpeed\r\n"
                                         "BOTH_A1_BL_TR       \t18\t6\t-1\t30\r\n"
                                         "BOTH_B1_BL___       \t18\t1\t-1\t-10\r\n"
                                         "BOTH_STAND1 100 4 0 20 // trailing comment\r\n"
                                         "BOTH_REVERSE 200 5 -1 -10\r\n"
                                         "\r\n"
                                         "BROKEN_LINE 1 2\r\n"
                                         "NOT_NUMBERS a b c d\r\n"
                                         "BAD_LOOP 300 4 9 20\r\n";

    TEST(JediwindAnimationConfig, parsesRetailStyleLines)
    {
        const auto config = AnimationConfig::parse(sConfig);
        ASSERT_EQ(config.getSequences().size(), 5u);

        const AnimationSequence* attack = config.find("both_a1_bl_tr");
        ASSERT_NE(attack, nullptr);
        EXPECT_EQ(attack->mFirstFrame, 18);
        EXPECT_EQ(attack->mFrameCount, 6);
        EXPECT_FALSE(attack->loops());
        EXPECT_FALSE(attack->reversed());
        EXPECT_FLOAT_EQ(attack->durationSeconds(), 0.2f);

        const AnimationSequence* block = config.find("BOTH_B1_BL___");
        ASSERT_NE(block, nullptr);
        EXPECT_TRUE(block->reversed());
        EXPECT_FLOAT_EQ(block->framesPerSecond(), 10.f);

        EXPECT_TRUE(config.find("BOTH_STAND1")->loops());
        EXPECT_EQ(config.find("BAD_LOOP")->mLoopFrame, -1);
        EXPECT_EQ(config.find("BROKEN_LINE"), nullptr);
        EXPECT_EQ(config.getIssues().size(), 3u);
    }

    TEST(JediwindAnimationConfig, validatesAgainstLibraryLength)
    {
        const auto config = AnimationConfig::parse(sConfig);
        EXPECT_TRUE(config.validateAgainst(1000).empty());
        EXPECT_EQ(config.validateAgainst(200).size(), 2u); // BOTH_REVERSE and BAD_LOOP end past frame 200
    }

    TEST(JediwindPlayback, loopsWholeSequence)
    {
        const AnimationSequence stand{ "STAND", 100, 4, 0, 20 };
        auto s = sampleSequence(stand, 0.0);
        EXPECT_EQ(s.mFrameA, 100u);
        EXPECT_EQ(s.mFrameB, 101u);

        s = sampleSequence(stand, 3.5);
        EXPECT_EQ(s.mFrameA, 103u);
        EXPECT_EQ(s.mFrameB, 100u); // wraps to the loop frame
        EXPECT_FLOAT_EQ(s.mBlend, 0.5f);

        s = sampleSequence(stand, 9.25);
        EXPECT_EQ(s.mFrameA, 101u);
        EXPECT_FLOAT_EQ(s.mBlend, 0.25f);
    }

    TEST(JediwindPlayback, clampsNonLoopingSequence)
    {
        const AnimationSequence attack{ "ATTACK", 18, 6, -1, 30 };
        const auto s = sampleSequence(attack, 50.0);
        EXPECT_EQ(s.mFrameA, 23u);
        EXPECT_EQ(s.mFrameB, 23u);
        EXPECT_FLOAT_EQ(s.mBlend, 0.f);
    }

    TEST(JediwindPlayback, playsNegativeSpeedBackwards)
    {
        const AnimationSequence reverse{ "REVERSE", 200, 5, -1, -10 };
        auto s = sampleSequence(reverse, 0.0);
        EXPECT_EQ(s.mFrameA, 204u);
        EXPECT_EQ(s.mFrameB, 203u);
        s = sampleSequence(reverse, 4.0);
        EXPECT_EQ(s.mFrameA, 200u);
    }

    TEST(JediwindPlayback, independentPlayersShareImmutableSequences)
    {
        const AnimationSequence walk{ "WALK", 0, 26, 0, 20 };
        const AnimationSequence attack{ "ATTACK", 30, 6, -1, 30 };
        SequencePlayer a(walk);
        SequencePlayer b(walk, 2.f);
        SequencePlayer c(attack);

        a.advance(0.5f); // 10 frames
        b.advance(0.5f); // 20 frames
        c.advance(1.0f); // clamps at the last frame
        EXPECT_DOUBLE_EQ(a.getPosition(), 10.0);
        EXPECT_DOUBLE_EQ(b.getPosition(), 20.0);
        EXPECT_TRUE(c.isFinished());
        EXPECT_FALSE(a.isFinished());

        b.advance(0.5f); // 40 frames -> wraps to 14
        EXPECT_NEAR(b.getPosition(), 14.0, 1e-9);
        EXPECT_EQ(a.current().mFrameA, 10u);
    }
}
