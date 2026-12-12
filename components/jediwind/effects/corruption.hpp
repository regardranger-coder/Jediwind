#ifndef OPENMW_COMPONENTS_JEDIWIND_EFFECTS_CORRUPTION_H
#define OPENMW_COMPONENTS_JEDIWIND_EFFECTS_CORRUPTION_H

#include <cstddef>
#include <vector>

namespace Jediwind::Effects
{
    /// The dark side's mark on a body, and how it follows what its bearer did.
    /// Jediwind's own design (the looks are drawn by the object shader,
    /// files/shaders/compatibility/objects.frag).

    /// Dark side points by the kind of deed that earned them
    /// (scripts/jediwind/alignment.lua keeps them), and the innocents killed.
    struct CorruptionDeeds
    {
        float mBlood = 0.f; ///< murder, assault, the Morag Tong's work
        float mPower = 0.f; ///< the dark side's own powers: grip, lightning, drain, rage
        float mGuile = 0.f; ///< theft, pickpocketing, picked locks, the Thieves Guild's work
        int mInnocentKills = 0; ///< murders: people killed who had not turned on their killer
    };

    /// More innocents killed than this and the killer is a fiend.
    inline constexpr int sFiendKills = 666;

    /// What the shader draws. The three paths' weights add up to one.
    struct CorruptionLook
    {
        float mAmount = 0.f; ///< how far the mark has gone, 0 to 1
        /// Blood: a cold pallor webbed with dark veins, bruised red sockets, red eyes.
        float mBlood = 0.f;
        /// Power: bone-pale skin split by deep cracks, burning yellow eyes ringed with orange.
        float mPower = 1.f;
        /// Guile: a grey, shadowed face, faintly veined, with violet eyes.
        float mGuile = 0.f;
        /// The fiend (1 or 0): crimson scaled skin, dead white eyes, glowing runes. Over the rest.
        float mFiend = 0.f;
    };

    /// The look of someone with that alignment rating and those deeds. The
    /// amount follows the rating (Combat::darkSideCorruption); the path is the
    /// one most of the dark side points came by, the others showing through as
    /// far as they contributed (squared shares, so one deed among many does
    /// not muddy the look). No deeds on record: power, the dark side's plain
    /// mark. The fiend is marked in full whatever the rating.
    CorruptionLook corruptionLook(float rating, const CorruptionDeeds& deeds);

    struct Rgb
    {
        float r = 0.f, g = 0.f, b = 0.f;
    };

    /// The colours of one 4x4 S3TC block (the 8 colour bytes; DXT3 and DXT5
    /// keep theirs after 8 bytes of alpha), row by row. `dxt1`: a block whose
    /// first colour is not the greater has three colours and black.
    void decodeS3tcColors(const unsigned char* block, bool dxt1, Rgb out[16]);

    /// A piece of a face texture around one eye, texel by texel.
    struct EyeImage
    {
        int mWidth = 0;
        int mHeight = 0;
        std::vector<Rgb> mPixels; ///< rows of mWidth

        const Rgb& at(int x, int y) const { return mPixels[static_cast<std::size_t>(y) * mWidth + x]; }
    };

    /// Where the eyeball shows between the lids, in texels of the EyeImage
    /// (texel centres at +0.5).
    struct EyeShape
    {
        bool mFound = false;
        /// The opening spans mCentreX +/- mHalfWidth. With t = (x - mCentreX) /
        /// mHalfWidth the lids' edges are y = c[0] + c[1] t + c[2] t^2: mUpper
        /// the one at lesser y, mLower at greater. The eyeball is between.
        float mCentreX = 0.f;
        float mHalfWidth = 0.f;
        float mUpper[3] = { 0.f, 0.f, 0.f };
        float mLower[3] = { 0.f, 0.f, 0.f };
        /// The iris: centre and radius. In the middle of the opening, as high as it.
        float mIrisX = 0.f;
        float mIrisY = 0.f;
        float mIrisRadius = 0.f;
    };

    /// Tells the eyeball from the lids around it in a face texture. `x0..y1`:
    /// the box (texels of `image`) the head mesh says the eye opening is in;
    /// the image should reach about half a box further on every side, to show
    /// the skin around. The skin's colour is the median outside the box. In the
    /// box, texels that are no shade of the skin (greyer, of another hue, far
    /// stronger or far darker) are eye; of their patches the one weighing most
    /// about the box's middle is taken. The shape given is a lens of that
    /// patch's area, spread and slant: two parabolas meeting at the corners.
    /// Not found if there is no such patch or it is too small.
    EyeShape analyseEye(const EyeImage& image, float x0, float y0, float x1, float y1);
}

#endif
