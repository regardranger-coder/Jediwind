// Jediwind setup: installs the game for the current Windows user, and removes
// it again. One program, drawn as the launcher is (Terminal.cs).
//
// Next to it in the download is the folder "game". Setup copies that, finds
// the player's own Morrowind and Jedi Academy, imports Morrowind.ini with
// openmw-iniimporter and writes the configuration. Both games are read from
// where they are installed; nothing is copied out of them or changed in them.
// It needs no administrator rights, no PowerShell and nothing installed
// beyond Windows 10 or 11 itself (.NET Framework 4 is part of both).
//
//   "Jediwind Setup.exe"                          the window
//   "Jediwind Setup.exe" --silent [options]       no window; exit code 0 or 1
//       --install-dir <folder> --profile-dir <folder> --morrowind <folder> --jedi-academy <folder>
//       --no-start-menu --no-desktop --no-register
//   "Jediwind Setup.exe" --shot out.png [--page choose|working|done|failed|uninstall|removed]
//   "Uninstall Jediwind.exe" [--silent] [--remove-saves]   the same program, in the install folder
//
// What it did, or why it stopped, is in %TEMP%\Jediwind-setup.log.
// Builds with the C# 5 compiler that ships with Windows: see build-launcher.ps1.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace Jediwind
{
    /// A reason to stop that the player can do something about.
    class SetupException : Exception
    {
        public SetupException(string message) : base(message) { }
    }

    // ---- finding the games ----

    static class Games
    {
        static IEnumerable<RegistryKey> Keys(string path)
        {
            foreach (RegistryHive hive in new RegistryHive[] { RegistryHive.CurrentUser, RegistryHive.LocalMachine })
                foreach (RegistryView view in new RegistryView[] { RegistryView.Registry64, RegistryView.Registry32 })
                {
                    RegistryKey key = null;
                    try { key = RegistryKey.OpenBaseKey(hive, view).OpenSubKey(path); } catch (Exception) { }
                    if (key != null) yield return key;
                }
        }

        static string Value(RegistryKey key, string name)
        {
            try { return key.GetValue(name) as string; } catch (Exception) { return null; }
        }

        static IEnumerable<RegistryKey> Children(string path)
        {
            foreach (RegistryKey key in Keys(path))
                foreach (string name in key.GetSubKeyNames())
                {
                    RegistryKey child = null;
                    try { child = key.OpenSubKey(name); } catch (Exception) { }
                    if (child != null) yield return child;
                }
        }

        static string Join(string a, string b)
        {
            try { return Path.Combine(a, b); } catch (ArgumentException) { return null; }
        }

        static IEnumerable<string> SteamLibraries()
        {
            foreach (RegistryKey key in Keys(@"Software\Valve\Steam"))
                foreach (string name in new string[] { "SteamPath", "InstallPath" })
                {
                    string root = Value(key, name);
                    if (string.IsNullOrEmpty(root)) continue;
                    root = root.Replace('/', '\\');
                    yield return root;
                    string list = Join(root, @"steamapps\libraryfolders.vdf"), text = "";
                    try { if (File.Exists(list)) text = File.ReadAllText(list); } catch (Exception) { }
                    foreach (Match m in Regex.Matches(text, "\"path\"\\s+\"([^\"]+)\"")) yield return m.Groups[1].Value.Replace(@"\\", @"\");
                }
        }

        /// Folders a game called something like `name` may be in, likeliest first.
        static IEnumerable<string> Places(string steamName, string name, string[] usual)
        {
            foreach (string library in SteamLibraries()) yield return Join(library, @"steamapps\common\" + steamName);
            // GOG's own list, then Windows' list of installed programs (any shop or disc).
            foreach (RegistryKey game in Children(@"SOFTWARE\GOG.com\Games"))
                if ((Value(game, "gameName") ?? "").IndexOf(name, StringComparison.OrdinalIgnoreCase) >= 0) yield return Value(game, "path");
            foreach (RegistryKey program in Children(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall"))
                if ((Value(program, "DisplayName") ?? "").IndexOf(name, StringComparison.OrdinalIgnoreCase) >= 0) yield return Value(program, "InstallLocation");
            foreach (RegistryKey key in Keys(@"SOFTWARE\Bethesda Softworks\Morrowind")) yield return Value(key, "Installed Path");
            foreach (string maker in new string[] { @"SOFTWARE\LucasArts", @"SOFTWARE\LucasArts Entertainment Company LLC" })
                foreach (RegistryKey game in Children(maker))
                {
                    yield return Value(game, "Install Path");
                    foreach (string version in game.GetSubKeyNames())
                    {
                        RegistryKey child = null;
                        try { child = game.OpenSubKey(version); } catch (Exception) { }
                        if (child != null) yield return Value(child, "Install Path");
                    }
                }
            foreach (DriveInfo drive in DriveInfo.GetDrives())
            {
                bool ready = false;
                try { ready = drive.DriveType == DriveType.Fixed && drive.IsReady; } catch (Exception) { }
                if (ready)
                    foreach (string folder in usual) yield return Join(drive.RootDirectory.FullName, folder);
            }
        }

        static IEnumerable<string> Around(string dir)
        {
            dir = dir.Trim().Trim('"').TrimEnd('\\');
            if (dir.EndsWith(":")) dir += "\\";
            yield return dir;
            // A folder inside the game's was picked, or the one it is in.
            string up = dir;
            for (int i = 0; i < 2; i++)
            {
                try { up = Path.GetDirectoryName(up); } catch (Exception) { up = null; }
                if (string.IsNullOrEmpty(up)) break;
                yield return up;
            }
            for (int depth = 1; depth <= 2; depth++)
                foreach (string below in Below(dir, depth)) yield return below;
        }

        static IEnumerable<string> Below(string dir, int depth)
        {
            string[] children = new string[0];
            try { if (Directory.Exists(dir)) children = Directory.GetDirectories(dir); } catch (Exception) { }
            if (children.Length > 200) yield break;
            foreach (string child in children)
                if (depth == 1) yield return child;
                else foreach (string c in Below(child, depth - 1)) yield return c;
        }

        static bool IsMorrowind(string dir) { return File.Exists(Join(dir, @"Data Files\Morrowind.esm")); }
        static bool IsJediAcademy(string dir)
        {
            return File.Exists(Join(dir, @"GameData\base\assets0.pk3")) || File.Exists(Join(dir, @"base\assets0.pk3"));
        }

        static string Resolve(string dir, Predicate<string> check)
        {
            if (string.IsNullOrEmpty(dir)) return null;
            foreach (string place in Around(dir))
                if (check(place)) return place;
            return null;
        }

        /// The game's folder if `dir` is it, is inside it or holds it; else null.
        public static string ResolveMorrowind(string dir) { return Resolve(dir, IsMorrowind); }
        public static string ResolveJediAcademy(string dir)
        {
            // The folder that holds GameData, rather than GameData itself.
            string found = Resolve(dir, d => File.Exists(Join(d, @"GameData\base\assets0.pk3")));
            return found ?? Resolve(dir, IsJediAcademy);
        }

        public static string FindMorrowind()
        {
            foreach (string place in Places("Morrowind", "Morrowind", new string[] {
                @"GOG Games\Morrowind", @"Program Files (x86)\GOG Galaxy\Games\Morrowind", @"Program Files (x86)\GOG.com\Morrowind",
                @"Program Files (x86)\Bethesda Softworks\Morrowind", @"Program Files\Bethesda Softworks\Morrowind", @"Games\Morrowind", "Morrowind",
                @"XboxGames\The Elder Scrolls III- Morrowind (PC)", @"XboxGames\The Elder Scrolls III- Morrowind (PC)\Content",
                @"Amazon Games\Library\Morrowind", @"SteamLibrary\steamapps\common\Morrowind" }))
            {
                // (Only the place itself and below: a wrong entry must not lead to a search of the drive.)
                if (string.IsNullOrEmpty(place) || !Directory.Exists(place)) continue;
                if (IsMorrowind(place)) return place;
                for (int depth = 1; depth <= 2; depth++)
                    foreach (string below in Below(place, depth)) if (IsMorrowind(below)) return below;
            }
            return null;
        }

        public static string FindJediAcademy()
        {
            foreach (string place in Places("Jedi Academy", "Jedi Academy", new string[] {
                @"GOG Games\Star Wars Jedi Knight - Jedi Academy", @"GOG Games\Star Wars Jedi Knight Jedi Academy",
                @"Program Files (x86)\GOG Galaxy\Games\Star Wars Jedi Knight - Jedi Academy",
                @"Program Files (x86)\LucasArts\Star Wars Jedi Knight Jedi Academy", @"Program Files\LucasArts\Star Wars Jedi Knight Jedi Academy",
                @"Games\Jedi Academy", "Jedi Academy", @"SteamLibrary\steamapps\common\Jedi Academy" }))
            {
                if (string.IsNullOrEmpty(place) || !Directory.Exists(place)) continue;
                if (IsJediAcademy(place)) return place;
                foreach (string below in Below(place, 1)) if (IsJediAcademy(below)) return below;
            }
            return null;
        }
    }

    // ---- installing and removing ----

    /// What an install did, kept in its folder for updating and removing it.
    class InstallInfo
    {
        public const string FileName = "install-info.txt";
        public string Version = "", Profile = "", Morrowind = "", JediAcademy = "";
        public bool Registered;
        public List<string> Shortcuts = new List<string>();
        public List<string> Files = new List<string>(); // relative to the install folder

        public static InstallInfo Load(string dir)
        {
            string file = Path.Combine(dir, FileName);
            if (!File.Exists(file)) return null;
            InstallInfo info = new InstallInfo();
            foreach (string line in File.ReadAllLines(file))
            {
                int eq = line.IndexOf('=');
                if (eq <= 0) continue;
                string key = line.Substring(0, eq), value = line.Substring(eq + 1);
                if (key == "version") info.Version = value;
                else if (key == "profile") info.Profile = value;
                else if (key == "morrowind") info.Morrowind = value;
                else if (key == "jedi-academy") info.JediAcademy = value;
                else if (key == "registered") info.Registered = value == "1";
                else if (key == "shortcut") info.Shortcuts.Add(value);
                else if (key == "file") info.Files.Add(value);
            }
            return info;
        }

        public void Save(string dir)
        {
            List<string> lines = new List<string>();
            lines.Add("# What Jediwind's setup put here. Uninstall Jediwind.exe reads it; do not edit.");
            lines.Add("version=" + Version);
            lines.Add("profile=" + Profile);
            lines.Add("morrowind=" + Morrowind);
            lines.Add("jedi-academy=" + JediAcademy);
            lines.Add("registered=" + (Registered ? "1" : "0"));
            foreach (string s in Shortcuts) lines.Add("shortcut=" + s);
            foreach (string f in Files) lines.Add("file=" + f);
            Setup.WriteLines(Path.Combine(dir, FileName), lines);
        }
    }

    class Choices
    {
        public string InstallDir, ProfileDir, Morrowind, JediAcademy;
        public bool StartMenu = true, Desktop = true, Register = true;
    }

    static class Setup
    {
        public const string Uninstaller = "Uninstall Jediwind.exe";
        public const string Launcher = "Jediwind.exe";
        const string RegistryPath = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\Jediwind";
        static readonly UTF8Encoding sUtf8 = new UTF8Encoding(false);

        public static string Here { get { return Path.GetDirectoryName(Application.ExecutablePath); } }
        public static string GameSource { get { return Path.Combine(Here, "game"); } }

        public static string Version
        {
            get
            {
                try { return File.ReadAllLines(Path.Combine(GameSource, "version.txt"))[0].Trim(); }
                catch (Exception) { return "Jediwind"; }
            }
        }

        public static void WriteLines(string file, IEnumerable<string> lines)
        {
            File.WriteAllText(file, string.Join("\r\n", lines) + "\r\n", sUtf8);
        }

        public static void Log(string text)
        {
            try { File.AppendAllText(Path.Combine(Path.GetTempPath(), "Jediwind-setup.log"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss ") + text + "\r\n", sUtf8); }
            catch (Exception) { }
        }

        public static Choices Defaults()
        {
            Choices c = new Choices();
            c.InstallDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), @"Programs\Jediwind");
            c.ProfileDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), @"My Games\Jediwind");
            // Updating: what was chosen before.
            using (RegistryKey key = Registry.CurrentUser.OpenSubKey(RegistryPath))
            {
                string dir = key == null ? null : key.GetValue("InstallLocation") as string;
                if (!string.IsNullOrEmpty(dir) && Directory.Exists(dir)) c.InstallDir = dir;
            }
            InstallInfo before = null;
            try { before = InstallInfo.Load(c.InstallDir); } catch (Exception) { }
            if (before != null)
            {
                if (before.Profile.Length > 0) c.ProfileDir = before.Profile;
                if (before.Morrowind.Length > 0 && Directory.Exists(before.Morrowind)) c.Morrowind = Games.ResolveMorrowind(before.Morrowind);
                if (before.JediAcademy.Length > 0 && Directory.Exists(before.JediAcademy)) c.JediAcademy = Games.ResolveJediAcademy(before.JediAcademy);
            }
            if (c.Morrowind == null) c.Morrowind = Games.FindMorrowind();
            if (c.JediAcademy == null) c.JediAcademy = Games.FindJediAcademy();
            return c;
        }

        /// A path as openmw.cfg writes it: quoted, with & before a & or a quote.
        static string Quote(string path) { return "\"" + path.Replace("&", "&&").Replace("\"", "&\"") + "\""; }

        static string Full(string path, string what)
        {
            try
            {
                path = Path.GetFullPath(path.Trim().Trim('"'));
                return path.Length > 3 ? path.TrimEnd('\\') : path;
            }
            catch (Exception) { throw new SetupException("The " + what + " folder is not a folder's name: " + path); }
        }

        static bool Same(string a, string b) { return string.Equals(a, b, StringComparison.OrdinalIgnoreCase); }
        static bool Within(string inner, string outer) { return (inner + "\\").StartsWith(outer.TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase); }

        public static void Check(Choices c)
        {
            if (!Environment.Is64BitOperatingSystem) throw new SetupException("Jediwind needs a 64-bit Windows 10 or 11.");
            if (!File.Exists(Path.Combine(GameSource, "openmw.exe")))
                throw new SetupException("The game folder is not beside setup. Extract the whole zip first.");
            if (c.Morrowind == null) throw new SetupException("Morrowind was not found. Pick the folder that holds Data Files.");
            if (c.JediAcademy == null) throw new SetupException("Jedi Academy was not found. Pick the folder that holds GameData.");
            c.InstallDir = Full(c.InstallDir, "install");
            c.ProfileDir = Full(c.ProfileDir, "settings");
            if (c.InstallDir.Length <= 3) throw new SetupException("Pick a folder to install to, not a whole drive.");
            if (Same(c.InstallDir, c.ProfileDir)) throw new SetupException("The game and its settings need two different folders.");
            foreach (string game in new string[] { c.Morrowind, c.JediAcademy, Here })
                if (Within(c.InstallDir, game)) throw new SetupException("Pick an install folder outside " + game);
            // Only an empty folder or an earlier install: updating and uninstalling remove files there.
            if (Directory.Exists(c.InstallDir) && Directory.GetFileSystemEntries(c.InstallDir).Length > 0
                && !File.Exists(Path.Combine(c.InstallDir, InstallInfo.FileName)) && !File.Exists(Path.Combine(c.InstallDir, "install-info.json")))
                throw new SetupException("The install folder holds other files. Pick an empty or a new one.");
        }

        static void CopyFile(string from, string to, byte[] buffer)
        {
            if (File.Exists(to)) File.SetAttributes(to, FileAttributes.Normal);
            using (FileStream source = new FileStream(from, FileMode.Open, FileAccess.Read, FileShare.Read))
            using (FileStream target = new FileStream(to, FileMode.Create, FileAccess.Write, FileShare.None))
                for (int n; (n = source.Read(buffer, 0, buffer.Length)) > 0; ) target.Write(buffer, 0, n);
        }

        /// `report` gets what is being done and how far it is (0 to 1).
        public static void Install(Choices c, Action<string, float> report)
        {
            Check(c);
            Log("Installing " + Version + " to " + c.InstallDir + "; settings " + c.ProfileDir + "; Morrowind " + c.Morrowind + "; Jedi Academy " + c.JediAcademy);
            InstallInfo info = new InstallInfo();
            info.Version = Version;
            info.Profile = c.ProfileDir;
            info.Morrowind = c.Morrowind;
            info.JediAcademy = c.JediAcademy;

            string source = GameSource;
            long total = 0, done = 0;
            foreach (string file in Directory.GetFiles(source, "*", SearchOption.AllDirectories))
            {
                info.Files.Add(file.Substring(source.Length + 1));
                total += new FileInfo(file).Length;
            }
            try
            {
                DriveInfo drive = new DriveInfo(Path.GetPathRoot(c.InstallDir));
                if (drive.AvailableFreeSpace < total + (50 << 20))
                    throw new SetupException("Not enough room on " + drive.Name + ": Jediwind needs " + ((total >> 20) + 50) + " MB.");
            }
            catch (ArgumentException) { } // a network folder: no way to ask
            InstallInfo before = InstallInfo.Load(c.InstallDir);
            string exe = Path.Combine(c.InstallDir, "openmw.exe");
            if (File.Exists(exe))
                try { using (new FileStream(exe, FileMode.Open, FileAccess.ReadWrite, FileShare.None)) { } }
                catch (IOException) { throw new SetupException("Jediwind is running. Close the game, then install again."); }

            // The record goes first, so that a copy cut short can be repeated or removed.
            report("Copying the game", 0f);
            Directory.CreateDirectory(c.InstallDir);
            info.Files.Add(Uninstaller);
            info.Files.Add("launcher.ini");
            if (before != null)
                foreach (string s in before.Shortcuts) info.Shortcuts.Add(s);
            info.Save(c.InstallDir);
            byte[] buffer = new byte[1 << 20];
            foreach (string file in info.Files)
            {
                string from = Path.Combine(source, file);
                if (!File.Exists(from)) continue;
                string to = Path.Combine(c.InstallDir, file);
                Directory.CreateDirectory(Path.GetDirectoryName(to));
                CopyFile(from, to, buffer);
                done += new FileInfo(from).Length;
                report("Copying the game", 0.85f * done / Math.Max(1, total));
            }
            CopyFile(Application.ExecutablePath, Path.Combine(c.InstallDir, Uninstaller), buffer);
            // What an earlier version had and this one has not.
            List<string> old = new List<string>(new string[] { "install-info.json", "uninstall.ps1", "Uninstall Jediwind.cmd" });
            if (before != null) old.AddRange(before.Files);
            HashSet<string> now = new HashSet<string>(info.Files, StringComparer.OrdinalIgnoreCase);
            foreach (string file in old)
                if (!now.Contains(file)) Remove(c.InstallDir, file);

            report("Writing the configuration", 0.87f);
            Directory.CreateDirectory(Path.Combine(c.ProfileDir, "data"));
            WriteGameConfig(c);
            WriteLauncher(c);
            report("Importing Morrowind's settings", 0.9f);
            WritePlayerConfig(c);
            WriteSettings(c);

            report("Creating shortcuts", 0.97f);
            List<string> links = new List<string>();
            if (c.StartMenu) links.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "Jediwind.lnk"));
            if (c.Desktop) links.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "Jediwind.lnk"));
            foreach (string s in info.Shortcuts)
                if (!links.Contains(s)) DeleteFile(s);
            info.Shortcuts.Clear();
            foreach (string link in links)
                // The game is installed all the same if a shortcut cannot be made (a policy, a redirected desktop).
                try { Shortcut.Create(link, Path.Combine(c.InstallDir, Launcher), c.InstallDir, "Jediwind"); info.Shortcuts.Add(link); }
                catch (Exception e) { Log("No shortcut " + link + ": " + e.Message); }
            if (c.Register)
                try { Register(c, info.Version, total); info.Registered = true; }
                catch (Exception e) { Log("Not added to Windows' installed apps: " + e.Message); }
            else if (before != null) info.Registered = before.Registered;
            info.Save(c.InstallDir);
            report("Installed", 1f);
            Log("Installed.");
        }

        /// The game's own openmw.cfg: where the profile is. The rest of the template stays.
        static void WriteGameConfig(Choices c)
        {
            List<string> lines = new List<string>();
            foreach (string line in File.ReadAllLines(Path.Combine(GameSource, "openmw.cfg")))
                if (line.StartsWith("data-local=")) lines.Add("data-local=" + Quote(Path.Combine(c.ProfileDir, @"data\data")));
                else if (line.StartsWith("user-data=")) lines.Add("user-data=" + Quote(Path.Combine(c.ProfileDir, "data")));
                else if (line.StartsWith("config=")) lines.Add("config=" + Quote(c.ProfileDir));
                else if (line.StartsWith("resources=")) lines.Add("resources=\"?local?resources\"");
                else if (line.StartsWith("data=./resources/vfs-mw")) lines.Add("data=\"?local?resources/vfs-mw\"");
                else lines.Add(line);
            WriteLines(Path.Combine(c.InstallDir, "openmw.cfg"), lines);
        }

        static void WriteLauncher(Choices c)
        {
            WriteLines(Path.Combine(c.InstallDir, "launcher.ini"), File.ReadAllLines(Path.Combine(GameSource, "launcher.ini")));
        }

        /// The player's openmw.cfg: Morrowind's settings, data and add-ons, then Jediwind's, then
        /// the mods an earlier one had.
        static void WritePlayerConfig(Choices c)
        {
            string file = Path.Combine(c.ProfileDir, "openmw.cfg");
            string[] earlier = new string[0];
            if (File.Exists(file))
            {
                earlier = File.ReadAllLines(file);
                File.Copy(file, file + ".before-setup-" + DateTime.Now.ToString("yyyyMMdd-HHmmss"), true);
            }
            string ini = Path.Combine(c.Morrowind, "Morrowind.ini");
            string imported = Path.Combine(c.ProfileDir, "openmw-import.tmp");
            List<string> fromIni = new List<string>();
            WriteLines(imported, new string[] { "# import" });
            try
            {
                if (!File.Exists(ini)) Log("No Morrowind.ini: the game's defaults are used.");
                else
                {
                    ProcessStartInfo start = new ProcessStartInfo(Path.Combine(c.InstallDir, "openmw-iniimporter.exe"),
                        "-i \"" + ini + "\" -c \"" + imported + "\" -g -e win1252");
                    start.UseShellExecute = false;
                    start.CreateNoWindow = true;
                    start.WorkingDirectory = c.InstallDir;
                    using (Process importer = Process.Start(start))
                    {
                        if (!importer.WaitForExit(60000)) { importer.Kill(); Log("The Morrowind.ini importer did not finish."); }
                        else if (importer.ExitCode != 0) Log("Morrowind.ini could not be imported (" + importer.ExitCode + "): the game's defaults are used.");
                        else
                            foreach (string line in File.ReadAllLines(imported))
                                if (line.StartsWith("fallback=") || line.StartsWith("fallback-archive=") || line.StartsWith("encoding=") || line.StartsWith("no-sound=")) fromIni.Add(line);
                    }
                }
            }
            catch (System.ComponentModel.Win32Exception e) { Log("The Morrowind.ini importer did not start: " + e.Message); }
            finally { DeleteFile(imported); }

            string data = Path.Combine(c.Morrowind, "Data Files");
            List<string> lines = new List<string>();
            lines.Add("# Written by the setup of " + Version + ". Running setup again rewrites it: mods added here are carried");
            lines.Add("# over to the end, and the file as it was is kept beside it.");
            lines.Add("");
            lines.Add("# Morrowind, from Morrowind.ini");
            lines.AddRange(fromIni);
            if (!fromIni.Exists(l => l.StartsWith("encoding="))) lines.Add("encoding=win1252");
            foreach (string bsa in new string[] { "Morrowind.bsa", "Tribunal.bsa", "Bloodmoon.bsa" })
                if (File.Exists(Path.Combine(data, bsa)) && !fromIni.Exists(l => Same(l, "fallback-archive=" + bsa))) lines.Add("fallback-archive=" + bsa);
            lines.Add("data=" + Quote(data));
            foreach (string esm in new string[] { "Morrowind.esm", "Tribunal.esm", "Bloodmoon.esm" })
                if (File.Exists(Path.Combine(data, esm))) lines.Add("content=" + esm);
            lines.Add("");
            lines.Add("# Jediwind: Jedi Academy is read from its installation; nothing is copied.");
            lines.Add("jedi-academy=" + Quote(c.JediAcademy));
            lines.Add("# Jedi Academy mods (PK3 files) can be added, one per line, later ones winning:");
            lines.Add("#   jedi-academy-archive=\"C:\\path\\to\\a-mod.pk3\"");
            lines.Add("# The saber duels and their test menu (loaded from the launcher's Saber Duels only).");
            lines.Add("data=" + Quote(Path.Combine(c.InstallDir, @"mods\jediwind-duels")));
            lines.Add("# Starter kit: sabers in the inventory of a new game. Remove both lines to turn it off.");
            lines.Add("data=" + Quote(Path.Combine(c.InstallDir, @"mods\jediwind-starter")));
            lines.Add("content=jediwind-starter.omwscripts");

            HashSet<string> have = new HashSet<string>(lines, StringComparer.OrdinalIgnoreCase);
            List<string> mods = new List<string>();
            foreach (string line in earlier)
            {
                if (have.Contains(line)) continue;
                if (line.StartsWith("content=") || line.StartsWith("fallback-archive=") || line.StartsWith("groundcover=") || line.StartsWith("jedi-academy-archive=")) mods.Add(line);
                else if (line.StartsWith("data="))
                {
                    string dir = line.Substring(5).Trim().Trim('"').Replace("&&", "&");
                    // Not the folders setup itself wrote for another place.
                    if (Regex.IsMatch(dir, @"[\\/]mods[\\/]jediwind-(starter|duels)$", RegexOptions.IgnoreCase)) continue;
                    if (File.Exists(Path.Combine(dir, "Morrowind.esm"))) continue;
                    mods.Add(line);
                }
            }
            if (mods.Count > 0)
            {
                lines.Add("");
                lines.Add("# Mods");
                lines.AddRange(mods);
                Log("Carried over " + mods.Count + " lines of mods.");
            }
            WriteLines(file, lines);
        }

        /// A first settings.cfg: this screen's own size (the engine's default is a small window).
        static void WriteSettings(Choices c)
        {
            string file = Path.Combine(c.ProfileDir, "settings.cfg");
            if (File.Exists(file)) return;
            Size screen = Screen.PrimaryScreen.Bounds.Size;
            WriteLines(file, new string[] { "[Video]", "resolution x = " + screen.Width, "resolution y = " + screen.Height, "window mode = 1" });
        }

        static void Register(Choices c, string version, long size)
        {
            using (RegistryKey key = Registry.CurrentUser.CreateSubKey(RegistryPath))
            {
                string uninstaller = Path.Combine(c.InstallDir, Uninstaller);
                key.SetValue("DisplayName", "Jediwind");
                key.SetValue("DisplayVersion", version.Substring(version.LastIndexOf(' ') + 1));
                key.SetValue("Publisher", "Jediwind");
                key.SetValue("InstallLocation", c.InstallDir);
                key.SetValue("DisplayIcon", uninstaller);
                key.SetValue("UninstallString", "\"" + uninstaller + "\"");
                key.SetValue("QuietUninstallString", "\"" + uninstaller + "\" --silent");
                key.SetValue("EstimatedSize", (int)(size >> 10), RegistryValueKind.DWord);
                key.SetValue("NoModify", 1, RegistryValueKind.DWord);
                key.SetValue("NoRepair", 1, RegistryValueKind.DWord);
            }
        }

        static void DeleteFile(string file)
        {
            try { if (File.Exists(file)) { File.SetAttributes(file, FileAttributes.Normal); File.Delete(file); } }
            catch (Exception e) { Log("Left behind: " + file + " (" + e.Message + ")"); }
        }

        static void Remove(string dir, string file)
        {
            string path;
            try { path = Path.GetFullPath(Path.Combine(dir, file)); } catch (Exception) { return; }
            if (Within(path, dir)) DeleteFile(path);
        }

        /// Removes what setup put here and nothing else; the settings and saves only if asked.
        public static void Uninstall(string dir, bool removeSaves)
        {
            InstallInfo info = InstallInfo.Load(dir);
            if (info == null) throw new SetupException("This folder is not a Jediwind install: " + dir);
            string exe = Path.Combine(dir, "openmw.exe");
            if (File.Exists(exe))
                try { using (new FileStream(exe, FileMode.Open, FileAccess.ReadWrite, FileShare.None)) { } }
                catch (IOException) { throw new SetupException("Jediwind is running. Close the game, then try again."); }
            Log("Removing " + info.Version + " from " + dir);
            foreach (string link in info.Shortcuts) DeleteFile(link);
            if (info.Registered)
            {
                bool ours;
                using (RegistryKey key = Registry.CurrentUser.OpenSubKey(RegistryPath))
                    ours = key != null && Same(key.GetValue("InstallLocation") as string, dir);
                if (ours) Registry.CurrentUser.DeleteSubKeyTree(RegistryPath, false);
            }
            if (removeSaves && File.Exists(Path.Combine(info.Profile, "openmw.cfg"))) Directory.Delete(info.Profile, true);
            foreach (string file in info.Files)
                if (!Same(file, Uninstaller)) Remove(dir, file);
            Remove(dir, InstallInfo.FileName);
            RemoveEmpty(dir);
            // This program runs from the folder: it and the folder (if nothing else is in it) go once it has ended.
            mLeftover = dir;
            Log("Removed.");
        }

        static string mLeftover;

        static void RemoveEmpty(string dir)
        {
            foreach (string child in Directory.GetDirectories(dir))
            {
                RemoveEmpty(child);
                try { if (Directory.GetFileSystemEntries(child).Length == 0) Directory.Delete(child); } catch (Exception) { }
            }
        }

        public static void Finish()
        {
            if (mLeftover == null || !Same(Here, mLeftover)) return;
            // The folder goes to cmd in its environment, not in the command: names may hold & or %.
            ProcessStartInfo start = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"),
                "/v:on /c ping -n 3 127.0.0.1 >nul & del /q \"!JW_EXE!\" & rmdir \"!JW_DIR!\"");
            start.UseShellExecute = false;
            start.CreateNoWindow = true;
            start.WorkingDirectory = Path.GetTempPath();
            start.EnvironmentVariables["JW_EXE"] = Application.ExecutablePath;
            start.EnvironmentVariables["JW_DIR"] = mLeftover;
            try { Process.Start(start); } catch (Exception e) { Log("Left behind: " + mLeftover + " (" + e.Message + ")"); }
        }
    }

    // ---- Windows' own pieces ----

    static class Shortcut
    {
        [ComImport, Guid("00021401-0000-0000-C000-000000000046")] class ShellLink { }

        [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("000214F9-0000-0000-C000-000000000046")]
        interface IShellLinkW
        {
            void GetPath([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder file, int max, IntPtr data, uint flags);
            void GetIDList(out IntPtr list);
            void SetIDList(IntPtr list);
            void GetDescription([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder name, int max);
            void SetDescription([MarshalAs(UnmanagedType.LPWStr)] string name);
            void GetWorkingDirectory([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder dir, int max);
            void SetWorkingDirectory([MarshalAs(UnmanagedType.LPWStr)] string dir);
            void GetArguments([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder args, int max);
            void SetArguments([MarshalAs(UnmanagedType.LPWStr)] string args);
            void GetHotkey(out short key);
            void SetHotkey(short key);
            void GetShowCmd(out int show);
            void SetShowCmd(int show);
            void GetIconLocation([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder path, int max, out int icon);
            void SetIconLocation([MarshalAs(UnmanagedType.LPWStr)] string path, int icon);
            void SetRelativePath([MarshalAs(UnmanagedType.LPWStr)] string path, uint reserved);
            void Resolve(IntPtr window, uint flags);
            void SetPath([MarshalAs(UnmanagedType.LPWStr)] string file);
        }

        public static void Create(string file, string target, string dir, string description)
        {
            IShellLinkW link = (IShellLinkW)new ShellLink();
            link.SetPath(target);
            link.SetWorkingDirectory(dir);
            link.SetDescription(description);
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            ((IPersistFile)link).Save(file, true);
        }
    }

    /// Windows' folder window (the one with an address bar, where a path can be pasted).
    static class FolderPicker
    {
        [ComImport, Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7")] class FileOpenDialog { }

        [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE")]
        interface IShellItem
        {
            void BindToHandler(IntPtr context, ref Guid handler, ref Guid id, out IntPtr result);
            void GetParent(out IShellItem parent);
            void GetDisplayName(uint form, [MarshalAs(UnmanagedType.LPWStr)] out string name);
            void GetAttributes(uint mask, out uint attributes);
            void Compare(IShellItem other, uint hint, out int order);
        }

        [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("42F85136-DB7E-439C-85F1-E4075D135FC8")]
        interface IFileDialog
        {
            [PreserveSig] int Show(IntPtr owner);
            void SetFileTypes(uint count, IntPtr types);
            void SetFileTypeIndex(uint index);
            void GetFileTypeIndex(out uint index);
            void Advise(IntPtr events, out uint cookie);
            void Unadvise(uint cookie);
            void SetOptions(uint options);
            void GetOptions(out uint options);
            void SetDefaultFolder(IShellItem item);
            void SetFolder(IShellItem item);
            void GetFolder(out IShellItem item);
            void GetCurrentSelection(out IShellItem item);
            void SetFileName([MarshalAs(UnmanagedType.LPWStr)] string name);
            void GetFileName([MarshalAs(UnmanagedType.LPWStr)] out string name);
            void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string title);
            void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)] string text);
            void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)] string text);
            void GetResult(out IShellItem item);
        }

        [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
        static extern int SHCreateItemFromParsingName(string path, IntPtr context, ref Guid id, out IShellItem item);

        /// The folder picked, or null.
        public static string Pick(IWin32Window owner, string title, string start)
        {
            while (!string.IsNullOrEmpty(start) && !Directory.Exists(start))
                try { start = Path.GetDirectoryName(start); } catch (Exception) { start = null; }
            try
            {
                IFileDialog dialog = (IFileDialog)new FileOpenDialog();
                uint options;
                dialog.GetOptions(out options);
                dialog.SetOptions(options | 0x20 /* FOS_PICKFOLDERS */ | 0x40 /* FOS_FORCEFILESYSTEM */);
                dialog.SetTitle(title);
                Guid id = typeof(IShellItem).GUID;
                IShellItem item;
                if (!string.IsNullOrEmpty(start) && SHCreateItemFromParsingName(start, IntPtr.Zero, ref id, out item) == 0) dialog.SetFolder(item);
                if (dialog.Show(owner.Handle) != 0) return null;
                dialog.GetResult(out item);
                string path;
                item.GetDisplayName(0x80058000 /* SIGDN_FILESYSPATH */, out path);
                return path;
            }
            catch (Exception e)
            {
                if (!(e is COMException) && !(e is InvalidCastException)) throw;
                using (FolderBrowserDialog dialog = new FolderBrowserDialog())
                {
                    dialog.Description = title;
                    dialog.SelectedPath = start ?? "";
                    return dialog.ShowDialog(owner) == DialogResult.OK ? dialog.SelectedPath : null;
                }
            }
        }
    }

    // ---- the window ----

    class SetupForm : TerminalForm
    {
        enum Page { Choose, Working, Done, Uninstall, Removed }

        const float FieldHeight = 50, FieldGap = 9, SwitchHeight = 36, WindowHeight = 612;

        readonly Choices mChoices;
        readonly string mDir; // the install to remove, or null
        readonly string mVersion;
        readonly List<Plate> mFields = new List<Plate>();   // install to, settings, Morrowind, Jedi Academy
        readonly List<Plate> mSwitches = new List<Plate>(); // Start menu, desktop
        readonly Plate mGo = new Plate(), mClose = new Plate();
        readonly List<Plate> mPlates = new List<Plate>();   // the ones of this page
        Page mPage;
        volatile string mStep = "";
        float mProgress;

        public SetupForm(Choices choices, string dir) : base(dir == null ? "Jediwind Setup" : "Uninstall Jediwind", WindowHeight)
        {
            mChoices = choices;
            mDir = dir;
            InstallInfo info = dir == null ? null : InstallInfo.Load(dir);
            mVersion = info != null ? info.Version : Setup.Version;
            float y = HeaderHeight;
            foreach (string label in new string[] { "Install to", "Settings and saves", "Morrowind", "Jedi Academy" })
            {
                Plate p = new Plate();
                p.Title = label;
                p.Bounds = new RectangleF(PlateMargin, y, BaseWidth - 2 * PlateMargin, FieldHeight);
                mFields.Add(p);
                y += FieldHeight + FieldGap;
            }
            float half = (BaseWidth - 2 * PlateMargin - FieldGap) / 2;
            foreach (string label in new string[] { "Start menu shortcut", "Desktop shortcut" })
            {
                Plate p = new Plate();
                p.Title = label;
                p.Bounds = new RectangleF(PlateMargin + mSwitches.Count * (half + FieldGap), y, half, SwitchHeight);
                mSwitches.Add(p);
            }
            mGo.Legend = mClose.Legend = "";
            Go(dir == null ? Page.Choose : Page.Uninstall);
        }

        protected override IList<Plate> Plates { get { return mPlates; } }

        void Go(Page page)
        {
            mPage = page;
            mPlates.Clear();
            mFocus = 0;
            mHot = -1;
            float bottom = WindowHeight - FooterHeight - PlateHeight;
            RectangleF low = new RectangleF(PlateMargin, bottom, BaseWidth - 2 * PlateMargin, PlateHeight);
            RectangleF high = new RectangleF(PlateMargin, bottom - PlateHeight - PlateGap, BaseWidth - 2 * PlateMargin, PlateHeight);
            mGo.Bounds = page == Page.Choose ? low : high;
            mClose.Bounds = low;
            if (page == Page.Choose)
            {
                mPlates.AddRange(mFields);
                mPlates.AddRange(mSwitches);
                mPlates.Add(mGo);
                mFocus = mPlates.Count - 1;
                mGo.Title = "Install";
                Refill();
            }
            else if (page == Page.Done)
            {
                mGo.Title = "Play";
                mGo.Subtitle = "Open the Jediwind launcher";
                mClose.Title = "Close";
                mClose.Subtitle = mChoices.StartMenu ? "Jediwind is in the Start menu" : "Start Jediwind.exe in the install folder to play";
                mPlates.Add(mGo);
                mPlates.Add(mClose);
            }
            else if (page == Page.Uninstall)
            {
                mGo.Title = "Uninstall";
                mGo.Subtitle = "Remove Jediwind; settings and saves stay";
                mClose.Title = "Keep it";
                mClose.Subtitle = "Close without changing anything";
                mPlates.Add(mGo);
                mPlates.Add(mClose);
                mFocus = 1;
            }
            else if (page == Page.Removed)
            {
                mClose.Title = "Close";
                mClose.Subtitle = "Settings and saves were kept";
                mPlates.Add(mClose);
            }
            Invalidate();
        }

        /// The fields' text and what the Install plate says, from the choices.
        void Refill()
        {
            mFields[0].Subtitle = mChoices.InstallDir;
            mFields[1].Subtitle = mChoices.ProfileDir;
            mFields[2].Subtitle = mChoices.Morrowind;
            mFields[3].Subtitle = mChoices.JediAcademy;
            mFields[2].Problem = mChoices.Morrowind == null ? "Not found: press to pick the folder that holds Data Files" : null;
            mFields[3].Problem = mChoices.JediAcademy == null ? "Not found: press to pick the folder that holds GameData" : null;
            mGo.Problem = mFields[2].Problem != null || mFields[3].Problem != null ? "Your own copies of both games are needed" : null;
            mGo.Subtitle = InstallInfoExists() ? "Update the Jediwind in that folder; saves are kept" : "Your copies of both games are read, never changed";
        }

        bool InstallInfoExists()
        {
            try { return File.Exists(Path.Combine(mChoices.InstallDir, InstallInfo.FileName)); } catch (Exception) { return false; }
        }

        protected override void Press(int index)
        {
            if (index < 0 || index >= mPlates.Count) return;
            Plate p = mPlates[index];
            mStatus = null;
            if (p == mClose) Close();
            else if (p == mGo && mPage == Page.Choose) Install();
            else if (p == mGo && mPage == Page.Uninstall) Uninstall();
            else if (p == mGo) Play();
            else if (p == mSwitches[0]) mChoices.StartMenu = !mChoices.StartMenu;
            else if (p == mSwitches[1]) mChoices.Desktop = !mChoices.Desktop;
            else PickFolder(mFields.IndexOf(p));
            Invalidate();
        }

        void PickFolder(int field)
        {
            string[] titles = { "Where Jediwind goes", "Where Jediwind keeps settings and saves", "Morrowind's folder (it holds Data Files)", "Jedi Academy's folder (it holds GameData)" };
            string[] now = { mChoices.InstallDir, mChoices.ProfileDir, mChoices.Morrowind, mChoices.JediAcademy };
            string picked = FolderPicker.Pick(this, titles[field], now[field]);
            if (picked == null) return;
            if (field == 0 || field == 1)
            {
                // A folder with other things in it gets one of Jediwind's own inside.
                string mine = field == 0 ? InstallInfo.FileName : "openmw.cfg";
                try
                {
                    if (Directory.Exists(picked) && Directory.GetFileSystemEntries(picked).Length > 0 && !File.Exists(Path.Combine(picked, mine)))
                        picked = Path.Combine(picked, "Jediwind");
                }
                catch (Exception e) { mStatus = e.Message; return; }
                if (field == 0) mChoices.InstallDir = picked; else mChoices.ProfileDir = picked;
            }
            else
            {
                string found = field == 2 ? Games.ResolveMorrowind(picked) : Games.ResolveJediAcademy(picked);
                if (found == null) mStatus = field == 2 ? "No Morrowind in " + picked : "No Jedi Academy in " + picked;
                else if (field == 2) mChoices.Morrowind = found;
                else mChoices.JediAcademy = found;
            }
            Refill();
        }

        void Work(Action work, Page after, Page back)
        {
            Go(Page.Working);
            Cursor = Cursors.Default;
            Thread thread = new Thread(delegate()
            {
                string problem = null;
                try { work(); }
                catch (UnauthorizedAccessException e) { problem = "Windows did not allow it. Pick another folder."; Setup.Log(e.ToString()); }
                catch (Exception e) { problem = e.Message.Replace("\r", "").Replace('\n', ' '); Setup.Log(e.ToString()); }
                BeginInvoke(new Action(delegate()
                {
                    Go(problem == null ? after : back);
                    mStatus = problem;
                }));
            });
            thread.SetApartmentState(ApartmentState.STA); // for the shell's shortcuts
            thread.IsBackground = false;
            thread.Start();
        }

        void Install()
        {
            try { Setup.Check(mChoices); }
            catch (Exception e) { mStatus = e.Message; return; }
            Work(delegate { Setup.Install(mChoices, delegate(string step, float part) { mStep = step; mProgress = part; }); }, Page.Done, Page.Choose);
        }

        void Uninstall()
        {
            mStep = "Removing Jediwind";
            mProgress = 0.5f;
            Work(delegate { Setup.Uninstall(mDir, false); }, Page.Removed, Page.Uninstall);
        }

        void Play()
        {
            try
            {
                ProcessStartInfo start = new ProcessStartInfo(Path.Combine(mChoices.InstallDir, Setup.Launcher));
                start.WorkingDirectory = mChoices.InstallDir;
                start.UseShellExecute = false;
                Process.Start(start);
                Close();
            }
            catch (Exception e) { mStatus = "Could not start it: " + e.Message; }
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (mPage == Page.Working) e.Cancel = true; // not in the middle of writing
            base.OnFormClosing(e);
        }

        // ---- drawing ----

        /// A folder: its label, the path and what pressing it does.
        void DrawField(Graphics g, Plate p, int i)
        {
            bool lit = mHot == i || (mHot < 0 && mFocus == i), dead = p.Problem != null;
            PointF[] shape = Cut(p.Bounds, 10);
            using (SolidBrush b = new SolidBrush(lit ? Color.FromArgb(22, 66, 150) : Color.FromArgb(9, 26, 66))) g.FillPolygon(b, shape);
            using (Pen line = new Pen(dead ? sAlert : lit ? sAccent : Color.FromArgb(110, sLine), lit ? 2f : 1f)) g.DrawPolygon(line, shape);
            RectangleF r = p.Bounds;
            using (SolidBrush lamp = new SolidBrush(dead ? sAlert : sAccent)) g.FillRectangle(lamp, r.Left + 16, r.Top + 14, 5, 5);
            using (Font label = TextFont(8f))
            using (Font path = TextFont(9.5f))
            using (SolidBrush dim = new SolidBrush(lit ? Color.FromArgb(190, 214, 246) : Color.FromArgb(110, 146, 198)))
            using (SolidBrush text = new SolidBrush(dead ? Color.FromArgb(255, 120, 104) : lit ? Color.White : sText))
            {
                Centered(g, p.Title.ToUpperInvariant(), label, dim, new RectangleF(r.Left + 28, r.Top + 8, 260, 16), StringAlignment.Near);
                Centered(g, dead ? "PICK A FOLDER" : "CHANGE", label, dim, new RectangleF(r.Right - 140, r.Top + 8, 124, 16), StringAlignment.Far);
                Centered(g, dead ? p.Problem : p.Subtitle, path, text, new RectangleF(r.Left + 28, r.Top + 24, r.Width - 44, 20), StringAlignment.Near);
            }
        }

        void DrawSwitch(Graphics g, Plate p, int i, bool on)
        {
            bool lit = mHot == i || (mHot < 0 && mFocus == i);
            RectangleF r = p.Bounds, box = new RectangleF(r.Left + 16, r.Top + 11, 14, 14);
            PointF[] shape = Cut(r, 10);
            using (SolidBrush b = new SolidBrush(lit ? Color.FromArgb(22, 66, 150) : Color.FromArgb(9, 26, 66))) g.FillPolygon(b, shape);
            using (Pen line = new Pen(lit ? sAccent : Color.FromArgb(110, sLine), lit ? 2f : 1f)) g.DrawPolygon(line, shape);
            using (Pen line = new Pen(on ? sAccent : sDim, 1.5f)) g.DrawRectangle(line, box.X, box.Y, box.Width, box.Height);
            if (on) using (SolidBrush b = new SolidBrush(sAccent)) g.FillRectangle(b, box.X + 4, box.Y + 4, 6.5f, 6.5f);
            using (Font font = TextFont(9f))
            using (SolidBrush text = new SolidBrush(lit ? Color.White : sText))
                Centered(g, p.Title, font, text, new RectangleF(r.Left + 42, r.Top, r.Width - 54, r.Height), StringAlignment.Near);
        }

        /// A bar of blocks that fill up, the one being filled blinking.
        void DrawProgress(Graphics g, float time)
        {
            const int blocks = 40;
            RectangleF r = new RectangleF(PlateMargin, 330, BaseWidth - 2 * PlateMargin, 40);
            using (Pen line = new Pen(sLine, 1f)) g.DrawPolygon(line, Cut(r, 10));
            float step = (r.Width - 28) / blocks;
            int full = (int)(mProgress * blocks);
            for (int i = 0; i < blocks; i++)
            {
                bool on = i < full || (i == full && (int)(time * 5f) % 2 == 0);
                using (SolidBrush b = new SolidBrush(on ? (i < full ? sLine : sAccent) : Color.FromArgb(40, sLine)))
                    g.FillRectangle(b, r.Left + 14 + i * step, r.Top + 12, step - 3, r.Height - 24);
            }
            using (Font font = TextFont(9.5f))
            using (SolidBrush text = new SolidBrush(sText))
                Centered(g, (int)(mProgress * 100) + "%", font, text, new RectangleF(r.Left, r.Bottom + 8, r.Width, 22), StringAlignment.Center);
        }

        void DrawHeading(Graphics g, string heading, string[] lines)
        {
            using (Font title = TitleFont(17f))
            using (Font font = TextFont(9.5f))
            using (SolidBrush white = new SolidBrush(Color.White))
            using (SolidBrush text = new SolidBrush(sText))
            {
                Centered(g, heading.ToUpperInvariant(), title, white, new RectangleF(PlateMargin, 196, BaseWidth - 2 * PlateMargin, 34), StringAlignment.Center);
                for (int i = 0; i < lines.Length; i++)
                    Centered(g, lines[i], font, text, new RectangleF(PlateMargin, 242 + i * 24, BaseWidth - 2 * PlateMargin, 22), StringAlignment.Center);
            }
        }

        protected override void DrawContent(Graphics g, float time)
        {
            if (mPage == Page.Choose)
            {
                for (int i = 0; i < mFields.Count; i++) DrawField(g, mFields[i], i);
                DrawSwitch(g, mSwitches[0], mFields.Count, mChoices.StartMenu);
                DrawSwitch(g, mSwitches[1], mFields.Count + 1, mChoices.Desktop);
                DrawPlate(g, time, mGo, mPlates.Count - 1, true);
            }
            else
            {
                if (mPage == Page.Working) { DrawHeading(g, mStep, new string[0]); DrawProgress(g, time); }
                else if (mPage == Page.Done) DrawHeading(g, "Installed", new string[] { mChoices.InstallDir, "Settings and saves: " + mChoices.ProfileDir });
                else if (mPage == Page.Uninstall) DrawHeading(g, "Uninstall Jediwind?", new string[] { mDir, "Morrowind and Jedi Academy are not touched." });
                else DrawHeading(g, "Jediwind was removed", new string[0]);
                for (int i = 0; i < mPlates.Count; i++) DrawPlate(g, time, mPlates[i], i, true);
            }
            DrawFooter(g, time, mVersion);
        }

        /// For checking the layout: a page as it would look.
        public void Show(string page)
        {
            if (page == "working") { mStep = "Copying the game"; mProgress = 0.62f; Go(Page.Working); }
            else if (page == "done") Go(Page.Done);
            else if (page == "uninstall") Go(Page.Uninstall);
            else if (page == "removed") Go(Page.Removed);
            else if (page == "failed") { mChoices.JediAcademy = null; Refill(); mStatus = "No Jedi Academy in C:\\Games\\Other"; }
        }
    }

    static class SetupProgram
    {
        [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

        static string Option(string[] args, string name)
        {
            for (int i = 0; i + 1 < args.Length; i++)
                if (args[i] == name) return args[i + 1];
            return null;
        }

        static bool Has(string[] args, string name) { return Array.IndexOf(args, name) >= 0; }

        [STAThread]
        static int Main(string[] args)
        {
            SetProcessDPIAware();
            Application.EnableVisualStyles();
            bool remove = Has(args, "--uninstall") || File.Exists(Path.Combine(Setup.Here, InstallInfo.FileName));
            bool silent = Has(args, "--silent");
            try
            {
                if (remove && silent)
                {
                    Setup.Uninstall(Setup.Here, Has(args, "--remove-saves"));
                    Setup.Finish();
                    return 0;
                }
                Choices c = remove ? new Choices() : Setup.Defaults();
                if (!remove)
                {
                    c.InstallDir = Option(args, "--install-dir") ?? c.InstallDir;
                    c.ProfileDir = Option(args, "--profile-dir") ?? c.ProfileDir;
                    if (Option(args, "--morrowind") != null) c.Morrowind = Games.ResolveMorrowind(Option(args, "--morrowind"));
                    if (Option(args, "--jedi-academy") != null) c.JediAcademy = Games.ResolveJediAcademy(Option(args, "--jedi-academy"));
                    c.StartMenu = !Has(args, "--no-start-menu");
                    c.Desktop = !Has(args, "--no-desktop");
                    c.Register = !Has(args, "--no-register");
                }
                if (silent)
                {
                    Setup.Install(c, delegate { });
                    return 0;
                }
                using (SetupForm form = new SetupForm(c, remove ? Setup.Here : null))
                {
                    string shot = Option(args, "--shot");
                    if (shot != null)
                    {
                        form.Show(Option(args, "--page") ?? "choose");
                        form.SaveShot(shot);
                        return 0;
                    }
                    Application.Run(form);
                }
                Setup.Finish();
                return 0;
            }
            catch (Exception e)
            {
                Setup.Log(e.ToString());
                if (!silent) MessageBox.Show(e.Message, "Jediwind Setup", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return 1;
            }
        }
    }
}
