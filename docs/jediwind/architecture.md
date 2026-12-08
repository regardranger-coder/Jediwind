# Architecture

All Jediwind code is additive. Upstream OpenMW files are touched only at clearly marked integration points, so rebasing onto new OpenMW releases stays cheap.

```
components/jediwind/
  binaryview.hpp            bounds-checked little-endian reader, FormatError, checked arithmetic
  installation.{hpp,cpp}    JA install resolution, Steam detection, PK3 ordering, VFS registration
  pk3/zipfile.{hpp,cpp}     independent ZIP reader (EOCD, central directory, local headers, inflate, CRC32)
  ghoul2/transform          Matrix3x4 (Ghoul2 3x4 convention) <-> OSG conversion, BoneTransform
  ghoul2/glafile            GLA skeleton + compressed animation pool decoder (immutable, shareable)
  ghoul2/glmheader          GLM header parse, GLM->GLA reference resolution
  ghoul2/glmfile            GLM surface hierarchy, LOD geometry and tags (immutable)
  ghoul2/glmscene           rigid GLM -> OSG geometry (textures, V flip, winding)
  ghoul2/animationconfig    animation.cfg parser
  ghoul2/playback           sequence sampling (loop/clamp/reverse) and per-actor SequencePlayer
  saber/saberdefinition     .sab saber definition parser (hilt, sounds, blade count, length, colour)
  saber/sabermodel          saber scene: hilt in Morrowind weapon axes, hidden blades (core + glow)
  saber/saberloader         `.jwsaber` model paths, VFS lookup of definitions, hilts, textures, sounds
  effects/effectfile        `.efx` subset reader: Particle, Tail and Sound primitives, curves, lists
  effects/effectinstance    CPU particles of one playing effect, drawn additively; built-in clash fallback
  effects/effectloader      VFS lookup of effect files, their textures and sounds
  combat/bladeclash         blade lines, segment distance, swept contact
  combat/saberlock          lock kinds, pose and break names, lock power, the struggle
  combat/specialmove        special move choice (player and AI), sequences, fatigue, lunge speed, re-hits
  combat/acrobatics         jump, flip and landing sequences, kick choice (player and AI), kick effect, jump attacks
  retarget/retargeter       Skeleton, Profile (text format), Retargeter (immutable binding), Pose
  retarget/ghoul2source     GLA -> Skeleton, GlaSampler (per-actor scratch buffers)
  retarget/nifskeleton      NIF NiNode tree -> Skeleton
  retarget/scenedriver      AnimationLibrary, findSceneBones, SceneDriver (per-actor OSG update callback)
components/vfs/pk3archive   VFS::Archive implementation over ZipFile
apps/openmw/mwrender/jediwindanimation   shared library/retargeter cache, createDriver()
apps/openmw/mwrender/jediwindsaber       per-actor lightsaber: ignition, hum, off-sound
                                         (weapon aim: SceneDriver rotates `Jediwind Aim` below `Weapon Bone`)
files/data/scripts/jediwind/sabers.lua   lightsaber item records (`I.Jediwind`)
apps/jediwind_inspect       CLI diagnostics: GLA, GLM, cfg, NIF skeletons, VFS listing and hex dumps (console only)
files/data/jediwind/retarget/*.jwprofile   built-in retarget profiles (installed to resources/vfs)
```

## Integration points in upstream code

