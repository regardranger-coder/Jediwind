#include "corruption.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include <components/jediwind/combat/alignment.hpp>

namespace Jediwind::Effects
{
    CorruptionLook corruptionLook(float rating, const CorruptionDeeds& deeds)
    {
        CorruptionLook look;
        look.mFiend = deeds.mInnocentKills > sFiendKills ? 1.f : 0.f;
        look.mAmount = look.mFiend > 0.f ? 1.f : Combat::darkSideCorruption(rating);
        const float blood = std::max(deeds.mBlood, 0.f);
        const float power = std::max(deeds.mPower, 0.f);
        const float guile = std::max(deeds.mGuile, 0.f);
        const float total = blood * blood + power * power + guile * guile;
        if (total > 0.f)
        {
            look.mBlood = blood * blood / total;
            look.mPower = power * power / total;
            look.mGuile = guile * guile / total;
        }
        return look;
    }

    namespace
    {
        Rgb rgb565(unsigned value)
        {
            Rgb c;
            c.r = static_cast<float>((value >> 11) & 31) / 31.f;
            c.g = static_cast<float>((value >> 5) & 63) / 63.f;
            c.b = static_cast<float>(value & 31) / 31.f;
            return c;
        }

        Rgb mix(const Rgb& a, const Rgb& b, float t)
        {
            return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
        }

        float luma(const Rgb& c)
        {
            return 0.3f * c.r + 0.59f * c.g + 0.11f * c.b;
        }

        float saturation(const Rgb& c)
        {
            const float high = std::max({ c.r, c.g, c.b }), low = std::min({ c.r, c.g, c.b });
            return high > 0.f ? (high - low) / high : 0.f;
        }

        /// Hue in turns, 0 to 1 (red 0, green 1/3, blue 2/3).
        float hue(const Rgb& c)
        {
            const float high = std::max({ c.r, c.g, c.b }), low = std::min({ c.r, c.g, c.b });
            const float range = high - low;
            if (range <= 0.f)
                return 0.f;
            float h;
            if (high == c.r)
                h = (c.g - c.b) / range;
            else if (high == c.g)
                h = 2.f + (c.b - c.r) / range;
            else
                h = 4.f + (c.r - c.g) / range;
            h /= 6.f;
            return h < 0.f ? h + 1.f : h;
        }

        float median(std::vector<float>& values)
        {
            const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
            std::nth_element(values.begin(), middle, values.end());
            return *middle;
        }
    }

    void decodeS3tcColors(const unsigned char* block, bool dxt1, Rgb out[16])
    {
        const unsigned c0 = block[0] | (block[1] << 8);
        const unsigned c1 = block[2] | (block[3] << 8);
        Rgb palette[4];
        palette[0] = rgb565(c0);
        palette[1] = rgb565(c1);
        if (!dxt1 || c0 > c1)
        {
            palette[2] = mix(palette[0], palette[1], 1.f / 3.f);
            palette[3] = mix(palette[0], palette[1], 2.f / 3.f);
        }
        else
        {
            palette[2] = mix(palette[0], palette[1], 0.5f);
            palette[3] = Rgb{};
        }
        for (int i = 0; i < 16; ++i)
            out[i] = palette[(block[4 + i / 4] >> (2 * (i % 4))) & 3];
    }

