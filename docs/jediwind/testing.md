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
| `JEDIWIND_STICK_DIR` | optional: folder where `writesStickFigures` writes `stick-<SEQUENCE>.svg` (Jedi Academy source on top, Morrowind retarget below, front and side views) |

| Suite | Kind |
|---|---|
| `JediwindZipFile.*` | synthetic ZIPs, including truncated, overlapping, CRC-bad, ZIP64, encrypted and oversized ones |
| `JediwindPk3Archive.*` | VFS namespace isolation, priority, install resolution, corrupt-archive skipping |
| `JediwindGla.*`, `JediwindGlm.*`, `JediwindGlmFile.*`, `JediwindGlmScene.*` | synthetic GLA/GLM decode (header, hierarchy, geometry, tags) and malformed-file rejection; GLM to OSG geometry (tags skipped, texture names, V flip, winding) |
| `JediwindAnimationConfig.*` | parsing, validation, loop/clamp/reverse playback |
| `JediwindSaberStyle.*`, `JediwindSaberChain.*` | weapon-type styles, swing direction from movement, JA sequence names, combo state machine, chain limits, fallbacks, staff grip |
| `JediwindRetarget.*`, `JediwindWeaponAim.*` | synthetic retargeting, including the joint-position regression and `side`/`orient` mappings; weapon aim rotation in the weapon bone frame |
| `JediwindSaberDefinition.*`, `JediwindSaberLoader.*`, `JediwindSaberModel.*` | `.sab` parsing (comments, quotes, defaults, malformed blocks), saber model paths, file candidates, hilt axes and scale, hidden blades, blade colours and frames |
| `JediwindGuardTest.*`, `JediwindDuel.*`, `JediwindSaberLock.*`, `JediwindBladeClash.*`, `JediwindClashFlareTest.*`, `JediwindSaberTrailTest.*` | parry odds and reads, duel AI moves and combo lengths, the lock struggle and its press rate, blade contact and lock spacing, flare size and fade, trail ribbons |
| `JediwindGuns.*`, `JediwindGunTrigger.*`, `JediwindGunShot.*`, `JediwindGunCrosshair.*`, `JediwindGunView.*`, `JediwindWeaponData.*`, `JediwindMd3.*` | Jedi Academy's guns: every gun's two ways of firing, model paths, the trigger (instant fire, repeat, second trigger, charge, empty click), spread and fans, charge damage and cells, splash falloff, the first-person bob and kick, `weapons.dat` parsing, synthetic MD3 decode and malformed-file rejection; the install itself in `JediwindRetail.everyGunIsInTheInstall` |
| `JediwindChargen.*` | Jediwind's two classes (playable, ten different skills each, what each leads with) and The Balance with its ability |
| `JediwindRetail.*` | retail PK3/GLA/cfg/GLM checks (geometry of every hilt and character model, hilt blade tags), every saber definition loads end to end with blades and sounds, every saber-style and combo sequence exists |
| `JediwindCarriedBlend.*`, `JediwindCurvedSampling.*` | blends that carry on the motion under way, fades that keep their way round, an aim that does not spin, and curves between animation frames |
| `JediwindRetailRetarget.*` | retail JA animation on retail Morrowind skeletons, frame-to-frame smoothness, motion carried through transitions, a blade that never snaps, `SceneDriver` writes, no feedback drift, fade-out, skinning refresh, feet following the source foot, weapon aimed along the Jedi Academy blade (strong stance upright), stick-figure SVGs of source and retarget (`writesStickFigures`, skipped unless `JEDIWIND_STICK_DIR` is set) |
| `JediwindRetailRotation.*` | diagnostic only (prints, never fails): GLA bone rotations against joint motion |

Last Jediwind results (2026-12-13, after the smoother blends): 523 pass and `writesStickFigures` is skipped; openmw-tests 490/490.

Earlier full results (2026-12-07):