| File | Change |
|---|---|
| `components/CMakeLists.txt` | new component dirs, `pk3archive` in vfs |
| `apps/openmw/options.cpp` | `jedi-academy`, `jedi-academy-autodetect`, `jedi-academy-archive` |
| `apps/openmw/main.cpp` | forwards the options to the engine |
| `apps/openmw/engine.{hpp,cpp}` | `setJediAcademy`; mounts PK3s in `prepareEngine` before the regular archives, then the `jedi-academy-archive` mod archives |
| `files/data/CMakeLists.txt` | installs the `.jwprofile` files |
| root `CMakeLists.txt` | `BUILD_JEDIWIND_INSPECT` |
| `apps/components_tests/CMakeLists.txt` | Jediwind tests |
| `apps/openmw/mwrender/animation.{hpp,cpp}` | per-actor driver, `playJediAcademy`/`stopJediAcademy`, `setJediAcademyProgress`, update at the start of `runAnimation` |
| `apps/openmw/mwrender/npcanimation.{hpp,cpp}` | records the actor's skeleton model for binding; weapon aim and grip transforms; lightsaber attach, ignition update and extinguish on sheathe |
| `components/resource/scenemanager.cpp` | loads `.jwsaber` model paths through `Jediwind::Saber::loadSaberModel` |
| `files/data/builtin.omwscripts`, `files/data/CMakeLists.txt` | `scripts/jediwind/sabers.lua` |
| `apps/openmw/mwlua/animationbindings.cpp`, `files/lua_api/openmw/animation.lua` | Lua API |
| `apps/openmw/engine.cpp` | `JEDIWIND_AUTOSCREENSHOT` / `JEDIWIND_AUTOQUIT` / `JEDIWIND_SCREENSHOT_ON_CLASH` / `JEDIWIND_CLASH_SHOT_TIMES` diagnostics |
| `components/sceneutil/skeleton.hpp` | `markBoneMatricesDirty()` so skinning sees poses written after the update traversal |
| `apps/openmw/mwmechanics/combat.{hpp,cpp}`, `apps/openmw/mwclass/npc.cpp`, `apps/openmw/mwclass/creature.cpp` | `jediwindParryMeleeAttack`, called after the shield block; `Npc::hit` skips the reach check for blade hits, and block and parry for lock breaks |
| `apps/openmw/mwmechanics/creaturestats.hpp` | `JediwindCombatState` (swing start, parry and bounce events; not saved) |
| `apps/openmw/mwmechanics/character.{hpp,cpp}` | `updateJediwindCombat`: saber style, stance, swings and chains from the attack state; parry guard and bounce ; blade swings skip `evaluateHit` and the hit key, `jediwindBladeHit`, misses; saber lock commands; special moves; lock and lunge movement |
| `apps/openmw/mwmechanics/actors.{hpp,cpp}` | `updateJediwindClashes` after the controller updates; blade hits on bodies; saber locks (`tryStartJediwindLock`, `updateJediwindLocks`); special move hits |
| `apps/openmw/mwrender/animation.hpp`, `npcanimation.{hpp,cpp}` | `getJediwindBlade`: the held weapon as a world-space line |
| `apps/openmw/mwbase/world.hpp`, `mwworld/worldimp.{hpp,cpp}`, `mwrender/renderingmanager.{hpp,cpp}` | `spawnJediwindEffect`, passed down to the effect manager |
| `apps/openmw/mwrender/effectmanager.{hpp,cpp}` | `addJediwindEffect`: plays, updates and removes Jedi Academy effects |

## VFS namespace

Every PK3 entry is exposed as `jediacademy/<path>`. Morrowind assets therefore cannot be shadowed by Jedi Academy files (there is a test for this). Within Jedi Academy, PK3s are mounted in case-insensitive ascending filename order, so later archives override earlier ones: the same rule the original engine uses for `assets0..3.pk3`. Corrupt archives are logged and skipped; they never abort startup.

Archive reads are lazy. Only the central directory is read at mount time; each file is opened and inflated on demand and bounded by `ZipFile::sMaxEntrySize` (512 MiB).

## Immutable data vs per-actor state

| Shared, immutable | Per actor |
|---|---|
| `GlaFile` (decoded pool, skeleton) | `SequencePlayer` (time, speed, sequence) |
| `AnimationConfig` | `GlaSampler` (scratch model-space buffers) |
| `Retargeter` (profile bound to source+target skeletons) | `Pose` (target local transforms) |

`Retargeter::apply` is `const` and keeps no mutable state, so one instance can serve every actor that shares a skeleton (test `independentActorsShareOneBinding`).

## In-world data flow

Implemented as `SceneDriver`. Sequences are selected by `CharacterController::updateJediwindCombat` (combat state, see retargeting.md) or by Lua.

```
Lua / CharacterController ──selects JA sequence──▶ SequencePlayer (per actor)
                                                  │ FrameSample
                                                  ▼
             GlaFile (shared) ──▶ GlaSampler ──▶ source model-space pose
                                                  │
     native OSG skeleton (after KF controllers) ─▶ Retargeter::apply(weight, mask)
                                                  │
                                                  ▼
                        bone nodes written, then Skeleton::markBoneMatricesDirty()
```

The retargeter runs **after** Morrowind's own keyframe controllers. That way unmapped bones (tails, toes, Weapon Bone, Shield Bone, body-part attachment nodes) keep native animation, and equipment stays attached to the animated hands.

## Lightsabers

