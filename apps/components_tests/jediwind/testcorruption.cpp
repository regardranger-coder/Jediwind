#include <components/jediwind/effects/corruption.hpp>

#include <gtest/gtest.h>

#include <cmath>

namespace
{
    using namespace Jediwind::Effects;

    TEST(JediwindCorruption, amountFollowsTheRating)
    {
        const CorruptionDeeds none;
        EXPECT_FLOAT_EQ(corruptionLook(100.f, none).mAmount, 0.f);
        EXPECT_FLOAT_EQ(corruptionLook(-50.f, none).mAmount, 0.f);
        EXPECT_FLOAT_EQ(corruptionLook(-100.f, none).mAmount, 0.5f);
        EXPECT_FLOAT_EQ(corruptionLook(-400.f, none).mAmount, 1.f);
    }

    TEST(JediwindCorruption, noDeedsOnRecordIsThePlainMarkOfPower)
    {
        const CorruptionLook look = corruptionLook(-150.f, CorruptionDeeds{});
        EXPECT_FLOAT_EQ(look.mPower, 1.f);
        EXPECT_FLOAT_EQ(look.mBlood, 0.f);
        EXPECT_FLOAT_EQ(look.mGuile, 0.f);
        EXPECT_FLOAT_EQ(look.mFiend, 0.f);
    }

    TEST(JediwindCorruption, theDeedsPickThePath)
    {
        CorruptionDeeds killer;
        killer.mBlood = 120.f;
        killer.mPower = 30.f;
        killer.mGuile = 10.f;
        const CorruptionLook blood = corruptionLook(-160.f, killer);
        EXPECT_GT(blood.mBlood, 0.9f);
        EXPECT_GT(blood.mBlood, blood.mPower);
        EXPECT_GT(blood.mPower, blood.mGuile);
        EXPECT_NEAR(blood.mBlood + blood.mPower + blood.mGuile, 1.f, 1e-5f);

        CorruptionDeeds thief;
        thief.mGuile = 90.f;
        thief.mPower = 20.f;
        EXPECT_GT(corruptionLook(-110.f, thief).mGuile, 0.9f);

        CorruptionDeeds sorcerer;
        sorcerer.mPower = 200.f;
        sorcerer.mBlood = 40.f;
        EXPECT_GT(corruptionLook(-240.f, sorcerer).mPower, 0.9f);

        // Evenly earned: none stands out.
        CorruptionDeeds mixed;
        mixed.mBlood = mixed.mPower = mixed.mGuile = 50.f;
        const CorruptionLook even = corruptionLook(-150.f, mixed);
        EXPECT_NEAR(even.mBlood, 1.f / 3.f, 1e-5f);
        EXPECT_NEAR(even.mGuile, 1.f / 3.f, 1e-5f);
    }

    TEST(JediwindCorruption, theFiendComesAfter666InnocentsWhateverTheRating)
    {
        CorruptionDeeds deeds;
        deeds.mBlood = 6660.f;
        deeds.mInnocentKills = 666;
        EXPECT_FLOAT_EQ(corruptionLook(-6660.f, deeds).mFiend, 0.f);
        deeds.mInnocentKills = 667;
        EXPECT_FLOAT_EQ(corruptionLook(-6670.f, deeds).mFiend, 1.f);
        // Atoned for on paper: the body does not forget.
        const CorruptionLook atoned = corruptionLook(200.f, deeds);
        EXPECT_FLOAT_EQ(atoned.mFiend, 1.f);
        EXPECT_FLOAT_EQ(atoned.mAmount, 1.f);
    }

    TEST(JediwindCorruption, s3tcBlocksDecode)
    {
        // Red and blue, four colours: first row red, second blue, then the two blends.
        const unsigned char block[8] = { 0x00, 0xF8, 0x1F, 0x00, 0x00, 0x55, 0xAA, 0xFF };
        Rgb colors[16];
        decodeS3tcColors(block, true, colors);
        EXPECT_FLOAT_EQ(colors[0].r, 1.f);
        EXPECT_FLOAT_EQ(colors[0].b, 0.f);
        EXPECT_FLOAT_EQ(colors[4].r, 0.f);
        EXPECT_FLOAT_EQ(colors[4].b, 1.f);
        EXPECT_NEAR(colors[8].r, 2.f / 3.f, 1e-5f);
        EXPECT_NEAR(colors[12].b, 2.f / 3.f, 1e-5f);
        // The lesser colour first: DXT1's fourth colour is black; DXT3 and DXT5 blocks still blend.
        const unsigned char swapped[8] = { 0x1F, 0x00, 0x00, 0xF8, 0xFF, 0xFF, 0xFF, 0xFF };
        decodeS3tcColors(swapped, true, colors);
        EXPECT_FLOAT_EQ(colors[0].r + colors[0].g + colors[0].b, 0.f);
        decodeS3tcColors(swapped, false, colors);
        EXPECT_NEAR(colors[0].r, 2.f / 3.f, 1e-5f);
    }