    EyeShape analyseEye(const EyeImage& image, float x0, float y0, float x1, float y1)
    {
        EyeShape shape;
        const int width = image.mWidth, height = image.mHeight;
        if (width < 4 || height < 4 || image.mPixels.size() < static_cast<std::size_t>(width) * height || x1 <= x0
            || y1 <= y0)
            return shape;

        // The skin: what is around the box, by the median (brows and hair are the lesser part). The eye
        // is looked for in the box and a texel around it: the shadows under a brow are further off.
        const float growX = 0.1f * (x1 - x0) + 1.f, growY = 1.f;
        const int left = std::clamp(static_cast<int>(std::floor(x0 - growX)), 0, width - 1);
        const int right = std::clamp(static_cast<int>(std::ceil(x1 + growX)) - 1, 0, width - 1);
        const int top = std::clamp(static_cast<int>(std::floor(y0 - growY)), 0, height - 1);
        const int bottom = std::clamp(static_cast<int>(std::ceil(y1 + growY)) - 1, 0, height - 1);
        const auto inRegion = [&](int x, int y) { return x >= left && x <= right && y >= top && y <= bottom; };
        std::vector<float> channel[3];
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                if (!inRegion(x, y))
                {
                    const Rgb& c = image.at(x, y);
                    channel[0].push_back(c.r);
                    channel[1].push_back(c.g);
                    channel[2].push_back(c.b);
                }
        if (channel[0].size() < 8)
            return shape;
        const Rgb skin{ median(channel[0]), median(channel[1]), median(channel[2]) };
        // The eye: texels that are no shade of the skin. A lid in shadow is the skin's hue, somewhat
        // darker and stronger; the white of an eye is greyer than any skin, an iris is another hue or
        // (on grey skin) far stronger, a pupil far darker. Of the patches of such texels the eye is the
        // one that weighs most about the middle of the box.
        const float skinLuma = luma(skin), skinSaturation = saturation(skin), skinHue = hue(skin);
        const auto isEye = [&](const Rgb& c) {
            const float l = luma(c), s = saturation(c);
            if (l < 0.34f * skinLuma)
                return true;
            if (skinSaturation > 0.12f && s < 0.72f * skinSaturation)
                return true;
            if (s > skinSaturation + 0.3f)
                return true;
            float turn = std::abs(hue(c) - skinHue);
            turn = std::min(turn, 1.f - turn);
            return turn > 0.09f && s > 0.15f && skinSaturation > 0.15f;
        };
        const int regionWidth = right - left + 1, regionHeight = bottom - top + 1;
        std::vector<int> label(static_cast<std::size_t>(regionWidth) * regionHeight, 0);
        const auto cell = [&](int x, int y) -> int& {
            return label[static_cast<std::size_t>(y - top) * regionWidth + (x - left)];
        };
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x)
                cell(x, y) = isEye(image.at(x, y)) ? -1 : 0;
        const float middleX = 0.5f * (x0 + x1), middleY = 0.5f * (y0 + y1);
        const float reachX = 0.5f * (x1 - x0), reachY = 0.5f * (y1 - y0);
        int patches = 0, best = 0;
        float bestWeight = 0.f;
        std::vector<std::pair<int, int>> stack;
        for (int sy = top; sy <= bottom; ++sy)
            for (int sx = left; sx <= right; ++sx)
            {
                if (cell(sx, sy) != -1)
                    continue;
                ++patches;
                float weight = 0.f;
                cell(sx, sy) = patches;
                stack.push_back({ sx, sy });
                while (!stack.empty())
                {
                    const auto [x, y] = stack.back();
                    stack.pop_back();
                    const float dx = (x + 0.5f - middleX) / reachX, dy = (y + 0.5f - middleY) / reachY;
                    weight += std::exp(-dx * dx - dy * dy);
                    for (int ny = y - 1; ny <= y + 1; ++ny)
                        for (int nx = x - 1; nx <= x + 1; ++nx)
                            if (inRegion(nx, ny) && cell(nx, ny) == -1)
                            {
                                cell(nx, ny) = patches;
                                stack.push_back({ nx, ny });
                            }
                }
                if (weight > bestWeight)
                {
                    bestWeight = weight;
                    best = patches;
                }
            }
        if (best == 0)
            return shape;
        // A lens as large as the patch, as long as it is spread out, along the way it lies. The patch's
        // own outline is too ragged at this size to follow: a painted eye is some fourteen texels by four.
        double count = 0, sumX = 0, sumY = 0;
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x)
                if (cell(x, y) == best)
                {
                    ++count;
                    sumX += x + 0.5;
                    sumY += y + 0.5;
                }
        if (count < 6)
            return shape;
        const double meanX = sumX / count, meanY = sumY / count;
        double varX = 0, covXY = 0;
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x)
                if (cell(x, y) == best)
                {
                    varX += (x + 0.5 - meanX) * (x + 0.5 - meanX);
                    covXY += (x + 0.5 - meanX) * (y + 0.5 - meanY);
                }
        varX = varX / count + 1.0 / 12.0; // a texel is a square, not a point
        // A lens of half-width w and half-height h(t) = h0 (1 - t^2) has the area 8/3 h0 w and its
        // texels' x spread over w^2 / 5.
        const float halfWidth = std::min(static_cast<float>(std::sqrt(5.0 * varX)), 0.6f * (x1 - x0));
        // No slits and no saucers: between a fifth and a half of the half-width.
        const float halfHeight = std::clamp(static_cast<float>(3.0 * count / (8.0 * halfWidth)), 0.2f * halfWidth, 0.5f * halfWidth);
        if (halfWidth < 0.2f * (x1 - x0) || halfWidth < 1.5f || halfHeight < 0.75f)
            return shape;
        const float slope = std::clamp(static_cast<float>(covXY / (count * varX)), -0.25f, 0.25f);
        shape.mFound = true;
        shape.mCentreX = static_cast<float>(meanX);
        shape.mHalfWidth = halfWidth;
        shape.mUpper[0] = static_cast<float>(meanY) - halfHeight;
        shape.mUpper[1] = slope * halfWidth;
        shape.mUpper[2] = halfHeight;
        shape.mLower[0] = static_cast<float>(meanY) + halfHeight;
        shape.mLower[1] = slope * halfWidth;
        shape.mLower[2] = -halfHeight;
        shape.mIrisX = shape.mCentreX;
        shape.mIrisY = static_cast<float>(meanY);
        shape.mIrisRadius = 1.05f * halfHeight;
        return shape;
    }
}