- 93 Jediwind tests: 92 pass with retail data and `writesStickFigures` is skipped (it runs only with `JEDIWIND_STICK_DIR`), after weapon aim (2026-12-07).
- Full runs: components-tests 1486 pass and 1 fails, where the one failure is pre-existing upstream (`DetourNavigatorAsyncNavMeshUpdaterTest.should_stop_writing_to_db_when_size_limit_is_reached`, which also fails on the unmodified 0.51.0 baseline); openmw-tests 490/490.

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

## In-world animation check (isolated, unattended)

The engine reads three diagnostic environment variables:

| Variable | Effect |
|---|---|
| `JEDIWIND_DEBUG_SEQUENCE=NAME` | every supported actor loops that JA sequence |
| `JEDIWIND_AUTOSCREENSHOT=7,7.5` | screenshots N seconds after the game starts running |
| `JEDIWIND_FP_ARMS="x y z elevation"` | first-person arms: the offset (actor axes, +Y forward) and the weapon hand's height in view in degrees (default `-2 -10 0 -25`) |
| `JEDIWIND_REFERENCE_MODEL=1` or a path | draws the Jedi Academy character (Kyle, or e.g. `models/players/jedi_hf/model.glm`) beside every driven actor, posed like it (third person only) |
| `JEDIWIND_REFERENCE_HIDE=a,b` | surfaces of the reference model to hide (default `head_eyes_mouth`) |
| `JEDIWIND_DEBUG_CORRUPTION=<0..1>[,blood|power|guile|fiend]` | every NPC shows that much of the dark side's mark on the body, of that path (power if none is named), to look at each race; NPCs placed with `PlaceAtPC` and `tai` (toggle AI) make a line-up |
| `JEDIWIND_DEBUG_CUTS=<seconds>` | every NPC and creature is cut, harmlessly, on the camera's side that often, to look at wounds, flashes and smoke close up |
| `JEDIWIND_DISMEMBER_CHANCE=<0..1>` | overrides the dismemberment chance setting (1.1 for every kill) |
| `JEDIWIND_DEBUG_SLICE=1` | logs each stretch of the blade's path tried on a killed body (samples, times, blade ends), the fitted plane, and for every body segment the length of its crossing, how much of it the blade covered, the area on each side and the joint's distance |
| `JEDIWIND_DEBUG_EYES=<folder>` | writes a picture of every eye the corruption looks at (the face texture around it, enlarged, twice side by side) with the mesh's opening (yellow), the lens found (green upper lid, red lower) and the iris (blue); the log also gets each part's texture scale |
| `JEDIWIND_DEBUG_UI=force,legend,alignment,dialogue=N` | the magic window opens on its Force Powers tab (`force`), the map window with its legend shown (`legend`) and the Stats window on its Alignment tab (`alignment`), for screenshots; `dialogue=N` picks reply N a second after a conversation opens; `settings=<page>` goes from the in-game main menu to that page of the script settings |
| `JEDIWIND_MENU_SCREENSHOT=4` | on the main menu (start without `--skip-menu`): one screenshot after N seconds, then quit |
| `JEDIWIND_AUTOQUIT=8` | quits N seconds after the game starts running |
| `JEDIWIND_DEBUG_DRIVER=1` | once a second per driven actor: sequence, weight, whether weapons are shown, whether the driver is bound to the on-screen hand node, and whether the hand and upper arm still hold its last write (nothing overwrote them) |

The harness is outside the repository, in `J:\smoke`:
- `mod/jwtest.omwscripts` is added to the smoke `openmw.cfg` with `data="J:\smoke\mod"` and `content=jwtest.omwscripts`. Its player script holds a static camera in front of the target actor; its NPC script calls `playJediAcademy` on the target and can stop it after a delay.
- `run-scene.ps1` writes the per-run Lua config and a console script, then starts the game with `--skip-menu --start CELL --script-run`. The console script runs `tai`, sets midday and places the NPC with `PlaceAtPC`. Afterwards it copies the screenshots and the log to `J:\smoke\shots`.

```powershell
& J:\smoke\run-scene.ps1 -Start Balmora -Target 'redoran guard male' -Seq BOTH_SABERFAST_STANCE -Tag dunmer
& J:\smoke\run-scene.ps1 -Start Balmora -Target 'skeetul' -Seq BOTH_SABERFAST_STANCE -Tag argonian -ViewYaw 1.5708 -Distance 260
```

