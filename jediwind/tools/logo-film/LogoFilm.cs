// Renders Jediwind's logo film: the short piece played before the main menu.
//
// A saber's emitter, close, in the dark, a red lamp blinking on it; the blade
// ignites and for a moment its light fills the picture; it is held, lighting a
// panelled metal wall behind; it goes out, and where it was the title is left
// on the wall as a white-hot burn; the hilt draws away; the burn cools to
// scorched cuts with ember edges while the wall's lamps come on, and the
// picture dissolves into the main menu's backdrop.
//
// The wall, the saber, the letters (a system font) and the sparks are drawn
// here, and the hum, the burn's crackle and the lamps' sounds are synthesized.
// The ignition, shut-off and hum sounds are given as files (--sounds, --hum); the menu
// backdrop is read for the last second.
////   LogoFilm.exe --still 3.2 frame.png [--still ...]      single frames, for checking
//   LogoFilm.exe --sounds on.wav off.wav --hum loop.wav --wav film.wav   the sound alone (48 kHz 16-bit stereo WAVs)
//   LogoFilm.exe --encode ffmpeg.exe film.wav out.mp4     the film (frames are piped to FFmpeg)
//   --backdrop menu_backdrop.png                          the picture to dissolve into
//
// Build and run it with make-logo-film.ps1.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading.Tasks;

static class LogoFilm
{
    const int W = 1920, H = 1080, N = W * H;
    const int Fps = 60;

    // The film's times, in seconds.
    const float LampOn = 0.30f;        // the hilt's lamp starts to blink
    const float Ignite = 1.30f;        // the blade ignites and floods the picture
    const float OffSound = 2.55f;      // the shut-off sound starts (it swells for 1.28 s, then stops dead)
    const float RetractStart = 3.10f;  // the blade starts to draw in
    const float Off = 3.83f;           // the blade is gone; the burn is left on the wall
    const float LampsOn = 5.50f;       // the wall's lamps flicker on as the burn cools
    const float LampsFull = 6.40f;
    const float Dissolve = 7.60f;      // into the menu's backdrop
    const float End = 8.60f;

    // The saber, seen close: its emitter's mouth, and the way the blade points (up and to the right).
    const float EmitterX = 700, EmitterY = 700;
    const float DirX = 0.9135f, DirY = -0.4067f;

    static float[] sAlbR, sAlbG, sAlbB;   // the wall's colour (linear light)
    static float[] sEmR, sEmG, sEmB;      // its lamps
    static float[] sEmGlow;               // the lamps' haze
    static float[] sAmbient;              // the lamps' light on the wall
    static float[] sMask, sHalo, sGlow;   // the title: its shape, the scorch round it, its light on the wall
    static byte[] sBackdrop;              // BGR, or null
    static readonly byte[] sTone = new byte[4097];

    // --- small helpers -------------------------------------------------------

    static float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
    static float Smooth(float v) { v = Clamp01(v); return v * v * (3 - 2 * v); }

    static float Hash(int x, int y, int f)
    {
        unchecked
        {
            uint h = (uint)(x * 374761393 + y * 668265263 + f * 1274126177);
            h = (h ^ (h >> 13)) * 1274126177u;
            h ^= h >> 16;
            return (h & 0xFFFFFF) / 16777216f;
        }
    }

    /// A box blur run three times: close to a Gaussian.
    static float[] Blur(float[] source, int radius)
    {
        float[] a = (float[])source.Clone();
        float[] b = new float[N];
        for (int pass = 0; pass < 3; pass++)
        {
            Parallel.For(0, H, y =>
            {
                int row = y * W;
                float sum = 0;
                for (int i = -radius; i <= radius; i++) sum += a[row + Math.Min(W - 1, Math.Max(0, i))];
                for (int x = 0; x < W; x++)
                {
                    b[row + x] = sum / (2 * radius + 1);
                    sum += a[row + Math.Min(W - 1, x + radius + 1)] - a[row + Math.Max(0, x - radius)];
                }
            });
            Parallel.For(0, W, x =>
            {
                float sum = 0;
                for (int i = -radius; i <= radius; i++) sum += b[Math.Min(H - 1, Math.Max(0, i)) * W + x];
                for (int y = 0; y < H; y++)
                {
                    a[y * W + x] = sum / (2 * radius + 1);
                    sum += b[Math.Min(H - 1, y + radius + 1) * W + x] - b[Math.Max(0, y - radius) * W + x];
                }
            });
        }
        return a;
    }

    static byte[] Pixels(Bitmap bitmap)
    {
        BitmapData data = bitmap.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        byte[] bytes = new byte[N * 4];
        Marshal.Copy(data.Scan0, bytes, 0, bytes.Length);
        bitmap.UnlockBits(data);
        return bytes;
    }

    static GraphicsPath RoundRect(float x, float y, float w, float h, float r)
    {
        GraphicsPath p = new GraphicsPath();
        p.AddArc(x, y, 2 * r, 2 * r, 180, 90);
        p.AddArc(x + w - 2 * r, y, 2 * r, 2 * r, 270, 90);
        p.AddArc(x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90);
        p.AddArc(x, y + h - 2 * r, 2 * r, 2 * r, 90, 90);
        p.CloseFigure();
        return p;
    }

    // --- the wall ------------------------------------------------------------

    static void Seam(Graphics g, float x0, float y0, float x1, float y1)
    {
        using (Pen dark = new Pen(Color.FromArgb(24, 26, 32), 5))
            g.DrawLine(dark, x0, y0, x1, y1);
        bool across = Math.Abs(y1 - y0) < 1;
        using (Pen light = new Pen(Color.FromArgb(120, 170, 178, 190), 1.5f))
            g.DrawLine(light, x0 + (across ? 0 : 3.5f), y0 + (across ? 3.5f : 0), x1 + (across ? 0 : 3.5f), y1 + (across ? 3.5f : 0));
    }

