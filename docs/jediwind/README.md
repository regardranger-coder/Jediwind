# Jediwind

Jediwind is a gameplay overhaul built on OpenMW 0.51.0. Morrowind's characters, races, armour and RPG systems stay; on top of them come Jedi Academy combat animation (retargeted onto Morrowind skeletons), lightsabers, directional combat, acrobatics and Force powers. It is **not** a Star Wars total conversion. It also does not load BSP maps, embed a second engine, or use the OpenJK renderer.

The player supplies their own Jedi Academy installation. Its PK3 archives are read in place at runtime; nothing is extracted, copied or redistributed.

| Document | Contents |
|---|---|
| [architecture.md](architecture.md) | Module layout, data flow, threading, what lives where |
| [formats.md](formats.md) | PK3, GLA, GLM header and geometry, `animation.cfg`: verified layouts and the retail measurements that confirm them |
| [retargeting.md](retargeting.md) | Retargeting model, profile file format, race handling |
| [testing.md](testing.md) | Building, test suites, retail-data tests, runtime smoke test |
| [provenance.md](provenance.md) | Licensing and clean-room provenance |
| [roadmap.md](roadmap.md) | Milestones and the next objective |

## Status

Status categories: **Implemented** (code exists), **Compiled**, **Unit-tested** (synthetic data), **Integration-tested** (several modules together), **Retail-tested** (against the user's real Jedi Academy / Morrowind data), **In-world** (observed inside the running game), **Blocked**.

| Feature | Status |
|---|---|
| Reproducible Windows x64 build (`jediwind/tools/build-windows.ps1`) | Compiled, 0 warnings in Jediwind code |
| Bounds-checked binary reader | Unit-tested |
| ZIP/PK3 reader (stored + deflate, CRC32, malformed-archive rejection) | Unit-tested, Retail-tested |
| `VFS::Pk3Archive` in the `jediacademy/` namespace, deterministic priority | Integration-tested, Retail-tested |
| Steam / manual JA install detection | Unit-tested; Retail-tested via explicit path |
| `jedi-academy` / `jedi-academy-autodetect` options in `openmw` | **In-world**: client mounts all 4 retail PK3s and starts a new game |
| `jedi-academy-archive` option: extra JA mod PK3s mounted after the install | **In-world**: TFU effects and Galen saber PK3s mounted from the Downloads folder; the TFU clash effect plays |
| GLA (`_humanoid.gla`) decoder | Unit-tested, Retail-tested (53 bones, 21376 frames). **Fixed 2026-12-07**: stored transforms are parent-relative; the old reading gave a near-static A-pose (see formats.md). **In-world** after the fix: the player with an iron longsword shows a crouched two-handed `BOTH_STAND2` and a full overhead `BOTH_A2_T__B_` chop |
| GLM header + GLM→GLA resolution | Unit-tested, Retail-tested |
| `animation.cfg` parser and playback (loop, clamp, reverse) | Unit-tested, Retail-tested (1417 sequences) |
| Retargeter (aim from joint positions, twist from bone rotation, orient, delta feet, rest-pose correction, limb-length compensation, root motion, masks, blending) | Unit-tested, Retail-tested on male, female and beast skeletons (limb error under 1°, no bone turns more than 20° beyond its source); stick-figure renders of source and retarget match |
| In-world playback on NPC skeletons (`SceneDriver`, Lua `playJediAcademy`) | **In-world**: an armoured Dunmer guard and an Argonian hold `BOTH_SABERFAST_STANCE`, with armour, clothes and head following; the Argonian's tail and digitigrade legs stay native |
| JA attack in-world (`BOTH_A1_T__B_`) | **In-world**, plays and loops; swing quality not yet reviewed |
| Selection from `CharacterController` (ready weapon → stance, attack type → swing), `[Jediwind]` settings, 0.25 s grace period | **In-world**: stance and swings alternate cleanly; drop-outs fell from several per run (10–200 ms) to one 20 ms blip in two 13 s runs |
| All melee weapons as sabers (fast / medium / strong / staff style by weapon type) | **In-world**: a Redoran guard fights with an iron dagger (fast), iron longsword (medium), iron claymore (strong) and iron spear (staff), cycling stance → swings → stance with the right style each time; Retail-tested (every mapped sequence exists). After the GLA decoder fix (2026-12-07): the dagger shows the crouched one-handed fast stance and quick slashes, the claymore the strong stance (blade upright beside the head) with full overhead and low wide swings. The staff stance spreads both arms wide as in Jedi Academy, and in staff sequences the spear now slides to a middle grip (Unit-tested; **In-world**: the guard holds the shaft at its middle, the spear reaching from above the head to the ground). The spear's stance angle is now set by the weapon aim (see the weapon aim row; checked in world with the saber staff, not yet with the spear) |
| Arm twist from two side lines (`aim ... side SA SB SC SD`) | Unit-tested, Retail-tested (no arm bone turns more than 60° per frame) |
| Level feet (`level` mapping) | Unit-tested, Retail-tested (tilt < 0.1°) |
| Player in third person | **In-world**: an iron longsword drawn by the player shows the medium stance (sword level at the waist) and overhead chops, in a static side view and the normal third-person camera |
| Directional swings and combos (`SaberChain`: movement picks the swing; JA start, swing, chain transition and return sequences; chain limit per style; upper body only while moving) | Unit-tested, Retail-tested (every chain between any two swings finds a JA transition, all four styles); **In-world**: the player with an iron longsword, attacking every 0.6 s while moving forward, right, forward-left, left, back-right and standing, gets `T__B_`, `_L__R`, `TR_BL`, `_R__L`, `BL_TR` and a chop, chained through `T2_BL__L`, `T2__R_TR`, `T2__L_BL`, `T2_TR_T_`; the medium limit restarts from the ready pose after 3; legs keep the native walk while the arms swing |
| Player in first person | Binds `xbase_anim.1st.nif` (27 bones, 0 unresolved) and plays; not yet looked at |
| GLM mesh import (saber hilts) | Unit-tested (decode, malformed-file rejection, scene builder), Retail-tested (all 18 hilts and 78 character models, 448396 vertices, decode with in-range indices and unit normals; every hilt has a `*blade1` tag along its long axis). Hilt geometry not yet seen in-world (milestone 8 attaches it) |
| Lightsaber items (`I.Jediwind.giveSaber(actor, "single_1", "green")`): real JA hilt from the install, blades from its `*blade` tags (white core and a soft glow in the blade colour), ignition over 0.15 s with the on-sound, looping hum, off-sound on sheathe | Unit-tested, Retail-tested (all 30 retail definitions parse; 28 load end to end with hilt textures, blades and sounds; `empty` is the no-weapon placeholder, `sith_sword` draws no blade by design, and `yoda` names a hilt the install does not contain). **In-world** (2026-12-07): the player draws `single_1` green and holds a textured JA hilt with a white-cored green blade through the medium stance, chops and returns, in the side view, third person and first person; `dual_1` red shows a two-bladed staff in the staff stance and swings. The staff stance orientation is fixed by the weapon aim (next row). Ignition verified from the verbose log (2026-12-07): one ignition with `saberon.mp3`, the `saberhum4.wav` loop, blades fully out after 0.150 s, and no second ignition on the camera switches to third and first person. The soft glow shows in world. An `iron spear` in the staff stance lies across the body held at its middle and swings along the staff arc (front and back views). Sounds checked by log, not by ear |
| Weapon aim (the held weapon follows the Jedi Academy blade, +Z of `rhang_tag_bone`, every frame) | Unit-tested, Retail-tested (on the Morrowind skeleton the weapon stays within 0.5° of the Jedi Academy blade in the strong, staff and medium stances; upright in the strong stance; identity after fade-out). **In-world** (2026-12-07): seen from the front and back, the saber staff now lies across the body in the staff stance with a slight tilt, as in Jedi Academy (from the side it points at the camera, which is correct); the single saber points forward and up in the medium stance instead of standing upright. In first person the staff passes close across the camera |
| Parry (milestone 10 part 1): a ready melee weapon parries hits by Morrowind's block formula with the weapon skill; the defender takes the JA guard pose for the mirrored quadrant, the attacker's blade bounces back to its swing start, JA block sound | Implemented, Unit-tested (names, guard quadrants, bounce and guard steps), Retail-tested (every bounce and guard pose the parry can ask for exists, all four styles). **In-world** (2026-12-07, verbose log of a duel between the player and a Redoran guard, both with single sabers): the player parries a slash from the guard's right (`B2__R___` bounce, player guard `P1_S1_TL`) and a rising cut from its bottom right (`B2_BR___`, guard `P1_S1_BL`); the guard parries the player's overhead chop twice (player bounce `B2_T____`, guard `P1_S1_T_`). With Long Blade, Agility and Luck at 100 both sides sit at the 50% limit; the default test character stays at the 10% floor. Screenshots show the duel but caught no guard pose clearly |
| Blade clash (milestone 10 part 2): two swinging blades that meet (swept test between the two weapon lines in world space) both bounce back and lose their hits, and the clash effect (`effects/saber/saber_clash.efx` from the mounted archives, such as the TFU effects pack, or a built-in flash) and its sound play at the contact point. A resting blade no longer stops a swing; the parry roll decides those | Implemented, Unit-tested (segment distance, clamping, swept contact; effect reader, particle lifetime, gravity and delay; retail: clash effect, its textures and sound resolve, every retail `.efx` parses). **Effect in-world** (2026-12-07, duel with the TFU pack mounted): three clashes, each frame from `JEDIWIND_SCREENSHOT_ON_CLASH` shows a gold-white flare with spark streaks at the contact point; no missing-texture warnings. The faint red embers are not clearly visible in the frames. **In-world** (2026-12-07, verbose log of the saber duel with the default test character): six clashes in about 16 s with no errors. Five times the guard's swing met the player's resting stance blade and bounced (`B2_BR___` twice, `B2__L___`, `B2_T____`), so those hits never landed; once the player's overhead chop met the guard's blade and bounced (`B2_T____`). Roughly half of the guard's swings were stopped this way, before any parry roll; so resting blades no longer stop swings (2026-12-07). The first clash screenshots (`JEDIWIND_SCREENSHOT_ON_CLASH`) showed the blades meeting, but the effect then used, Morrowind's hit effect, rendered as a grey smoke cloud; it was replaced by the `.efx` effect |
| Blade hits (milestone 10 part 3): with sabers on, an NPC's or the player's melee swing lands where its blade enters a body (swept against an upright capsule from the collision box), not by Morrowind's hit-chance roll; the defender's block and parry still apply; NPC blades only hit actors they are fighting; a swing that touches nobody is a miss | Implemented, Unit-tested (body capsule, swept entry, near miss, over the head). **In-world** (2026-12-07, verbose log of the saber duel, 15 s): the guard's blade hit the player 6 times and missed twice; the player's blade hit the guard 5 times and missed twice; the guard parried 2 of the player's 4 parryable hits (50%), the player none of the guard's (10%); one blade-against-blade clash. One more guard hit came through Morrowind's own hit (no blade hit logged before it), so a swing released outside the saber animation still uses the dice |
| Saber locks (milestone 10 part 4): head-on swings of two facing, standing saber fighters lock 30% of the time; the JA lock poses (`BOTH_LK_*_L_*`) are scrubbed by a struggle driven by attack presses and a power drift (weapon skill, Strength, Luck, fatigue); the winner plays the break-through (`SB_1_W`) and lands an unblockable cut, the loser is thrown back (`SB_1_L`) | Implemented, Compiled, Unit-tested (names, power, struggle, timeout); retail: every lock pose and break for the four styles exists. **In-world** (2026-12-07, duel with `JEDIWIND_LOCK_CHANCE=1`, 25 s, verbose log): one lock, from a swing-against-swing contact; the guard won it after 2.3 s; no errors. The first screenshot came before the pose blended in. A second run (40 s) had no lock: its only swing-against-swing contact ended in a plain clash. A third run (40 s) had one lock, which the guard won after 2.3 s; shots at 0.05, 0.5, 1.0 and 1.8 s (`JEDIWIND_CLASH_SHOT_TIMES`) show the two blades crossed high and held, with the guard leaning in over its hilt. The camera sits close behind the player. The first run's lock came from a swing that had already hit; landed swings no longer clash or lock |
| Blade collision, Force powers, acrobatics | Not started |

## Quick start

```powershell
& J:\jw\jediwind\tools\build-windows.ps1 -Deps J:\deps\vcpkg -Build J:\b
```

To enable Jedi Academy data in the client, add this to `openmw.cfg`:

```
jedi-academy="C:\Program Files (x86)\Steam\steamapps\common\Jedi Academy"
```

Or leave it out: `jedi-academy-autodetect` (on by default) finds a Steam install (app 6020). The log then shows one `Mounted Jedi Academy archive ... under 'jediacademy/'` line per PK3.

Jedi Academy mods packed as PK3s can be mounted from anywhere, without copying them into the game folder. Their files override the retail ones:

```
jedi-academy-archive="C:\path\to\z_TFU_effects.pk3"
```

Diagnostics: `jediwind-inspect --jedi-academy <dir> gla models/players/_humanoid/_humanoid.gla`, plus `glm ...`, `handaxes <model.glm>`, `blade <model.glm> <name filter>`, `cfg ...`, `nif ...` (with `--data`/`--bsa`), `ls <substring>` and `dump <path> [offset] [count]`. All output goes to the console; nothing is written to disk.