Expected log lines: `Jediwind: bound profile 'humanoid' to meshes/xbase_anim.nif (27 driven bones, 0 unresolved)` (`'beast'`, `xbase_animkna.nif`, 23 bones for the Argonian) and `jwtest: playJediAcademy ... -> true`. Verified 2026-12-07: the Dunmer and the Argonian hold the stance, with the face, helmet, armour and clothes aligned.

Combat mode (milestone 6b): pass `-Weapon "'iron longsword'"` and an empty `-Seq`. The console script then leaves AI on. The global script removes the NPC's own weapons (otherwise combat AI switches back to the one it rates higher) and puts the test weapon in its inventory, and the NPC script equips it, starts a Combat package against the player (`tgm` keeps the player alive) and logs every Jedi Academy sequence change with its time and the weapon held. The smoke `settings.cfg` sets `[Jediwind] melee weapons as sabers = true`.

```powershell
& J:\smoke\run-scene.ps1 -Start Balmora -Target 'redoran guard male' -Seq '' -Tag combat -ViewYaw 1.5708 -Distance 300 -Height 90 -Weapon "'iron longsword'" -Shots '5,5.6,6.2' -Quit '14'
```

Verified 2026-12-07 with `iron dagger`, `iron longsword`, `iron claymore` and `iron spear`: each plays its style (`BOTH_SABERFAST_STANCE` + `BOTH_A1_*`, `BOTH_STAND2` + `BOTH_A2_*`, `BOTH_SABERSLOW_STANCE` + `BOTH_A3_*`, `BOTH_SABERSTAFF_STANCE` + `BOTH_A7_*`). The first runs showed gaps with no sequence when a swing ended during the grace period; the controller now holds the stance there, leaving one 20 ms blip in two 13 s runs.

Player mode: `-Target player` places nobody; the player script arms the player, draws the weapon 0.5 s later (drawing in the same frame as equipping skips the draw animation, so the weapon is never shown, also in plain OpenMW), attacks on a timer, and switches cameras: static side view to 9 s, third person to 11.5 s, first person after. It logs the stance and the active native animation groups once a second.

```powershell
& J:\smoke\run-scene.ps1 -Start Balmora -Target player -Seq '' -Tag player -ViewYaw 1.5708 -Distance 260 -Height 90 -Weapon "'iron longsword'" -Shots '4,7.5,10' -Quit '12'
```

Verified 2026-12-07: `BOTH_STAND2` and `BOTH_A2_T__B_` alternate on the player with the sword shown; the driver is bound to the on-screen hand and nothing overwrites its pose. First person verified 2026-12-08 with all four styles; `-StopAfter 10` stops the player's attacks so the first-person shots show the stance.

Duel mode (milestone 10): in player mode, `-Opponent '<npc id>' -OpponentWeapon "'<weapon>'"` places that NPC, arms it and sets it on the player. The player keeps facing it and attacks on the usual timer. `-Weapon` and `-OpponentWeapon` both accept `'saber:<definition>[.<colour>]'`. `-Console 'cmd1;cmd2'` adds console commands to the scene script, here to raise the test character's skills so that parries are common (otherwise the default character parries at the 10% floor). Set `OPENMW_DEBUG_LEVEL=VERBOSE` to log each parry attempt.

```powershell
$env:OPENMW_DEBUG_LEVEL='VERBOSE'
& J:\smoke\run-scene.ps1 -Start Balmora -Target player -Seq '' -Tag duel -ViewYaw 1.5708 -Distance 420 -Height 100 -Weapon "'saber:single_1.green'" -Opponent 'redoran guard male' -OpponentWeapon "'saber:single_1.red'" -Console 'player->setlongblade 100;player->setagility 100;player->setluck 100' -Shots '4,6.2,13' -Quit '17'
```

Verified 2026-12-07: both sides parry at 50% ("Jediwind: ... parries ..."), each parry followed by a `BOTH_B*` bounce on the attacker and a `BOTH_P1_S1_*` guard on the defender for the mirrored quadrant. No errors other than the missing weather meshes.