    static void Recess(Graphics g, float x, float y, float w, float h, Color fill)
    {
        using (SolidBrush b = new SolidBrush(fill))
            g.FillRectangle(b, x, y, w, h);
        using (Pen dark = new Pen(Color.FromArgb(26, 28, 34), 2))
            g.DrawRectangle(dark, x, y, w, h);
        using (Pen light = new Pen(Color.FromArgb(110, 176, 184, 196), 1))
        {
            g.DrawLine(light, x + 1, y + h + 1.5f, x + w + 1, y + h + 1.5f);
            g.DrawLine(light, x + w + 1.5f, y + 1, x + w + 1.5f, y + h + 1);
        }
    }

    /// Small fittings in one bay of a strip: vents, hatches, boxes and bars.
    static void Fittings(Graphics g, Graphics lamps, Random random, float x, float y, float w, float h)
    {
        int kind = random.Next(5);
        float pad = 26;
        if (kind == 0)
        {
            // A vent: a row of slots.
            float vx = x + pad + random.Next(40), vw = w - 2 * pad - 80;
            Recess(g, vx, y + 22, vw, h - 44, Color.FromArgb(52, 56, 64));
            using (SolidBrush slot = new SolidBrush(Color.FromArgb(14, 15, 18)))
                for (float sx = vx + 12; sx < vx + vw - 14; sx += 16)
                    g.FillRectangle(slot, sx, y + 30, 7, h - 60);
        }
        else if (kind == 1)
        {
            // A hatch with a lamp beside it.
            Recess(g, x + pad, y + 18, w * 0.55f, h - 36, Color.FromArgb(74, 79, 88));
            using (Pen line = new Pen(Color.FromArgb(34, 36, 42), 2))
                g.DrawLine(line, x + pad + 14, y + h / 2, x + pad + w * 0.55f - 14, y + h / 2);
            Recess(g, x + w * 0.70f, y + 30, 70, h - 60, Color.FromArgb(40, 43, 50));
            using (SolidBrush lamp = new SolidBrush(random.Next(2) == 0 ? Color.FromArgb(255, 60, 40) : Color.FromArgb(255, 170, 50)))
                lamps.FillRectangle(lamp, x + w * 0.70f + 12, y + 42, 12, 12);
        }
        else if (kind == 2)
        {
            // Three boxes.
            for (int i = 0; i < 3; i++)
                Recess(g, x + pad + i * (w - 2 * pad) / 3f, y + 26 + (i % 2) * 8, (w - 2 * pad) / 3f - 18, h - 60, Color.FromArgb(62 + i * 8, 66 + i * 8, 76 + i * 8));
        }
        else if (kind == 3)
        {
            // Two conduits running along.
            for (int i = 0; i < 2; i++)
            {
                float by = y + 30 + i * 30;
                using (LinearGradientBrush b = new LinearGradientBrush(new RectangleF(x, by - 1, w, 16), Color.FromArgb(128, 134, 146), Color.FromArgb(40, 43, 50), 90f))
                    g.FillRectangle(b, x + 8, by, w - 16, 14);
                using (SolidBrush clamp = new SolidBrush(Color.FromArgb(36, 38, 44)))
                    for (float cx = x + 60; cx < x + w - 40; cx += 110)
                        g.FillRectangle(clamp, cx, by - 3, 12, 20);
            }
        }
        else
        {
            // A plain plate with a small readout lamp.
            Recess(g, x + w * 0.3f, y + 30, w * 0.4f, h - 60, Color.FromArgb(46, 50, 58));
            using (SolidBrush lamp = new SolidBrush(Color.FromArgb(90, 170, 255)))
                for (int i = 0; i < 4; i++)
                    lamps.FillRectangle(lamp, x + w * 0.3f + 16 + i * 22, y + h / 2 - 4, 12, 8);
        }
    }

