# Releasing Jediwind for Windows

A release is a zip players extract and install from. It holds no file of
Morrowind, Jedi Academy or any mod: the installer points the game at the
player's own installations, which are read where they are and never changed.

## Making one

1. Commit everything: the source archive is made from `HEAD`.
2. Build the client and the Morrowind.ini importer:

   ```powershell
   .\jediwind\tools\build-windows.ps1 -Deps <vcpkg bundle> -Build <build dir> -Targets "openmw openmw-iniimporter"
   ```

3. Package:

   ```powershell
   .\jediwind\tools\package-windows.ps1 -Build <build dir> -Deps <vcpkg bundle> -Out <release dir> [-Version 0.1.0-alpha]
   ```

`<release dir>` then holds `Jediwind-<version>-win64.zip` (for players),
`Jediwind-<version>-source.zip` (the corresponding source, as the GPL
requires) and `SHA256SUMS.txt`. The packager refuses a dirty tree unless
`-AllowDirty` is given, and fails if any `.pk3`, `.esm`, `.esp`, `.bsa`,
`.gla` or `.glm` file would ship.

## What the zip holds

| Path | What |
|---|---|
| `Install Jediwind.cmd` | starts `setup\install.ps1` (PowerShell, no administrator rights) |
| `README.txt` | the player's guide (`jediwind/release/README.txt`) |
| `LICENSE.txt` | GPL 3 |
| `setup\` | `install.ps1`, `uninstall.ps1`, `Uninstall Jediwind.cmd` |
| `game\` | `openmw.exe`, `openmw-iniimporter.exe`, the dependency DLLs and OSG plugins, the Visual C++ runtime (app-local), `resources\`, `defaults.bin`, the `openmw.cfg` template, `mods\jediwind-starter\`, `licenses\` (one file per library of the dependency bundle) and `version.txt` |

## What the installer does

`jediwind/release/setup/install.ps1`, with a window or `-Silent`:

1. Finds Morrowind (a folder with `Data Files\Morrowind.esm`) and Jedi
   Academy (`GameData\base\assets0.pk3`) in every Steam library, in GOG's
   registry entries and in the retail installers' registry keys; the player
   can pick other folders.
2. Copies `game\` to the install folder (default
   `%LOCALAPPDATA%\Programs\Jediwind`). It refuses a non-empty folder that is
   not an earlier Jediwind install, because uninstalling removes what it
   copied.
3. Writes the game's `openmw.cfg` with the profile folder (default
   `Documents\My Games\Jediwind`, apart from OpenMW's own).
4. Writes the player's `openmw.cfg`: `openmw-iniimporter` imports
   Morrowind.ini (content files, archives, fallback values), then the
   installer adds `data=` for Morrowind's Data Files, `jedi-academy=` and the
   starter kit. An existing file is kept as
   `openmw.cfg.before-jediwind-<version>`.
5. Creates Start menu and desktop shortcuts and an entry in Windows' installed
   apps (current user), unless `-NoShortcuts` / `-NoRegister`.
6. Records what it did in `install-info.json`; `uninstall.ps1` removes exactly
   those files, the shortcuts and the entry, and keeps the profile unless
   `-RemoveSaves`.

## Starter kit

`jediwind/release/mods/jediwind-starter` gives a new game three sabers and a
double-bladed staff through `I.Jediwind.giveSaber`. Players turn it off by
removing its two lines from their `openmw.cfg`.

## Checked for 0.1.0-alpha

- The zip extracts; `-Silent` installs into a test folder, finds both Steam
  installations and imports Morrowind.ini.
- The installed game mounts Jedi Academy, loads Morrowind, Tribunal,
  Bloodmoon and the starter kit, and a new game receives the four sabers (by
  log).
- Uninstall removes the install folder and keeps the profile; a non-empty
  folder is refused with its files untouched; installing twice keeps one set
  of lines and a backup of the previous configuration.
- The setup window shows the detected folders (screenshot). Its Install button,
  the shortcuts and the installed-apps entry were not exercised on the
  developer's machine.
- Not tested: GOG or disc installations, a machine without Visual Studio, a
  user name with non-Latin characters.