    /// A painted eye: skin, an almond of white between two lids, lash lines
    /// along them, a dark iris.
    struct PaintedEye
    {
        EyeImage mImage;
        float mBox[4] = { 8.f, 7.f, 32.f, 17.f };
        float mIrisX = 21.f;
        float mIrisY = 12.f;

        static float upper(float x) { return 12.f - 4.f * (1.f - (x - 20.f) * (x - 20.f) / 121.f); }
        static float lower(float x) { return 12.f + 3.f * (1.f - (x - 20.f) * (x - 20.f) / 121.f); }

        explicit PaintedEye(bool iris = true, bool lashes = true)
        {
            mImage.mWidth = 40;
            mImage.mHeight = 24;
            mImage.mPixels.assign(40 * 24, Rgb{ 0.74f, 0.58f, 0.48f });
            for (int y = 0; y < 24; ++y)
                for (int x = 0; x < 40; ++x)
                {
                    Rgb& texel = mImage.mPixels[y * 40 + x];
                    const float px = x + 0.5f, py = y + 0.5f;
                    if (y < 3 && x > 10 && x < 32)
                        texel = Rgb{ 0.2f, 0.14f, 0.1f }; // a brow, outside the box
                    if (std::abs(px - 20.f) >= 11.f)
                        continue;
                    if (py > upper(px) && py < lower(px))
                    {
                        texel = Rgb{ 0.85f, 0.84f, 0.82f };
                        if (iris && std::hypot(px - mIrisX, py - mIrisY) < 3.2f)
                            texel = Rgb{ 0.18f, 0.22f, 0.3f };
                    }
                    else if (lashes && py > upper(px) - 1.f && py <= upper(px))
                        texel = Rgb{ 0.12f, 0.08f, 0.07f };
                }
        }
    };

    float at(const float c[3], float t)
    {
        return c[0] + c[1] * t + c[2] * t * t;
    }

    TEST(JediwindCorruption, eyeballIsToldFromTheLids)
    {
        const PaintedEye eye(true, false);
        const EyeShape shape = analyseEye(eye.mImage, eye.mBox[0], eye.mBox[1], eye.mBox[2], eye.mBox[3]);
        ASSERT_TRUE(shape.mFound);
        EXPECT_NEAR(shape.mCentreX, 20.f, 0.75f);
        EXPECT_NEAR(shape.mHalfWidth, 11.f, 1.5f);
        // As high as the painted opening (seven texels at the middle), about its middle line, level.
        EXPECT_NEAR(at(shape.mLower, 0.f) - at(shape.mUpper, 0.f), 7.f, 1.f);
        EXPECT_NEAR(0.5f * (at(shape.mLower, 0.f) + at(shape.mUpper, 0.f)), 11.5f, 0.75f);
        EXPECT_NEAR(shape.mUpper[1], 0.f, 0.5f);
        // The lids meet at the corners.
        EXPECT_NEAR(at(shape.mLower, 1.f), at(shape.mUpper, 1.f), 1e-4f);
        EXPECT_NEAR(at(shape.mLower, -1.f), at(shape.mUpper, -1.f), 1e-4f);
        // Skin above and below the middle of the opening stays skin.
        EXPECT_GT(at(shape.mUpper, 0.f), 6.5f);
        EXPECT_LT(at(shape.mLower, 0.f), 16.5f);
        EXPECT_NEAR(shape.mIrisX, shape.mCentreX, 1e-4f);
        EXPECT_NEAR(shape.mIrisRadius, 3.5f, 1.f);
    }

    TEST(JediwindCorruption, lashLinesAndABlackEyeStillGiveALens)
    {
        // Lashes painted along the upper lid add a texel at most.
        const PaintedEye lashed(true, true);
        const EyeShape shape = analyseEye(lashed.mImage, lashed.mBox[0], lashed.mBox[1], lashed.mBox[2], lashed.mBox[3]);
        ASSERT_TRUE(shape.mFound);
        EXPECT_NEAR(at(shape.mLower, 0.f) - at(shape.mUpper, 0.f), 7.5f, 1.25f);
        // An eye of one colour.
        const PaintedEye plain(false, false);
        const EyeShape white = analyseEye(plain.mImage, plain.mBox[0], plain.mBox[1], plain.mBox[2], plain.mBox[3]);
        ASSERT_TRUE(white.mFound);
        EXPECT_NEAR(white.mCentreX, 20.f, 0.75f);
        EXPECT_NEAR(white.mIrisY, 11.5f, 0.75f);
    }

    TEST(JediwindCorruption, bareSkinHasNoEye)
    {
        EyeImage skin;
        skin.mWidth = 40;
        skin.mHeight = 24;
        skin.mPixels.assign(40 * 24, Rgb{ 0.7f, 0.55f, 0.45f });
        EXPECT_FALSE(analyseEye(skin, 8.f, 7.f, 32.f, 17.f).mFound);
        EXPECT_FALSE(analyseEye(EyeImage{}, 0.f, 0.f, 1.f, 1.f).mFound);
    }
}