Jedi Academy duelling: the parry log now reads `parries "<attacker>" (<chance>%, read <r>, style <s>)`; `read 25` marks a repeated opening, `read -25` a side switch. Hold attack with a direction key held, then change keys (each swing is logged as `swing <n> of its chain`): the log shows chained `BOTH_T<n>_*` transitions and `BOTH_A<n>_*` swings without the stance between them, up to the style's chain limit.

Blade clash (milestone 10 part 2), same duel command without `-Console`. Set `JEDIWIND_SCREENSHOT_ON_CLASH=6` to take a screenshot two frames after each clash (at most 6), since fixed-time screenshots rarely catch one. The verbose log shows `Jediwind: blades of "<a>" (swinging) and "<b>" clash at x y z`, followed by a `BOTH_B*` bounce on each swinging actor. Verified 2026-12-07: six clashes in about 16 s. The smoke config mounts the TFU effects pack with `jedi-academy-archive`, so the log should also show `Mounted Jedi Academy mod archive` and `Jediwind: loaded effect jediacademy/effects/saber/saber_clash.efx (4 primitives)` at the first clash. The clash screenshots should show a white flare with sparks and red embers at the contact point.

Blade hits (milestone 10 part 3), same duel command: the verbose log shows `Jediwind: blade of "<a>" hits "<b>" at x y z` when a blade enters a body, then the defender's `parries` / `fails to parry` line when it can parry (saber drawn, facing the attacker, not attacking), and `Jediwind: "<a>" swings and misses` for swings that touch nobody. Resting blades no longer stop swings, so expect fewer clashes than before.

Saber locks (milestone 10 part 4): set `JEDIWIND_LOCK_CHANCE=1` so every swing-against-swing clash between two standing, facing fighters locks. The log shows `... (swinging) lock at x y z`, then `Jediwind: "<a>" wins the saber lock against "<b>" after <t> s` (or `saber lock broken off`) and the winner's hit line. `JEDIWIND_SCREENSHOT_ON_CLASH` also fires when a lock starts. `JEDIWIND_CLASH_SHOT_TIMES="0.05,0.5,1.0,1.8"` takes a burst of shots at those delays after each clash or lock. When a clash does not lock, `Jediwind: no saber lock: ...` says why. `JEDIWIND_LOCK_PLAYER_RATE=8` pushes for the player that many times a second (0: not at all), and `JEDIWIND_DEBUG_DUEL=1` logs every saber fighter's sequence and state, and the gap between locked blades, twenty times a second. `JediwindRetailRetarget.lockedBladesTouchThroughoutTheStruggle` checks every pair of retail lock poses.

Special moves (milestone 10 part 5): set `JEDIWIND_AI_SPECIAL_ROLL=0` so the guard tries a special move on every attack (a kata for the medium style; a lunge for the fast style at 100 to 250 units). The log shows `Jediwind: "<a>" starts special move BOTH_...` and `Jediwind: special move of "<a>" hits "<b>"`. The player's moves need sneaking: `-Acro true` drives them.

Saber trails, impacts and burn marks: the smoke config mounts Key's trails, the Original Trilogy sounds and the Enhanced Impact effects after the TFU pack. `-SaberWall true` puts the player facing the nearest wall at 3 s, 55 units off (`-WallGap`), and swings from 5 s (wind up 0.3 s, release, a side step every other swing) until `-StopAfter`:

```powershell
$env:OPENMW_DEBUG_LEVEL='VERBOSE'; & J:\smoke\run-scene.ps1 -Start "Seyda Neen" -Target player -Weapon "'saber:single_1.blue'" -SaberWall true -StopAfter 8 -Tag sw -Shots "6,7,8.3,9.5" -Quit 10 -ViewYaw 2.6 -Distance 150 -Height 90 -Pitch 0.25
```

The log shows `Jediwind: loaded effect jediacademy/effects/sparks/spark_nosnd.efx` and `blade of "player" touches <object or the ground> at x y z` once per contact. The shots show thin glowing orange lines on the wall, pillar and floor where the blade went through them, scuffed burns for the rest of 10 s, and a short trail behind the blade. In the duel command, a parry logs `loaded effect .../saber_block.efx` and a hit that is not parried `is burned at ...`; the shots show red and green trails. Verified 2026-12-08.

