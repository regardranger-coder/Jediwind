#include "theme.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace Jediwind::Ui
{
    namespace
    {
        struct Rgb
        {
            float r = 0.f;
            float g = 0.f;
            float b = 0.f;

            Rgb operator*(float f) const { return { r * f, g * f, b * f }; }
            Rgb operator+(const Rgb& o) const { return { r + o.r, g + o.g, b + o.b }; }
        };

        Rgb mix(const Rgb& a, const Rgb& b, float t)
        {
            return a * (1.f - t) + b * t;
        }

        // The palette. Gunmetal and deep navy panels, cyan light, amber accents.
        constexpr Rgb sPanel{ 0.028f, 0.042f, 0.068f };
        constexpr Rgb sSteel{ 0.10f, 0.135f, 0.18f };
        constexpr Rgb sSteelLight{ 0.21f, 0.27f, 0.34f };
        constexpr Rgb sCyan{ 0.34f, 0.80f, 1.f };
        constexpr Rgb sAmber{ 1.f, 0.66f, 0.22f };
        constexpr Rgb sIce{ 0.84f, 0.95f, 1.f };

        float smoothstep(float edge0, float edge1, float x)
        {
            const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        }

        /// Straight-alpha RGBA canvas with "over" blending.
        class Canvas
        {
        public:
            Canvas(int width, int height)
                : mWidth(width)
                , mHeight(height)
                , mData(static_cast<std::size_t>(width) * height * 4, 0.f)
            {
            }

            int width() const { return mWidth; }
            int height() const { return mHeight; }

            void over(int x, int y, const Rgb& colour, float alpha)
            {
                if (x < 0 || y < 0 || x >= mWidth || y >= mHeight || alpha <= 0.f)
                    return;
                alpha = std::min(alpha, 1.f);
                float* p = &mData[(static_cast<std::size_t>(y) * mWidth + x) * 4];
                const float outAlpha = alpha + p[3] * (1.f - alpha);
                if (outAlpha <= 0.f)
                    return;
                const float keep = p[3] * (1.f - alpha);
                p[0] = (colour.r * alpha + p[0] * keep) / outAlpha;
                p[1] = (colour.g * alpha + p[1] * keep) / outAlpha;
                p[2] = (colour.b * alpha + p[2] * keep) / outAlpha;
                p[3] = outAlpha;
            }

            /// Added light (keeps the alpha at least as strong as the light).
            void add(int x, int y, const Rgb& colour, float amount)
            {
                if (x < 0 || y < 0 || x >= mWidth || y >= mHeight || amount <= 0.f)
                    return;
                float* p = &mData[(static_cast<std::size_t>(y) * mWidth + x) * 4];
                const float a = p[3];
                p[0] = p[0] * a + colour.r * amount;
                p[1] = p[1] * a + colour.g * amount;
                p[2] = p[2] * a + colour.b * amount;
                p[3] = std::min(1.f, std::max(a, amount));
                for (int i = 0; i < 3; ++i)
                    p[i] = std::min(1.f, p[i] / std::max(p[3], 1e-4f));
            }

            void clear(int x, int y)
            {
                if (x < 0 || y < 0 || x >= mWidth || y >= mHeight)
                    return;
                float* p = &mData[(static_cast<std::size_t>(y) * mWidth + x) * 4];
                p[0] = p[1] = p[2] = p[3] = 0.f;
            }

            ThemeImage image() const
            {
                ThemeImage result;
                result.mWidth = mWidth;
                result.mHeight = mHeight;
                result.mPixels.resize(mData.size());
                for (std::size_t i = 0; i < mData.size(); ++i)
                    result.mPixels[i] = static_cast<std::uint8_t>(std::lround(std::clamp(mData[i], 0.f, 1.f) * 255.f));
                return result;
            }

        private:
            int mWidth;
            int mHeight;
            std::vector<float> mData;
        };

        std::uint32_t hash(std::uint32_t x, std::uint32_t y, std::uint32_t seed)
        {
            std::uint32_t h = x * 374761393u + y * 668265263u + seed * 2246822519u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return h ^ (h >> 16);
        }

        float hashUnit(std::uint32_t x, std::uint32_t y, std::uint32_t seed)
        {
            return static_cast<float>(hash(x, y, seed) >> 8) / static_cast<float>(1u << 24);
        }

        float valueNoise(float x, float y, std::uint32_t seed)
        {
            const float fx = std::floor(x);
            const float fy = std::floor(y);
            const auto ix = static_cast<std::uint32_t>(static_cast<std::int32_t>(fx));
            const auto iy = static_cast<std::uint32_t>(static_cast<std::int32_t>(fy));
            const float tx = smoothstep(0.f, 1.f, x - fx);
            const float ty = smoothstep(0.f, 1.f, y - fy);
            const float a = hashUnit(ix, iy, seed);
            const float b = hashUnit(ix + 1, iy, seed);
            const float c = hashUnit(ix, iy + 1, seed);
            const float d = hashUnit(ix + 1, iy + 1, seed);
            return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty;
        }

        float fbm(float x, float y, std::uint32_t seed)
        {
            float sum = 0.f;
            float amplitude = 0.5f;
            for (int octave = 0; octave < 4; ++octave)
            {
                sum += amplitude * valueNoise(x, y, seed + static_cast<std::uint32_t>(octave) * 101u);
                x *= 2.03f;
                y *= 2.03f;
                amplitude *= 0.5f;
            }
            return sum / 0.9375f;
        }

        float segmentDistance(float px, float py, float ax, float ay, float bx, float by)
        {
            const float vx = bx - ax;
            const float vy = by - ay;
            const float lengthSquared = vx * vx + vy * vy;
            float t = lengthSquared > 0.f ? ((px - ax) * vx + (py - ay) * vy) / lengthSquared : 0.f;
            t = std::clamp(t, 0.f, 1.f);
            const float dx = px - (ax + vx * t);
            const float dy = py - (ay + vy * t);
            return std::sqrt(dx * dx + dy * dy);
        }

        struct Shade
        {
            Rgb mColour;
            float mAlpha = 0.f;
        };

        /// A frame's band, `c` from its centre line (0) to either side (1), `along`
        /// pixels along it, `thickness` its width in pixels, `length` its tiled length.
        Shade bandShade(ThemeKind kind, ThemePart part, float c, float along, int thickness, int length)
        {
            const float line = thickness <= 2 ? 1.f : std::exp(-std::pow(c * static_cast<float>(thickness) / 1.6f, 2.f));
            switch (kind)
            {
                case ThemeKind::ThinBorder:
                    return { mix(sSteel, sCyan, line * 0.9f), 0.9f };
                case ThemeKind::ButtonFrame:
                    return { mix(sPanel, sCyan, line * 0.7f), 0.75f + 0.2f * line };
                case ThemeKind::ThickBorder:
                {
                    Rgb colour = c > 0.7f ? sSteelLight : mix(sPanel, sSteel, c);
                    colour = mix(colour, sCyan, line);
                    // Amber ticks on the centre line, a whole number of them per tile.
                    if (length >= 24 && c < 0.4f)
                    {
                        const float period = static_cast<float>(length) / std::round(static_cast<float>(length) / 32.f);
                        if (std::fmod(along, period) < 3.f)
                            colour = mix(colour, sAmber, 0.85f);
                    }
                    return { colour, 0.96f };
                }
                case ThemeKind::HeadBlock:
                    if (part == ThemePart::Left || part == ThemePart::Right)
                        return { mix(sPanel, sAmber, std::exp(-std::pow(c * 1.4f, 2.f))), 0.92f };
                    return { mix(sPanel, sCyan, line * 0.85f), 0.9f };
                case ThemeKind::ButtonUp:
                    return { mix(sSteel, sCyan, line * 0.55f), 0.9f };
                case ThemeKind::ButtonDown:
                    return { mix(sSteel, sAmber, line * 0.8f), 0.95f };
                default:
                    return {};
            }
        }

        Rgb accentOf(ThemeKind kind)
        {
            switch (kind)
            {
                case ThemeKind::ThickBorder:
                case ThemeKind::HeadBlock:
                case ThemeKind::ButtonDown:
                    return sAmber;
                default:
                    return sCyan;
            }
        }

        void drawFrame(Canvas& canvas, ThemeKind kind, ThemePart part)
        {
            const int w = canvas.width();
            const int h = canvas.height();
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(w);
                    const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
                    const float cu = std::abs(u * 2.f - 1.f);
                    const float cv = std::abs(v * 2.f - 1.f);
                    switch (part)
                    {
                        case ThemePart::Top:
                        case ThemePart::Bottom:
                        {
                            const Shade s = bandShade(kind, part, cv, static_cast<float>(x), h, w);
                            canvas.over(x, y, s.mColour, s.mAlpha);
                            break;
                        }
                        case ThemePart::Left:
                        case ThemePart::Right:
                        {
                            const Shade s = bandShade(kind, part, cu, static_cast<float>(y), w, h);
                            canvas.over(x, y, s.mColour, s.mAlpha);
                            break;
                        }
                        case ThemePart::Middle:
                        case ThemePart::Whole:
                        {
                            Rgb colour = sPanel;
                            float alpha = 0.88f;
                            if (kind == ThemeKind::HeadBlock)
                            {
                                // A title strip: lighter at the top, faint scan lines.
                                colour = mix(sSteel, sPanel, v) * ((y % 2 == 0) ? 1.f : 0.88f);
                                alpha = 0.92f;
                            }
                            else if (kind == ThemeKind::ButtonUp)
                                colour = mix(sSteelLight, sSteel, v);
                            else if (kind == ThemeKind::ButtonDown)
                            {
                                colour = mix(mix(sSteel, sCyan, 0.35f), sSteel, v);
                                alpha = 0.95f;
                            }
                            canvas.over(x, y, colour, alpha);
                            break;
                        }
                        default:
                        {
                            // Corners: both bands, cut off at 45 degrees with an accent line on the cut.
                            const bool left = part == ThemePart::TopLeft || part == ThemePart::BottomLeft;
                            const bool top = part == ThemePart::TopLeft || part == ThemePart::TopRight;
                            const float dx = left ? static_cast<float>(x) + 0.5f : static_cast<float>(w - x) - 0.5f;
                            const float dy = top ? static_cast<float>(y) + 0.5f : static_cast<float>(h - y) - 0.5f;
                            const float cut = 0.5f * static_cast<float>(w + h) - 0.5f;
                            const float diagonal = dx + dy - cut;
                            if (diagonal < -0.75f)
                                break; // outside the cut: transparent
                            if (diagonal <= 0.75f)
                            {
                                canvas.over(x, y, accentOf(kind), 0.95f);
                                break;
                            }
                            const ThemePart band = cu < cv ? ThemePart::Left : ThemePart::Top;
                            const Shade s = bandShade(kind, band, std::min(cu, cv), 0.f, std::min(w, h), 0);
                            canvas.over(x, y, s.mColour, s.mAlpha);
                            break;
                        }
                    }
                }
        }

        void drawBar(Canvas& canvas)
        {
            // White, tinted by the skin's colour: a glossy vertical gradient.
            const int h = canvas.height();
            for (int y = 0; y < h; ++y)
            {
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
                float light = 0.58f + 0.42f * (1.f - v);
                light += 0.25f * std::exp(-std::pow((v - 0.22f) / 0.09f, 2.f));
                if (y == h - 1 && h > 3)
                    light *= 0.6f;
                light = std::min(light, 1.f);
                for (int x = 0; x < canvas.width(); ++x)
                    canvas.over(x, y, { light, light, light }, 1.f);
            }
        }

        void drawBoxOutline(Canvas& canvas, const Rgb& colour, float alpha)
        {
            const int w = canvas.width();
            const int h = canvas.height();
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    if (x == 0 || y == 0 || x == w - 1 || y == h - 1)
                        canvas.over(x, y, colour, alpha);
        }

        void drawLine(Canvas& canvas, float ax, float ay, float bx, float by, float width, const Rgb& colour,
            float alpha, float glow = 0.f)
        {
            const int x0 = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - width - 2.5f * glow - 1)));
            const int x1 = std::min(canvas.width() - 1, static_cast<int>(std::ceil(std::max(ax, bx) + width + 2.5f * glow + 1)));
            const int y0 = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - width - 2.5f * glow - 1)));
            const int y1
                = std::min(canvas.height() - 1, static_cast<int>(std::ceil(std::max(ay, by) + width + 2.5f * glow + 1)));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float d = segmentDistance(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, ax, ay, bx, by);
                    if (glow > 0.f)
                        canvas.add(x, y, colour, alpha * 0.45f * std::exp(-std::pow(d / glow, 2.f)));
                    const float core = smoothstep(width * 0.5f + 0.6f, width * 0.5f - 0.6f, d);
                    canvas.over(x, y, colour, alpha * core);
                }
        }

        void drawArrow(Canvas& canvas, ThemePart direction)
        {
            const int w = canvas.width();
            const int h = canvas.height();
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    canvas.over(x, y, sPanel, 0.92f);
            drawBoxOutline(canvas, sCyan, 0.6f);
            // A chevron pointing up, turned for the other directions.
            float pts[3][2] = { { 0.28f, 0.62f }, { 0.5f, 0.38f }, { 0.72f, 0.62f } };
            for (auto& p : pts)
            {
                float px = p[0];
                float py = p[1];
                if (direction == ThemePart::Bottom)
                    py = 1.f - py;
                else if (direction == ThemePart::Left)
                    std::swap(px, py);
                else if (direction == ThemePart::Right)
                {
                    std::swap(px, py);
                    px = 1.f - px;
                }
                p[0] = px * static_cast<float>(w);
                p[1] = py * static_cast<float>(h);
            }
            const float width = std::max(1.2f, 0.1f * static_cast<float>(std::min(w, h)));
            drawLine(canvas, pts[0][0], pts[0][1], pts[1][0], pts[1][1], width, sCyan, 1.f);
            drawLine(canvas, pts[1][0], pts[1][1], pts[2][0], pts[2][1], width, sCyan, 1.f);
        }

        void drawThumb(Canvas& canvas, bool vertical)
        {
            const int w = canvas.width();
            const int h = canvas.height();
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const float t = vertical ? (static_cast<float>(x) + 0.5f) / static_cast<float>(w)
                                             : (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
                    canvas.over(x, y, mix(sSteelLight, sSteel, t), 0.95f);
                }
            drawBoxOutline(canvas, sCyan, 0.85f);
        }

        void drawCrosshair(Canvas& canvas)
        {
            const float w = static_cast<float>(canvas.width());
            const float h = static_cast<float>(canvas.height());
            const float cx = w * 0.5f;
            const float cy = h * 0.5f;
            const float size = std::min(w, h);
            const float r1 = 0.2f * size;
            const float r2 = 0.42f * size;
            const float width = std::max(1.f, 0.05f * size);
            drawLine(canvas, cx - r2, cy, cx - r1, cy, width, sCyan, 0.95f);
            drawLine(canvas, cx + r1, cy, cx + r2, cy, width, sCyan, 0.95f);
            drawLine(canvas, cx, cy - r2, cx, cy - r1, width, sCyan, 0.95f);
            drawLine(canvas, cx, cy + r1, cx, cy + r2, width, sCyan, 0.95f);
            drawLine(canvas, cx, cy, cx, cy, width * 1.2f, sIce, 1.f);
        }

        void drawMenuPlate(Canvas& canvas, ThemePart state)
        {
            // OpenMW's main menu shows the top three quarters of a button image.
            const float w = static_cast<float>(canvas.width());
            const float shown = static_cast<float>(canvas.height()) * 0.75f;
            const float top = shown * 0.14f;
            const float bottom = shown * 0.86f;
            const float left = w * 0.03f;
            const float right = w * 0.97f;
            const float chamfer = (bottom - top) * 0.45f;
            Rgb fill = sPanel;
            float fillAlpha = 0.6f;
            if (state == ThemePart::Over)
            {
                fill = mix(sPanel, sCyan, 0.2f);
                fillAlpha = 0.78f;
            }
            else if (state == ThemePart::Pressed)
            {
                fill = mix(sPanel, sCyan, 0.38f);
                fillAlpha = 0.88f;
            }
            for (int y = 0; y < canvas.height(); ++y)
                for (int x = 0; x < canvas.width(); ++x)
                {
                    const float px = static_cast<float>(x) + 0.5f;
                    const float py = static_cast<float>(y) + 0.5f;
                    if (py < top || py > bottom || px < left || px > right)
                        continue;
                    // Cut the top-left and bottom-right corners.
                    if ((px - left) + (py - top) < chamfer || (right - px) + (bottom - py) < chamfer)
                        continue;
                    const float u = (px - left) / (right - left);
                    canvas.over(x, y, fill, fillAlpha);
                    // Light lines along the top and bottom, fading to the ends.
                    if (py - top < 1.5f || bottom - py < 1.5f)
                        canvas.over(x, y, sCyan, 0.9f * (1.f - std::pow(std::abs(u * 2.f - 1.f), 3.f)));
                    if (state == ThemePart::Over || state == ThemePart::Pressed)
                    {
                        // Amber end caps.
                        const float fromLeft = (px - left) + (py - top) - chamfer;
                        const float fromRight = (right - px) + (bottom - py) - chamfer;
                        if (fromLeft < 3.f || fromRight < 3.f)
                            canvas.over(x, y, sAmber, 0.95f);
                    }
                }
        }

        /// The Jediwind wordmark in angular strokes, on a 4 x 6 grid per letter (y down).
        struct Stroke
        {
            float ax, ay, bx, by;
        };

        std::vector<Stroke> letterStrokes(char letter)
        {
            switch (letter)
            {
                case 'J':
                    return { { 0.5f, 0, 4, 0 }, { 3, 0, 3, 5 }, { 3, 5, 2, 6 }, { 2, 6, 0, 6 }, { 0, 6, 0, 4.5f } };
                case 'E':
                    return { { 4, 0, 0, 0 }, { 0, 0, 0, 6 }, { 0, 6, 4, 6 }, { 0, 3, 3, 3 } };
                case 'D':
                    return { { 0, 0, 0, 6 }, { 0, 0, 3, 0 }, { 3, 0, 4, 1 }, { 4, 1, 4, 5 }, { 4, 5, 3, 6 },
                        { 3, 6, 0, 6 } };
                case 'I':
                    return { { 2, 0, 2, 6 }, { 1, 0, 3, 0 }, { 1, 6, 3, 6 } };
                case 'W':
                    return { { 0, 0, 1, 6 }, { 1, 6, 2, 2.5f }, { 2, 2.5f, 3, 6 }, { 3, 6, 4, 0 } };
                case 'N':
                    return { { 0, 6, 0, 0 }, { 0, 0, 4, 6 }, { 4, 6, 4, 0 } };
                default:
                    return {};
            }
        }

        void drawWordmark(Canvas& canvas, std::string_view text, float centreX, float centreY, float scale)
        {
            constexpr float advance = 5.6f;
            const float textWidth = (static_cast<float>(text.size()) * advance - 1.6f) * scale;
            const float originX = centreX - textWidth * 0.5f;
            const float originY = centreY - 3.f * scale;
            const float width = std::max(2.f, 0.55f * scale);
            std::vector<Stroke> strokes;
            for (std::size_t i = 0; i < text.size(); ++i)
                for (const Stroke& s : letterStrokes(text[i]))
                {
                    const float ox = originX + static_cast<float>(i) * advance * scale;
                    strokes.push_back({ ox + s.ax * scale, originY + s.ay * scale, ox + s.bx * scale,
                        originY + s.by * scale });
                }
            // One glow for the whole word, from the distance to the nearest
            // stroke, so overlapping strokes do not pile up into a white block;
            // then crisp cores on top.
            const float glow = 1.1f * scale;
            const float reach = 3.f * glow;
            const int x0 = std::max(0, static_cast<int>(originX - reach));
            const int x1 = std::min(canvas.width() - 1, static_cast<int>(originX + textWidth + reach));
            const int y0 = std::max(0, static_cast<int>(originY - reach));
            const int y1 = std::min(canvas.height() - 1, static_cast<int>(originY + 6.f * scale + reach));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float px = static_cast<float>(x) + 0.5f;
                    const float py = static_cast<float>(y) + 0.5f;
                    float d = reach;
                    for (const Stroke& s : strokes)
                        d = std::min(d, segmentDistance(px, py, s.ax, s.ay, s.bx, s.by));
                    canvas.add(x, y, sCyan, 0.32f * std::exp(-std::pow(d / glow, 2.f)));
                }
            for (const Stroke& s : strokes)
                drawLine(canvas, s.ax, s.ay, s.bx, s.by, width, sIce, 1.f);
            // An underline that fades to the sides, with an amber mark in its middle.
            const float lineY = originY + 6.f * scale + 2.2f * scale;
            const float half = textWidth * 0.62f;
            for (int x = static_cast<int>(centreX - half); x <= static_cast<int>(centreX + half); ++x)
            {
                const float u = std::abs((static_cast<float>(x) - centreX) / half);
                canvas.over(x, static_cast<int>(lineY), sCyan, 0.85f * (1.f - u * u));
            }
            drawLine(canvas, centreX - 2.f * scale, lineY + 0.5f, centreX + 2.f * scale, lineY + 0.5f,
                std::max(2.f, 0.35f * scale), sAmber, 1.f, 0.8f * scale);
        }

        void drawBackdrop(Canvas& canvas, bool title, unsigned seed)
        {
            const int w = canvas.width();
            const int h = canvas.height();
            const float fw = static_cast<float>(w);
            const float fh = static_cast<float>(h);
            const float size = std::max(fw, fh);
            // Deep space, a nebula and a planet's lit rim along the bottom.
            const float planetX = fw * (0.62f + 0.2f * hashUnit(1, 2, seed));
            const float planetY = fh * 1.62f;
            const float planetR = fh * 0.86f;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const float u = static_cast<float>(x) / size;
                    const float v = static_cast<float>(y) / size;
                    const float vy = static_cast<float>(y) / fh;
                    Rgb colour = mix({ 0.008f, 0.012f, 0.03f }, { 0.03f, 0.05f, 0.1f }, vy);
                    const float cloud = fbm(u * 3.2f + 7.f, v * 3.2f + 3.f, seed);
                    const float tint = fbm(u * 1.7f + 1.f, v * 1.7f + 9.f, seed + 17u);
                    const float band = std::exp(-std::pow((u - v * 0.7f - 0.15f) * 2.2f, 2.f));
                    const float nebula = smoothstep(0.42f, 0.9f, cloud) * (0.25f + 0.75f * band);
                    colour = colour + mix({ 0.32f, 0.13f, 0.52f }, { 0.08f, 0.34f, 0.55f }, tint) * (nebula * 0.42f);

                    const float dx = static_cast<float>(x) - planetX;
                    const float dy = static_cast<float>(y) - planetY;
                    const float distance = std::sqrt(dx * dx + dy * dy);
                    if (distance < planetR)
                    {
                        // The night side, faintly lit towards the upper left.
                        const float lit = std::max(0.f, (-dx - dy) / (planetR * 1.414f));
                        colour = mix({ 0.006f, 0.01f, 0.02f }, { 0.04f, 0.07f, 0.11f }, lit * 0.6f);
                    }
                    const float rim = std::exp(-std::pow((distance - planetR) / (fh * 0.012f), 2.f));
                    const float rimSide = std::clamp(0.35f + (-dx - dy * 1.6f) / (planetR * 1.6f), 0.f, 1.f);
                    colour = colour + sCyan * (rim * rimSide * 0.9f);
                    if (distance > planetR)
                        colour = colour
                            + sCyan * (0.18f * rimSide * std::exp(-(distance - planetR) / (fh * 0.06f)));

                    // Vignette.
                    const float ex = (static_cast<float>(x) / fw) * 2.f - 1.f;
                    const float ey = vy * 2.f - 1.f;
                    colour = colour * (1.f - 0.35f * std::min(1.f, (ex * ex + ey * ey) * 0.5f));
                    canvas.over(x, y, colour, 1.f);
                }

            // Stars, the brightest with four-pointed glints; none on the planet.
            const int stars = std::max(1, (w * h) / 700);
            for (int i = 0; i < stars; ++i)
            {
                const float sx = hashUnit(static_cast<std::uint32_t>(i), 11u, seed) * fw;
                const float sy = hashUnit(static_cast<std::uint32_t>(i), 23u, seed) * fh;
                const float pdx = sx - planetX;
                const float pdy = sy - planetY;
                if (pdx * pdx + pdy * pdy < planetR * planetR)
                    continue;
                const float brightness = std::pow(hashUnit(static_cast<std::uint32_t>(i), 37u, seed), 3.f);
                const Rgb starColour = mix(sIce, { 1.f, 0.85f, 0.7f }, hashUnit(static_cast<std::uint32_t>(i), 41u, seed) * 0.5f);
                const float radius = 0.6f + 1.2f * brightness;
                const int r = static_cast<int>(std::ceil(radius * 2.f));
                for (int oy = -r; oy <= r; ++oy)
                    for (int ox = -r; ox <= r; ++ox)
                    {
                        const int px = static_cast<int>(sx) + ox;
                        const int py = static_cast<int>(sy) + oy;
                        const float d2 = (px + 0.5f - sx) * (px + 0.5f - sx) + (py + 0.5f - sy) * (py + 0.5f - sy);
                        canvas.add(px, py, starColour, (0.25f + 0.75f * brightness) * std::exp(-d2 / (radius * radius)));
                    }
                if (brightness > 0.75f)
                {
                    const float glint = 6.f + 10.f * brightness;
                    for (int k = -static_cast<int>(glint); k <= static_cast<int>(glint); ++k)
                    {
                        const float fade = 0.5f * (1.f - std::abs(static_cast<float>(k)) / glint);
                        canvas.add(static_cast<int>(sx) + k, static_cast<int>(sy), starColour, fade);
                        canvas.add(static_cast<int>(sx), static_cast<int>(sy) + k, starColour, fade);
                    }
                }
            }

            if (title)
                drawWordmark(canvas, "JEDIWIND", fw * 0.5f, fh * 0.26f, fw / 90.f);
        }

        ThemePart partFromSuffix(std::string_view suffix)
        {
            std::string s(suffix);
            const std::string corner = "_corner";
            if (s.size() > corner.size() && s.compare(s.size() - corner.size(), corner.size(), corner) == 0)
                s.resize(s.size() - corner.size());
            if (s == "top")
                return ThemePart::Top;
            if (s == "bottom")
                return ThemePart::Bottom;
            if (s == "left")
                return ThemePart::Left;
            if (s == "right")
                return ThemePart::Right;
            if (s == "top_left")
                return ThemePart::TopLeft;
            if (s == "top_right")
                return ThemePart::TopRight;
            if (s == "bottom_left")
                return ThemePart::BottomLeft;
            if (s == "bottom_right")
                return ThemePart::BottomRight;
            if (s == "middle" || s == "center")
                return ThemePart::Middle;
            return ThemePart::Whole;
        }

        constexpr std::string_view sMenuButtons[] = { "return", "newgame", "savegame", "loadgame", "options", "credits",
            "exitgame" };
    }

    std::array<std::uint8_t, 4> ThemeImage::pixel(int x, int y) const
    {
        const std::size_t i = (static_cast<std::size_t>(y) * mWidth + x) * 4;
        return { mPixels[i], mPixels[i + 1], mPixels[i + 2], mPixels[i + 3] };
    }

    ThemeTexture classifyThemeTexture(std::string_view path)
    {
        const std::size_t slash = path.find_last_of('/');
        const std::string_view directory = slash == std::string_view::npos ? std::string_view() : path.substr(0, slash);
        std::string_view stem = slash == std::string_view::npos ? path : path.substr(slash + 1);
        const std::size_t dot = stem.find_last_of('.');
        if (dot != std::string_view::npos)
            stem = stem.substr(0, dot);

        ThemeTexture result;
        if (directory == "splash")
        {
            result.mKind = ThemeKind::Backdrop;
            std::uint32_t seed = 2166136261u;
            for (const char c : stem)
                seed = (seed ^ static_cast<unsigned char>(c)) * 16777619u;
            result.mSeed = seed;
            return result;
        }
        if (directory != "textures")
            return result;

        struct Prefix
        {
            std::string_view mPrefix;
            ThemeKind mKind;
        };
        constexpr Prefix frames[] = {
            { "menu_thin_border_", ThemeKind::ThinBorder },
            { "menu_thick_border_", ThemeKind::ThickBorder },
            { "menu_head_block_", ThemeKind::HeadBlock },
            { "menu_button_frame_", ThemeKind::ButtonFrame },
            { "menu_rightbuttonup_", ThemeKind::ButtonUp },
            { "menu_rightbuttondown_", ThemeKind::ButtonDown },
        };
        for (const Prefix& frame : frames)
            if (stem.starts_with(frame.mPrefix))
            {
                const ThemePart part = partFromSuffix(stem.substr(frame.mPrefix.size()));
                if (part == ThemePart::Whole)
                    return result;
                result.mKind = frame.mKind;
                result.mPart = part;
                return result;
            }

        if (stem == "menu_morrowind")
        {
            result.mKind = ThemeKind::Backdrop;
            result.mTitle = true;
            return result;
        }
        if (stem == "menu_bar_gray")
        {
            result.mKind = ThemeKind::Bar;
            return result;
        }
        if (stem == "target")
        {
            result.mKind = ThemeKind::Crosshair;
            return result;
        }
        constexpr std::string_view scroll = "omw_menu_scroll_";
        if (stem.starts_with(scroll))
        {
            const std::string_view which = stem.substr(scroll.size());
            if (which == "center_v" || which == "center_h")
            {
                result.mKind = ThemeKind::ScrollThumb;
                result.mPart = which == "center_v" ? ThemePart::Top : ThemePart::Left;
                return result;
            }
            const ThemePart part = which == "up" ? ThemePart::Top
                : which == "down"                ? ThemePart::Bottom
                : which == "left"                ? ThemePart::Left
                : which == "right"               ? ThemePart::Right
                                                 : ThemePart::Whole;
            if (part != ThemePart::Whole)
            {
                result.mKind = ThemeKind::ScrollArrow;
                result.mPart = part;
            }
            return result;
        }
        constexpr std::string_view menu = "menu_";
        if (stem.starts_with(menu))
        {
            std::string_view id = stem.substr(menu.size());
            ThemePart state = ThemePart::Whole;
            if (id.ends_with("_over"))
            {
                state = ThemePart::Over;
                id.remove_suffix(5);
            }
            else if (id.ends_with("_pressed"))
            {
                state = ThemePart::Pressed;
                id.remove_suffix(8);
            }
            if (std::find(std::begin(sMenuButtons), std::end(sMenuButtons), id) != std::end(sMenuButtons))
            {
                result.mKind = ThemeKind::MenuPlate;
                result.mPart = state;
            }
        }
        return result;
    }

    std::optional<ThemeImage> drawThemeTexture(const ThemeTexture& texture, int width, int height)
    {
        if (texture.mKind == ThemeKind::None || width <= 0 || height <= 0)
            return std::nullopt;
        Canvas canvas(width, height);
        switch (texture.mKind)
        {
            case ThemeKind::ThinBorder:
            case ThemeKind::ThickBorder:
            case ThemeKind::HeadBlock:
            case ThemeKind::ButtonFrame:
            case ThemeKind::ButtonUp:
            case ThemeKind::ButtonDown:
                drawFrame(canvas, texture.mKind, texture.mPart);
                break;
            case ThemeKind::Bar:
                drawBar(canvas);
                break;
            case ThemeKind::ScrollArrow:
                drawArrow(canvas, texture.mPart);
                break;
            case ThemeKind::ScrollThumb:
                drawThumb(canvas, texture.mPart == ThemePart::Top);
                break;
            case ThemeKind::Crosshair:
                drawCrosshair(canvas);
                break;
            case ThemeKind::MenuPlate:
                drawMenuPlate(canvas, texture.mPart);
                break;
            case ThemeKind::Backdrop:
                drawBackdrop(canvas, texture.mTitle, texture.mSeed);
                break;
            case ThemeKind::None:
                return std::nullopt;
        }
        return canvas.image();
    }

    const std::vector<std::pair<std::string_view, std::string_view>>& themeFontColours()
    {
        static const std::vector<std::pair<std::string_view, std::string_view>> colours = {
            { "FontColor_color_normal", "196,212,228" },
            { "FontColor_color_normal_over", "255,214,140" },
            { "FontColor_color_normal_pressed", "255,255,255" },
            { "FontColor_color_active", "255,176,64" },
            { "FontColor_color_active_over", "255,214,140" },
            { "FontColor_color_active_pressed", "255,255,255" },
            { "FontColor_color_disabled", "104,116,132" },
            { "FontColor_color_disabled_over", "140,152,168" },
            { "FontColor_color_disabled_pressed", "160,172,188" },
            { "FontColor_color_link", "96,200,255" },
            { "FontColor_color_link_over", "170,230,255" },
            { "FontColor_color_link_pressed", "255,255,255" },
            { "FontColor_color_answer", "255,190,96" },
            { "FontColor_color_answer_over", "255,224,160" },
            { "FontColor_color_answer_pressed", "255,255,255" },
            { "FontColor_color_header", "255,184,72" },
            { "FontColor_color_notify", "220,236,250" },
            { "FontColor_color_big_normal", "196,212,228" },
            { "FontColor_color_big_normal_over", "255,214,140" },
            { "FontColor_color_big_normal_pressed", "255,255,255" },
            { "FontColor_color_big_link", "96,200,255" },
            { "FontColor_color_big_link_over", "170,230,255" },
            { "FontColor_color_big_link_pressed", "255,255,255" },
            { "FontColor_color_big_answer", "255,190,96" },
            { "FontColor_color_big_answer_over", "255,224,160" },
            { "FontColor_color_big_answer_pressed", "255,255,255" },
            { "FontColor_color_big_header", "255,184,72" },
            { "FontColor_color_big_notify", "220,236,250" },
            { "FontColor_color_background", "6,12,22" },
            { "FontColor_color_focus", "90,200,255" },
            { "FontColor_color_health", "226,64,72" },
            { "FontColor_color_magic", "64,142,255" },
            { "FontColor_color_fatigue", "72,214,150" },
            { "FontColor_color_misc", "0,204,255" },
            { "FontColor_color_weapon_fill", "255,176,64" },
            { "FontColor_color_magic_fill", "90,200,255" },
            { "FontColor_color_positive", "110,226,150" },
            { "FontColor_color_negative", "236,88,88" },
            { "FontColor_color_count", "230,236,244" },
        };
        return colours;
    }

    std::string_view menuCaptionKey(std::string_view buttonId)
    {
        if (buttonId == "return")
            return "MenuReturn";
        if (buttonId == "newgame")
            return "MenuNewGame";
        if (buttonId == "savegame")
            return "MenuSaveGame";
        if (buttonId == "loadgame")
            return "MenuLoadGame";
        if (buttonId == "options")
            return "MenuOptions";
        if (buttonId == "credits")
            return "MenuCredits";
        if (buttonId == "exitgame")
            return "MenuExitGame";
        return {};
    }
}
