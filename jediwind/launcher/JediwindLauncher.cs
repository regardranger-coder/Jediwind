// Jediwind launcher: a small window with one plate per game profile.
//
// It reads launcher.ini from its own folder (see launcher.ini.example) and
// starts openmw.exe with the chosen profile's config folder:
//     openmw.exe --replace=config --config="<profile>\cfg" [extra args]
// or, for config=default, with the profile named in the game's own openmw.cfg.
//
// Everything on screen is drawn (Terminal.cs) from shapes and system fonts, as a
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
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace Jediwind
{
    class Entry : Plate
    {
        public string Config = "";   // the profile's config folder (holds openmw.cfg), or "default"
        public string Args = "";     // extra arguments for openmw.exe
        public List<KeyValuePair<string, string>> Env = new List<KeyValuePair<string, string>>(); // set for the game only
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
                else if (e.Config == "default") e.Problem = null; // the one the game's own openmw.cfg names
                else if (!File.Exists(Path.Combine(cfg, "openmw.cfg"))) e.Problem = "Profile not found: " + cfg;
                else e.Problem = null;
            }
        }
    }

    class LauncherForm : TerminalForm
    {
        readonly Settings mSettings;
        readonly List<Plate> mPlates = new List<Plate>();

        /// A plate is taller by its feature lines.
        static float HeightOf(Entry e)
        {
            return PlateHeight + (e.Features.Count > 0 ? e.Features.Count * FeatureHeight + 8 : 0);
        }

        static float HeightOf(Settings settings)
        {
            float plates = settings.Entries.Count == 0 ? PlateHeight : -PlateGap;
            foreach (Entry e in settings.Entries) plates += HeightOf(e) + PlateGap;
            return HeaderHeight + plates + FooterHeight;
        }

        public LauncherForm(Settings settings) : base("Jediwind", HeightOf(settings))
        {
            mSettings = settings;
            mStatus = settings.Problem;
            float y = HeaderHeight;
            foreach (Entry e in settings.Entries)
            {
                e.Bounds = new RectangleF(PlateMargin, y, BaseWidth - 2 * PlateMargin, HeightOf(e));
                y += HeightOf(e) + PlateGap;
                mPlates.Add(e);
            }
        }

        protected override IList<Plate> Plates { get { return mPlates; } }

        protected override void DrawContent(Graphics g, float time)
        {
            for (int i = 0; i < mPlates.Count; i++) DrawPlate(g, time, mPlates[i], i, true);
            string exe = mSettings.Resolve(mSettings.Exe);
            DrawFooter(g, time, exe + "  |  " + File.GetLastWriteTime(exe).ToString("yyyy-MM-dd HH:mm"));
        }

        protected override void Press(int index) { Launch(index); }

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
                    if (e.Config != "default")
                        info.Arguments = "--replace=config --config=\"" + mSettings.Resolve(e.Config).TrimEnd('\\') + "\" ";
                    info.Arguments += e.Args;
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
