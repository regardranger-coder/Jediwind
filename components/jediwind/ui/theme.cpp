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

        // The palette, by side (setThemeSide): the interface is a terminal
        // display, line art on a dark screen. Light: blue lines and blocks with
        // white highlights and red markers. Dark: red lines with amber markers.
        struct Palette
        {
            Rgb panel; ///< the screen: window and box fill
            Rgb steel; ///< filled blocks (title strips, buttons)
            Rgb steelLight; ///< lit blocks
            Rgb line; ///< the display's lines
            Rgb accent; ///< ticks, cut corners, title ends: the brightest lines
            Rgb select; ///< pressed and chosen buttons and tabs
            Rgb ice; ///< highlights (the crosshair's dot, the wordmark's core, moving lights)
            Rgb alert; ///< sparse warning markers
        };
        constexpr Palette sLightPalette{ { 0.012f, 0.028f, 0.065f }, { 0.05f, 0.16f, 0.42f }, { 0.20f, 0.48f, 0.95f },
            { 0.42f, 0.74f, 1.f }, { 0.90f, 0.96f, 1.f }, { 0.10f, 0.34f, 0.85f }, { 1.f, 1.f, 1.f },
            { 1.f, 0.22f, 0.18f } };
        constexpr Palette sDarkPalette{ { 0.060f, 0.008f, 0.008f }, { 0.36f, 0.03f, 0.025f }, { 0.85f, 0.10f, 0.07f },
            { 1.f, 0.22f, 0.15f }, { 1.f, 0.80f, 0.74f }, { 0.62f, 0.05f, 0.04f }, { 1.f, 0.92f, 0.90f },
            { 1.f, 0.72f, 0.20f } };
        bool sDarkSide = false;
        float sTime = 0.f; ///< seconds, for what moves (setThemeTime)
        const Palette& P()
        {
            return sDarkSide ? sDarkPalette : sLightPalette;
        }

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
            // Line art: a crisp line one or two pixels wide down the band's middle, the screen's dark beside it.
            const bool core = thickness <= 2 || c < std::max(0.34f, 1.01f / static_cast<float>(thickness));
            const Rgb beside = mix(P().panel, P().steel, 0.6f);
            switch (kind)
            {
                case ThemeKind::ThinBorder:
                    return { core ? P().line * 0.85f : beside, core ? 0.95f : 0.9f };
                case ThemeKind::ButtonFrame:
                    return { core ? P().line * 0.8f : P().panel, core ? 0.95f : 0.75f };
                case ThemeKind::ThickBorder:
                {
                    Rgb colour = core ? P().line : beside;
                    if (length >= 24)
                    {
                        // A ruler tick across the band, one per tile (more would crowd the line).
                        if (along < 1.5f)
                            colour = P().accent;
                        // A light that runs along the line, once per tile (setThemeTime moves it).
                        if (core)
                        {
                            float behind = std::fmod(sTime * 40.f - along, static_cast<float>(length));
                            if (behind < 0.f)
                                behind += static_cast<float>(length);
                            if (behind < 10.f)
                                colour = mix(colour, P().ice, 1.f - behind / 10.f);
                        }
                    }
                    return { colour, 0.96f };
                }
                case ThemeKind::HeadBlock:
                    if (part == ThemePart::Left || part == ThemePart::Right)
                        return { c < 0.5f ? P().accent : P().steel, 0.95f };
                    return { core ? P().line : P().steel, 0.92f };
                case ThemeKind::ButtonUp:
                    return { core ? P().line * 0.7f : P().steel * 0.6f, 0.9f };
                case ThemeKind::ButtonDown:
                    return { core ? P().accent : P().select, 0.95f };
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
                    return P().accent;
                default:
                    return P().line;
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
                            Rgb colour = P().panel;
                            float alpha = 0.88f;
                            const float scan = (y % 2 == 0) ? 1.f : 0.72f;
                            if (kind == ThemeKind::HeadBlock)
                            {
                                // A title strip: a filled block with scan lines, and one
                                // bright line that rolls down it (setThemeTime moves it).
                                colour = mix(P().steelLight, P().steel, 0.35f + 0.65f * v) * scan;
                                const int row = static_cast<int>(std::fmod(sTime * 14.f, static_cast<float>(h + 10)));
                                if (y == row)
                                    colour = mix(colour, P().ice, 0.55f);
                                else if (y == row - 1)
                                    colour = mix(colour, P().ice, 0.2f);
                                alpha = 0.92f;
                            }
                            else if (kind == ThemeKind::ButtonUp)
                                colour = P().steel * (0.75f * scan);
                            else if (kind == ThemeKind::ButtonDown)
                            {
                                colour = P().select * scan;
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
            // White, tinted by the skin's colour: a flat fill with scan lines.
            const int h = canvas.height();
            for (int y = 0; y < h; ++y)
            {
                float light = (y % 2 == 0) ? 1.f : 0.74f;
                if (y == h - 1 && h > 3)
                    light = 0.55f;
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
                    canvas.over(x, y, P().panel, 0.92f);
            drawBoxOutline(canvas, P().line, 0.6f);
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
            drawLine(canvas, pts[0][0], pts[0][1], pts[1][0], pts[1][1], width, P().line, 1.f);
            drawLine(canvas, pts[1][0], pts[1][1], pts[2][0], pts[2][1], width, P().line, 1.f);
        }

        void drawThumb(Canvas& canvas, bool vertical)
        {
            const int w = canvas.width();
            const int h = canvas.height();
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    canvas.over(x, y, mix(P().steel, P().steelLight, 0.35f) * (((vertical ? y : x) % 2 == 0) ? 1.f : 0.75f),
                        0.95f);
            drawBoxOutline(canvas, P().line, 0.85f);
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
            drawLine(canvas, cx - r2, cy, cx - r1, cy, width, P().line, 0.95f);
            drawLine(canvas, cx + r1, cy, cx + r2, cy, width, P().line, 0.95f);
            drawLine(canvas, cx, cy - r2, cx, cy - r1, width, P().line, 0.95f);
            drawLine(canvas, cx, cy + r1, cx, cy + r2, width, P().line, 0.95f);
            drawLine(canvas, cx, cy, cx, cy, width * 1.2f, P().ice, 1.f);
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
            Rgb fill = P().panel;
            float fillAlpha = 0.6f;
            if (state == ThemePart::Over)
            {
                fill = mix(P().panel, P().line, 0.2f);
                fillAlpha = 0.78f;
            }
            else if (state == ThemePart::Pressed)
            {
                fill = mix(P().panel, P().line, 0.38f);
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
                        canvas.over(x, y, P().line, 0.9f * (1.f - std::pow(std::abs(u * 2.f - 1.f), 3.f)));
                    if (state == ThemePart::Over || state == ThemePart::Pressed)
                    {
                        // Amber end caps.
                        const float fromLeft = (px - left) + (py - top) - chamfer;
                        const float fromRight = (right - px) + (bottom - py) - chamfer;
                        if (fromLeft < 3.f || fromRight < 3.f)
                            canvas.over(x, y, P().accent, 0.95f);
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
                    canvas.add(x, y, P().line, 0.32f * std::exp(-std::pow(d / glow, 2.f)));
                }
            for (const Stroke& s : strokes)
                drawLine(canvas, s.ax, s.ay, s.bx, s.by, width, P().ice, 1.f);
            // An underline that fades to the sides, with an amber mark in its middle.
            const float lineY = originY + 6.f * scale + 2.2f * scale;
            const float half = textWidth * 0.62f;
            for (int x = static_cast<int>(centreX - half); x <= static_cast<int>(centreX + half); ++x)
            {
                const float u = std::abs((static_cast<float>(x) - centreX) / half);
                canvas.over(x, static_cast<int>(lineY), P().line, 0.85f * (1.f - u * u));
            }
            drawLine(canvas, centreX - 2.f * scale, lineY + 0.5f, centreX + 2.f * scale, lineY + 0.5f,
                std::max(2.f, 0.35f * scale), P().accent, 1.f, 0.8f * scale);
        }

        void drawDisc(Canvas& canvas, float cx, float cy, float r, const Rgb& colour, float alpha, float glow);

        void fillRect(Canvas& canvas, float x0, float y0, float x1, float y1, const Rgb& colour, float alpha)
        {
            const int left = std::max(0, static_cast<int>(std::floor(x0)));
            const int right = std::min(canvas.width(), static_cast<int>(std::ceil(x1)));
            const int top = std::max(0, static_cast<int>(std::floor(y0)));
            const int bottom = std::min(canvas.height(), static_cast<int>(std::ceil(y1)));
            for (int y = top; y < bottom; ++y)
                for (int x = left; x < right; ++x)
                    canvas.over(x, y, colour, alpha);
        }

        void drawRing(Canvas& canvas, float cx, float cy, float r, float width, const Rgb& colour, float alpha)
        {
            const float reach = r + width + 1.f;
            const int x0 = std::max(0, static_cast<int>(cx - reach));
            const int x1 = std::min(canvas.width() - 1, static_cast<int>(cx + reach));
            const int y0 = std::max(0, static_cast<int>(cy - reach));
            const int y1 = std::min(canvas.height() - 1, static_cast<int>(cy + reach));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float d
                        = std::abs(std::hypot(static_cast<float>(x) + 0.5f - cx, static_cast<float>(y) + 0.5f - cy) - r);
                    canvas.over(x, y, colour, alpha * smoothstep(width * 0.5f + 0.6f, width * 0.5f - 0.6f, d));
                }
        }

        /// A made-up readout: a row of glyphs, each a few strokes between the points
        /// of a 3 x 4 grid picked by the seed. They belong to no alphabet.
        void drawReadout(Canvas& canvas, float x, float y, int glyphs, float size, const Rgb& colour, float alpha,
            unsigned seed)
        {
            for (int g = 0; g < glyphs; ++g)
            {
                const float ox = x + static_cast<float>(g) * size * 1.5f;
                const int strokes = 2 + static_cast<int>(hash(static_cast<std::uint32_t>(g), 1u, seed) % 3u);
                for (int s = 0; s < strokes; ++s)
                {
                    const std::uint32_t r = hash(static_cast<std::uint32_t>(g), static_cast<std::uint32_t>(s) + 7u, seed);
                    const float ax = static_cast<float>(r % 3u) * 0.5f;
                    const float ay = static_cast<float>((r >> 4) % 4u) / 3.f;
                    // Each stroke runs along the grid or across one cell of it.
                    const bool flat = ((r >> 8) & 1u) != 0;
                    const float bx = flat ? 1.f - ax : ax + (((r >> 9) & 1u) != 0 ? 0.5f : 0.f);
                    const float by = flat ? ay : 1.f - ay;
                    drawLine(canvas, ox + ax * size, y + ay * size * 1.3f, ox + std::min(bx, 1.f) * size,
                        y + by * size * 1.3f, std::max(1.f, size * 0.16f), colour, alpha);
                }
            }
        }

        /// Loading screens and the stock main menu's background: a terminal's
        /// display. Lines, blocks, rulers, a sweep scope, a row of meters and
        /// made-up readouts, placed by the seed; Jediwind's own composition.
        void drawBackdrop(Canvas& canvas, bool title, unsigned seed)
        {
            const int w = canvas.width();
            const int h = canvas.height();
            const float fw = static_cast<float>(w);
            const float fh = static_cast<float>(h);
            const float unit = std::max(1.f, fh / 540.f); // a hairline
            const int scanRow = std::max(1, static_cast<int>(std::lround(unit)));
            auto rnd = [seed](unsigned i, unsigned k) { return hashUnit(i, k, seed); };
            const Rgb line = P().line;
            const Rgb block = mix(P().steel, P().steelLight, 0.3f);
            const Rgb bright = P().accent;
            const Rgb alert = P().alert;

            // The screen: nearly black, lit a little in the middle, with scan lines.
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const float ex = (static_cast<float>(x) / fw) * 2.f - 1.f;
                    const float ey = (static_cast<float>(y) / fh) * 2.f - 1.f;
                    const float glow = 1.f - std::min(1.f, (ex * ex + ey * ey) * 0.55f);
                    Rgb colour = mix(P().panel * 0.3f, P().panel * 1.4f + P().steel * 0.10f, glow);
                    if ((y / scanRow) % 2 == 1)
                        colour = colour * 0.78f;
                    canvas.over(x, y, colour, 1.f);
                }

            const float top = fh * 0.06f;
            const float fieldBottom = fh * 0.70f;
            const float left = fw * 0.04f;
            const float right = fw * 0.96f;

            // A faint grid.
            for (float gx = left; gx < right; gx += 60.f * unit)
                fillRect(canvas, gx, top, gx + unit, fieldBottom, line, 0.07f);
            for (float gy = top; gy < fieldBottom; gy += 60.f * unit)
                fillRect(canvas, left, gy, right, gy + unit, line, 0.07f);

            // Filled blocks under the lines.
            for (unsigned i = 0; i < 12; ++i)
            {
                const float bw = fw * (0.04f + 0.10f * rnd(i, 61));
                const float bh = unit * (8.f + 24.f * rnd(i, 62));
                const float bx = left + (right - left - bw) * rnd(i, 63);
                const float by = top + (fieldBottom - top - bh) * rnd(i, 64);
                fillRect(canvas, bx, by, bx + bw, by + bh, block, 0.40f + 0.40f * rnd(i, 65));
            }

            // Long horizontal lines, and one tight bundle of them.
            for (unsigned i = 0; i < 18; ++i)
            {
                const float y = top + (fieldBottom - top) * rnd(i, 1);
                const float x0 = left + (right - left) * 0.4f * rnd(i, 2);
                const float x1 = left + (right - left) * (0.55f + 0.45f * rnd(i, 3));
                fillRect(canvas, x0, y, x1, y + unit, line, 0.25f + 0.55f * rnd(i, 4));
            }
            const float bundleY = top + (fieldBottom - top) * (0.15f + 0.3f * rnd(0, 5));
            for (int i = 0; i < 7; ++i)
                fillRect(canvas, left, bundleY + static_cast<float>(i) * 5.f * unit, right,
                    bundleY + static_cast<float>(i) * 5.f * unit + unit, i == 3 ? bright : line, i == 3 ? 0.9f : 0.6f);

            // A bundle of vertical lines, the middle one marked at both ends.
            const float columnX = left + (right - left) * (0.40f + 0.25f * rnd(0, 6));
            for (int i = 0; i < 9; ++i)
            {
                const float x = columnX + static_cast<float>(i) * 5.f * unit;
                fillRect(canvas, x, top, x + unit, fieldBottom, i == 4 ? bright : line, i == 4 ? 0.95f : 0.5f);
            }
            const float markX = columnX + 20.5f * unit;
            for (int i = 0; i < static_cast<int>(9.f * unit); ++i)
            {
                const float half = (9.f * unit - static_cast<float>(i)) * 0.6f;
                fillRect(canvas, markX - half, top + static_cast<float>(i), markX + half, top + static_cast<float>(i) + 1.f,
                    bright, 1.f);
                fillRect(canvas, markX - half, fieldBottom - static_cast<float>(i) - 1.f, markX + half,
                    fieldBottom - static_cast<float>(i), bright, 1.f);
            }

            // Brackets: tall lines with a foot at each end.
            for (unsigned i = 0; i < 3; ++i)
            {
                const float x = left + (right - left) * (0.08f + 0.84f * rnd(i, 8));
                const float foot = (rnd(i, 9) < 0.5f ? -10.f : 10.f) * unit;
                fillRect(canvas, x, top, x + 1.5f * unit, fieldBottom, line, 0.85f);
                fillRect(canvas, std::min(x, x + foot), top, std::max(x, x + foot), top + 1.5f * unit, line, 0.85f);
                fillRect(canvas, std::min(x, x + foot), fieldBottom - 1.5f * unit, std::max(x, x + foot), fieldBottom, line,
                    0.85f);
            }

            // Two long diagonals that cross, with a target mark where they meet.
            const float ax = left + (right - left) * 0.3f * rnd(0, 10);
            const float ay = top + (fieldBottom - top) * (0.75f + 0.25f * rnd(0, 11));
            const float bx = right;
            const float by = top + (fieldBottom - top) * (0.1f + 0.25f * rnd(0, 12));
            const float cx = left + (right - left) * (0.45f + 0.2f * rnd(0, 13));
            const float cy = top;
            const float dx = right;
            const float dy = top + (fieldBottom - top) * (0.5f + 0.3f * rnd(0, 14));
            drawLine(canvas, ax, ay, bx, by, 1.4f * unit, line, 0.75f);
            drawLine(canvas, cx, cy, dx, dy, 1.4f * unit, line, 0.75f);
            {
                // Where a*(1-t) + b*t meets c*(1-s) + d*s.
                const float rx = bx - ax, ry = by - ay, sx = dx - cx, sy = dy - cy;
                const float det = rx * sy - ry * sx;
                if (std::abs(det) > 1e-3f)
                {
                    const float t = ((cx - ax) * sy - (cy - ay) * sx) / det;
                    if (t > 0.f && t < 1.f)
                    {
                        const float mx = ax + rx * t, my = ay + ry * t;
                        drawRing(canvas, mx, my, 11.f * unit, 3.f * unit, bright, 1.f);
                        drawRing(canvas, mx, my, 4.f * unit, 2.f * unit, bright, 1.f);
                        fillRect(canvas, mx - 20.f * unit, my - unit, mx - 14.f * unit, my + unit, bright, 1.f);
                        fillRect(canvas, mx + 14.f * unit, my - unit, mx + 20.f * unit, my + unit, bright, 1.f);
                    }
                }
            }

            // A sweep scope: rings, a cross, ticks round the rim, a fading sweep and a few returns.
            const float scopeR = fh * 0.17f;
            const float scopeX = left + scopeR + (right - left - 2.f * scopeR) * rnd(0, 20);
            const float scopeY = top + scopeR + (fieldBottom - top - 2.f * scopeR) * rnd(0, 21);
            const float sweep = 6.2832f * rnd(0, 22);
            for (int y = static_cast<int>(scopeY - scopeR); y <= static_cast<int>(scopeY + scopeR); ++y)
                for (int x = static_cast<int>(scopeX - scopeR); x <= static_cast<int>(scopeX + scopeR); ++x)
                {
                    const float px = static_cast<float>(x) + 0.5f - scopeX;
                    const float py = static_cast<float>(y) + 0.5f - scopeY;
                    if (px * px + py * py > scopeR * scopeR)
                        continue;
                    canvas.over(x, y, P().panel * 0.5f, 0.85f);
                    float behind = std::fmod(sweep - std::atan2(py, px) + 12.5664f, 6.2832f);
                    if (behind < 1.1f)
                        canvas.add(x, y, line, 0.30f * (1.f - behind / 1.1f));
                }
            for (const float f : { 1.f, 0.66f, 0.33f })
                drawRing(canvas, scopeX, scopeY, scopeR * f, 1.2f * unit, line, f == 1.f ? 0.95f : 0.6f);
            fillRect(canvas, scopeX - scopeR, scopeY, scopeX + scopeR, scopeY + unit, line, 0.5f);
            fillRect(canvas, scopeX, scopeY - scopeR, scopeX + unit, scopeY + scopeR, line, 0.5f);
            for (int i = 0; i < 24; ++i)
            {
                const float a = static_cast<float>(i) * 0.2618f;
                const float r1 = scopeR * (i % 3 == 0 ? 1.10f : 1.05f);
                drawLine(canvas, scopeX + scopeR * std::cos(a), scopeY + scopeR * std::sin(a), scopeX + r1 * std::cos(a),
                    scopeY + r1 * std::sin(a), 1.2f * unit, line, 0.8f);
            }
            for (unsigned i = 0; i < 5; ++i)
            {
                const float a = 6.2832f * rnd(i, 23);
                const float r = scopeR * (0.2f + 0.7f * rnd(i, 24));
                drawDisc(canvas, scopeX + r * std::cos(a), scopeY + r * std::sin(a), 2.2f * unit, i == 0 ? alert : bright,
                    1.f, 2.f * unit);
            }

            // Warning markers: two chevrons, point to point.
            for (unsigned i = 0; i < 4; ++i)
            {
                const float mx = left + (right - left) * rnd(i, 30);
                const float my = top + (fieldBottom - top) * rnd(i, 31);
                const float s = 5.f * unit;
                drawLine(canvas, mx - s, my - s * 0.4f, mx, my - s * 1.3f, 1.6f * unit, alert, 1.f);
                drawLine(canvas, mx + s, my - s * 0.4f, mx, my - s * 1.3f, 1.6f * unit, alert, 1.f);
                drawLine(canvas, mx - s, my + s * 0.4f, mx, my + s * 1.3f, 1.6f * unit, alert, 1.f);
                drawLine(canvas, mx + s, my + s * 0.4f, mx, my + s * 1.3f, 1.6f * unit, alert, 1.f);
            }

            // Made-up readouts down the right side.
            for (unsigned i = 0; i < 6; ++i)
            {
                const float y = top + (fieldBottom - top) * (0.05f + 0.16f * static_cast<float>(i));
                drawReadout(canvas, right - 70.f * unit, y, 3 + static_cast<int>(rnd(i, 40) * 3.f), 7.f * unit, bright, 0.9f,
                    seed + i * 31u);
                fillRect(canvas, right - 84.f * unit, y + 3.f * unit, right - 76.f * unit, y + 4.f * unit + unit, line, 0.8f);
            }

            // The console strip along the bottom: boxed meters, lamps and columns.
            const float stripTop = fh * 0.745f;
            const float stripBottom = fh * 0.95f;
            fillRect(canvas, left, stripTop - 8.f * unit, right, stripTop - 8.f * unit + unit, line, 0.6f);
            const int panels = 6;
            const float panelW = (right - left) / static_cast<float>(panels);
            for (int p = 0; p < panels; ++p)
            {
                const auto up = static_cast<unsigned>(p);
                const float x0 = left + static_cast<float>(p) * panelW + 6.f * unit;
                const float x1 = x0 + panelW * 0.62f;
                const float y0 = stripTop + (rnd(up, 50) < 0.5f ? 0.f : 12.f * unit);
                const float y1 = y0 + (stripBottom - stripTop) * 0.5f;
                // The box, a filled band along its top, and thin strokes inside.
                fillRect(canvas, x0, y0, x1, y0 + unit, line, 0.9f);
                fillRect(canvas, x0, y1, x1, y1 + unit, line, 0.9f);
                fillRect(canvas, x0, y0, x0 + unit, y1, line, 0.9f);
                fillRect(canvas, x1, y0, x1 + unit, y1 + unit, line, 0.9f);
                fillRect(canvas, x0 + 3.f * unit, y0 + 3.f * unit, x1 - 2.f * unit, y0 + 9.f * unit, block, 0.9f);
                const int strokes = 5 + static_cast<int>(rnd(up, 51) * 9.f);
                for (int s = 0; s < strokes; ++s)
                {
                    const float sx = x0 + (x1 - x0) * (0.06f + 0.9f * rnd(up * 16u + static_cast<unsigned>(s), 52));
                    fillRect(canvas, sx, y0 + 11.f * unit, sx + unit, y1 - 2.f * unit, bright, 0.9f);
                }
                // Lamps and columns beside and below it.
                for (int k = 0; k < 4; ++k)
                {
                    const float roll = rnd(up * 8u + static_cast<unsigned>(k), 53);
                    const float lx = x1 + 8.f * unit + static_cast<float>(k % 2) * 9.f * unit;
                    const float ly = y0 + 2.f * unit + static_cast<float>(k / 2) * 9.f * unit;
                    fillRect(canvas, lx, ly, lx + 5.f * unit, ly + 5.f * unit, roll < 0.15f ? alert : roll < 0.6f ? bright : block,
                        1.f);
                }
                for (int k = 0; k < 4; ++k)
                {
                    const float ch = (stripBottom - y1) * (0.25f + 0.6f * rnd(up * 8u + static_cast<unsigned>(k), 54));
                    const float colX = x0 + static_cast<float>(k) * 11.f * unit;
                    fillRect(canvas, colX, stripBottom - ch, colX + 6.f * unit, stripBottom, block, 0.95f);
                }
            }

            // A frame round the whole display, corners cut.
            const float m = fh * 0.025f;
            const float cut = fh * 0.05f;
            const float fx0 = m, fy0 = m, fx1 = fw - m, fy1 = fh - m;
            const float fwid = 1.6f * unit;
            drawLine(canvas, fx0 + cut, fy0, fx1 - cut, fy0, fwid, line, 0.9f);
            drawLine(canvas, fx1 - cut, fy0, fx1, fy0 + cut, fwid, bright, 0.9f);
            drawLine(canvas, fx1, fy0 + cut, fx1, fy1 - cut, fwid, line, 0.9f);
            drawLine(canvas, fx1, fy1 - cut, fx1 - cut, fy1, fwid, bright, 0.9f);
            drawLine(canvas, fx1 - cut, fy1, fx0 + cut, fy1, fwid, line, 0.9f);
            drawLine(canvas, fx0 + cut, fy1, fx0, fy1 - cut, fwid, bright, 0.9f);
            drawLine(canvas, fx0, fy1 - cut, fx0, fy0 + cut, fwid, line, 0.9f);
            drawLine(canvas, fx0, fy0 + cut, fx0 + cut, fy0, fwid, bright, 0.9f);

            if (title)
            {
                // A cleared band behind the wordmark.
                fillRect(canvas, fw * 0.14f, fh * 0.14f, fw * 0.86f, fh * 0.40f, P().panel * 0.4f, 0.9f);
                drawWordmark(canvas, "JEDIWIND", fw * 0.5f, fh * 0.26f, fw / 90.f);
            }
        }

        // ---- The HUD's own art (scripts/jediwind/hud.lua) ----

        constexpr Rgb sWhite{ 1.f, 1.f, 1.f };

        void drawDisc(Canvas& canvas, float cx, float cy, float r, const Rgb& colour, float alpha, float glow)
        {
            const float reach = r + 2.5f * glow + 1.f;
            for (int y = static_cast<int>(cy - reach); y <= static_cast<int>(cy + reach); ++y)
                for (int x = static_cast<int>(cx - reach); x <= static_cast<int>(cx + reach); ++x)
                {
                    const float d = std::hypot(static_cast<float>(x) + 0.5f - cx, static_cast<float>(y) + 0.5f - cy) - r;
                    if (glow > 0.f && d > 0.f)
                        canvas.add(x, y, colour, alpha * 0.45f * std::exp(-std::pow(d / glow, 2.f)));
                    canvas.over(x, y, colour, alpha * smoothstep(0.6f, -0.6f, d));
                }
        }

        /// Polyline through points (x, y pairs), each segment a glowing line.
        void drawPath(Canvas& canvas, std::initializer_list<float> points, float width, float glow)
        {
            const std::vector<float> p(points);
            for (std::size_t i = 0; i + 3 < p.size(); i += 2)
                drawLine(canvas, p[i], p[i + 1], p[i + 2], p[i + 3], width, sWhite, 1.f, glow);
        }

        /// Arc around (cx, cy) from angle a0 to a1 (radians; y down, 0 points right).
        void drawArc(Canvas& canvas, float cx, float cy, float r, float a0, float a1, float width, float glow)
        {
            const int steps = std::max(4, static_cast<int>(std::abs(a1 - a0) * r / 3.f));
            for (int i = 0; i < steps; ++i)
            {
                const float t0 = a0 + (a1 - a0) * i / steps;
                const float t1 = a0 + (a1 - a0) * (i + 1) / steps;
                drawLine(canvas, cx + r * std::cos(t0), cy + r * std::sin(t0), cx + r * std::cos(t1),
                    cy + r * std::sin(t1), width, sWhite, 1.f, glow);
            }
        }

        /// A frame for the HUD's panels, a terminal's readout box: the dark
        /// screen inside one thin line, corners cut, with a brighter bracket
        /// inside each corner that slowly pulses (setThemeTime). Light: blue;
        /// dark: red. Sliced 16 / 16 / 16: the brackets stay in the corners.
        void drawHudFrame(Canvas& canvas, bool dark)
        {
            const Palette& p = dark ? sDarkPalette : sLightPalette;
            const float w = static_cast<float>(canvas.width());
            const float h = static_cast<float>(canvas.height());
            const float pulse = 0.5f + 0.5f * std::sin(sTime * 2.4f);
            const Rgb bracket = mix(p.line, p.accent, 0.35f + 0.65f * pulse);
            for (int y = 0; y < canvas.height(); ++y)
                for (int x = 0; x < canvas.width(); ++x)
                {
                    const float px = static_cast<float>(x) + 0.5f;
                    const float py = static_cast<float>(y) + 0.5f;
                    const float cornerX = std::min(px, w - px);
                    const float cornerY = std::min(py, h - py);
                    const float inset = std::min(std::min(cornerX, cornerY), (cornerX + cornerY - 7.f) * 0.7071f);
                    if (inset < 1.f)
                        continue;
                    if (inset < 2.2f)
                    {
                        canvas.over(x, y, p.line, 0.95f);
                        continue;
                    }
                    canvas.over(x, y, p.panel, 0.80f);
                    canvas.add(x, y, p.line, 0.22f * std::exp(-(inset - 2.2f) / 2.2f));
                    if (inset >= 4.f && inset < 6.f && cornerX < 15.f && cornerY < 15.f)
                        canvas.over(x, y, bracket, 0.95f);
                }
        }

        /// Light side: a sun with twelve rays and a swept wing to each side.
        /// Dark side: an angular sigil, a long diamond under a hooked bar and two
        /// horns. Both Jediwind's own designs, drawn white to be tinted.
        void drawHudEmblem(Canvas& canvas, bool dark)
        {
            const float s = static_cast<float>(canvas.width()) / 128.f;
            const float glow = 3.f * s;
            if (!dark)
            {
                drawDisc(canvas, 64 * s, 52 * s, 11 * s, sWhite, 1.f, glow);
                for (int i = 0; i < 12; ++i)
                {
                    const float a = -1.5708f + i * 0.5236f;
                    if (i >= 5 && i <= 7)
                        continue; // none straight down
                    const float r1 = (i % 2 == 0 ? 31.f : 25.f) * s;
                    drawLine(canvas, 64 * s + 16 * s * std::cos(a), 52 * s + 16 * s * std::sin(a),
                        64 * s + r1 * std::cos(a), 52 * s + r1 * std::sin(a), (i % 2 == 0 ? 3.2f : 2.2f) * s, sWhite,
                        1.f, glow);
                }
                for (const float side : { -1.f, 1.f })
                    for (int k = 0; k < 4; ++k)
                    {
                        // A feather: a curve from beside the sun up and out, shorter lower down.
                        const float x0 = 64 + side * (20 + k * 2), y0 = 66 + k * 7.f;
                        const float cx = 64 + side * (46 - k * 2), cy = 70 + k * 6.f;
                        const float x1 = 64 + side * (60 - k * 6), y1 = 34 + k * 15.f;
                        float px = x0, py = y0;
                        for (int i = 1; i <= 12; ++i)
                        {
                            const float t = i / 12.f;
                            const float qx = (1 - t) * (1 - t) * x0 + 2 * (1 - t) * t * cx + t * t * x1;
                            const float qy = (1 - t) * (1 - t) * y0 + 2 * (1 - t) * t * cy + t * t * y1;
                            drawLine(canvas, px * s, py * s, qx * s, qy * s, (3.4f - k * 0.5f) * (1.f - 0.5f * t) * s,
                                sWhite, 1.f, glow);
                            px = qx;
                            py = qy;
                        }
                    }
                drawPath(canvas, { 64 * s, 98 * s, 70 * s, 106 * s, 64 * s, 114 * s, 58 * s, 106 * s, 64 * s, 98 * s },
                    2.4f * s, glow);
            }
            else
            {
                drawPath(canvas,
                    { 64 * s, 22 * s, 80 * s, 60 * s, 64 * s, 112 * s, 48 * s, 60 * s, 64 * s, 22 * s }, 3.4f * s,
                    glow);
                drawPath(canvas, { 34 * s, 66 * s, 24 * s, 52 * s, 104 * s, 52 * s, 94 * s, 66 * s }, 3.4f * s, glow);
                drawPath(canvas, { 56 * s, 38 * s, 42 * s, 12 * s }, 3.f * s, glow);
                drawPath(canvas, { 72 * s, 38 * s, 86 * s, 12 * s }, 3.f * s, glow);
                drawDisc(canvas, 64 * s, 66 * s, 5 * s, sWhite, 1.f, glow);
            }
        }

        const std::vector<std::string_view> sGlyphNames = { "push", "pull", "jump", "heal", "speed", "sense",
            "mindtrick", "protect", "absorb", "grip", "lightning", "drain", "rage", "saberthrow" };

        /// A plain symbol for each Force power (Jediwind's own), on a 64 x 64 grid.
        void drawHudGlyph(Canvas& canvas, int glyph)
        {
            const float w = 3.4f;
            const float g = 2.2f;
            const float pi = 3.14159265f;
            switch (glyph)
            {
                case 0: // push: an arrow outwards through widening waves
                    drawPath(canvas, { 8, 32, 30, 32 }, w, g);
                    drawPath(canvas, { 22, 24, 30, 32, 22, 40 }, w, g);
                    for (const float r : { 12.f, 20.f, 28.f })
                        drawArc(canvas, 26, 32, r, -0.75f, 0.75f, w * 0.8f, g);
                    break;
                case 1: // pull: waves closing in on an arrow pointing back
                    drawPath(canvas, { 56, 32, 30, 32 }, w, g);
                    drawPath(canvas, { 38, 24, 30, 32, 38, 40 }, w, g);
                    for (const float r : { 12.f, 20.f, 28.f })
                        drawArc(canvas, 18, 32, r, -0.75f, 0.75f, w * 0.8f, g);
                    break;
                case 2: // jump: an arrow up from the ground
                    drawPath(canvas, { 32, 50, 32, 12 }, w, g);
                    drawPath(canvas, { 22, 22, 32, 12, 42, 22 }, w, g);
                    drawPath(canvas, { 14, 56, 50, 56 }, w, g);
                    break;
                case 3: // heal: a cross
                    drawPath(canvas, { 32, 12, 32, 52 }, 8.f, g);
                    drawPath(canvas, { 12, 32, 52, 32 }, 8.f, g);
                    break;
                case 4: // speed: double chevron with trailing lines
                    drawPath(canvas, { 24, 16, 38, 32, 24, 48 }, w, g);
                    drawPath(canvas, { 36, 16, 50, 32, 36, 48 }, w, g);
                    drawPath(canvas, { 6, 24, 16, 24 }, w * 0.7f, g);
                    drawPath(canvas, { 4, 32, 18, 32 }, w * 0.7f, g);
                    drawPath(canvas, { 6, 40, 16, 40 }, w * 0.7f, g);
                    break;
                case 5: // sense: an eye
                    drawArc(canvas, 32, 54, 30, -pi * 0.78f, -pi * 0.22f, w, g);
                    drawArc(canvas, 32, 10, 30, pi * 0.22f, pi * 0.78f, w, g);
                    drawDisc(canvas, 32, 32, 6.f, sWhite, 1.f, g);
                    break;
                case 6: // mind trick: a spiral
                {
                    float px = 32, py = 32;
                    for (int i = 1; i <= 80; ++i)
                    {
                        const float t = i * 4.f * pi / 80.f;
                        const float r = 2.f + 1.95f * t;
                        const float qx = 32 + r * std::cos(t), qy = 32 + r * std::sin(t);
                        drawLine(canvas, px, py, qx, qy, w * 0.85f, sWhite, 1.f, g);
                        px = qx;
                        py = qy;
                    }
                    break;
                }
                case 7: // protect: a shield
                    drawPath(canvas, { 14, 12, 50, 12, 50, 32, 32, 54, 14, 32, 14, 12 }, w, g);
                    drawPath(canvas, { 32, 18, 32, 44 }, w * 0.7f, g);
                    break;
                case 8: // absorb: a ring taking in four arrows
                    drawArc(canvas, 32, 32, 24, 0.f, 2.f * pi, w, g);
                    for (int i = 0; i < 4; ++i)
                    {
                        const float a = pi * 0.25f + i * pi * 0.5f;
                        const float c = std::cos(a), s = std::sin(a);
                        drawLine(canvas, 32 + 18 * c, 32 + 18 * s, 32 + 8 * c, 32 + 8 * s, w * 0.8f, sWhite, 1.f, g);
                    }
                    drawDisc(canvas, 32, 32, 4.f, sWhite, 1.f, g);
                    break;
                case 9: // grip: three hooked claws over a ring
                    drawArc(canvas, 32, 44, 10, 0.f, 2.f * pi, w, g);
                    drawPath(canvas, { 20, 36, 14, 14, 22, 8 }, w, g);
                    drawPath(canvas, { 32, 32, 32, 8, 40, 6 }, w, g);
                    drawPath(canvas, { 44, 36, 50, 14, 42, 8 }, w, g);
                    break;
                case 10: // lightning: a forked bolt
                    drawPath(canvas, { 42, 4, 22, 32, 36, 32, 20, 60 }, w, g);
                    drawPath(canvas, { 30, 44, 42, 50 }, w * 0.6f, g);
                    break;
                case 11: // drain: three streams into a point
                    drawPath(canvas, { 10, 10, 32, 46 }, w * 0.8f, g);
                    drawPath(canvas, { 32, 6, 32, 46 }, w * 0.8f, g);
                    drawPath(canvas, { 54, 10, 32, 46 }, w * 0.8f, g);
                    drawDisc(canvas, 32, 50, 6.f, sWhite, 1.f, g);
                    break;
                case 12: // rage: a flame
                    drawPath(canvas,
                        { 32, 6, 44, 26, 40, 30, 50, 42, 42, 58, 22, 58, 14, 42, 24, 30, 20, 26, 32, 6 }, w, g);
                    drawPath(canvas, { 32, 30, 38, 44, 32, 52, 26, 44, 32, 30 }, w * 0.7f, g);
                    break;
                case 13: // saber throw: a blade in a turning arc
                    drawPath(canvas, { 20, 44, 48, 16 }, w, g);
                    drawPath(canvas, { 12, 52, 20, 44 }, w * 1.8f, g);
                    drawArc(canvas, 32, 32, 26, pi * 0.3f, pi * 1.4f, w * 0.7f, g);
                    break;
                default:
                    break;
            }
        }

        /// A meter's fill, white to be tinted, tiled along the meter: a
        /// segment six pixels wide with scan lines, then a gap of two.
        void drawHudBar(Canvas& canvas)
        {
            const int h = canvas.height();
            const int w = canvas.width();
            for (int y = 0; y < h; ++y)
            {
                const float v = (y % 2 == 0) ? 1.f : 0.78f;
                for (int x = 0; x < w - w / 4; ++x)
                    canvas.over(x, y, sWhite * v, 1.f);
            }
        }

        /// Scan lines over a window's or a HUD panel's screen, tiled: every
        /// third row darkened, and a faint band of light that rolls down the
        /// tile (setThemeTime) as a display's refresh does.
        void drawScanlines(Canvas& canvas)
        {
            const int h = canvas.height();
            const float band = std::fmod(sTime * 22.f, static_cast<float>(h));
            // The whole display flickers a little, a step at a time.
            const float flicker = 0.85f + 0.15f * hashUnit(static_cast<std::uint32_t>(sTime * 15.f), 3u, 77u);
            for (int y = 0; y < h; ++y)
            {
                float away = std::abs(static_cast<float>(y) + 0.5f - band);
                away = std::min(away, static_cast<float>(h) - away);
                const float light = 0.10f * flicker * std::exp(-std::pow(away / 6.f, 2.f));
                for (int x = 0; x < canvas.width(); ++x)
                {
                    if (y % 3 == 2)
                        canvas.over(x, y, Rgb{ 0.f, 0.f, 0.f }, 0.24f);
                    canvas.add(x, y, P().line, light);
                }
            }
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
        if (directory == "textures/jediwind")
        {
            if (stem == "hud_frame_light" || stem == "hud_frame_dark")
                result.mKind = ThemeKind::HudFrame;
            else if (stem == "emblem_light" || stem == "emblem_dark")
                result.mKind = ThemeKind::HudEmblem;
            else if (stem == "emblem_window" || stem == "emblem_watermark")
            {
                result.mKind = ThemeKind::HudEmblem;
                result.mSideEmblem = stem == "emblem_window" ? 1 : 2;
            }
            else if (stem == "hud_bar")
                result.mKind = ThemeKind::HudBar;
            else if (stem == "scanlines_window" || stem == "scanlines_hud")
            {
                result.mKind = ThemeKind::Scanlines;
                result.mWindowOnly = stem == "scanlines_window";
            }
            else if (stem.starts_with("glyph_"))
            {
                const auto found = std::find(sGlyphNames.begin(), sGlyphNames.end(), stem.substr(6));
                if (found != sGlyphNames.end())
                {
                    result.mKind = ThemeKind::HudGlyph;
                    result.mGlyph = static_cast<int>(found - sGlyphNames.begin());
                }
            }
            result.mDark = stem.ends_with("_dark");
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

    void setThemeSide(bool dark)
    {
        sDarkSide = dark;
    }

    bool themeSideDark()
    {
        return sDarkSide;
    }

    bool dependsOnSide(const ThemeTexture& texture)
    {
        switch (texture.mKind)
        {
            case ThemeKind::ThinBorder:
            case ThemeKind::ThickBorder:
            case ThemeKind::HeadBlock:
            case ThemeKind::ButtonFrame:
            case ThemeKind::ButtonUp:
            case ThemeKind::ButtonDown:
            case ThemeKind::ScrollArrow:
            case ThemeKind::ScrollThumb:
            case ThemeKind::Crosshair:
            case ThemeKind::MenuPlate:
            case ThemeKind::Scanlines:
                return true;
            case ThemeKind::HudEmblem:
                return texture.mSideEmblem != 0;
            default:
                return false;
        }
    }

    void setThemeTime(float seconds)
    {
        sTime = seconds;
    }

    bool dependsOnTime(const ThemeTexture& texture)
    {
        switch (texture.mKind)
        {
            case ThemeKind::ThickBorder:
                return texture.mPart == ThemePart::Top || texture.mPart == ThemePart::Bottom
                    || texture.mPart == ThemePart::Left || texture.mPart == ThemePart::Right;
            case ThemeKind::HeadBlock:
                return texture.mPart == ThemePart::Middle;
            case ThemeKind::Scanlines:
            case ThemeKind::HudFrame:
                return true;
            default:
                return false;
        }
    }

    bool isHudTexture(const ThemeTexture& texture)
    {
        switch (texture.mKind)
        {
            case ThemeKind::HudFrame:
            case ThemeKind::HudEmblem:
            case ThemeKind::HudGlyph:
            case ThemeKind::HudBar:
            case ThemeKind::Scanlines:
                return true;
            default:
                return false;
        }
    }

    std::pair<int, int> hudTextureSize(const ThemeTexture& texture)
    {
        switch (texture.mKind)
        {
            case ThemeKind::HudFrame:
                return { 48, 48 };
            case ThemeKind::HudEmblem:
                return { 128, 128 };
            case ThemeKind::HudGlyph:
                return { 64, 64 };
            case ThemeKind::HudBar:
                return { 8, 16 };
            case ThemeKind::Scanlines:
                return { 8, 128 };
            default:
                return { 0, 0 };
        }
    }

    const std::vector<std::string_view>& hudGlyphNames()
    {
        return sGlyphNames;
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
            case ThemeKind::HudFrame:
                drawHudFrame(canvas, texture.mDark);
                break;
            case ThemeKind::HudEmblem:
                drawHudEmblem(canvas, texture.mSideEmblem != 0 ? sDarkSide : texture.mDark);
                if (texture.mSideEmblem != 0)
                {
                    // In the side's colours: the accent for titles, a faint line colour for watermarks.
                    ThemeImage image = canvas.image();
                    const Rgb colour = texture.mSideEmblem == 1 ? P().accent : P().line;
                    const float alpha = texture.mSideEmblem == 1 ? 1.f : 0.10f;
                    for (std::size_t i = 0; i + 3 < image.mPixels.size(); i += 4)
                    {
                        const float light = image.mPixels[i] / 255.f;
                        image.mPixels[i] = static_cast<std::uint8_t>(std::lround(255.f * std::min(1.f, colour.r * light)));
                        image.mPixels[i + 1] = static_cast<std::uint8_t>(std::lround(255.f * std::min(1.f, colour.g * light)));
                        image.mPixels[i + 2] = static_cast<std::uint8_t>(std::lround(255.f * std::min(1.f, colour.b * light)));
                        image.mPixels[i + 3] = static_cast<std::uint8_t>(std::lround(image.mPixels[i + 3] * alpha));
                    }
                    return image;
                }
                break;
            case ThemeKind::HudGlyph:
                drawHudGlyph(canvas, texture.mGlyph);
                break;
            case ThemeKind::HudBar:
                drawHudBar(canvas);
                break;
            case ThemeKind::Scanlines:
                drawScanlines(canvas);
                break;
            case ThemeKind::None:
                return std::nullopt;
        }
        return canvas.image();
    }

    const std::vector<std::pair<std::string_view, std::string_view>>& themeFontColours()
    {
        static const std::vector<std::pair<std::string_view, std::string_view>> colours = {
            { "FontColor_color_normal", "196,218,250" },
            { "FontColor_color_normal_over", "255,255,255" },
            { "FontColor_color_normal_pressed", "255,255,255" },
            { "FontColor_color_active", "255,255,255" },
            { "FontColor_color_active_over", "190,225,255" },
            { "FontColor_color_active_pressed", "255,255,255" },
            { "FontColor_color_disabled", "74,98,142" },
            { "FontColor_color_disabled_over", "96,122,168" },
            { "FontColor_color_disabled_pressed", "118,144,190" },
            { "FontColor_color_link", "110,180,255" },
            { "FontColor_color_link_over", "190,225,255" },
            { "FontColor_color_link_pressed", "255,255,255" },
            { "FontColor_color_answer", "255,128,104" },
            { "FontColor_color_answer_over", "255,186,170" },
            { "FontColor_color_answer_pressed", "255,255,255" },
            { "FontColor_color_header", "120,190,255" },
            { "FontColor_color_notify", "224,236,255" },
            { "FontColor_color_big_normal", "196,218,250" },
            { "FontColor_color_big_normal_over", "255,255,255" },
            { "FontColor_color_big_normal_pressed", "255,255,255" },
            { "FontColor_color_big_link", "110,180,255" },
            { "FontColor_color_big_link_over", "190,225,255" },
            { "FontColor_color_big_link_pressed", "255,255,255" },
            { "FontColor_color_big_answer", "255,128,104" },
            { "FontColor_color_big_answer_over", "255,186,170" },
            { "FontColor_color_big_answer_pressed", "255,255,255" },
            { "FontColor_color_big_header", "120,190,255" },
            { "FontColor_color_big_notify", "224,236,255" },
            { "FontColor_color_background", "2,6,16" },
            { "FontColor_color_focus", "255,255,255" },
            { "FontColor_color_health", "255,64,56" },
            { "FontColor_color_magic", "64,150,255" },
            { "FontColor_color_fatigue", "80,230,170" },
            { "FontColor_color_misc", "150,200,255" },
            { "FontColor_color_weapon_fill", "200,225,255" },
            { "FontColor_color_magic_fill", "110,170,255" },
            { "FontColor_color_positive", "110,235,170" },
            { "FontColor_color_negative", "255,90,80" },
            { "FontColor_color_count", "230,240,255" },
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