A lightsaber is an ordinary Morrowind weapon record whose model is a saber model path, `jediwind/sabers/<definition>[.<colour>].jwsaber`; the built-in script `scripts/jediwind/sabers.lua` creates such records (`I.Jediwind.saberRecord(definition, colour)`, `I.Jediwind.giveSaber(actor, definition, colour)`), a single saber as a one-handed long blade (medium style) and a `dual_*` staff as a spear (staff style). When the scene manager meets the `.jwsaber` extension it reads the named definition from the user's `ext_data/sabers/*.sab`, builds its hilt GLM with textures from the install, turns the hilt's blade axis (+Z) onto the Morrowind weapon axis (+Y), scales Jedi Academy units by 2.15, and adds one hidden blade per `*blade<n>` tag. Hidden blades take no part in bounds or collision shapes, so a dropped saber is just its hilt.

`MWRender::JediwindSaber` shows the blades when the saber goes into the hand: they extend over 0.15 s with the definition's on-sound, the hum loops on the actor, and sheathing plays the off-sound. A part rebuild or camera switch while the hum is playing re-attaches without a second ignition; a saber removed and not re-attached by the next frame (unequipped) goes out.

Rendering notes: blades are hidden while the scene manager runs its shader pass on a new model, so `JediwindSaber` runs `SceneManager::recreateShaders` on each blade when it attaches the saber (without it the blades render black). The glow uses `SceneUtil::AutoDepth` so that its depth test follows the renderer's reversed-Z setting.

Each blade is a thin white core tube plus a soft glow: three quads crossed at 60 degrees along the blade, 3 JA units to each side and reaching 2 units past the tip, drawn additively in the blade colour through a small generated texture (a Gaussian falloff across the width, fading in at the emitter and out past the tip). The texture is made in code, so no Jedi Academy effect image is read or copied. The glow is soft from every side except straight down the blade.

With `OPENMW_DEBUG_LEVEL=VERBOSE` the saber logs its ignition, the time until the blades are fully extended, each sound it plays or could not play, and going out, so ignition can be checked from the log.

## Parry (milestone 10, part 1)

