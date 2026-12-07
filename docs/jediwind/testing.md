# Building and testing

## Build (Windows x64)

Prerequisites:

- Visual Studio 2022+ with C++ and a Windows SDK;
- CMake ≥ 3.25 and Ninja;
- the official OpenMW Windows dependency bundle (`vcpkg-x64-windows-2022-*.7z`), extracted.

```powershell
& J:\jw\jediwind\tools\build-windows.ps1 -Deps J:\deps\vcpkg -Build J:\b
& J:\jw\jediwind\tools\build-windows.ps1 -Deps J:\deps\vcpkg -Build J:\b -Targets components-tests
```

The script finds MSVC via `vswhere`, configures with the vcpkg toolchain and copies runtime DLLs and OSG plugins next to the binaries. On long paths, map a drive with `subst` and set `git config core.longpaths true`.

Outputs in the build directory: `openmw.exe`, `jediwind-inspect.exe`, `components-tests.exe`, `openmw-tests.exe`.

## Test suites

```powershell
J:\b\components-tests.exe --gtest_filter=Jediwind*
J:\b\components-tests.exe
J:\b\openmw-tests.exe
```

Retail tests run only when these variables are set; otherwise they are skipped:

| Variable | Meaning |
|---|---|
| `JEDIWIND_JA_BASE` | Jedi Academy root, `GameData` or `GameData/base` |
| `JEDIWIND_MW_DATA` | Morrowind `Data Files` directory (containing `Morrowind.bsa`) |

| Suite | Kind |
|---|---|
| `JediwindZipFile.*` | synthetic ZIPs, including truncated, overlapping, CRC-bad, ZIP64, encrypted and oversized ones |
| `JediwindPk3Archive.*` | VFS namespace isolation, priority, install resolution, corrupt-archive skipping |
| `JediwindGla.*`, `JediwindGlm.*` | synthetic GLA/GLM decode and malformed-file rejection |
| `JediwindAnimationConfig.*` | parsing, validation, loop/clamp/reverse playback |
| `JediwindRetarget.*` | synthetic retargeting, including the joint-position regression |
| `JediwindRetail.*` | retail PK3/GLA/cfg/GLM checks |
| `JediwindRetailRetarget.*` | retail JA animation on retail Morrowind skeletons |

Last results (2026-12-07):

- components-tests: 1446/1447. The one failure is pre-existing upstream (`DetourNavigatorAsyncNavMeshUpdaterTest.should_stop_writing_to_db_when_size_limit_is_reached`, which also fails on the unmodified 0.51.0 baseline).
- openmw-tests: 490/490.
- All 52 Jediwind tests pass with retail data.

## Runtime smoke test (isolated)

OpenMW writes its log and `settings.cfg` to the *last active config directory*. To run without touching the user's normal `Documents\My Games\OpenMW`, give it its own config directory and replace the config chain:

```
# J:\smoke\cfg\openmw.cfg   (save WITHOUT a UTF-8 BOM, or the first line is ignored)
data="C:\Program Files (x86)\Steam\steamapps\common\Morrowind\Data Files"
content=Morrowind.esm
fallback-archive=Morrowind.bsa
user-data="J:\smoke\data"
jedi-academy="C:\Program Files (x86)\Steam\steamapps\common\Jedi Academy"
```

```powershell
J:\b\openmw.exe --replace=config --config=J:\smoke\cfg --skip-menu --new-game
```

Expected in `J:\smoke\cfg\openmw.log`: four `Mounted Jedi Academy archive ...assets0-3.pk3 under 'jediacademy/'` lines, then `Starting a new game` and `Loading cell Imperial Prison Ship`. Verified 2026-12-07. A file snapshot before and after showed the user's config folder unchanged.
