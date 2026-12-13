// The terminal display the launcher and the setup program share: the window's
// frame, wordmark, lamps, plates, footer and scan lines, and its input. See
// JediwindLauncher.cs and JediwindSetup.cs.
//
// Everything is drawn from shapes and system fonts. Builds with the C# 5
// compiler that ships with Windows (.NET Framework 4).

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace Jediwind
{
    /// One block of the display that can be pressed.
    class Plate
    {
        public string Title = "";
        public string Subtitle = "";
        public List<string> Features = new List<string>(); // lines listed under the subtitle
        public string Problem;       // shown in place of the subtitle; a plate with one is dark
        public string Legend = null; // the small text in its top right corner
        public RectangleF Bounds;
    }

    abstract class TerminalForm : Form
    {
        protected const int CloseIndex = 1000;
        protected const float BaseWidth = 720, HeaderHeight = 176, PlateHeight = 84, PlateGap = 14, PlateMargin = 70, FooterHeight = 64, FeatureHeight = 17;

        protected readonly float mScale;
        protected int mHot = -1;       // plate under the mouse, CloseIndex for the close mark
        protected int mFocus = 0;      // plate with the key focus
        protected string mStatus;      // an error to show in the footer
        protected readonly Stopwatch mClock = Stopwatch.StartNew();                 // the display's clock
        readonly System.Windows.Forms.Timer mTick = new System.Windows.Forms.Timer(); // redraws it as it moves
        protected RectangleF mCloseBounds;

        [DllImport("user32.dll")] static extern bool ReleaseCapture();
        [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, IntPtr lParam);

        /// `height`: the window's height in 96 dpi units, as for all the drawing here.
        protected TerminalForm(string title, float height)
        {
            float scale;
            using (Graphics g = CreateGraphics()) scale = g.DpiX / 96f;
            // Smaller than the display's own scale if the window would not fit on it.
            Size room = Screen.PrimaryScreen.WorkingArea.Size;
            mScale = Math.Min(scale, Math.Min(room.Height / height, room.Width / BaseWidth));

            Text = title;
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.CenterScreen;
            AutoScaleMode = AutoScaleMode.None;
            DoubleBuffered = true;
            KeyPreview = true;
            BackColor = Color.FromArgb(3, 7, 17);
            mTick.Interval = 33;
            mTick.Tick += delegate { Invalidate(); };
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }
            ClientSize = new Size((int)Math.Round(BaseWidth * mScale), (int)Math.Round(height * mScale));
            mCloseBounds = new RectangleF(BaseWidth - 58, 22, 30, 30);
        }

        /// The blocks that can be pressed now, in the order the keys walk them.
        protected abstract IList<Plate> Plates { get; }
        protected abstract void Press(int index);
        protected abstract void DrawContent(Graphics g, float time);

        // ---- drawing (all coordinates in 96 dpi units; the graphics is scaled) ----

        protected static PointF[] Cut(RectangleF r, float c)
        {
            return new PointF[] {
                new PointF(r.Left + c, r.Top), new PointF(r.Right - c, r.Top), new PointF(r.Right, r.Top + c),
                new PointF(r.Right, r.Bottom - c), new PointF(r.Right - c, r.Bottom), new PointF(r.Left + c, r.Bottom),
                new PointF(r.Left, r.Bottom - c), new PointF(r.Left, r.Top + c) };
        }

        protected static FontFamily Family(params string[] names)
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

        protected static void Centered(Graphics g, string text, Font font, Brush brush, RectangleF box, StringAlignment align)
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
        protected static readonly Color sScreen = Color.FromArgb(3, 7, 17);
        protected static readonly Color sLine = Color.FromArgb(107, 189, 255);
        protected static readonly Color sBlock = Color.FromArgb(13, 41, 107);
        protected static readonly Color sBlockLit = Color.FromArgb(40, 104, 214);
        protected static readonly Color sAccent = Color.FromArgb(230, 245, 255);
        protected static readonly Color sAlert = Color.FromArgb(255, 56, 46);
        protected static readonly Color sText = Color.FromArgb(196, 218, 250);
        protected static readonly Color sDim = Color.FromArgb(74, 110, 170);

        /// The point `along` pixels round a closed outline, and the outline's length.
        protected static PointF Along(PointF[] outline, float along, out float length)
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
        protected static GraphicsPath SpacedText(string text, FontFamily family, FontStyle style, float emSize, float spacing, RectangleF box)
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

            DrawContent(g, time);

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

        /// Text sizes are given in points of a 96 dpi display and scaled with everything else.
        protected static Font TitleFont(float size) { return new Font(Family("Bahnschrift", "Segoe UI"), size * 96f / 72f, FontStyle.Regular, GraphicsUnit.World); }
        protected static Font TextFont(float size) { return new Font(Family("Consolas", "Lucida Console"), size * 96f / 72f, FontStyle.Regular, GraphicsUnit.World); }

        /// A filled block; the one in focus lights up and gains end caps and a marker.
        protected void DrawPlate(Graphics g, float time, Plate e, int i, bool enabled)
        {
            using (Font title = TitleFont(17f))
            using (Font sub = TextFont(8.5f))
            {
                bool lit = enabled && (mHot == i || (mHot < 0 && mFocus == i));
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
                    Centered(g, e.Legend ?? (i + 1).ToString("00"), sub, legend, new RectangleF(r.Right - 220, r.Top + 6, 200, 16), StringAlignment.Far);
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
        }

        /// A status lamp, then an error (mStatus) or `text`.
        protected void DrawFooter(Graphics g, float time, string text)
        {
            float w = BaseWidth, h = ClientSize.Height / mScale;
            RectangleF foot = new RectangleF(PlateMargin, h - FooterHeight + 12, w - 2 * PlateMargin, 28);
            bool blink = (int)(time * 2f) % 2 == 0;
            using (SolidBrush lamp = new SolidBrush(mStatus != null ? (blink ? sAlert : Color.FromArgb(90, sAlert)) : (blink ? sAccent : sDim)))
                g.FillRectangle(lamp, PlateMargin - 14, foot.Top + 11, 6, 6);
            using (Font small = TextFont(8.5f))
            using (SolidBrush b = new SolidBrush(mStatus != null ? Color.FromArgb(255, 120, 104) : Color.FromArgb(104, 140, 196)))
                Centered(g, mStatus ?? text, small, b, foot, StringAlignment.Center);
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
            IList<Plate> plates = Plates;
            for (int i = 0; i < plates.Count; i++)
                if (plates[i].Bounds.Contains(q)) return i;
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
            else if (hit >= 0) { mFocus = hit; Press(hit); }
            else
            {
                // Drag the window by its background.
                ReleaseCapture();
                SendMessage(Handle, 0xA1 /* WM_NCLBUTTONDOWN */, (IntPtr)2 /* HTCAPTION */, IntPtr.Zero);
            }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            int n = Plates.Count;
            if (e.KeyCode == Keys.Escape) Close();
            else if (n == 0) return;
            else if (e.KeyCode == Keys.Up || (e.KeyCode == Keys.Tab && e.Shift)) { mFocus = (mFocus + n - 1) % n; mHot = -1; Invalidate(); }
            else if (e.KeyCode == Keys.Down || e.KeyCode == Keys.Tab) { mFocus = (mFocus + 1) % n; mHot = -1; Invalidate(); }
            else if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) Press(Math.Min(mFocus, n - 1));
            else if (e.KeyCode >= Keys.D1 && e.KeyCode <= Keys.D9 && e.KeyCode - Keys.D1 < n) Press(e.KeyCode - Keys.D1);
        }

        protected override bool ProcessDialogKey(Keys keyData)
        {
            // Tab and the arrows go to OnKeyDown: there are no child controls.
            return false;
        }
    }
}