NPC moves and clashes: a duel with `-Opponent` shows the NPC's hops, leaps, roll stabs and specials in the log (`hops`, `leaps at its target`, `starts special move`); set `JEDIWIND_AI_DUEL_ROLL3=0.02` for hops and leaps every time, or `JEDIWIND_AI_DUEL_ROLL=0.1` with `JEDIWIND_AI_DUEL_ROLL3=0.95` and `JEDIWIND_AI_DUEL_ROLL4=0.01` for roll stabs. For clash pictures, `-Hold true` with `JEDIWIND_SCREENSHOT_ON_CLASH=40` and `JEDIWIND_CLASH_SHOT_TIMES=0.03,0.12` (and the AI's special, kick and Force rolls at 0.99, so they do not use up the shots).

Movement and dodges: `run-scene.ps1 -Walk true` (with `-Target player -Seq ''` and a saber) makes the player run the eight compass directions 1.2 s each from 3 s on, then walk them, hop left (23 s) and back (24.5 s), crouch and attack on the spot (26 s: a plain swing) and roll forward into a run (29 s), with a static camera; with `JEDIWIND_DEBUG_BLADE=1` and verbose logging the log shows each loop, its rate and the legs yaw.

Acrobatics and kicks (milestone 11 part 1): `run-scene.ps1 -Acro true` makes the duel player cycle through moves every 2.5 s from 5 s on: sneak kicks right, front (sneak back) and left, then jumps forward, left and back with an attack 0.25 s into the air. The camera stays static. Add `-Console 'player->setacrobatics 70;player->setstrength 100'` for flips and likely knockdowns. `JEDIWIND_AI_KICK_ROLL=0` makes the guard kick every attack it makes within reach (the player has god mode, so it is never knocked down). The log shows `starts special move BOTH_A7_KICK_...`, `kick of "<a>" hits "<b>" [and knocks it down]` or `misses`, `flips BOTH_FLIP_...`, and for an AI attack without a move `attacks without a special move at <distance> units`. Special moves and kicks also trigger `JEDIWIND_SCREENSHOT_ON_CLASH` shots.

Kick step-in and Jedi Academy knockdowns (milestone 11 part 2): the `-Acro true` duel shows them. The log has `"<a>" is knocked down: BOTH_KNOCKDOWNn` and then the stab down. A knockdown also triggers the `JEDIWIND_SCREENSHOT_ON_CLASH` burst; use `JEDIWIND_CLASH_SHOT_TIMES='0.2,0.8,1.6,2.6,3.6'` to catch the fall, the lie and the get-up.

Timed key presses (roadmap rows 54 and 55): `run-scene.ps1 -Kind "'inputs'"` plays `scripts/jwtest/inputs.lua`, a list of `{ seconds, 'keys', style = }` from 3 s on. Keys: `f b l r u j c` (move, attack, jump, crouch) and, asked for once, `kick kata alt pull speed`. A segment may also have `wall = gap` (puts the player that far from the nearest high wall, with `turn` and `along`), `drop = height` (with Acrobatics 0 and god mode off, 900 units is a knockdown), `bring = { ids, right, forward, ... }` (puts those actors round the player) and `pitch` (looks up or down). The log has `wall move BOTH_...`, `gets up: BOTH_...`, `starts special move BOTH_...` and `kick of ...`. Set `camera sensitivity` to almost nothing in the harness profile, or the real mouse turns the player. Holding `j` asks for a Force jump after 0.2 s, as the game's controls do. Test movement also with `-Weapon 'nil'` and `player->setmysticism 5`: a new player has neither a saber out nor the skill. The scene's setup turns god mode on; `tgm` in `-Console` turns it off again.

