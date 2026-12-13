# Releasing Jediwind for Windows

A release is a zip players extract and install from. It holds no file of
Morrowind, Jedi Academy or any mod: the installer points the game at the
player's own installations, which are read where they are and never changed.

## Making one

1. Build the client and the Morrowind.ini importer:

   ```powershell
   .\jediwind\tools\build-windows.ps1 -Deps <vcpkg bundle> -Build <build dir> -Targets "openmw openmw-iniimporter"
   ```

2. Package:

   ```powershell
   .\jediwind\tools\package-windows.ps1 -Build <build dir> -Deps <vcpkg bundle> -Out <release dir> [-Version 0.4.0]
   ```

`<release dir>` then holds `Jediwind-Alpha v<version>.zip`, the one file players
need, and `SHA256SUMS.txt`. The corresponding source is inside, as the GPL
requires: the repository's files as they are when it is packaged, uncommitted
ones too (version.txt then says "with changes"). Commit first for a public
release. The packager fails if any `.pk3`, `.esm`, `.esp`, `.bsa`, `.gla` or
`.glm` file would ship, or a text file that names the developer's folders.

## What the zip holds

| Path | What |
|---|---|
| `Jediwind Setup.exe` | the installer (`jediwind/launcher/JediwindSetup.cs`) |
| `README.txt` | the player's guide (`jediwind/release/README.txt`) |
| `LICENSE.txt` | GPL 3 |
| `game\` | `openmw.exe`, `Jediwind.exe` (the launcher) and its `launcher.ini`, `openmw-iniimporter.exe`, the dependency DLLs and OSG plugins, the Visual C++ runtime (app-local), `resources\`, `defaults.bin`, the `openmw.cfg` template, `mods\jediwind-starter\`, `mods\jediwind-duels\` (`jediwind/playtest/mod`), `licenses\` (one file per library of the dependency bundle) and `version.txt` |
| `source\` | the corresponding source |

## What the installer does

`Jediwind Setup.exe` is one C# program for the .NET Framework 4 that Windows 10
and 11 hold, so it needs nothing installed, no administrator rights and no
PowerShell. It shares its look with the launcher (`Terminal.cs`).

1. Finds Morrowind (a folder with `Data Files\Morrowind.esm`) and Jedi
   Academy (`GameData\base\assets0.pk3`): every Steam library, GOG's registry
   entries, Windows' list of installed programs, the retail installers' keys,
   and the usual folders of every fixed drive. The player can pick other
   folders; one inside the game's or just above it will do.
2. Copies `game\` to the install folder (default
   `%LOCALAPPDATA%\Programs\Jediwind`). It refuses a folder that holds other
   files, one inside either game, and a running game.
3. Writes the game's `openmw.cfg` with the profile folder (default
   `Documents\My Games\Jediwind`, apart from OpenMW's own). The launcher's
   `config=default` uses it, so the path never goes through a command line.
4. Writes the player's `openmw.cfg`: `openmw-iniimporter` imports
   Morrowind.ini (archives, fallback values), then come `data=` for Morrowind's
   Data Files, `jedi-academy=`, the two mods, and the mods an earlier file
   named. That file is kept as `openmw.cfg.before-setup-<date>`.
5. Writes `settings.cfg` with the screen's own size, if there is none.
6. Creates Start menu and desktop shortcuts to the launcher and an entry in
   Windows' installed apps (current user).
7. Records what it did in `install-info.txt`. Run from the install folder, as
   `Uninstall Jediwind.exe`, the same program removes exactly those files, the
   shortcuts and the entry, and keeps the profile (`--silent --remove-saves`
   removes it too).

`--silent` installs without the window, `--shot out.png --page <page>` draws a
page to a picture. The log is `%TEMP%\Jediwind-setup.log`.

## Starter kit

`jediwind/release/mods/jediwind-starter` gives a new game three sabers and a
double-bladed staff through `I.Jediwind.giveSaber`. Players turn it off by
removing its two lines from their `openmw.cfg`.

## Checked for 0.4.0

On the developer's machine, from the zip:

- Silent install into folders with accents, Cyrillic letters and an `&` in
  their names; both Steam games found, Morrowind.ini imported. The game, with
  nothing but Windows on the PATH, mounts Jedi Academy and starts a saber duel
  (log and screenshot).
- In the window: installing over an earlier install (the mods in openmw.cfg
  carried over, the earlier file kept, a file the new version lacks removed),
  Play, the launcher's first button, both shortcuts, the installed-apps entry,
  and uninstalling (the folder gone, the settings and saves kept).
- Refused: an install folder with other files, one folder for both game and
  settings, a wrong Jedi Academy folder, uninstalling while the game runs.
- Not tested: another computer, GOG, disc or Xbox copies of the games, Windows
  10, the folder window's fallback, a 4K display.
