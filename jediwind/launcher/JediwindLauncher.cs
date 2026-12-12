// Jediwind launcher: a small window with one plate per game profile.
//
// It reads launcher.ini from its own folder (see launcher.ini.example) and
// starts openmw.exe with the chosen profile's config folder:
//     openmw.exe --replace=config --config="<profile>\cfg" [extra args]
//
// Everything on screen is drawn here from shapes and system fonts, as a
// terminal's display in the style of the game's interface theme and main menu
// (components/jediwind/ui/theme.cpp, jediwind/tools/make-menu-art.ps1): line art
// on a dark screen under scan lines, and it moves (a light runs round the
// frame, a band of light rolls down, lamps walk and blink).
//
// Builds with the C# 5 compiler that ships with Windows (.NET Framework 4):
// see build-launcher.ps1. No third-party code.
//
//   "Jediwind Launcher.exe"                 the window
//   "Jediwind Launcher.exe" --shot out.png  draw the window to a PNG and exit (for checking the layout)

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace Jediwind
{
    class Entry
    {
        public string Title = "";
        public string Subtitle = "";
        public List<string> Features = new List<string>(); // lines listed under the subtitle
        public string Config = "";   // the profile's config folder (holds openmw.cfg)
        public string Args = "";     // extra arguments for openmw.exe
        public List<KeyValuePair<string, string>> Env = new List<KeyValuePair<string, string>>(); // set for the game only
        public string Problem;       // why it cannot start, or null
        public RectangleF Bounds;
    }

    class Settings
    {
        public string Root;
        public string Exe = @"build\openmw.exe";
        public bool CloseOnLaunch = true;
        public List<Entry> Entries = new List<Entry>();
        public string Problem;

        public string Resolve(string path)
        {
            if (string.IsNullOrEmpty(path)) return path;
            path = Environment.ExpandEnvironmentVariables(path);
            return Path.IsPathRooted(path) ? path : Path.GetFullPath(Path.Combine(Root, path));
        }

        public static Settings Load(string root)
        {
            Settings s = new Settings();
            s.Root = root;
            string file = Path.Combine(root, "launcher.ini");
            if (!File.Exists(file))
            {
                s.Problem = "launcher.ini is missing next to the launcher";
                return s;
            }
            SortedDictionary<int, Entry> buttons = new SortedDictionary<int, Entry>();
            string section = "";
            foreach (string raw in File.ReadAllLines(file))
            {
                string line = raw.Trim();
                if (line.Length == 0 || line[0] == '#' || line[0] == ';') continue;
                if (line[0] == '[' && line[line.Length - 1] == ']')
                {
                    section = line.Substring(1, line.Length - 2).Trim().ToLowerInvariant();
                    continue;
                }
                int eq = line.IndexOf('=');
                if (eq <= 0) continue;
                string key = line.Substring(0, eq).Trim().ToLowerInvariant();
                string value = line.Substring(eq + 1).Trim();
                if (value.Length >= 2 && value[0] == '"' && value[value.Length - 1] == '"')
                    value = value.Substring(1, value.Length - 2);

                if (section == "launcher")
                {
                    if (key == "exe") s.Exe = value;
                    else if (key == "close_on_launch") s.CloseOnLaunch = value != "0" && value.ToLowerInvariant() != "false";
                }
                else if (section.StartsWith("button"))
                {
                    int n;
                    if (!int.TryParse(section.Substring(6), out n)) continue;
                    Entry e;
                    if (!buttons.TryGetValue(n, out e)) { e = new Entry(); buttons[n] = e; }
                    if (key == "title") e.Title = value;
                    else if (key == "subtitle") e.Subtitle = value;
                    else if (key == "feature") e.Features.Add(value);
                    else if (key == "config") e.Config = value;
                    else if (key == "args") e.Args = value;
                    else if (key == "env")
                    {
                        int at = value.IndexOf('=');
                        if (at > 0) e.Env.Add(new KeyValuePair<string, string>(value.Substring(0, at).Trim(), value.Substring(at + 1).Trim()));
                    }
                }
            }
            s.Entries.AddRange(buttons.Values);
            if (s.Entries.Count == 0) s.Problem = "launcher.ini has no [button1] section";
            s.Check();
            return s;
        }

        public void Check()
        {
            string exe = Resolve(Exe);
            if (Problem == null && !File.Exists(exe)) Problem = "Game not found: " + exe;
            foreach (Entry e in Entries)
            {
                string cfg = Resolve(e.Config);
                if (string.IsNullOrEmpty(e.Config)) e.Problem = "no config= line in launcher.ini";
                else if (!File.Exists(Path.Combine(cfg, "openmw.cfg"))) e.Problem = "Profile not found: " + cfg;
                else e.Problem = null;
            }
        }
    }

    class LauncherForm : Form
    {
        const int CloseIndex = 1000;
        const float BaseWidth = 720, HeaderHeight = 176, PlateHeight = 84, PlateGap = 14, PlateMargin = 70, FooterHeight = 64, FeatureHeight = 17;

        /// A plate is taller by its feature lines.
        static float HeightOf(Entry e)
        {
            return PlateHeight + (e.Features.Count > 0 ? e.Features.Count * FeatureHeight + 8 : 0);
        }

        readonly Settings mSettings;
        readonly float mScale;
        int mHot = -1;       // plate under the mouse, CloseIndex for the close mark
        int mFocus = 0;      // plate with the key focus
        string mStatus;      // an error to show in the footer
        readonly Stopwatch mClock = Stopwatch.StartNew();                 // the display's clock
        readonly System.Windows.Forms.Timer mTick = new System.Windows.Forms.Timer(); // redraws it as it moves
        RectangleF mCloseBounds;

        [DllImport("user32.dll")] static extern bool ReleaseCapture();
        [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, IntPtr lParam);

        public LauncherForm(Settings settings)
        {
            mSettings = settings;
            mStatus = settings.Problem;
            using (Graphics g = CreateGraphics()) mScale = g.DpiX / 96f;

            Text = "Jediwind";
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.CenterScreen;
            AutoScaleMode = AutoScaleMode.None;
            DoubleBuffered = true;
            KeyPreview = true;
            BackColor = Color.FromArgb(3, 7, 17);
            mTick.Interval = 33;
            mTick.Tick += delegate { Invalidate(); };
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }

            int n = Math.Max(1, settings.Entries.Count);
            float plates = 0;
            foreach (Entry e in settings.Entries) plates += HeightOf(e);
            if (settings.Entries.Count == 0) plates = PlateHeight;
            float height = HeaderHeight + plates + (n - 1) * PlateGap + FooterHeight;
            ClientSize = new Size((int)Math.Round(BaseWidth * mScale), (int)Math.Round(height * mScale));

            float y = HeaderHeight;
            for (int i = 0; i < settings.Entries.Count; i++)
            {
                float tall = HeightOf(settings.Entries[i]);
                settings.Entries[i].Bounds = new RectangleF(PlateMargin, y, BaseWidth - 2 * PlateMargin, tall);
                y += tall + PlateGap;
            }
            mCloseBounds = new RectangleF(BaseWidth - 58, 22, 30, 30);
        }

        // ---- drawing (all coordinates in 96 dpi units; the graphics is scaled) ----

        static PointF[] Cut(RectangleF r, float c)
        {
            return new PointF[] {
                new PointF(r.Left + c, r.Top), new PointF(r.Right - c, r.Top), new PointF(r.Right, r.Top + c),
                new PointF(r.Right, r.Bottom - c), new PointF(r.Right - c, r.Bottom), new PointF(r.Left + c, r.Bottom),
                new PointF(r.Left, r.Bottom - c), new PointF(r.Left, r.Top + c) };
        }

        static FontFamily Family(params string[] names)
        {
            foreach (string name in names)
            {
                try
                {
                    FontFamily f = new FontFamily(name);
                    if (string.Equals(f.Name, name, StringComparison.OrdinalIgnoreCase)) return f;
                }
                catch (ArgumentException) { }
            }
            return FontFamily.GenericSansSerif;
        }

        static void Centered(Graphics g, string text, Font font, Brush brush, RectangleF box, StringAlignment align)
        {
            using (StringFormat f = new StringFormat(StringFormatFlags.NoWrap))
            {
                f.Alignment = align;
                f.LineAlignment = StringAlignment.Center;
                f.Trimming = StringTrimming.EllipsisPath;
                g.DrawString(text, font, brush, box, f);
            }
        }

        // The palette of the game's interface theme (components/jediwind/ui/theme.cpp, light side).
        static readonly Color sScreen = Color.FromArgb(3, 7, 17);
        static readonly Color sLine = Color.FromArgb(107, 189, 255);
        static readonly Color sBlock = Color.FromArgb(13, 41, 107);
        static readonly Color sBlockLit = Color.FromArgb(40, 104, 214);
        static readonly Color sAccent = Color.FromArgb(230, 245, 255);
        static readonly Color sAlert = Color.FromArgb(255, 56, 46);
        static readonly Color sText = Color.FromArgb(196, 218, 250);
        static readonly Color sDim = Color.FromArgb(74, 110, 170);

        /// The point `along` pixels round a closed outline, and the outline's length.
        static PointF Along(PointF[] outline, float along, out float length)
        {
            length = 0;
            for (int i = 0; i < outline.Length; i++)
            {
                PointF a = outline[i], b = outline[(i + 1) % outline.Length];
                length += (float)Math.Sqrt((b.X - a.X) * (b.X - a.X) + (b.Y - a.Y) * (b.Y - a.Y));
            }
            along %= length;
            if (along < 0) along += length;
            for (int i = 0; i < outline.Length; i++)
            {
                PointF a = outline[i], b = outline[(i + 1) % outline.Length];
                float side = (float)Math.Sqrt((b.X - a.X) * (b.X - a.X) + (b.Y - a.Y) * (b.Y - a.Y));
                if (along <= side)
                    return new PointF(a.X + (b.X - a.X) * along / side, a.Y + (b.Y - a.Y) * along / side);
                along -= side;
            }
            return outline[0];
        }

        /// Text with its letters spaced out, centred in `box`, as one outline.
        static GraphicsPath SpacedText(string text, FontFamily family, FontStyle style, float emSize, float spacing, RectangleF box)
        {
            GraphicsPath whole = new GraphicsPath(FillMode.Winding); // the font's strokes overlap; alternate filling would cut holes
            float x = 0;
            using (StringFormat f = (StringFormat)StringFormat.GenericTypographic.Clone())
            {
                foreach (char c in text)
                {
                    using (GraphicsPath letter = new GraphicsPath(FillMode.Winding))
                    {
                        letter.AddString(c.ToString(), family, (int)style, emSize, new PointF(0, 0), f);
                        RectangleF b = letter.GetBounds();
                        using (Matrix m = new Matrix())
                        {
                            m.Translate(x - b.Left, 0);
                            letter.Transform(m);
                        }
                        whole.AddPath(letter, false);
                        x += b.Width + spacing;
                    }
                }
            }
            RectangleF all = whole.GetBounds();
            using (Matrix m = new Matrix())
            {
                m.Translate(box.Left + (box.Width - all.Width) / 2 - all.Left, box.Top + (box.Height - all.Height) / 2 - all.Top);
                whole.Transform(m);
            }
            return whole;
        }

        /// The window is a terminal's display, as the game's interface is: line
        /// art on a dark screen under scan lines. `time` (seconds) moves it: a
        /// light runs round the frame, a band of light rolls down the screen,
        /// lamps walk and blink.
        public void Draw(Graphics g, float time)
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            g.ScaleTransform(mScale, mScale);
            float w = BaseWidth, h = ClientSize.Height / mScale;

            // The screen, lit a little behind the wordmark, with a faint grid.
            using (SolidBrush b = new SolidBrush(sScreen))
                g.FillRectangle(b, 0, 0, w, h);
            using (GraphicsPath glow = new GraphicsPath())
            {
                glow.AddEllipse(w / 2 - 320, 0, 640, 190);
                using (PathGradientBrush b = new PathGradientBrush(glow))
                {
                    b.CenterColor = Color.FromArgb(130, 30, 84, 190);
                    b.SurroundColors = new Color[] { Color.FromArgb(0, 30, 84, 190) };
                    g.FillPath(b, glow);
                }
            }
            using (Pen grid = new Pen(Color.FromArgb(16, sLine), 1f))
            {
                for (float x = 30; x < w; x += 30) g.DrawLine(grid, x, 0, x, h);
                for (float y = 30; y < h; y += 30) g.DrawLine(grid, 0, y, w, y);
            }

            // The frame: one line with cut corners, a fainter one inside it, ruler ticks, and a light running round.
            PointF[] frame = Cut(new RectangleF(7, 7, w - 14, h - 14), 30);
            using (Pen line = new Pen(sLine, 2f))
                g.DrawPolygon(line, frame);
            using (Pen inner = new Pen(Color.FromArgb(110, sLine), 1f))
                g.DrawPolygon(inner, Cut(new RectangleF(14, 14, w - 28, h - 28), 26));
            using (SolidBrush tick = new SolidBrush(sAccent))
                foreach (float x in new float[] { 110, 200, w - 234, w - 144 })
                {
                    g.FillRectangle(tick, x, 4, 24, 6);
                    g.FillRectangle(tick, x, h - 10, 24, 6);
                }
            using (Pen ruler = new Pen(sDim, 1f))
                for (float x = 60; x <= w - 60; x += 20)
                    g.DrawLine(ruler, x, 14, x, x % 100 == 60 ? 22 : 18);
            float around;
            Along(frame, 0, out around);
            for (int i = 0; i < 14; i++)
            {
                PointF a = Along(frame, time * 150f - i * 5f, out around);
                PointF b = Along(frame, time * 150f - (i + 1) * 5f, out around);
                using (Pen light = new Pen(Color.FromArgb(255 - i * 17, 255, 255, 255), 3f))
                    g.DrawLine(light, a, b);
            }

            // Lamps: a light walks along the row at the top left; made-up tick readouts at the top right.
            int walk = (int)(time * 4f) % 6;
            for (int i = 0; i < 6; i++)
                using (SolidBrush lamp = new SolidBrush(i == walk ? sAccent : sDim))
                    g.FillRectangle(lamp, 46 + i * 9, 30, 6, 6);
            using (SolidBrush alert = new SolidBrush(sAlert))
                g.FillRectangle(alert, 46 + 6 * 9, 30, 6, 6);
            using (Pen stroke = new Pen(sDim, 1.5f))
                for (int i = 0; i < 9; i++)
                {
                    float x = w - 130 + i * 8;
                    float tall = 3 + ((i * 7 + 3) % 5) * 2;
                    g.DrawLine(stroke, x, 36, x, 36 - tall);
                }

            // Wordmark, letters spaced, white running to blue.
            using (GraphicsPath word = SpacedText("JEDIWIND", Family("Bahnschrift", "Segoe UI"), FontStyle.Bold, 78f, 13f, new RectangleF(0, 44, w, 76)))
            {
                using (Pen halo = new Pen(Color.FromArgb(70, 58, 140, 255), 9f))
                {
                    halo.LineJoin = LineJoin.Round;
                    g.DrawPath(halo, word);
                }
                using (Pen edge = new Pen(Color.FromArgb(2, 8, 20), 4f))
                {
                    edge.LineJoin = LineJoin.Round;
                    g.DrawPath(edge, word);
                }
                using (LinearGradientBrush b = new LinearGradientBrush(new RectangleF(0, 40, w, 84), Color.White, Color.FromArgb(90, 168, 255), 90f))
                    g.FillPath(b, word);
            }
            // The rule under it: two tapering lines and a diamond.
            float ry = 140, cx = w / 2;
            using (SolidBrush lineBrush = new SolidBrush(sLine))
            using (SolidBrush dark = new SolidBrush(sScreen))
            {
                g.FillPolygon(lineBrush, new PointF[] { new PointF(PlateMargin + 20, ry), new PointF(cx - 22, ry - 2), new PointF(cx - 22, ry + 2) });
                g.FillPolygon(lineBrush, new PointF[] { new PointF(w - PlateMargin - 20, ry), new PointF(cx + 22, ry - 2), new PointF(cx + 22, ry + 2) });
                g.FillPolygon(lineBrush, new PointF[] { new PointF(cx, ry - 10), new PointF(cx + 11, ry), new PointF(cx, ry + 10), new PointF(cx - 11, ry) });
                g.FillPolygon(dark, new PointF[] { new PointF(cx, ry - 5), new PointF(cx + 5.5f, ry), new PointF(cx, ry + 5), new PointF(cx - 5.5f, ry) });
            }

            // Plates: filled blocks; the one in focus lights up and gains end caps and a marker.
            using (Font title = new Font(Family("Bahnschrift", "Segoe UI"), 17f, FontStyle.Regular, GraphicsUnit.Point))
            using (Font sub = new Font(Family("Consolas", "Lucida Console"), 8.5f, FontStyle.Regular, GraphicsUnit.Point))
            using (Font small = new Font(Family("Consolas", "Lucida Console"), 8.5f, FontStyle.Regular, GraphicsUnit.Point))
            {
                for (int i = 0; i < mSettings.Entries.Count; i++)
                {
                    Entry e = mSettings.Entries[i];
                    bool lit = (mHot == i || (mHot < 0 && mFocus == i));
                    bool dead = e.Problem != null;
                    RectangleF r = e.Bounds;
                    PointF[] shape = Cut(r, 16);
                    Color top = dead ? Color.FromArgb(24, 30, 44) : lit ? sBlockLit : Color.FromArgb(17, 58, 140);
                    Color bottom = dead ? Color.FromArgb(14, 18, 28) : lit ? Color.FromArgb(18, 62, 150) : sBlock;
                    using (LinearGradientBrush b = new LinearGradientBrush(r, top, bottom, 90f))
                        g.FillPolygon(b, shape);
                    using (Pen p = new Pen(lit && !dead ? sAccent : Color.FromArgb(150, sLine), lit ? 2f : 1f))
                        g.DrawPolygon(p, shape);
                    if (lit && !dead)
                    {
                        using (SolidBrush cap = new SolidBrush(sAccent))
                        {
                            g.FillPolygon(cap, new PointF[] { new PointF(r.Left + 3, r.Top + 18), new PointF(r.Left + 15, r.Top + 4),
                                new PointF(r.Left + 15, r.Bottom - 4), new PointF(r.Left + 3, r.Bottom - 18) });
                            g.FillPolygon(cap, new PointF[] { new PointF(r.Right - 3, r.Top + 18), new PointF(r.Right - 15, r.Top + 4),
                                new PointF(r.Right - 15, r.Bottom - 4), new PointF(r.Right - 3, r.Bottom - 18) });
                        }
                        // Two chevrons that blink beside the title.
                        if ((int)(time * 2.5f) % 2 == 0)
                            using (Pen mark = new Pen(sAccent, 2f))
                            {
                                float my = r.Top + 29;
                                g.DrawLines(mark, new PointF[] { new PointF(r.Left + 34, my - 7), new PointF(r.Left + 41, my), new PointF(r.Left + 34, my + 7) });
                                g.DrawLines(mark, new PointF[] { new PointF(r.Left + 43, my - 7), new PointF(r.Left + 50, my), new PointF(r.Left + 43, my + 7) });
                            }
                    }
                    // The plate's number, as a key's legend.
                    using (SolidBrush legend = new SolidBrush(dead ? sDim : lit ? sAccent : Color.FromArgb(160, sLine)))
                        Centered(g, (i + 1).ToString("00"), small, legend, new RectangleF(r.Right - 60, r.Top + 6, 40, 16), StringAlignment.Far);
                    Color tc = dead ? Color.FromArgb(110, 124, 150) : lit ? Color.White : Color.FromArgb(150, 208, 255);
                    Color sc = dead ? Color.FromArgb(230, 120, 110) : lit ? Color.FromArgb(214, 232, 255) : Color.FromArgb(128, 164, 214);
                    using (SolidBrush tb = new SolidBrush(tc))
                        Centered(g, e.Title.ToUpperInvariant(), title, tb, new RectangleF(r.Left + 24, r.Top + 10, r.Width - 48, 38), StringAlignment.Center);
                    using (SolidBrush sb = new SolidBrush(sc))
                        Centered(g, dead ? e.Problem : e.Subtitle, sub, sb, new RectangleF(r.Left + 24, r.Top + 46, r.Width - 48, 26), StringAlignment.Center);
                    if (!dead)
                        using (SolidBrush fb = new SolidBrush(lit ? Color.FromArgb(190, 214, 246) : Color.FromArgb(110, 146, 198)))
                            for (int k = 0; k < e.Features.Count; k++)
                                Centered(g, e.Features[k], sub, fb, new RectangleF(r.Left + 24, r.Top + 72 + k * FeatureHeight, r.Width - 48, FeatureHeight), StringAlignment.Center);
                }

                // Footer: a status lamp, then an error or what will be started.
                RectangleF foot = new RectangleF(PlateMargin, h - FooterHeight + 12, w - 2 * PlateMargin, 28);
                bool blink = (int)(time * 2f) % 2 == 0;
                using (SolidBrush lamp = new SolidBrush(mStatus != null ? (blink ? sAlert : Color.FromArgb(90, sAlert)) : (blink ? sAccent : sDim)))
                    g.FillRectangle(lamp, PlateMargin - 14, foot.Top + 11, 6, 6);
                if (mStatus != null)
                    using (SolidBrush red = new SolidBrush(Color.FromArgb(255, 120, 104)))
                        Centered(g, mStatus, small, red, foot, StringAlignment.Center);
                else
                    using (SolidBrush dim = new SolidBrush(Color.FromArgb(104, 140, 196)))
                    {
                        string exe = mSettings.Resolve(mSettings.Exe);
                        Centered(g, exe + "  |  " + File.GetLastWriteTime(exe).ToString("yyyy-MM-dd HH:mm"), small, dim, foot, StringAlignment.Center);
                    }
            }

            // Close mark.
            using (Pen p = new Pen(mHot == CloseIndex ? Color.White : Color.FromArgb(150, sLine), 2f))
            {
                RectangleF c = RectangleF.Inflate(mCloseBounds, -9, -9);
                g.DrawLine(p, c.Left, c.Top, c.Right, c.Bottom);
                g.DrawLine(p, c.Right, c.Top, c.Left, c.Bottom);
            }

            // Over everything: scan lines (every third row darker) and a band of light rolling down.
            using (Pen scan = new Pen(Color.FromArgb(58, 0, 0, 0), 1f))
            {
                g.SmoothingMode = SmoothingMode.None;
                for (float y = 2; y < h; y += 3) g.DrawLine(scan, 0, y, w, y);
            }
            float bandHeight = 46;
            float bandY = (time * 70f) % (h + bandHeight) - bandHeight;
            RectangleF bandBox = new RectangleF(0, bandY, w, bandHeight);
            using (LinearGradientBrush band = new LinearGradientBrush(bandBox, Color.Transparent, Color.Transparent, 90f))
            {
                ColorBlend blend = new ColorBlend();
                blend.Colors = new Color[] { Color.FromArgb(0, sLine), Color.FromArgb(26, sLine), Color.FromArgb(0, sLine) };
                blend.Positions = new float[] { 0f, 0.5f, 1f };
                band.InterpolationColors = blend;
                g.FillRectangle(band, bandBox);
            }
        }

        protected override void OnShown(EventArgs e)
        {
            base.OnShown(e);
            mTick.Start();
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            mTick.Stop();
            base.OnFormClosed(e);
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            // Draw paints the whole window: no flicker from a cleared background.
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Draw(e.Graphics, (float)mClock.Elapsed.TotalSeconds);
        }

        public void SaveShot(string file)
        {
            using (Bitmap bmp = new Bitmap(ClientSize.Width, ClientSize.Height))
            {
                using (Graphics g = Graphics.FromImage(bmp)) Draw(g, 1.3f);
                bmp.Save(file, ImageFormat.Png);
            }
        }

        // ---- input ----

        int HitTest(Point p)
        {
            PointF q = new PointF(p.X / mScale, p.Y / mScale);
            if (mCloseBounds.Contains(q)) return CloseIndex;
            for (int i = 0; i < mSettings.Entries.Count; i++)
                if (mSettings.Entries[i].Bounds.Contains(q)) return i;
            return -1;
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            int hot = HitTest(e.Location);
            if (hot != mHot)
            {
                mHot = hot;
                if (hot >= 0 && hot != CloseIndex) mFocus = hot;
                Cursor = hot >= 0 ? Cursors.Hand : Cursors.Default;
                Invalidate();
            }
        }

        protected override void OnMouseLeave(EventArgs e)
        {
            if (mHot != -1) { mHot = -1; Invalidate(); }
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            if (e.Button != MouseButtons.Left) return;
            int hit = HitTest(e.Location);
            if (hit == CloseIndex) Close();
            else if (hit >= 0) Launch(hit);
            else
            {
                // Drag the window by its background.
                ReleaseCapture();
                SendMessage(Handle, 0xA1 /* WM_NCLBUTTONDOWN */, (IntPtr)2 /* HTCAPTION */, IntPtr.Zero);
            }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            int n = mSettings.Entries.Count;
            if (e.KeyCode == Keys.Escape) Close();
            else if (n == 0) return;
            else if (e.KeyCode == Keys.Down || e.KeyCode == Keys.Tab) { mFocus = (mFocus + 1) % n; mHot = -1; Invalidate(); }
            else if (e.KeyCode == Keys.Up) { mFocus = (mFocus + n - 1) % n; mHot = -1; Invalidate(); }
            else if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) Launch(mFocus);
            else if (e.KeyCode >= Keys.D1 && e.KeyCode <= Keys.D9 && e.KeyCode - Keys.D1 < n) Launch(e.KeyCode - Keys.D1);
        }

        protected override bool ProcessDialogKey(Keys keyData)
        {
            // Tab and the arrows go to OnKeyDown: there are no child controls.
            return false;
        }

        void Launch(int index)
        {
            mSettings.Check();
            Entry e = mSettings.Entries[index];
            string exe = mSettings.Resolve(mSettings.Exe);
            mStatus = null;
            if (!File.Exists(exe)) mStatus = "Game not found: " + exe;
            else if (e.Problem != null) mStatus = e.Problem;
            if (mStatus == null)
            {
                try
                {
                    ProcessStartInfo info = new ProcessStartInfo();
                    info.FileName = exe;
                    info.WorkingDirectory = Path.GetDirectoryName(exe);
                    info.Arguments = "--replace=config --config=\"" + mSettings.Resolve(e.Config).TrimEnd('\\') + "\"";
                    if (e.Args.Length > 0) info.Arguments += " " + e.Args;
                    info.UseShellExecute = false;
                    foreach (KeyValuePair<string, string> v in e.Env) info.EnvironmentVariables[v.Key] = v.Value;
                    Process.Start(info);
                    if (mSettings.CloseOnLaunch) { Close(); return; }
                }
                catch (Exception ex)
                {
                    mStatus = "Could not start the game: " + ex.Message;
                }
            }
            Invalidate();
        }
    }

    static class Program
    {
        [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

        [STAThread]
        static int Main(string[] args)
        {
            SetProcessDPIAware();
            Application.EnableVisualStyles();
            string root = Path.GetDirectoryName(Application.ExecutablePath);
            Settings settings = Settings.Load(root);
            using (LauncherForm form = new LauncherForm(settings))
            {
                if (args.Length == 2 && args[0] == "--shot")
                {
                    form.SaveShot(args[1]);
                    return 0;
                }
                Application.Run(form);
            }
            return 0;
        }
    }
}