Rolls, aerials and wall moves (milestone 11 part 3): `run-scene.ps1 -Wall true` (indoors works best, e.g. `-Start "Balmora, Guild of Mages" -Target player -Seq ''`) finds the nearest long wall with 24 rays and runs a move every 3 s from 5 s: (0) beside the wall, jump forward and press jump again twice (wall run, leap off); (1-3) move back, right, forward and press crouch (rolls, cartwheel); (4) jump left (aerial); (5) facing the wall, jump and press again (wall flip). It teleports the player for moves 0 and 5 and keeps the camera static. Add `-Console 'player->setacrobatics 80'` for cartwheels and aerials. The log shows `rolls BOTH_...`, `flips BOTH_...` and `wall move BOTH_WALL_...`; each also triggers the `JEDIWIND_SCREENSHOT_ON_CLASH` burst (`JEDIWIND_CLASH_SHOT_TIMES='0.15,0.45,0.8'` suits them).

Skills in saber combat (milestone 11 part 1): any player duel or `-Combo true` run logs `plays <sequence> at speed <s>` for each swing step not at speed 1. Compare `-Console 'player->setlongblade 5'` with `'player->setlongblade 100'` (the default saber is a long blade). For training, run `-Wall true` and watch the Acrobatics progress in the stats window, or compare the skill progress in a save before and after.

Force pool and powers (milestones 11 and 13 part 1): `run-scene.ps1 -Force true` (with an `-Opponent`) makes the player use push, pull, a forward Force jump and heal, 3 s apart from 5 s, through the same Lua call as the keys, with a static camera. By hand: in a player duel, press Z (push), X (pull), C (Force jump) or V (heal) with the saber drawn; the bar above the health bars shows the pool. The log shows `uses Force <power> (<sequence>), <n> of <max> Force left`, `Force push of "<a>" takes "<b>" at <d> units [and knocks it down | while it is down]` or `takes no one`, `heals <n>`, and `too little Force` / `too busy`. `JEDIWIND_AI_FORCE_ROLL=0` makes a saber-wielding NPC use a power whenever it considers one (once a second). Force powers trigger the `JEDIWIND_SCREENSHOT_ON_CLASH` burst.

Force powers part 2: `-ForcePowers 'grip,lightning,drain,saberthrow'` picks the powers the harness cycles (comma-separated Lua names) and `-ForceInterval 5` the seconds between them (held powers last up to 4 s). Add `-Console 'player->setmysticism 100'` for level 3 (the advanced powers need Mysticism 25). By hand: N and B select a power (its name and level show beside the Force bar), G uses it; a held power's key again lets go. The log shows `uses Force <power> level <n> (<sequence>[, no saber])`, `does not know Force <power> yet`, `is under Force <power> level <n> for <s> s`, `Force grip of "<a>" takes "<b>"` then `holds "<b>", health <h>` each 0.6 s and `lets go of Force grip (<why>)`, `Force lightning of "<a>" strikes "<b>"`, `mind trick of "<a>" calms "<b>"` / `resists the mind trick`, `"<b>" resists the Force push`, `"<b>" absorbs Force <power>`, `throws the saber`, `thrown saber of "<a>" hits "<b>"`, `saber of "<a>" hits a wall after <n> units`, `catches the saber after <s> s`, and on the victim `is gripped` / `is let go`. `JEDIWIND_AI_FORCE_POWER=<name>` (with `JEDIWIND_AI_FORCE_ROLL=0`) makes a saber-wielding NPC use that one power, e.g. to see an NPC's grip or saber throw on the player.

Force powers of NPCs: unit tests `JediwindForce.ai*`, `whoUsesTheForce` and `breakingAGrip`. In game, record a fight with `JEDIWIND_AI_FORCE_POWER=<name>` and `-Console '"<opponent>"->setmysticism 80;"<opponent>"->setfight 90'` (a guard leans to the light and refuses the dark powers without the second command); start in `Vivec, Arena Pit`, as the rocks of `Balmora` block the line of sight. The harness turns god mode on, so add `tgm` for powers that hurt. Without the variable the log says what each NPC `chooses`, at what range and health. Allies: `-Watch "'encounter'" -Kind "'battle'"` in `Seyda Neen` with `player->setlevel 25`.