    static void BuildWall()
    {
        Random random = new Random(1977);
        using (Bitmap wall = new Bitmap(W, H, PixelFormat.Format32bppArgb))
        using (Bitmap lampMap = new Bitmap(W, H, PixelFormat.Format32bppArgb))
        {
            using (Graphics g = Graphics.FromImage(wall))
            using (Graphics lamps = Graphics.FromImage(lampMap))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                lamps.SmoothingMode = SmoothingMode.AntiAlias;
                lamps.Clear(Color.Black);
                // The field of large plates, with darker bands along the top and the bottom.
                using (LinearGradientBrush field = new LinearGradientBrush(new Rectangle(0, 0, W, H), Color.FromArgb(104, 110, 121), Color.FromArgb(88, 93, 104), 90f))
                    g.FillRectangle(field, 0, 0, W, H);
                using (SolidBrush band = new SolidBrush(Color.FromArgb(58, 62, 71)))
                {
                    g.FillRectangle(band, 0, 0, W, 150);
                    g.FillRectangle(band, 0, 930, W, 150);
                }
                using (SolidBrush strip = new SolidBrush(Color.FromArgb(80, 85, 95)))
                {
                    g.FillRectangle(strip, 0, 150, W, 112);
                    g.FillRectangle(strip, 0, 790, W, 140);
                }
                // Seams: the bands, the strips and the plates between them.
                foreach (float y in new float[] { 150, 262, 790, 930 })
                    Seam(g, 0, y, W, y);
                for (float x = 160; x < W; x += 400)
                {
                    Seam(g, x, 262, x, 790);
                    Seam(g, x - 200, 150, x - 200, 262);
                    Seam(g, x - 200, 790, x - 200, 930);
                    // Rivets at the plates' corners.
                    using (SolidBrush rivet = new SolidBrush(Color.FromArgb(46, 49, 56)))
                    using (SolidBrush shine = new SolidBrush(Color.FromArgb(150, 196, 202, 212)))
                        foreach (float ry in new float[] { 284, 768 })
                            foreach (float rx in new float[] { x - 22, x + 22 })
                            {
                                g.FillEllipse(rivet, rx - 5, ry - 5, 10, 10);
                                g.FillEllipse(shine, rx - 3, ry - 4, 4, 4);
                            }
                }
                // Fittings in the two strips.
                for (float x = -40; x < W; x += 400)
                {
                    Fittings(g, lamps, random, x, 150, 400, 112);
                    Fittings(g, lamps, random, x, 804, 400, 112);
                }
                // The top band: lamp housings; the bottom band: slats and a strip of floor lamps.
                for (float x = 360; x < W; x += 400)
                {
                    using (GraphicsPath housing = RoundRect(x - 140, 48, 280, 56, 28))
                    using (SolidBrush dark = new SolidBrush(Color.FromArgb(30, 32, 38)))
                        g.FillPath(dark, housing);
                    using (GraphicsPath lamp = RoundRect(x - 122, 62, 244, 28, 14))
                    using (SolidBrush lampWhite = new SolidBrush(Color.FromArgb(214, 232, 255)))
                        lamps.FillPath(lampWhite, lamp);
                }
                using (Pen slat = new Pen(Color.FromArgb(110, 22, 24, 30), 3))
                    for (float x = 10; x < W; x += 22)
                        g.DrawLine(slat, x, 946, x, 1000);
                using (SolidBrush trough = new SolidBrush(Color.FromArgb(26, 28, 34)))
                    g.FillRectangle(trough, 0, 1018, W, 22);
                using (SolidBrush floorLamp = new SolidBrush(Color.FromArgb(120, 180, 255)))
                    for (float x = 60; x < W; x += 372)
                        lamps.FillRectangle(floorLamp, x, 1025, 300, 8);
            }

            byte[] wallBytes = Pixels(wall);
            byte[] lampBytes = Pixels(lampMap);
            // Brushed metal: streaks along the plates, and slow stains.
            float[] white = new float[N];
            for (int i = 0; i < N; i++) white[i] = (float)random.NextDouble();
            float[] streak = new float[N];
            Parallel.For(0, H, y =>
            {
                const int r = 36;
                float sum = 0;
                for (int i = -r; i <= r; i++) sum += white[y * W + Math.Min(W - 1, Math.Max(0, i))];
                for (int x = 0; x < W; x++)
                {
                    streak[y * W + x] = sum / (2 * r + 1);
                    sum += white[y * W + Math.Min(W - 1, x + r + 1)] - white[y * W + Math.Max(0, x - r)];
                }
            });
            float[] stain = Blur(white, 70);
            sAlbR = new float[N]; sAlbG = new float[N]; sAlbB = new float[N];
            sEmR = new float[N]; sEmG = new float[N]; sEmB = new float[N];
            float[] lampLight = new float[N];
            Parallel.For(0, N, i =>
            {
                float grain = 1 + (streak[i] - 0.5f) * 1.5f + (white[i] - 0.5f) * 0.07f + (stain[i] - 0.5f) * 9f;
                grain = Math.Max(0.55f, Math.Min(1.4f, grain));
                sAlbB[i] = (float)Math.Pow(wallBytes[i * 4] / 255.0, 2.2) * grain;
                sAlbG[i] = (float)Math.Pow(wallBytes[i * 4 + 1] / 255.0, 2.2) * grain;
                sAlbR[i] = (float)Math.Pow(wallBytes[i * 4 + 2] / 255.0, 2.2) * grain;
                sEmB[i] = (float)Math.Pow(lampBytes[i * 4] / 255.0, 2.2);
                sEmG[i] = (float)Math.Pow(lampBytes[i * 4 + 1] / 255.0, 2.2);
                sEmR[i] = (float)Math.Pow(lampBytes[i * 4 + 2] / 255.0, 2.2);
                lampLight[i] = (sEmR[i] + sEmG[i] + sEmB[i]) / 3f;
            });
            sEmGlow = Blur(lampLight, 14);
            float[] near = Blur(lampLight, 70);
            float[] far = Blur(lampLight, 260);
            sAmbient = new float[N];
            Parallel.For(0, N, i => { sAmbient[i] = 0.10f + near[i] * 5f + far[i] * 22f; });
        }
    }

    // --- the title -----------------------------------------------------------

    /// Text as one outline, its letters spaced so that it is `width` wide, with its top left at (x, y).
    static void AddText(GraphicsPath target, string text, float emSize, float spacing, float x, float y, float width)
    {
        using (FontFamily family = new FontFamily("Bahnschrift"))
        using (StringFormat format = (StringFormat)StringFormat.GenericTypographic.Clone())
        using (GraphicsPath whole = new GraphicsPath(FillMode.Winding))
        {
            float pen = 0;
            foreach (char c in text)
            {
                if (c == ' ') { pen += emSize * 0.36f; continue; }
                using (GraphicsPath letter = new GraphicsPath(FillMode.Winding))
                {
                    letter.AddString(c.ToString(), family, (int)FontStyle.Bold, emSize, new PointF(0, 0), format);
                    RectangleF b = letter.GetBounds();
                    using (Matrix m = new Matrix()) { m.Translate(pen - b.Left, 0); letter.Transform(m); }
                    whole.AddPath(letter, false);
                    pen += b.Width + spacing;
                }
            }
            RectangleF all = whole.GetBounds();
            float scale = width / all.Width;
            using (Matrix m = new Matrix())
            {
                m.Translate(x, y);
                m.Scale(scale, scale);
                m.Translate(-all.Left, -all.Top);
                whole.Transform(m);
            }
            target.AddPath(whole, false);
        }
    }

    static void BuildTitle()
    {
        using (Bitmap bitmap = new Bitmap(W, H, PixelFormat.Format32bppArgb))
        {
            using (Graphics g = Graphics.FromImage(bitmap))
            using (GraphicsPath title = new GraphicsPath(FillMode.Winding))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.Clear(Color.Black);
                const float left = 372, width = 1176;
                AddText(title, "JEDIWIND", 300, 30, left, 332, width);
                AddText(title, "A STARWIND OVERHAUL", 100, 19, left, 648, width);
                // The rule between the two lines: two bars and a diamond.
                title.AddRectangle(new RectangleF(left, 586, width / 2 - 44, 9));
                title.AddRectangle(new RectangleF(left + width / 2 + 44, 586, width / 2 - 44, 9));
                title.AddPolygon(new PointF[] { new PointF(960, 568), new PointF(982, 590.5f), new PointF(960, 613), new PointF(938, 590.5f) });
                g.FillPath(Brushes.White, title);
            }
            byte[] bytes = Pixels(bitmap);
            float[] shape = new float[N];
            for (int i = 0; i < N; i++) shape[i] = bytes[i * 4 + 1] / 255f;
            sMask = Blur(shape, 1);
            sHalo = Blur(shape, 9);
            sGlow = Blur(shape, 44);
        }
    }

    // --- the film's state at a time -----------------------------------------

    /// How long the blade is, in pixels (most of it is off the screen).
    static float BladeReach(float t)
    {
        const float full = 1500;
        if (t < Ignite || t >= Off) return 0;
        if (t < Ignite + 0.14f) { float a = (t - Ignite) / 0.14f; return full * (1 - (1 - a) * (1 - a)); }
        if (t < RetractStart) return full;
        float b = (t - RetractStart) / (Off - RetractStart);
        return full * (1 - b * b);
    }

    /// The blade's light flooding the whole picture: at ignition, and as it goes out.
    static float Flood(float t)
    {
        float flood = 0;
        float x = t - Ignite;
        if (x >= 0) flood = x < 0.07f ? x / 0.07f : (float)Math.Exp(-(x - 0.07f) / 0.24f);
        if (t > RetractStart)
        {
            float y = t - Off;
            flood += 0.85f * (float)Math.Exp(y < 0 ? y / 0.16f : -y / 0.09f);
        }
        return flood;
    }

    /// How bright the wall's lamps are, 0 to 1: they catch twice, then come up.
    static float Lamps(float t)
    {
        float a = t - LampsOn;
        if (a < 0) return 0;
        if (a < 0.06f) return 0.5f;
        if (a < 0.20f) return 0.02f;
        if (a < 0.27f) return 0.7f;
        if (a < 0.38f) return 0.05f;
        return 0.25f + 0.75f * Smooth((a - 0.38f) / (LampsFull - LampsOn - 0.38f));
    }

    struct Spark { public float X, Y, Vx, Vy, Age, Life, Bright; }
    static readonly List<Spark> sSparks = new List<Spark>();
    static readonly Random sSparkRandom = new Random(4);
    static float[] sSparkLight = new float[N];

    /// Moves the sparks on by one frame; the fresh burn throws them for a moment.
    static void StepSparks(float t)
    {
        const float dt = 1f / Fps;
        for (int i = sSparks.Count - 1; i >= 0; i--)
        {
            Spark s = sSparks[i];
            s.Age += dt;
            if (s.Age >= s.Life || s.Y > H + 20) { sSparks.RemoveAt(i); continue; }
            s.Vy += 1300 * dt;
            s.X += s.Vx * dt;
            s.Y += s.Vy * dt;
            sSparks[i] = s;
        }
        float since = t - (Off - 0.10f);
        if (since < 0 || since > 0.9f) return;
        int want = (int)(16 * (1 - since / 0.9f)) + 1, made = 0;
        for (int attempt = 0; attempt < 200 && made < want; attempt++)
        {
            float x = 372 + (float)sSparkRandom.NextDouble() * 1176;
            float y = 332 + (float)sSparkRandom.NextDouble() * 420;
            if (sMask[(int)y * W + (int)x] < 0.5f) continue;
            Spark s = new Spark();
            s.X = x; s.Y = y;
            s.Vx = ((float)sSparkRandom.NextDouble() - 0.5f) * 520;
            s.Vy = 140 - (float)sSparkRandom.NextDouble() * 560;
            s.Life = 0.3f + (float)sSparkRandom.NextDouble() * 0.9f;
            s.Bright = 1.2f + (float)sSparkRandom.NextDouble() * 2.4f;
            sSparks.Add(s);
            made++;
        }
    }

    static void DrawSparks()
    {
        Array.Clear(sSparkLight, 0, N);
        foreach (Spark s in sSparks)
        {
            float fade = 1 - s.Age / s.Life;
            float tailX = s.Vx * 0.022f, tailY = s.Vy * 0.022f;
            int steps = Math.Max(2, (int)Math.Sqrt(tailX * tailX + tailY * tailY));
            for (int i = 0; i <= steps; i++)
            {
                float f = i / (float)steps;
                float x = s.X - tailX * f, y = s.Y - tailY * f;
                int px = (int)x, py = (int)y;
                if (px < 1 || py < 1 || px >= W - 1 || py >= H - 1) continue;
                float light = s.Bright * fade * (1 - f * 0.8f);
                int at = py * W + px;
                sSparkLight[at] += light;
                sSparkLight[at - 1] += light * 0.35f;
                sSparkLight[at + 1] += light * 0.35f;
                sSparkLight[at - W] += light * 0.35f;
                sSparkLight[at + W] += light * 0.35f;
            }
        }
    }

    // The hilt, seen close: turned sections along its length, from the emitter back.
    // Each is { where it starts, its radius, what it is made of (0 polished chrome, 1 matt black, 2 black with fins along it) }.
    // The first is a black shroud round the emitter whose mouth is cut on a slant.
    static readonly float[][] sHilt =
    {
        new float[] { -70, 112, 1 }, new float[] { 150, 100, 0 }, new float[] { 166, 92, 0 },
        new float[] { 330, 104, 1 }, new float[] { 402, 84, 0 }, new float[] { 440, 100, 2 },
    };
    const float ShroudSlant = 150;
    const float LampAlong = 215, LampAcross = -44;

    static float Band(float x, float centre, float width)
    {
        float d = (x - centre) / width;
        return (float)Math.Exp(-d * d);
    }

    /// What polished metal mirrors, across a cylinder (-1 its upper edge, 1 its lower): a broad light
    /// above, a hard highlight, a dark belt, a bounce from below and bright rims.
    static float Mirror(float n)
    {
        return 0.05f + 0.95f * Band(n, -0.62f, 0.20f) + 1.7f * Band(n, -0.20f, 0.035f) + 0.32f * Band(n, 0.60f, 0.17f)
            + 0.45f * Band(Math.Abs(n), 0.985f, 0.03f);
    }

    /// The hilt's colour at `along` pixels behind the emitter's mouth and `across` from its axis;
    /// false where the hilt is not.
    static bool Hilt(float along, float across, float rim, float blade, float ambient, float warm, bool lamp,
        out float r, out float g, out float b, out float cover)
    {
        r = g = b = cover = 0;
        int section = sHilt.Length - 1;
        while (section > 0 && along < sHilt[section][0]) section--;
        float radius = sHilt[section][1];
        int made = (int)sHilt[section][2];
        float into = along - sHilt[section][0];
        float edge = 1;
        bool lip = false;
        if (section == 0)
        {
            // The shroud's slanted mouth: it reaches further forward along its upper side, and the
            // blade comes out from behind the cut.
            float front = sHilt[0][0] + ShroudSlant * (across / radius + 1) / 2;
            if (along < front) return false;
            edge = Clamp01(along - front + 1);
            lip = along - front < 6;
            into = 10;
        }
        if (Math.Abs(across) >= radius) return false;
        cover = Clamp01(radius - Math.Abs(across)) * edge;
        float n = across / radius, z = (float)Math.Sqrt(1 - n * n);
        float bladeNear = (1.5f * (float)Math.Exp(-Math.Max(0, along) / 300f) + 0.18f) * blade;
        // A step between two sections is in shadow; just past it the new section's shoulder catches the light.
        float step = section > 0 && into < 4 ? 0.4f + 0.6f * into / 4f : 1;
        bool shoulder = section > 0 && into >= 4 && into < 8;

        // The control box on the body: matt black, standing out from the chrome, with a lamp and two studs.
        bool box = section == 2 && along > 186 && along < 304 && across > -74 && across < -16;
        if (box)
        {
            float flat = 0.5f;
            float boxEdge = Math.Min(Math.Min(along - 186, 304 - along), Math.Min(across + 74, -16 - across));
            float albedo = boxEdge < 3 ? 0.10f : 0.035f;
            float light = rim * 1.2f + ambient * flat;
            r = albedo * (light * 0.8f + bladeNear * flat + warm * flat);
            g = albedo * (light * 0.9f + bladeNear * flat * 0.09f + warm * flat * 0.45f);
            b = albedo * (light + bladeNear * flat * 0.06f + warm * flat * 0.15f);
            float lx = along - LampAlong, ly = across - LampAcross;
            if (lx * lx + ly * ly < 64) { if (lamp) { r += 3.2f; g += 0.16f; b += 0.08f; } else { r += 0.04f; } }
            foreach (float stud in new float[] { 250, 279 })
            {
                float sx = along - stud, sy = across - LampAcross;
                float d2 = sx * sx + sy * sy;
                if (d2 < 49)
                {
                    float shine = 0.25f + 1.2f * Band(sy / 7f, -0.4f, 0.3f);
                    r += shine * (rim * 2.4f + bladeNear * 0.8f + ambient); g += shine * (rim * 2.7f + bladeNear * 0.07f + ambient); b += shine * (rim * 3f + bladeNear * 0.05f + ambient);
                }
            }
            return true;
        }

        if (made == 0)
        {
            // Polished chrome: it has no colour of its own, only what it mirrors.
            float mirror = Mirror(n + 0.02f * (float)Math.Sin(along * 0.045f));
            if (shoulder) mirror = mirror * 1.5f + 0.25f;
            float cold = rim * 3.2f * mirror;
            float red = bladeNear * (0.22f + 1.35f * mirror);
            float room = ambient * (0.2f + 1.2f * mirror);
            float hot = warm * (0.2f + mirror);
            r = (cold * 0.80f + red + room * 0.80f + hot) * 0.94f * step;
            g = (cold * 0.90f + red * 0.09f + room * 0.88f + hot * 0.45f) * 0.95f * step;
            b = (cold + red * 0.06f + room + hot * 0.15f) * 0.97f * step;
            return true;
        }

        // Matt black: a little of the light, and a broad soft sheen. The grip has fins along its length.
        float albedoBlack = 0.028f, sheenGain = 0.20f;
        if (made == 2)
        {
            float fin = 0.5f + 0.5f * (float)Math.Cos(Math.Asin(n) * 22f);
            albedoBlack = 0.012f + 0.05f * fin;
            sheenGain = 0.45f * fin * fin;
        }
        if (lip) { albedoBlack = 0.09f; sheenGain = 0.6f; }
        float diffuse = Math.Max(0, -n * 0.75f + z * 0.45f);
        float sheen = (float)Math.Pow(Math.Max(0, -n * 0.55f + z * 0.83f), 7) * sheenGain;
        float bladeSheen = (float)Math.Pow(Math.Max(0, -n * 0.4f + z * 0.9f), 9) * sheenGain;
        float soft = 0.3f + 0.7f * z;
        float coldLight = rim * (diffuse * albedoBlack * 4f + sheen);
        float redLight = bladeNear * ((0.35f + 0.65f * z) * albedoBlack + bladeSheen * 0.6f);
        float roomLight = ambient * (soft * albedoBlack + sheen * 0.5f);
        float hotLight = warm * soft * albedoBlack;
        r = (coldLight * 0.80f + redLight + roomLight * 0.80f + hotLight) * step;
        g = (coldLight * 0.90f + redLight * 0.09f + roomLight * 0.88f + hotLight * 0.45f) * step;
        b = (coldLight + redLight * 0.06f + roomLight + hotLight * 0.15f) * step;
        return true;
    }

    static byte Tone(float linear)
    {
        int i = (int)(linear * 1024f);
        return sTone[i < 0 ? 0 : i > 4096 ? 4096 : i];
    }

    /// One frame at time t, as BGR bytes.
    static void Render(float t, int frame, byte[] output)
    {
        float reach = BladeReach(t);
        float flood = Flood(t);
        float hum = 1 + 0.05f * (float)Math.Sin(t * 91) + 0.03f * (float)Math.Sin(t * 57.3 + 1);
        float bladeLight = reach > 0 ? hum * (0.6f + 0.4f * Math.Min(1, reach / 700f)) * (1 + 1.5f * flood) : 0;
        // The hilt draws back out of the picture once the blade is out.
        float withdraw = 1250 * Smooth((t - Off - 0.05f) / 0.75f);
        float tipX = EmitterX - DirX * withdraw, tipY = EmitterY - DirY * withdraw;
        float rim = 0.16f * Smooth((t - 0.1f) / 0.7f);
        float lamps = Lamps(t);
        bool lampBlink = t >= LampOn && t < Ignite && ((int)((t - LampOn) / 0.16f) % 2 == 0);
        float lampX = tipX - DirX * LampAlong + -DirY * LampAcross, lampY = tipY - DirY * LampAlong + DirX * LampAcross;
        float dissolve = Smooth((t - Dissolve) / (End - Dissolve));
        // The burn: it is there from just before the blade is gone, hidden in its last flare.
        float age = t - (Off - 0.12f);
        float areaHeat = age > 0 ? (float)Math.Exp(-age / 1.7f) : 0;
        float heat = age > 0 ? (float)Math.Exp(-age / 1.25f) : 0;
        float burnt = Clamp01(age / 0.12f);
        float settle = 1 - 0.45f * Smooth((t - Off - 1.5f) / 2.5f);
        DrawSparks();

        Parallel.For(0, H, y =>
        {
            for (int x = 0; x < W; x++)
            {
                int i = y * W + x;
                float albR = sAlbR[i], albG = sAlbG[i], albB = sAlbB[i];
                // Light on the wall: the lamps, then the blade, then the hot letters.
                float ambient = sAmbient[i] * lamps;
                float lightR = ambient * 0.80f, lightG = ambient * 0.88f, lightB = ambient;
                float addR = sEmR[i] * lamps * 3f + sEmGlow[i] * lamps * 0.8f;
                float addG = sEmG[i] * lamps * 3f + sEmGlow[i] * lamps * 0.9f;
                float addB = sEmB[i] * lamps * 3f + sEmGlow[i] * lamps;

                // Where the pixel lies along the saber, and how far it is from the blade.
                float relX = x - tipX, relY = y - tipY;
                float along = relX * DirX + relY * DirY;
                float across = relX * -DirY + relY * DirX;
                float distance = 1e6f;
                if (reach > 0)
                {
                    float nearest = along < -70 ? -70 : along > reach ? reach : along;
                    float dx = relX - DirX * nearest, dy = relY - DirY * nearest;
                    distance = (float)Math.Sqrt(dx * dx + dy * dy);
                    float fall = 1 + (distance / 380f) * (distance / 380f);
                    float lit = 3.0f * bladeLight / fall;
                    lightR += lit; lightG += lit * 0.06f; lightB += lit * 0.04f;
                }

                float glow = sGlow[i];
                if (age > 0 && glow > 0.002f)
                {
                    float mask = sMask[i], halo = sHalo[i];
                    // The hot letters light the wall round them.
                    float warm = glow * areaHeat * 2.1f;
                    lightR += warm; lightG += warm * 0.45f; lightB += warm * 0.12f;
                    // The cut is black; the metal round it is scorched.
                    float scorch = Math.Min(1, halo * 1.4f) * (1 - mask);
                    float keep = (1 - 0.93f * mask * burnt) * (1 - 0.6f * scorch * burnt);
                    albR *= keep; albG *= keep * (1 - 0.06f * scorch); albB *= keep * (1 - 0.12f * scorch);
                    // White-hot, then yellow, orange and red.
                    float h2 = heat * heat;
                    float hot = mask * 2.8f * burnt;
                    addR += hot * Math.Min(1, heat * 2.8f);
                    addG += hot * Math.Min(1, h2 * 2.0f);
                    addB += hot * Math.Min(1, h2 * h2 * 1.6f);
                    float haze = scorch * areaHeat * areaHeat * 0.7f;
                    addR += haze; addG += haze * 0.22f; addB += haze * 0.03f;
                    // Embers that stay: along the cut's edge, and faintly within it.
                    float flicker = 0.82f + 0.18f * (float)Math.Sin(t * 6.3f + x * 0.043f + y * 0.031f);
                    float ember = burnt * settle * flicker * (4 * mask * (1 - mask) * (0.55f + 0.5f * areaHeat) + mask * 0.07f);
                    addR += ember; addG += ember * 0.34f; addB += ember * 0.06f;
                }

                float r = albR * lightR + addR, g = albG * lightG + addG, b = albB * lightB + addB;

                // The blade: a thick white core in a red glow that floods the picture as it ignites. It is
                // drawn before the hilt, and starts inside it, so that it comes out of the emitter's mouth.
                if (reach > 0)
                {
                    float core = Clamp01((64f - distance) / 10f);
                    float wide = 1 + 2.5f * flood;
                    float near = (float)Math.Exp(-Math.Max(0, distance - 54f) / (46f * wide)) * 1.6f + (float)Math.Exp(-distance / (230f * wide)) * 0.55f;
                    r += (core * 3f + near) * bladeLight;
                    g += (core * 3f + near * 0.05f) * bladeLight;
                    b += (core * 3f + near * 0.03f) * bladeLight;
                }
                // The hilt, in front of the wall.
                if (along < 71 && across > -114 && across < 114)
                {
                    float hr, hg, hb, cover;
                    if (Hilt(-along, across, rim, bladeLight, sAmbient[i] * lamps * 0.6f, areaHeat * 0.22f, lampBlink, out hr, out hg, out hb, out cover))
                    {
                        r += (hr - r) * cover; g += (hg - g) * cover; b += (hb - b) * cover;
                    }
                }
                if (lampBlink)
                {
                    // The lamp's red haze.
                    float lx = x - lampX, ly = y - lampY;
                    float d2 = lx * lx + ly * ly;
                    if (d2 < 40000) r += 0.5f * (float)Math.Exp(-d2 / 1500f) + 0.06f * (float)Math.Exp(-d2 / 9000f);
                }

                if (flood > 0.001f) { r += flood * 3.0f; g += flood * 0.42f; b += flood * 0.30f; }

                float spark = sSparkLight[i];
                if (spark > 0) { r += spark; g += spark * 0.72f; b += spark * 0.32f; }

                // Darker towards the corners.
                float vx = (x - W / 2f) / (W / 2f), vy = (y - H / 2f) / (H / 2f);
                float vignette = 1 - 0.30f * (vx * vx + vy * vy);
                r *= vignette; g *= vignette; b *= vignette;

                int o = i * 3;
                byte ob = Tone(b), og = Tone(g), or = Tone(r);
                if (dissolve > 0 && sBackdrop != null)
                {
                    ob = (byte)(ob + (sBackdrop[o] - ob) * dissolve);
                    og = (byte)(og + (sBackdrop[o + 1] - og) * dissolve);
                    or = (byte)(or + (sBackdrop[o + 2] - or) * dissolve);
                }
                else if (dissolve > 0)
                {
                    ob = (byte)(ob * (1 - dissolve)); og = (byte)(og * (1 - dissolve)); or = (byte)(or * (1 - dissolve));
                }
                output[o] = ob; output[o + 1] = og; output[o + 2] = or;
            }
        });
    }

    // --- the sound -----------------------------------------------------------

    /// Reads a 48 kHz, 16-bit stereo WAV (make-logo-film.ps1 converts the given sounds to that).
    static float[] ReadWav(string path)
    {
        byte[] bytes = File.ReadAllBytes(path);
        int at = 12;
        while (at + 8 <= bytes.Length)
        {
            string id = System.Text.Encoding.ASCII.GetString(bytes, at, 4);
            int size = BitConverter.ToInt32(bytes, at + 4);
            if (id == "data")
            {
                int count = Math.Min(size, bytes.Length - at - 8) / 2;
                float[] samples = new float[count];
                for (int i = 0; i < count; i++) samples[i] = BitConverter.ToInt16(bytes, at + 8 + i * 2) / 32768f;
                return samples;
            }
            at += 8 + size + (size & 1);
        }
        throw new InvalidDataException("No sound data in " + path);
    }

    /// The film's sound: the given ignition and shut-off sounds at their moments, with a quiet hum
    /// between them, the burn's crackle and the wall lamps (those three are synthesized).
    static void WriteWav(string path, string ignitePath, string offPath, string humPath)
    {
        const int rate = 48000;
        int count = (int)(End * rate);
        float[] left = new float[count], right = new float[count];
        Random random = new Random(7);
        double phase = 0, phase2 = 0;
        float humLow = 0, hissLow = 0, crackle = 0, airLow = 0;
        float[] humLoop = humPath != null ? ReadWav(humPath) : null;
        for (int n = 0; n < count; n++)
        {
            float t = n / (float)rate;
            float noise = (float)random.NextDouble() * 2 - 1;
            float sample = 0, humLeft = 0, humRight = 0;

            // The hum while the blade is held, under the ignition and shut-off sounds: the given
            // loop, or without one a quiet synthesized hum.
            float held = Smooth((t - Ignite - 0.1f) / 0.4f) * (1 - Smooth((t - RetractStart) / (Off - RetractStart)));
            if (held > 0 && humLoop != null)
            {
                int at = (int)((long)(n - (int)(Ignite * rate)) * 2 % (humLoop.Length & ~1));
                humLeft = humLoop[at] * held * 0.6f;
                humRight = humLoop[at + 1] * held * 0.6f;
            }
            else if (held > 0)
            {
                phase += 2 * Math.PI * 92 / rate;
                phase2 += 2 * Math.PI * 92 * 1.503 / rate;
                float tone = 0;
                for (int k = 1; k <= 7; k++)
                    tone += (float)Math.Sin(phase * k) / k + 0.5f * (float)Math.Sin(phase2 * k) / k;
                tone *= 1 + 0.3f * (float)Math.Sin(2 * Math.PI * 27 * t);
                humLow += (tone - humLow) * 0.2f;
                sample += humLow * held * 0.07f;
            }

            // The fresh burn: a hiss that crackles and dies away.
            float burning = t >= Off - 0.1f ? (float)Math.Exp(-(t - Off + 0.1f) / 0.9f) : 0;
            hissLow += (noise - hissLow) * 0.3f;
            crackle *= 0.9993f;
            if (random.NextDouble() < 0.0035) crackle = (float)random.NextDouble();
            sample += (noise - hissLow) * burning * (0.04f + 0.20f * crackle);

            // The wall's lamps: two ticks as they catch, a thump as they come on, then a faint mains hum.
            foreach (float tick in new float[] { LampsOn, LampsOn + 0.20f, LampsOn + 0.38f })
                if (t >= tick && t < tick + 0.012f)
                    sample += noise * 0.35f * (1 - (t - tick) / 0.012f);
            float since = t - (LampsOn + 0.38f);
            if (since > 0)
            {
                sample += (float)Math.Sin(2 * Math.PI * 52 * since) * (float)Math.Exp(-since / 0.3f) * 0.45f;
                float mains = Math.Min(1, since / 0.5f);
                airLow += (noise - airLow) * 0.02f;
                sample += mains * (0.018f * (float)Math.Sin(2 * Math.PI * 100 * t) + 0.007f * (float)Math.Sin(2 * Math.PI * 200 * t) + airLow * 0.05f);
            }
            left[n] = sample + humLeft; right[n] = sample + humRight;
        }
        // The given sounds: the ignition's attack on the ignition, the shut-off's end on the blade's going out.
        if (ignitePath != null) Mix(left, right, ReadWav(ignitePath), (int)((Ignite - 0.03f) * rate), 0.9f);
        if (offPath != null) Mix(left, right, ReadWav(offPath), (int)(OffSound * rate), 0.9f);
        using (BinaryWriter writer = new BinaryWriter(File.Create(path)))
        {
            int bytes = count * 4;
            writer.Write(new char[] { 'R', 'I', 'F', 'F' }); writer.Write(36 + bytes);
            writer.Write(new char[] { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' }); writer.Write(16);
            writer.Write((short)1); writer.Write((short)2); writer.Write(rate); writer.Write(rate * 4);
            writer.Write((short)4); writer.Write((short)16);
            writer.Write(new char[] { 'd', 'a', 't', 'a' }); writer.Write(bytes);
            for (int n = 0; n < count; n++)
            {
                float fade = 1 - Smooth((n / (float)rate - Dissolve) / (End - Dissolve - 0.05f));
                writer.Write((short)(Math.Tanh(left[n] * fade * 1.2f) * 32000));
                writer.Write((short)(Math.Tanh(right[n] * fade * 1.2f) * 32000));
            }
        }
    }

    static void Mix(float[] left, float[] right, float[] stereo, int at, float gain)
    {
        for (int i = 0; i + 1 < stereo.Length; i += 2)
        {
            int n = at + i / 2;
            if (n < 0 || n >= left.Length) continue;
            left[n] += stereo[i] * gain;
            right[n] += stereo[i + 1] * gain;
        }
    }

    // --- running -------------------------------------------------------------

    static void LoadBackdrop(string path)
    {
        using (Bitmap source = new Bitmap(path))
        using (Bitmap fitted = new Bitmap(W, H, PixelFormat.Format32bppArgb))
        {
            using (Graphics g = Graphics.FromImage(fitted))
            {
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.DrawImage(source, 0, 0, W, H);
            }
            byte[] bytes = Pixels(fitted);
            sBackdrop = new byte[N * 3];
            for (int i = 0; i < N; i++)
            {
                sBackdrop[i * 3] = bytes[i * 4]; sBackdrop[i * 3 + 1] = bytes[i * 4 + 1]; sBackdrop[i * 3 + 2] = bytes[i * 4 + 2];
            }
        }
    }

    static void SavePng(byte[] frame, string path)
    {
        using (Bitmap bitmap = new Bitmap(W, H, PixelFormat.Format24bppRgb))
        {
            BitmapData data = bitmap.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.WriteOnly, PixelFormat.Format24bppRgb);
            Marshal.Copy(frame, 0, data.Scan0, frame.Length);
            bitmap.UnlockBits(data);
            bitmap.Save(path, ImageFormat.Png);
        }
    }

    static int Main(string[] args)
    {
        List<KeyValuePair<float, string>> stills = new List<KeyValuePair<float, string>>();
        string wav = null, ffmpeg = null, encodeWav = null, encodeOut = null, backdrop = null;
        string crf = "18", igniteSound = null, offSound = null, humSound = null;
        for (int i = 0; i < args.Length; i++)
        {
            if (args[i] == "--still") { stills.Add(new KeyValuePair<float, string>(float.Parse(args[i + 1], CultureInfo.InvariantCulture), args[i + 2])); i += 2; }
            else if (args[i] == "--wav") wav = args[++i];
            else if (args[i] == "--sounds") { igniteSound = args[i + 1]; offSound = args[i + 2]; i += 2; }
            else if (args[i] == "--backdrop") backdrop = args[++i];
            else if (args[i] == "--hum") humSound = args[++i];
            else if (args[i] == "--crf") crf = args[++i];
            else if (args[i] == "--encode") { ffmpeg = args[i + 1]; encodeWav = args[i + 2]; encodeOut = args[i + 3]; i += 3; }
            else { Console.Error.WriteLine("Unknown argument: " + args[i]); return 2; }
        }
        // Light to screen: a soft shoulder, then the display's curve.
        for (int i = 0; i <= 4096; i++)
            sTone[i] = (byte)Math.Round(255 * Math.Pow(1 - Math.Exp(-(i / 1024.0) * 1.25), 1 / 2.2));
        if (wav != null) WriteWav(wav, igniteSound, offSound, humSound);
        if (stills.Count == 0 && ffmpeg == null) return 0;

        BuildWall();
        BuildTitle();
        if (backdrop != null) LoadBackdrop(backdrop);
        byte[] frame = new byte[N * 3];
        int frames = (int)(End * Fps);

        Process encoder = null;
        Stream pipe = null;
        if (ffmpeg != null)
        {
            ProcessStartInfo info = new ProcessStartInfo(ffmpeg,
                "-hide_banner -loglevel error -y -f rawvideo -pix_fmt bgr24 -s " + W + "x" + H + " -r " + Fps + " -i - -i \"" + encodeWav + "\""
                + " -c:v libx264 -preset slow -crf " + crf + " -pix_fmt yuv420p -c:a aac -b:a 192k -shortest -movflags +faststart \"" + encodeOut + "\"");
            info.UseShellExecute = false;
            info.RedirectStandardInput = true;
            // The pipe's text writer would otherwise put a byte-order mark in front of the first frame.
            try { Console.InputEncoding = new System.Text.UTF8Encoding(false); } catch (IOException) { }
            encoder = Process.Start(info);
            pipe = encoder.StandardInput.BaseStream;
        }
        stills.Sort((a, b) => a.Key.CompareTo(b.Key));
        int nextStill = 0;
        for (int f = 0; f < frames; f++)
        {
            float t = f / (float)Fps;
            StepSparks(t);
            bool still = nextStill < stills.Count && t >= stills[nextStill].Key;
            if (pipe == null && !still) continue;
            Render(t, f, frame);
            if (pipe != null) pipe.Write(frame, 0, frame.Length);
            while (nextStill < stills.Count && t >= stills[nextStill].Key)
                SavePng(frame, stills[nextStill++].Value);
            if (pipe == null && nextStill >= stills.Count) break;
            if (pipe != null && f % 60 == 0) Console.WriteLine("frame " + f + " of " + frames);
        }
        if (encoder != null)
        {
            pipe.Close();
            encoder.WaitForExit();
            return encoder.ExitCode;
        }
        return 0;
    }
}