A melee hit that lands (after Morrowind's hit roll) can be parried by a defender who holds a melee weapon animated as a saber, has it drawn and is not attacking. `MWMechanics::jediwindParryMeleeAttack` runs right after Morrowind's shield block in `Npc::hit` and `Creature::hit`, so a shield block still comes first. The roll is Morrowind's block formula with the defender's weapon skill in place of Block: the same block angles, swing, standing-still and fatigue terms, and the `iBlockMinChance`/`iBlockMaxChance` limits. A parry costs the defender block fatigue, zeroes the damage (so there is no stagger), plays a random `sound/weapons/saber/saberblock<1-9>` from the Jedi Academy install, and trains the player's weapon skill.

The two character controllers learn about it through `CreatureStats::getJediwindCombat()`. Each controller publishes the start quadrant of its swing when the swing is released. A parry sets `mBounced` on the attacker and `mParriedFrom` (that quadrant) on the defender, and each controller consumes its event on its next update:

- The attacker's swing bounces (`SaberChain::bounce`): the B sequence springs the blade back to the swing's start, which becomes the end that the return or the next chained swing continues from. Jedi Academy swings are short (0.2-0.3 s), so Morrowind's hit often lands when the swing has already turned into its return; the bounce then cuts the return short.
- The defender (`SaberChain::parry`) holds the guard pose P for the mirrored quadrant for 0.4 s, then settles back into the stance. A horizontal slash is met by the high guard on that side, since JA has no side guards.

`updateJediwindCombat` returns at once for animated objects, which also have character controllers but no creature stats. A defender who is walking (so not in the saber stance) can still parry, but shows no guard pose. Parry attempts are logged at Verbose level ("parries" or "fails to parry", with the chance).

## Blade clash (milestone 10, part 2)

Blades that meet mid-swing stop each other. `MWMechanics::Actors::updateJediwindClashes` runs every frame after all character controllers have posed their actors, so the blades are where they are drawn.

- **The blade line.** `NpcAnimation::getJediwindBlade` measures the bounds of the `Jediwind Grip` node, grip offset included, in the frame of the aim node above it. Weapons point along +Y there, so the blade is the line through the middle of the box from its -Y end to its +Y end (`Jediwind::Combat::segmentAlongY`), which is then taken into world space. Hidden saber blades take no part in the bounds, so an unlit saber is only its hilt. `CharacterController::getJediwindBlade` gives the line only while the saber animation drives the actor.
- **Swept test.** Each controller remembers last frame's line. For every pair of actors that are both in a swing that has not clashed or been parried yet, the motion from last frame to this one is sampled at 6 points (`Jediwind::Combat::sweptContact`), so a 0.2 s swing cannot pass through another blade between frames. Blades touch when their axes come within 5 Morrowind units: a lit saber's glow reaches about 6.5 units on each side, its core about 1.
- **On contact,** each swinging actor bounces (`SaberChain::bounce`) and its swing's hit, still to come at Morrowind's hit key, is dropped. A blade that is not swinging (a stance or guard) does not stop a swing: the swing goes on and the defender's parry roll at the hit decides it, so every swing faces exactly one skill-based defence (`Jediwind::Combat::bladesStopEachOther`). Until 2026-12-07 resting blades stopped swings too, which blocked about half of the guard's swings in the test duel before any parry roll. The clash effect's sound plays on the first actor (JA `saberbounce<1-3>` if the effect names none), the clash effect plays at the contact point (below), and Verbose logging records the clash and where it happened.
- **One clash per swing.** A parried or clashed swing is not tested again until the next swing is released, so a stat parry and a geometric clash never stack.

In first person the player's weapon belongs to the first-person arms, so its line follows the camera rather than the third-person body.

Open: weapon skill no longer changes whether a blade that touches lands, only the defender's parry roll against it. Whether skill should also scale damage or swing speed is undecided.
### Clash effect

A clash plays Jedi Academy's `effects/saber/saber_clash.efx`, read once from the mounted archives and cached. A mod archive mounted with `jedi-academy-archive` overrides the retail copy, so the TFU effects pack replaces it just by being listed. If no archive has the file, a built-in effect is drawn instead: a white flare and a burst of spark streaks with generated textures.

- **Reading.** `Jediwind::Effects::parseEffectFile` reads the subset described in [formats.md](formats.md#effects-efx). Blocks and keys it does not draw are skipped and logged at Verbose level.
- **Simulation.** `EffectInstance` spawns every primitive's particles at once (after their `delay`) and moves them on the CPU each frame: velocity, gravity along the effect axis, and the alpha, size, length and colour curves. The effect axis is world up. Jedi Academy distances, speeds and sizes are multiplied by 2.15. Spawn `origin` offsets are not applied, so everything starts at the contact point.
- **Drawing.** Each Particle is three crossed quads; each Tail is two crossed quads stretched behind its velocity. Colours are premultiplied by alpha and blended `GL_ONE, GL_ONE`, as the effects' own shader scripts ask. They use emissive vertex colour, depth test without depth writes, no culling and the transparent bin. Textures are the shader names resolved as image files (`.jpg`, `.tga`, `.png`). Shader scripts themselves are not read.
- **Lifetime.** `MWRender::EffectManager` updates each instance and removes it when its last particle dies (under half a second for the clash). The Sound primitive is played by `updateJediwindClashes`, which picks one of its sounds.

### Mod archives

`jedi-academy-archive=<path to .pk3>` (repeatable, in `openmw.cfg`) mounts extra Jedi Academy archives under `jediacademy/`, after the installation's own and in the order given, so their files win. Nothing is copied into the Jedi Academy installation. Unreadable archives are logged and skipped.

## Blade hits (milestone 10, part 3)

With sabers on, a melee swing lands where its blade touches someone, as in Jedi Academy, instead of by Morrowind's hit-chance roll at the animation's hit key. Morrowind's stats still set everything else: damage from the weapon record and attack strength, the weapon skill and attributes in the defender's parry roll, fatigue and condition.

- **Releasing the swing** (`CharacterController::prepareHit`): an NPC whose saber animation is running and whose weapon has a saber style skips `evaluateHit` (no target search, no hit-chance roll). Attack strength comes from the wind-up as usual, and the swing is marked as a blade swing. Creatures and actors without the saber animation keep Morrowind's hit.
- **Morrowind's hit key** does nothing for a blade swing.
- **Contact** (`Actors::updateJediwindClashes`, after the blade-against-blade pass): each blade swing that has not clashed is swept from last frame's line to this one (6 samples) against every nearby living actor's body. The body is an upright capsule from the collision box: as wide as its narrower side, from the feet to its top (`Jediwind::Combat::bodyCapsule`, `sweptBodyContact`). The first body entered takes the hit: `Class::hit` with that victim, the contact point and success. The reach check is skipped for it, because the blade touching the victim is the reach (`JediwindCombatState::mBladeHit`). Shield block and the saber parry roll then apply as before, so a parried blade hit bounces the attacker.
- **Who can be hit.** The player's blade hits anyone it touches. Other actors' blades only hit actors they are in combat with, so swings in a crowd do not start new fights.
- **A miss.** A blade swing that leaves the attacking phase without touching anyone (or clashing) is Morrowind's miss: fatigue for the swing, nobody hit (`endJediwindBladeSwing`).
- One hit per swing. Verbose logging records `blade of X hits Y at x y z` and `X swings and misses`.

Open: weapon skill no longer changes whether a blade that touches lands, only the defender's parry roll against it. Whether skill should also scale damage or swing speed is undecided.

## Saber locks (milestone 10, part 4)

Two swings that meet head-on may lock the blades together. The two fighters then struggle, and the winner breaks through and cuts the loser.

- **Starting** (`Actors::tryStartJediwindLock`, from the blade-against-blade pass). Both actors must be NPCs or the player, standing, in the saber animation with a lockable style, and facing each other within 60°. Then a 30% roll decides (`JEDIWIND_LOCK_CHANCE` overrides it for testing). A lock replaces the bounce; the clash effect and sound still play. Swings that both started high (top or a top corner) give a top lock (`T`), any other a circle lock (`S`). Each actor turns to face the other.
- **Poses.** `BOTH_LK_<own>_<other>_<T|S>_L_<n>` (`Jediwind::Combat::lockSequence`): `S` is a single-blade style, `ST` the staff. Same-family pairs use n = 1 and 2 for the two sides; mixed pairs each use their own n = 1. The pose is held at speed 0 and scrubbed (`Animation::setJediAcademyProgress`). Its first frame has the blade pushed forward and its last has it pushed back over the shoulder, read off `jediwind-inspect blade` for `BOTH_LK_S_S_T_L_1`: hand 20 units forward at frame 0, 2 at frame 44, blade tilted back.
- **Struggle** (`Jediwind::Combat::SaberLock`, Jediwind design values). The position runs from -1 to +1. Each second it drifts by 0.5 × the power advantage, where power is weapon skill + Strength/5 + Luck/10, times the fatigue term (`lockPower`). Each attack press (a rising edge of the attack flag, the player's button or the AI's attack) pushes it 0.15 toward the presser. Reaching ±1 wins. After 3 s the side ahead wins; a dead heat goes to the stronger side. A saberblock sound plays every 0.45 s.
- **Ending.** The winner plays `..._SB_1_W` and the loser `..._SB_1_L` (`lockBreakSequence`), then both return to their stances. The winner's cut is a full-strength slash at the loser's chest that cannot be blocked or parried (`JediwindCombatState::mUnblockable`). A lock ends undecided, with no break poses, if either fighter dies, is knocked down or paralysed, or is pulled more than 250 units away.
- While locked, the controller only counts attack presses. Morrowind's own attacks go on underneath but cannot hit: blade hits need a live swing, and dice hits are off for saber users.

The legacy names `BOTH_BF1LOCK`, `BOTH_BF2LOCK`, `BOTH_CWCIRCLELOCK` and `BOTH_CCWCIRCLELOCK` share frames with `BOTH_LK_S_S_T_L_2`, `_T_L_1`, `_S_L_1` and `_S_L_2`. The plain breaks (`_B_1_W`/`_L`) are not used yet, and single-against-single pairs have none.

## Special moves (milestone 10, part 5)

Ground-based Jedi Academy saber specials. Jump attacks (Death From Above, flips, butterflies, cartwheels) and the staff kicks wait for acrobatics, because they leave the ground or strike with the feet.

| Move | Sequence | Player control | AI | Fatigue |
|---|---|---|---|---|
| Lunge (fast style) | `BOTH_LUNGE2_B__T_` | sneak + forward + attack | 25% when 100-250 units from its target | 15 |
| Kata | `BOTH_A1_SPECIAL`, `A2_`, `A3_`, staff `BOTH_A7_SOULCAL` | sneak + standing still + attack | 8% | 30 |
| Back attack | `BOTH_ATTACK_BACK` | back + attack with an enemy within 200 behind | whenever an enemy is behind | 10 |
| Stab down | `BOTH_STABDOWN`, staff `BOTH_STABDOWN_STAFF` | attack with a knocked-down enemy within 130 in front | always then | 10 |

(`Jediwind::Combat::chooseSpecialMove`, `chooseAiSpecialMove`; Jediwind design values. Jedi Academy spends Force on specials; here they cost fatigue, and an attacker without enough fatigue makes a plain attack.)

- **Starting** (`CharacterController::startJediwindSpecial`): checked when a Morrowind attack starts winding up. "Enemy" means an actor fighting the player (for the player) or one the AI is fighting. `JEDIWIND_AI_SPECIAL_ROLL` replaces the AI's roll for testing. The move plays full-body and resets the combo. The Morrowind attack that triggered it plays out underneath without a swing of its own.
- **Hits.** While the move plays, its blade hits by contact like a swing (`Actors::updateJediwindClashes` → `jediwindSpecialHit`). It can strike several actors; a kata can strike the same actor again after 0.4 s, and the other moves hit each actor once. Each hit is a full-strength thrust (a slash for katas) that can still be blocked or parried. A knocked-down victim is tested as a low ball around where it stood (radius 0.9 × its half height), whichever way it fell.
- **Movement.** The lunge carries the attacker forward at 260 units/s for its first 0.45 s. (A saber lock now also holds both fighters in place.)
- Being hit, knocked down or killed ends a move early. Special-move blades do not clash with other blades yet.

## Acrobatics and kicks (milestone 11, part 1)

Saber wielders jump, flip and kick with Jedi Academy animations (`Jediwind::Combat` in `combat/acrobatics`; `CharacterController::updateJediwindJump`, `landJediwindKick`). OpenMW's jump physics are unchanged: height, distance, fall damage and the Acrobatics skill still decide the jump. The animations play over them.

- **Jumps.** On take-off (or when walking off a ledge) the jump's direction, from the movement input, picks `BOTH_JUMP1`, `JUMPBACK1`, `JUMPLEFT1` or `JUMPRIGHT1`. When it ends, the matching `INAIR` hold plays until touchdown. Then `LAND1`, `LANDBACK1`, `LANDLEFT1` or `LANDRIGHT1` plays if the actor stands still; moving on hands straight back to the running saber.
- **Flips.** A directional jump by an actor with Acrobatics 50 or more takes off with `BOTH_FLIP_F`, `_B`, `_L` or `_R` instead (`jumpFlips`; Jediwind design).
- **Jump attacks.** An attack begun in the air with no sideways or back input is the style's jump attack (`jumpAttackSequence`): fast `BOTH_JUMPFLIPSTABDOWN`, medium `BOTH_JUMPFLIPSLASHDOWN1`, strong `BOTH_FORCELEAP2_T__B_`, staff `BOTH_JUMPATTACK7`. It costs 20 fatigue and hits by blade contact like a special move (`SpecialMove::JumpAttack`).
- **Kicks** (`SpecialMove::Kick`). Kicks need no saber hit and work in every style:

  | Input when the attack begins | Kick |
  |---|---|
  | sneak + left / right | `BOTH_A7_KICK_L` / `_R` |
  | sneak + back | `BOTH_A7_KICK_B` with an enemy behind, else `BOTH_A7_KICK_F` |
  | in the air + left, right or back | the same kicks' `_AIR` versions; no sneak needed |
  | AI, target within reach plus the step (180 units) | `BOTH_A7_KICK_F`, 15% of attacks (`JEDIWIND_AI_KICK_ROLL` forces the roll) |

  Sneaking still is the kata, and sneaking forward is the fast lunge, so the two sets of controls do not overlap.
- **Stepping in.** A ground kick at an actor in its direction that is out of reach (110) but within 180 steps toward it until the foot lands. The step is up to 70 units, ending 80% of the reach away (`kickStepSpeed`; Jediwind design; it fixes the many misses against an AI that keeps 120 to 140 units off).
- **Kick hits.** 0.3 s in (the retail kicks run 0.7 to 0.75 s), the foot lands on the nearest actor within 110 units in the kick's direction (60° either side). NPCs kick only those they are fighting. The hit goes through Morrowind's `onHit`: 1 + Strength/25 health and 10 + Strength/5 fatigue, with Morrowind's own knockdown check. On top of that, a kick knocks the victim down with chance 0.25 + (kicker Strength − victim Agility)/200, +0.15 in the air, clamped to 5–75% (`kickEffect`). Kicks cannot be blocked or parried. They cost 8 fatigue (10 in the air). A knocked-down victim then draws the stab down.
- God mode protects from knockdowns (as it does from falls), so the test harness's player is never knocked down.

### Jedi Academy knockdowns

When a saber wielder is knocked down (by a kick or by Morrowind's own knockdown check), Jedi Academy's fall and get-up play instead of Morrowind's knockdown (`CharacterController::updateJediwindKnockdown`):

- **Which fall.** A blow from the front falls backward and ends face up (`BOTH_KNOCKDOWN2`, `BOTH_KNOCKDOWN4`, alternating). A blow from behind falls forward, face down (`3`, `5`). The retail poses decided this: the retail test `knockdownsEndLyingAndGetUpsStanding` checks which way each chest faces at the end. A kick records which side it came from (`JediwindCombatState::mKnockedFromBehind`); other knockdowns count as from the front.
- **Timing.** The actor falls, lies still for 0.6 s (`sKnockdownLieTime`), then plays the get-up with the same number (`BOTH_GETUPn`). The knockdown ends when the get-up does, not when Morrowind's `knockdown` animation ends; that animation is stopped then. The actor does not slide while down. A special move, swing, jump or kick in progress is dropped.
- Lying actors still draw the stab down. Their body is tested as a low ball where they stand (see Special moves).
- Knockouts (fatigue below zero) and actors without a saber stay native.

## Rolls, aerials and wall moves (milestone 11, part 3)

All of these apply to saber wielders only. The numbers are in `components/jediwind/combat/acrobatics.hpp`.

- **Rolls.** Sneak + a direction + jump rolls instead of jumping (`BOTH_ROLL_F`/`B`/`L`/`R`). From Acrobatics 75 (`sAerialSkill`), a sideways roll is a cartwheel (`BOTH_CARTWHEEL_LEFT`/`RIGHT`). A roll moves the actor 220 units/s for 0.7 s and costs 8 fatigue. While rolling, the blade pass tests the body as a low ball at the actor's feet, so high swings pass over it.
- **Aerials.** A sideways jump from Acrobatics 75 becomes an aerial (`BOTH_ARIAL_LEFT`/`RIGHT`) instead of a flip.
- **Roll get-ups.** A player lying after a knockdown who holds a direction rolls up (`BOTH_GETUP_BROLL_*` when face up, `BOTH_GETUP_FROLL_*` when face down) instead of the plain get-up, moving 150 units/s for 0.8 s. NPCs roll back with a 30% chance.
- **Butterflies.** With a staff, an attack begun in the air during a sideways jump is a butterfly (`BOTH_BUTTERFLY_LEFT`/`RIGHT`) in place of the staff jump attack.
- **Wall moves.** A second jump press in the air looks for a wall within 60 units (`sWallReach`) with three rays from chest height (left, right, ahead; world and doors only), `CharacterController::startJediwindWallMove`. A wall ahead gives a flip back off it (`BOTH_WALL_FLIP_BACK1`). Otherwise, moving forward with a wall to the side gives a wall run (`BOTH_WALL_RUN_LEFT`/`RIGHT`). Each costs 10 fatigue.
- **How a wall move flies.** For its length the actor is put in flight (`JediwindCombatState::mAcrobaticFlight`, which `World::isFlying` honours), so gravity is off and the movement is set directly (`wallMoveVelocity`): a run goes 300 units/s forward, rising 90 then sinking 70 after 0.6 s, for up to 1.6 s; the flip back goes 160 back and 260 up for 0.45 s. A run ends when the wall runs out. A jump press 0.2 s or more into a run leaps off the wall (`BOTH_WALL_RUN_LEFT_FLIP`/`RIGHT_FLIP`, 220 sideways, 120 forward, 220 up, for 0.35 s). Afterwards the actor falls normally and lands with the JA landing.
- The controller drops its jump state for a frame when flight ends. The air hold keeps going until the actor is really on the ground, so a wall move doesn't play a landing in mid-air.
- NPCs don't roll, run on walls or use aerials yet.

## Skills in saber combat (roadmap milestone 11, RPG integration, part 1)

(The acrobatics sections above say "milestone 11" for historical reasons; in the roadmap table they belong to milestone 12.) The rules are in `components/jediwind/combat/skills.hpp`.

- **Swing speed.** Every non-looping saber step (start, swing, transition, return, bounce) plays at `swingSpeed(weapon speed, weapon skill, fatigue term)` (`CharacterController::getJediwindSwingSpeed`); stances loop at their own pace. A lightsaber (Morrowind speed 1.5, `sReferenceWeaponSpeed`) at skill 50 with full fatigue plays at 1, so Jedi Academy timing is kept. Skill moves it from 0.85 (skill 0) to 1.15 (100; fortified skill counts as 100). Other weapons count relative to the saber, as the square root of the speed ratio clamped to 0.8–1.15: a speed-1 longsword swings at 0.82, a dagger (2.5) at 1.15. Morrowind's fatigue term slows an exhausted fighter by up to 16%. The result stays within 0.7–1.4. This applies to NPCs as to the player. Special moves, kicks, acrobatics and locks keep their own timing.
- **Training.** The player's moves train Morrowind skills through `skillUsageSucceeded`, with Morrowind's own gain for the use times a Jediwind factor (`trainingFactor`): flips (factor 1), aerials (1.5), rolls (0.5) and wall moves (2) train Acrobatics as a jump does; a kick that lands trains Hand-to-hand as a hit does (1). Blade hits and parries already trained the weapon's skill (milestone 10). NPCs don't train, as in Morrowind.
- Already in place from earlier parts: parries use the defender's weapon skill, Agility, Luck and fatigue; lock strength uses weapon skill, Strength, Luck and fatigue; special moves, kicks, rolls and wall moves cost fatigue and need enough of it; flips, aerials and cartwheels need Acrobatics 50/75.
- Not yet: a Force pool (with the Force powers, milestone 13), saber styles learned by skill, and skill-scaled damage (Morrowind damage stays as it is).

## The Force pool and Force powers (roadmap milestones 11 and 13, part 1)

The numbers are Jediwind's own design, in `components/jediwind/combat/force.hpp`; the Jedi Academy gesture and sound names come from the user's retail files (retail test `forcePowerSequencesExist`).

- **The pool.** Every actor has Force: at most 50 + Willpower/2 + Mysticism/2 (100 for an average character), refilled at 5 + Willpower/10 a second, after a 1 s pause once a power is used (`CharacterController::updateJediwindCombatSteps`). It lives in `JediwindCombatState` (`mForce`, `mForceMax`). The save doesn't hold it: the player's Lua script keeps it (`onSave`/`onLoad`), and everyone else starts full.
- **Powers.** Push (20 Force), pull (20), jump (15) and heal (35), for saber wielders with the saber drawn and nothing else going on (no swing, special move, roll, wall move, lock, knockdown, hit or jump). Too little Force plays Jedi Academy's `noforce` sound for the player. Each use trains Mysticism (`Spellcast_Success`, factor 1).
  - **Push and pull** play `BOTH_FORCEPUSH`/`BOTH_FORCEPULL` (arms only when moving) and act 0.25 s in on everyone within 300 + 3 × Mysticism units and 40° either side of the caster's facing, with a clear line of sight. Each victim loses 10 fatigue through Morrowind's `onHit` (so it counts as an attack), slides 350 units/s for up to 0.35 s (a pull stops 90 units from the caster; `JediwindCombatState::mShove*`, applied in the movement code), and is knocked down with chance 0.5 + (caster Mysticism − victim Willpower)/100, kept to 10–90%; otherwise staggered. A victim already on the ground slides but is not knocked down again. A push falls away from the caster and a pull towards them (`mKnockedFromBehind`), so the Jedi Academy knockdowns of milestone 11 part 2 play. God mode protects the player.
  - **Jump** plays `BOTH_FORCEJUMP<dir>1` and flies the jumper (`mAcrobaticFlight`) for 0.35 s at 450 + 2 × Mysticism units/s up and 250 the way it jumped, then lets it fall with the `BOTH_FORCEINAIR<dir>1` hold and `BOTH_FORCELAND<dir>1` landing. A wall move can follow, as from any jump.
  - **Heal** plays `BOTH_FORCEHEAL_QUICK` and restores 10 + 0.4 × Mysticism health 0.3 s in.
- **NPCs** in a fight with a saber drawn consider a power once a second (`chooseAiForcePower`): a heal below 35% health (half the time), a push at an enemy they face within 60% of their reach (15%), a pull at one further out (10%). `JEDIWIND_AI_FORCE_ROLL` replaces the roll for tests.
- **Lua.** `types.Actor.getJediwindForce(actor)` returns current and most Force; `setJediwindForce(self, value)` and `useJediwindForcePower(self, 'push'|'pull'|'jump'|'heal')` act on the script's own actor (queued with `addAction`; the controller takes the request on its next update). `scripts/jediwind/force.lua` (a built-in player script) registers four triggers, bound once by default to Z, X, C and V and rebindable under Controls ("Jediwind: Force powers"), and draws the Force bar above the health, magicka and fatigue bars.
- Not yet: other powers (speed, grip, lightning, drain, protect, mind trick...), power levels, Force for actors without a drawn saber, and resisting a push with `BOTH_RESISTPUSH`.