RPG Mode and Duel Mode: unit tests `JediwindDuelMode.*`. In game the log has a `Jediwind duel:` line for each clean hit, thrown saber and shot met, and `duel wear` in the parry lines. The harness sets the page from `mod/scripts/jwtest/duelcfg.lua` (`return { mode = 'combatModeDuel', autoBlock = false }`; empty for RPG Mode; `hold = true` holds the block key).

Lightning bolts and the interface theme: `-ForcePowers 'lightning'` with `-Console 'player->setmysticism 100'` and screenshots during the hold show the bolts from the hand (level 3: both hands); with no opponent they crackle into the air ahead. The theme is on by default (`[Jediwind] interface theme = true`); a run without `--skip-menu` shows the main menu backdrop and captions, and any run shows the frames, colours and loading screens. Set the option to `false` in the test config to compare with Morrowind's interface. Unit tests: `--gtest_filter=JediwindLightningBolt*:JediwindTheme*`.

Force looks: unit tests `JediwindForceEffects.*`, `JediwindForceShell.*` and `JediwindAfterimage.*`. In game, `-Target player -Weapon "'saber:single_1.green'" -Force true -ForcePowers protect -ForceInterval 12 -Shots '6,7'` in `Balmora` with `player->setmysticism 100` shows one power from 5.2 s; `-Third "'first'"` shows it in first person, and `-Walk true -ForcePowers speed -Shots '4.6'` runs with speed on for its afterimages. Effects packs in the Jedi Academy folders replace the retail effects, so the same power can look different from one set-up to another.

Jedi Academy duelling: `-Hold true` holds attack from 5 s (released for 1 s every 5.5 s) while the movement keys change every 0.7 s (right, left, forward, back-left, none). The log shows chains as `BOTH_T<n>_<from>_<to>` transitions between `BOTH_A<n>_...` swings, and each parry roll as `parries "player" (<chance>%, read <r>, style <s>)`. Interface windows: `-Ui "'Interface'"` opens the inventory, stats, map and magic windows at 2 s (any `I.UI.setMode` mode works).

Holocrons, saber crystals and the Saber tab: unit tests `JediwindHolocrons.*`, `JediwindCrystals.*` and `JediwindProps.*`. In the harness (`-Target player`), `-Watch "'holo-bench'"` with `JEDIWIND_DEBUG_UI=saber` opens the inventory on the Saber tab and attunes, fits a lens, swaps the crystal, bleeds and heals it (`jwholo:` lines give the saber in hand, the Force and the alignment after each step, and the tab's rows); `'holo-use'` studies four holocrons; `'holo-loot'` (start in a dungeon) counts the cell's containers and finds, then forces a fill; `'holo-props'` lays the item models on the floor; `'holo-blade'` with `-Kind "'<crystal>:<lens>'"` shows a saber of that build in hand. The scenes run on real time (menus pause the game), so set `-Shots` and `-Quit` to cover up to 18 s. The item and saber icons are redrawn with `jediwind/tools/make-item-icons.ps1`.

First-person shooting (2026-12-13): `-Target player -Weapon "'jwblaster:rifle'" -Opponent 'redoran guard male' -Third "'first'"` in `Vivec, Arena Pit`. `-OpponentWeapon "'none'"` leaves the guard at peace (the crosshair's green; take the screenshot before 3 s, when the harness's first shot makes the guard arrest the player); with no `-OpponentWeapon` the guard gets the player's gun and attacks (red). The log says each change: `the gun's crosshair turns red (hostile)`, `turns green (friendly)`, `is white (nothing)`. `-Gun "'charge'" -Weapon "'jwblaster:disruptor'"` with a screenshot at 5.0 s shows the scope; `-Gun "'alt'" -Weapon "'jwblaster:bowcaster'"` logs `a bolt glances off the scenery`; `-Gun "'alt'" -Weapon "'jwblaster:rocket'"` with an opponent logs `the shot seeks`. Deflection: `-Gun "'primary'" -OpponentWeapon "'saber:single_1.red'"` (the guard turns the player's bolts), and `-Weapon "'saber:single_1.green'" -OpponentWeapon "'jwblaster:rifle'" -StopAfter 1 -Console 'player->setlongblade 100;player->setshortblade 100'` (the player turns the guard's).
