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
  effects/clashflare        the flare where two blades meet: camera-facing, sized by distance
  combat/bladeclash         blade lines, segment distance, swept contact
  combat/saberlock          lock kinds, pose and break names, lock power, the struggle
  combat/swingmotion        procedural swing motion: per-swing variation, the weighted blade's spring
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
| `apps/openmw/mwrender/effectmanager.{hpp,cpp}` | `addJediwindEffect`: plays, updates and removes Jedi Academy effects; `addJediwindLightning`: Force lightning bolts (`spawnJediwindLightning` on the world); Force powers' effects in full detail (`spawnJediwindForceEffect`) and Force speed's afterimages (`spawnJediwindAfterimage`) |
| `components/myguiplatform/myguitexture.{hpp,cpp}` | `OSGTexture::setImageFilter`: replaces an interface image as it loads (the interface theme) |
| `apps/openmw/mwgui/windowmanagerimp.cpp` | installs the theme's image filter when `[Jediwind] interface theme` is on |
| `apps/openmw/main.cpp` | the theme's font colour fallbacks, over the configured ones |
| `apps/openmw/mwgui/mainmenu.{hpp,cpp}`, `windowmanagerimp.cpp` | under the theme: the artwork main menu with the player's character (the scene root and resource system are passed in); in game, text captions over the button plates |
| `apps/openmw/mwrender/characterpreview.{hpp,cpp}` | `MenuCharacterPreview`; the preview camera's node mask can be set |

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

In first person the driver writes only the arms (the clavicles and below), placed against the native head, so the camera keeps its native pose; see retargeting.md, "First person".

A debug reference model (`JEDIWIND_REFERENCE_MODEL`) reads the same source pose back from the driver (`SceneDriver::getSourcePose`) and skins a Jedi Academy character mesh with it beside the actor (`MWRender::JediwindReference`, `Ghoul2::SkinnedGlm`). It is for checking retargets only and replaces nothing.

The retargeter runs **after** Morrowind's own keyframe controllers. That way unmapped bones (tails, toes, Weapon Bone, Shield Bone, body-part attachment nodes) keep native animation, and equipment stays attached to the animated hands.

## Lightsabers

A lightsaber is an ordinary Morrowind weapon record whose model is a saber model path, `jediwind/sabers/<definition>[.<colour>].jwsaber`; the built-in script `scripts/jediwind/sabers.lua` creates such records (`I.Jediwind.saberRecord(definition, colour)`, `I.Jediwind.giveSaber(actor, definition, colour)`), a single saber as a one-handed long blade (medium style) and a `dual_*` staff as a spear (staff style). When the scene manager meets the `.jwsaber` extension it reads the named definition from the user's `ext_data/sabers/*.sab`, builds its hilt GLM with textures from the install, turns the hilt's blade axis (+Z) onto the Morrowind weapon axis (+Y), scales Jedi Academy units by 2.15, and adds one hidden blade per `*blade<n>` tag. Hidden blades take no part in bounds or collision shapes, so a dropped saber is just its hilt.

`MWRender::JediwindSaber` shows the blades when the saber goes into the hand: they extend over 0.18 s with the definition's on-sound, the hum loops on the actor, and sheathing plays the off-sound. A part rebuild or camera switch while the hum is playing re-attaches without a second ignition; a saber removed and not re-attached by the next frame (unequipped) goes out.

**Ignition and retraction** (Jediwind's own effect, drawn in code). Igniting, the blade shoots out with a slight overshoot past full length that settles by 0.18 s, a white-hot spark riding its tip; a flare (a soft round glow in the blade colour with a white middle, three crossed quads) bursts at the emitter and fades over 0.3 s. Retracting (`JediwindSaber::setLit(false)`), the blade draws in slowly and then snaps into the hilt over 0.22 s with the off-sound, the spark at the tip, and the emitter flashes as it goes. The flare and spark are nodes under each blade beside its extent node (`sBladeFlareNodeName`, `sBladeSparkNodeName`), so they are not stretched with it; the blade node now stays shown and the extent node hides. A saber attached while unlit shows only its hilt.

**No steel.** Morrowind's draw and put-away sounds (`Item Weapon Longblade Up` and the like, chosen by weapon type) are not played for a lightsaber, only the on- and off-sounds above; picked up or equipped from the inventory it sounds as a miscellaneous item (`Weapon::getUpSoundId`, `getDownSoundId`). Only for `.jwsaber` models: Starwind's own lightsabers wait for the weapon sound in their scripts and put their ignition in its place, so they keep it.

**Drawing and putting away.** A saber is drawn with Jedi Academy's `BOTH_STAND1TO2` and put away with `BOTH_STAND2TO1` (the same frames backwards), over Morrowind's own equip and unequip, which still time the weapon state (`CharacterController::updateJediwindDraw`). Morrowind's `equip attach` / `unequip detach` keys are skipped for it: the hilt appears in the hand at 0.25 s, when the hand reaches the belt, and the blade ignites at 0.55 s as the hilt swings up; putting away, the blade retracts at 0.05 s (before it sweeps down past the floor) and the hilt goes at 0.75 s. Times are Jediwind's, read off the blade's path in the log (`JEDIWIND_DEBUG_BLADE`). Moving, only the upper body plays it. Being hit, knocked down or killed ends it with the saber as Morrowind leaves it; a creature Jedi Academy cannot animate, or a weapon that is not a saber, keeps Morrowind's draw. A staff is gripped at its middle throughout.

Rendering notes: blades are hidden while the scene manager runs its shader pass on a new model, so `JediwindSaber` runs `SceneManager::recreateShaders` on each blade when it attaches the saber (without it the blades render black). The glow uses `SceneUtil::AutoDepth` so that its depth test follows the renderer's reversed-Z setting.

Each blade is a thin white core tube plus a soft glow: three quads crossed at 60 degrees along the blade, 3 JA units to each side and reaching 2 units past the tip, drawn additively in the blade colour through a small generated texture (a Gaussian falloff across the width, fading in at the emitter and out past the tip). The texture is made in code, so no Jedi Academy effect image is read or copied. The glow is soft from every side except straight down the blade.

With `OPENMW_DEBUG_LEVEL=VERBOSE` the saber logs its ignition, the time until the blades are fully extended, each sound it plays or could not play, and going out, so ignition can be checked from the log.

## Jedi Academy duelling: press to swing, hold to chain, read the guard

Saber fighters (NPCs and the player with a melee weapon animated as a saber) fight the Jedi Academy way, on top of Morrowind's attack states (`CharacterController::updateWeaponState` and `updateJediwindCombatSteps`):

- **Press to swing.** A saber swing is never charged, and the chain leads: `SaberChain` decides which move comes next (`CharacterController::advanceJediwindChain`), and Morrowind's attack is started and released to go with each swing (`beginJediwindSwing`), so it carries the damage, sounds and skill use but none of the timing. Every swing has its style's strength (`styleAttackStrength`: fast 0.55, staff 0.7, medium 0.8, strong 1), which scales damage between the weapon's minimum and maximum as Morrowind's charge did.
- **Direction.** The movement keys held as a move ends pick the next swing (`swingForDirection`: W overhead, A/D side slashes, W+A/W+D diagonals, S+A/S+D rising diagonals, S alone the overhead chop). From the stance, attack with nothing held is the overhead chop.
- **Chains, as Jedi Academy has them** (2026-12-13; behaviour studied, code our own). From the stance: start, swing. As a swing ends, attack held with a direction links the next one; otherwise the blade returns to the stance. If the next swing begins where the blade already is, it follows with nothing between (left-right-left and the opposite diagonals fan; never in the strong style); if not, a transition carries the blade round. A start or a transition once begun is carried through to its swing, whatever is let go.
- **Delayed attacks.** Attack and a direction as a return ends go on from there with a transition, not from the stance, and the chain counts on. Held without a direction, the blade comes to the stance and starts anew.
- **How long a chain lasts.** Strong: three swings, each beginning within 45 degrees of where the last one led; the same swing may be repeated once, as the second. Fast and medium tire by chance when a swing goes round too little (fast from about 5 swings, medium from 3 to 5); staff and two sabers do not tire. A spent chain returns to the stance, rests 0.1 s (`sChainRest`) and can begin again. Transitions play at 2x in the fast style and 0.8x in the strong (`transitionSpeed`).
- **NPCs** use the same chain, with a random direction among those their blade can follow (`SaberChain::follows`); `chainLimit` (fast, staff and two sabers 8, medium 5, strong 3) only plans how long they hold attack.
- The left-right-left overhead finisher, `[Jediwind] held attack flows`, the fixed time limits on moves between swings and the pause between the player's attacks were Jediwind's own and are gone.
- **Flinches.** A saber fighter's flinch lasts at most 0.35 s (`sFlinchTime`), and for 1.6 s after it (`sPoiseTime`) further hits hurt but do not stagger, so a combo does not hold its victim helpless.
- **Hits.** A blade that touches a body hits, with no Morrowind hit roll (milestone 10 part 3).
- **Reading the guard.** Each swing records where it started and, if the attacker's last swing was released within 1.5 s (`sGuardMemory`), where that one started (`mPreviousSwingFrom`). The parry chance (`saberParryChance`) is 50%, plus half Morrowind's skill difference (defender term minus attacker term, as in the block formula: weapon skill, Agility, Luck, the swing, standing still and fatigue terms) capped at 20 points either way (`sParrySkillSpan`), plus the read (`guardRead`: the same opening again +25, a switch to the other side -20, any other change -10, and +10 when the swing goes back to the opening before last, a pattern) and the attacker's style (`styleParryModifier`: fast +10, staff +5, medium 0, strong -15), within 5..85%. A repeated opening gets parried; mix-ups slip past the guard more often; skill still counts, but a good read counts for more.
- **Smoothness.** Every new Jedi Academy sequence blends in from the pose on screen over `[Jediwind] sequence blend time` (0.12 s, eased; `SceneDriver::setCrossFadeSeconds`), so chain transitions, returns, bounces, parries and the stance never snap. A one-shot sequence blends in over at most half of its own playing time (never under 0.08 s; `SceneDriver::crossFadeFor`), so a 0.2 s swing is not mostly blend. What it blends from is not frozen (`CarriedBlend`, `retarget/carriedblend`): every bone and the blade's aim go on the way they were moving and run down with a time constant of 0.05 s (at most 0.6 rad further), so the hand neither stops dead where two moves meet nor jumps in speed. The way round is chosen once a blend, so a target that passes behind does not throw the bone across; the fades of one layer over another (native, movement, `play()`) keep theirs too (`SteadyBlend`). A blade stopped by contact carries nothing on (`ChainStep::mCarry` 0: bounces, staggers, saber locks). A gait that comes while two others are still crossing blends in the same way from the legs as they are; before, one of the two was dropped and the foot jumped. Between Jedi Academy's frames (about 20 a second) standing movement and combat follow a curve through the frames on either side (`GlaSampler::mCurved`) instead of a straight line, and a curve next to a still frame does not swing past it; falls and deaths keep the straight line, which the ragdoll was tuned on. The blade blends as it stands in the hand, not under `Weapon Bone`, which is Morrowind's and jumps when its animations change; one gait's blade crosses into the next with the arms; while anything blends, the blade's roll goes on from the last frame's (`SteadyAim`), because the shortest turn to its direction spins when that passes the hand's far side. In first person the arms follow the view (`SceneDriver::setViewTurn`), not the hidden native neck and head. In a saber lock the turn toward the crossing point eases in (time constant 0.05 s). `JediwindRetailRetarget.sceneDriverNeverSnapsTheBlade` holds all this at 240 frames a second in both views: the tip never jumps more than 12 units off its course (8 measured, inside a real swing; up to 105 in first person before the fades kept their way round). Measured by `JediwindRetailRetarget.sceneDriverCarriesMotionThroughTransitions`: the blade tip's change of speed where sequences meet fell from 713 to 536 units/s (fast), 418 to 200 (medium), 467 to 229 (strong) and 450 to 349 (staff), and the largest step of a foot in one frame with gaits interrupted from 38 to 13 units (8 in a plain run). Fades between native and Jedi Academy animation (`blend time`, now 0.25 s) ease in and out; changes inside Jedi Academy animation (one gait to another, a swing's legs handing back to the movement layer) use the shorter `[Jediwind] movement blend time` (0.14 s; `SceneDriver::setLayerFadeSeconds`).

## Procedural swing motion (third person)

Jedi Academy's swings stay the backbone, but no two swings from the same side look quite the same, and the blade has weight (`combat/swingmotion.hpp`; Jediwind design, 2026-12-12). `SceneDriver::applySwingMotion` bends the sampled Jedi Academy pose (source model space) before it is retargeted, so the blade's real path changes too: hits, clashes, trails and cuts follow what is drawn. Not in first person, and not once a body falls by itself.

- **A variation per swing.** When a swing is wound up, `CharacterController::windUpNextJediwindSwing` rolls a `SwingVariation` (`rollSwingVariation`, six rolls from the world's generator): the arms with the blade turn about the upper chest (`thoracic`) by up to 9° about the forward axis (the swing's plane tilts), 7° about the vertical and 6° about the side axis; the chest (`upper_lumbar` and all it carries) leans up to 5° and twists up to 5° about the lower spine; the swing itself plays up to 7% faster or slower. The strong style uses 1.15 of that, fast and staff 0.8, dual 0.9; a spent fighter up to half as much again. It holds from the swing's lead-in to its end (a bounce included) and eases in and out with a 0.05 s time constant (`sVariationEaseSeconds`), on top of the sequence blends, so nothing snaps. Lead-ins, transitions and returns between swings, the stance and guards have none.
- **A blade with weight.** The authored blade is a target: a point 24 Jedi Academy units along it, seen from the upper chest, as a direction in the world. `BladeInertia` follows it on a spring whose damper works on the speed relative to the target, so a steady swing is followed without lag and only speeding up, stopping and the fighter's own turning show: the blade lags into a swing and runs on a little past its end. Per style (`bladeWeight`): fast 9 Hz, damping 0.75, at most 9°; medium 7 Hz, 0.65, 12°; strong 5 Hz, 0.55, 16°; staff 7.5 Hz, 0.7, 10°; dual 8 Hz, 0.7, 10°. A tired arm is slower (down to 0.75 of the frequency). The offset eases into its limit (`softLimit`) and both arms turn about the chest as one rigid piece, so a two-handed grip holds without IK; the wrist gives the blade alone a share of the offset again (0.2 to 0.4). A new sequence blends in by itself, so the blade's offset is carried over to it instead of chasing the jump (`BladeInertia::rebase`). It is on for every step of the saber chain (`CharacterController::playJediwindStep`) and fades in and out over 0.15 s; special moves, rolls, kicks and reactions play as authored.
- **What the blade meets knocks it** (2026-12-12). A contact gives the blade a real impulse from how fast the two met there (`bladePointVelocity`, `contactKnock`: momentum kept, shared out by `bladeMass`, fast 0.75, medium 1, strong 1.5, staff 1.1, dual 0.8), turned into a spin about the chest (`knockSpin`, easing into 14 radians a second). `BladeRecoil` is a spring of its own (4.5 to 6.5 Hz, at most 18 to 24° by style) that turns both arms as one piece, the wrist 0.35 more, and settles well within a second over whatever plays meanwhile. `CharacterController::jediwindKnockBlade` applies it. The sources:
  - *two swings that clash* throw each other apart, square to both blades, on top of the bounce; not when they lock;
  - *a parry*: the swing is thrown back and the guard gives, braced (its mass 1.6 times);
  - *a shield* stops the blade, which springs back;
  - *a wall or the ground*, for a lit blade in mid-swing (`JediwindSaberContact::update`): the first touch turns it off the surface, then the wall drags on it while it burns on. Swings are not stopped by walls.
- **Through a body** (`jediwindEnterFlesh`, `fleshKnock`, `fleshRate`). A cut bites: the blade loses a fifth of its speed and is turned out of its plane by a random amount either way, and the swing plays at 0.6 (fast), 0.7 (medium) or 0.8 (strong) of its speed until no blade is in the body any more, at most 0.3 s (`SceneDriver::setSwingRate`). Bodies already dead do the same. Dismemberment fits its plane to the blade's real path, so with the swing's own variation no two cuts are the same. Special moves (katas, lunges, jump attacks) do it too: they have no variation of their own, so the body turns them twice as far (`sSpecialFleshTurn`), and each time the blade comes back into the same body during the move it bites again, hit or not. The turn waits until the blade really moves (150 units a second): a lunge touches its victim before it has started. Blocked, parried or against a wall they carry on as authored.
- Contacts change no damage, hit or block chance by themselves; a blade turned by a wall may miss what stood behind it.
- **The legs** are not touched: the bending is limited to source bones from the upper spine up.
- **Settings.** `[Jediwind] swing variation`, `blade weight` and `blade contact` (each 0..2, default 1; 0 turns that part off), also in the game under Options > Scripts > Jediwind, "Blade Physics" (`scripts/jediwind/bladephysics.lua`); a change there counts from the next swing. The engine setting is the truth: the page takes its values when the script starts and writes changes back (`ui._getJediwindBladePhysics`, `ui._setJediwindBladePhysics`), and closing the options saves them. A new option there is an engine setting, its line in `jediwindBladePhysics` (`mwlua/uibindings.cpp`), a row in the script's `options` and its two texts in `l10n/Jediwind/en.yaml`. `JEDIWIND_SWING_ROLL` (0..1) replaces every roll for testing: 0.5 is no variation, 0 and 1 the extremes.
- **Tests.** `JediwindSwingMotion.*` (the rolls, the spring: lag, overshoot, limit, frame rate, rebase), `JediwindBladeContact.*` (impulses, spin, recoil, flesh) and `JediwindRetailRetarget.sceneDriverBendsSwingsProcedurally` (a retail swing with and without, the legs unchanged).

## Controls

Morrowind's keys are the default (`[Jediwind] jedi academy controls = false`, since 2026-12-08: players kept pressing F to ready a weapon and used a Force power instead). The number row 1 through = is the hotbar's with either set: `loadKeyDefaults` leaves Morrowind's quick keys 1-10 and spell cycling (- / =) unbound, and `hotbar.lua` binds the row. With Morrowind's keys the Force powers are on the hotbar only (`force.lua` leaves its per-power and use / next / previous triggers unbound, and lets go of any still on an earlier default: F / E / Q, Z / X / C / V, G / N / B, F1-F4, the number row); the alternate attack is Alt and the saber style L or the middle button (`controls.lua`; the right button stays Morrowind's menus, and a right-button binding left from Jedi Academy's keys is let go); the kata is V; Force jump is a hotbar power rather than a held jump. Morrowind's own bindings already saved (`input_v3.xml`) stay as they are.

`[Jediwind] jedi academy controls = true` gives new key bindings Jedi Academy's defaults, taken from the bindings in its own `default.cfg` (read once from the retail archive for reference; nothing is copied). Morrowind's actions get them in `MWInput::BindingsManager::loadKeyDefaults` (jump Space, sneak C, activate R, ready weapon X, third person P, the menus Tab, quick save F12; attack on Ctrl as well as the left button; ready magic moves to B, screenshots to Print Screen; the quick keys 1-10, their menu, spell cycling, auto-move and the post-processor HUD lose their key, so the number row is free for the hotbar). Morrowind's quick keys still work if the player binds them; their menu is not opened (`scripts/omw/input/playercontrols.lua`). The profiler and resource stats leave F3 / F4 for F5 / F6 (`components/resource/stats.cpp`). With Morrowind's controls too, Tab opens the menus (as well as the right button) and P switches first and third person. Bindings already saved stay as they are.

The rest are Lua triggers. `scripts/jediwind/force.lua`: F the selected power, E / Q next and previous; the per-power triggers have no key (defaults version 5, which also clears bindings still on Jediwind's earlier defaults, F1-F4 or the number row). `scripts/jediwind/hotbar.lua`: the hotbar (below). `scripts/jediwind/controls.lua`: the alternate attack (right button, Alt) throws the saber; the kata has its own key (`JediwindKata`, V in both sets of controls; `requestJediwindSpecial('kata')`, which waits up to 0.6 s for a swing in flight and starts on the move too; until 2026-12-12 it was the alternate attack with attack held, which `types.Actor.requestJediwindKata` still does for scripts); the saber style key (L, middle button) cycles a single blade fast → medium → strong (`setJediwindSaberStyle` → `mSaberStyleChoice`; `chosenSaberStyle` applies it wherever the controller, the parry roll and the swing strength ask for the style; the script keeps it in the save); holding jump 0.2 s uses Force jump, which may now start from a jump in progress; always run is switched on once, so Shift walks. Lua reads the setting as `core.jediAcademyControls`.

### Hotbar

`scripts/jediwind/hotbar.lua` replaces Morrowind's quick-keys menu with a bar of twelve slots in one row at the bottom centre of the HUD, one trigger a slot (`JediwindHotbar1`-`12`, "Jediwind: hotbar" under Controls), bound once to 1 through 9, 0, - and = with Jedi Academy's controls, so a 12-button mouse reaches every slot. Morrowind keeps no quick-key data Lua can read, so the slots are the script's own: `{kind, id}` with kind `power` (a Force power name), `spell` (a spell or power id) or `item` (an item record id), kept in the save (`onSave`/`onLoad`). A new character starts with push, pull, speed, sense, mind trick, heal, protect, absorb, grip, lightning, drain and rage.

- **Use.** A power goes to `useJediwindForcePower`; a spell is selected (`setSelectedSpell`) and magic readied; an item is found in the inventory by record id: cast-on-use and cast-once enchantments (scrolls) are selected (`setSelectedEnchantedItem`) and magic readied, anything else goes through Morrowind's own use (`UseItem` global event: equip, drink, eat, read).
- **Drawing.** Each slot shows the item's or the spell's first effect's icon, or a power's name, the key bound (`input.getKeyName`), the count of a stack, and a dark veil when it cannot be used (a power not known, a spell not known, no item left). The bar is rebuilt only when any of that changes.
- **Choosing.** With the inventory open (`Interface` mode) a left click on a slot opens a list in the `Windows` layer above the bar, with Force, Spells and Items tabs and ten rows a page; a click on a row fills the slot. A right click empties the slot. The list closes with the inventory.

In the controller: a crouch press (the sneak stance turning on) while moving rolls that way (was sneak + jump); the kata is the kata key (was attack + alternate attack, and sneaking still before that); the lunge stays crouch + forward + attack and kicks crouch, then side or back + attack.

## Parry (milestone 10, part 1)

A melee hit that lands (after Morrowind's hit roll) can be parried by a defender who holds a melee weapon animated as a saber, has it drawn and is not in a swing (holding attack between swings does not lower the guard). `MWMechanics::jediwindParryMeleeAttack` runs right after Morrowind's shield block in `Npc::hit` and `Creature::hit`, so a shield block still comes first. The roll is Morrowind's block formula with the defender's weapon skill in place of Block: the same block angles, swing, standing-still and fatigue terms, and the `iBlockMinChance`/`iBlockMaxChance` limits. A parry costs the defender block fatigue, zeroes the damage (so there is no stagger), plays a random `sound/weapons/saber/saberblock<1-9>` from the Jedi Academy install, and trains the player's weapon skill.

The two character controllers learn about it through `CreatureStats::getJediwindCombat()`. Each controller publishes the start quadrant of its swing when the swing is released. A parry sets `mBounced` on the attacker and `mParriedFrom` (that quadrant) on the defender, and each controller consumes its event on its next update:

- The attacker's swing bounces (`SaberChain::bounce`): the B sequence springs the blade back to the swing's start, which becomes the end that the return or the next chained swing continues from. With attack held it goes round to the other side, or straight into another swing if a different direction is held. Jedi Academy swings are short (0.2-0.3 s), so Morrowind's hit often lands when the swing has already turned into its return; the bounce then cuts the return short.
- The defender (`SaberChain::parry`) holds the guard pose P for the mirrored quadrant until 0.45 s after the parry, then settles back into the stance. The retail guards are two identical frames, so all of the movement is in the blends (`ChainStep::mBlend`): 0.18 s up, fast at first and then settling, and 0.28 s back down. The player's guard also takes over from a wind-up and from a swing that is spent (it has landed or met a blade), so a parry is always seen; a swing in flight is never cut. With attack held the answer comes out of the guard after 0.25 s (`sRiposteTime`): straight from the side that parried or, after a knock-away, in the direction held. A horizontal slash is met by the high guard on that side, since JA has no side guards.
- **Knock-aways.** When the parried swing is one the defender read (always when the attacker repeated the opening, 30% of the time when it fell into a back-and-forth pattern), the defender does not hold a pose but beats the blade aside with the knock-away for that quadrant (`knockAwaySequence`, `BOTH_K<n>_S<n>_<q>`), guarding until it ends. The attacker, instead of the plain bounce, staggers with the broken parry for the side the swing came from (`brokenParrySequence`, `BOTH_H<n>_S<n>_<q>`, played at 1.6, `sBrokenParrySpeed`) and cannot swing until it ends, or until something else (a flinch, a fall) cuts it short (`mJediwindBreakSequence`; until 2026-12-11 a hit during the stagger left its owner unable to attack for the rest of the fight). Varied attacks therefore keep the initiative; repeated ones lose it.

`updateJediwindCombat` returns at once for animated objects, which also have character controllers but no creature stats. A defender on the move shows the guard too, over the stride: the arms guard, the legs keep walking, running or strafing, and the saber goes back to the gait's carry afterwards (until 2026-12-12 a parry made while moving, jumping or landing played nothing). In the air the guard goes over a plain jump and the air hold follows it (`CharacterController::jediwindJumpGivesWay`); a flip, an attack in the air, a roll or a Force power plays on instead. This covers deflected bolts and blocked saber throws as well. Parry attempts are logged at Verbose level ("parries" or "fails to parry", with the chance).

## RPG Mode and Duel Mode

`scripts/jediwind/duelmode.lua` puts "Combat mode" first on the Jediwind settings page. RPG Mode, the default, is everything described elsewhere here: Morrowind's damage, skills, armour, fatigue and difficulty. Duel Mode is in the manner of Jedi Academy's multiplayer duels. The script sends the choice with `types.Actor.setJediwindDuelRules`; the engine keeps one `Jediwind::Combat::DuelRules` for the world (`jediwindDuelRules()`), so it changes at once, also in a fight. The rules are in `components/jediwind/combat/duelmode` (Jediwind design values).

- **What it covers.** Hits by a lit lightsaber (swings, special moves, lock breaks, throws), on anyone, by anyone who holds one (NPCs and the player), and blocks with a lit lightsaber, against any melee weapon, thrown sabers and shots. Spells, blasters, fists, ordinary weapons and what Force powers do keep Morrowind's numbers, and so do blocks with a shield or an ordinary weapon. Skills still grow by use.
- **Hits** (`duelDamage`). A clean hit takes 51% of the victim's full health, so two kill; or all of it. "By style" (default): the strong style kills with one, as does any hit on someone down, unaware of the player or just beaten in a lock. "One hit" and "Two hits" do as they say. A thrown saber takes a half, unless every hit kills. The damage is final: `attack.jediwindDuel` tells the combat script (`scripts/omw/combat/local.lua`) to leave armour and difficulty out. Survivors flinch; they are not knocked down for the size of the share.
- **Blocks** (`duelGuard`, `duelBlockChance`). Not while swinging, flinching or down, and only within the arc. The player's chance is the auto-block setting (80), 100 with the block key held, 0 with auto-block off; others have the opponents' setting (60) and up to 10 either way by weapon skill. Half of the read of the swing and of the attacker's style (see above) is added, except at 100. Each block wears the guard by 10 points, which come back at 12 a second: one opponent can hardly wear it out, quick or joint attacks do. No fatigue is spent.
- **Quick fighters.** Anyone with a lit saber drawn is agile whatever their stats (`jediwindDuelAgility`, `duelAgility`): Speed, Athletics, Acrobatics and Agility count as at least 80 for running, jump height, falls, flips, cartwheels and the duel AI's hops, rolls, leaps and combo lengths, and its pauses between combos are 0.4 of what they are otherwise (`sDuelComboPause`). Every lit saber swings in exactly Jedi Academy's time (`sDuelSwingSpeed` is 1; the skill, the weapon's speed, fatigue and the swing variation's tempo do not count; it was 1.25 until 2026-12-13), and the player's pause between attacks is 0.05 s, not 0.1. Rolls, hops, kicks, wall moves, jump attacks and roll stabs cost no fatigue (`jediwindAcrobaticCost`), and an NPC is never too tired to fight; the kata, lunge and back attack still cost theirs. Fatigue comes back four times as fast (`jediwindFatigueRegen`, `sDuelFatigueRegen`): for the player always, for others with a lit saber drawn; waiting and resting are as in RPG Mode.
- **The player's Force.** Intelligence and Willpower give ten times as much (`duelMaxForce`, `duelForceRegen`): 50 + half Mysticism + ten times the mean of the two, 575 for an average character where RPG Mode gives 100, and 55 a second back, not 10. Costs, power levels (Mysticism) and other people's Force are as in RPG Mode.
- **Shots and throws.** The same guard meets bolts and arrows (the player's auto-block only if "Auto-block shots" is on; no wear) and turns them back as at skill 75. A blocked throw flies back to its owner; in RPG Mode a thrown saber cannot be blocked.
- **The block key.** The boolean action `JediwindBlock`, on mouse button 5 and Y at first. "Block key" and "Second block key" on the Jediwind page rebind it, with the `inputBinding` renderer's `compact` box (`argument.compact`, and `argument.prompt` for the text shown while it waits for a key); the bindings are kept in `OMWInputBindings` with all others, so the group's Reset button leaves them alone. It shows no pose of its own until something is blocked.
- **For other scripts.** `I.JediwindDuelMode.isDuel()` and `.setDuel(boolean)` (player scripts).

## Blade clash (milestone 10, part 2)

Blades that meet mid-swing stop each other. `MWMechanics::Actors::updateJediwindClashes` runs every frame after all character controllers have posed their actors, so the blades are where they are drawn.

- **The blade line.** `NpcAnimation::getJediwindBlade` measures the bounds of the `Jediwind Grip` node, grip offset included, in the frame of the aim node above it. Weapons point along +Y there, so the blade is the line through the middle of the box from its -Y end to its +Y end (`Jediwind::Combat::segmentAlongY`), which is then taken into world space. Hidden saber blades take no part in the bounds, so an unlit saber is only its hilt. `CharacterController::getJediwindBlade` gives the line only while the saber animation drives the actor.
- **Swept test.** Each controller remembers last frame's line. For every pair of actors that are both in a swing that has not clashed or been parried yet, the motion from last frame to this one is sampled at 6 points (`Jediwind::Combat::sweptContact`), so a 0.2 s swing cannot pass through another blade between frames. Blades touch when their axes come within 10 Morrowind units (5 before 2026-12-11): a lit saber's glow reaches about 6.5 units on each side, its core about 1.
- **On contact,** each swinging actor bounces (`SaberChain::bounce`) and its swing's hit, still to come at Morrowind's hit key, is dropped. A blade that is not swinging (a stance or guard) does not stop a swing: the swing goes on and the defender's parry roll at the hit decides it, so every swing faces exactly one skill-based defence (`Jediwind::Combat::bladesStopEachOther`). Until 2026-12-07 resting blades stopped swings too, which blocked about half of the guard's swings in the test duel before any parry roll. The clash effect's sound plays on the first actor (JA `saberbounce<1-3>` if the effect names none), the clash effect plays at the contact point (below), and Verbose logging records the clash and where it happened.
- **One clash per swing.** A parried or clashed swing is not tested again until the next swing is released, so a stat parry and a geometric clash never stack.

In first person the player's weapon belongs to the first-person arms, so its line follows the camera rather than the third-person body.

Open: weapon skill no longer changes whether a blade that touches lands, only the defender's parry roll against it. Whether skill should also scale damage or swing speed is undecided.
### Clash effect

A clash plays Jedi Academy's `effects/saber/saber_clash.efx`, read once from the mounted archives and cached. A mod archive mounted with `jedi-academy-archive` overrides the retail copy, so the TFU effects pack replaces it just by being listed. If no archive has the file, a built-in effect is drawn instead: a white flare and a burst of spark streaks with generated textures.

- **Reading.** `Jediwind::Effects::parseEffectFile` reads the subset described in [formats.md](formats.md#effects-efx). Blocks and keys it does not draw are skipped and logged at Verbose level.
- **Simulation.** `EffectInstance` spawns every primitive's particles at once (after their `delay`) and moves them on the CPU each frame: velocity, gravity along the effect axis, and the alpha, size, length and colour curves. The effect axis is world up for a clash; impacts on a body point out of it, and wall sparks along the surface's normal. Jedi Academy distances, speeds and sizes are multiplied by 2.15. Spawn `origin` offsets are not applied, so everything starts at the contact point.
- **Drawing.** Each Particle is three crossed quads; each Tail is two crossed quads stretched behind its velocity. Colours are premultiplied by alpha and blended `GL_ONE, GL_ONE`, as the effects' own shader scripts ask. They use emissive vertex colour, depth test without depth writes, no culling and the transparent bin. Textures are the shader names resolved as image files (`.jpg`, `.tga`, `.png`). Shader scripts themselves are not read.
- **Lifetime.** `MWRender::EffectManager` updates each instance and removes it when its last particle dies (under half a second for the clash). The Sound primitive is played by `updateJediwindClashes`, which picks one of its sounds.
- **Cinematic layer.** Over whichever clash effect plays, every clash also draws Jediwind's own layer (`Jediwind::Effects::cinematicClashEffect`, drawn in code, no textures): a white-hot core flash (0.08 s), a flash in the two blades' mixed colour lifted toward white (0.17 s), an expanding shock glow (0.27 s), 26-38 spark streaks thrown out at 220-420 units/s that arc down under gravity and cool from white to orange (up to 0.65 s), a crackle in the blade colours just after the hit, and 8-14 embers that fall and fade from orange to red (up to 1.3 s). A brief point light at the contact (`World::spawnJediwindFlash`, `EffectManager::addJediwindFlash`) in the mixed colour lights the fighters and the ground for 0.22 s, fading fast (squared). Two swings meeting count 1.35 times as strong as a swing on a held blade: more sparks, bigger flashes, a wider light. The blade colours come from `Animation::getJediwindLitBlades`.

- **Flare** (`Jediwind::Effects::ClashFlare`, `World::spawnJediwindFlare`). As in Jedi Academy, a warm white flare fills a good part of the view where blades meet: one camera-facing additive quad with `gfx/effects/saberflare` from the user's install (a generated glow if it is missing), drawn over the fighters, for a fraction of a second. Its radius is 36 units + 0.3 × the distance to the camera, so it stays large from afar, and it is not drawn when the world hides the contact from the camera. Clashes and lock breaks get it full, parries of a lit blade at 0.8, and a saber lock burns with a small one throughout. `[Jediwind] clash flare strength` (0..2) scales it; 0 turns it off, for anyone troubled by flashing lights.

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


## Saber trails, impacts and burn marks

What a lit blade does to the air, to bodies and to the world, drawn with Jedi Academy's own images, effects and sounds from the mounted archives. A mod archive listed with `jedi-academy-archive` replaces any of them just by shipping the file. Everything here needs a lit lightsaber: a Morrowind blade swung with saber animation keeps Morrowind's swish and hit sounds.

- **Lit blades.** `JediwindSaber` (the hilt in the hand) records each blade node's core length and glow colour when it attaches, and `getLitBlades()` gives every showing blade as a world-space segment, emitter to tip, with its colour (`Jediwind::Saber::LitBlade`; `Animation::getJediwindLitBlades`). An inventory preview has none.
- **Every frame** (`Actors::updateJediwindClashes`, first thing, for every actor with lit blades, whether or not `melee weapons as sabers` is on): `MWMechanics::JediwindSaberContact` samples each blade for its trail and casts a ray from emitter to tip against world geometry, terrain and doors (not actors).
- **Trails** (`Jediwind::Effects::SaberTrail`, setting `saber trails`). A ribbon through where the blade was over the last 0.2 s, in world space under the effect manager's node, one per actor blade. Two layers: `gfx/effects/sabers/blurglow` tinted with the blade's colour at 0.75, and `blurcore` in white at 0.28. Both add light, as Jedi Academy's do, but the glow also covers up to half of what is behind it (`withCover`: the image's brightness becomes its alpha), because light alone turned white against Morrowind's bright sky. U runs from the blade now (0) to its oldest sample (1), V from emitter to tip. The images fade out within the first quarter of U, so they set how long the trail looks; a trail mod's images change it. A trail whose blade jumps more than 300 units between frames restarts. Once its blade stops being sampled (put away, actor gone), the trail runs out and is removed.
- **Saber light** (setting `saber light`). The first lit blade carries a light in its colour (radius 230), strong as the blade is extended, so sabers light the ground, the walls and both fighters.
- **Wall contact** (setting `saber wall marks`, Jedi Academy's `cg_saberEntMarks`). Where the ray hits: `effects/sparks/spark_nosnd.efx` along the surface's normal every 0.08 s, and `saberhitwall1-3` when the blade first touches and every 0.4 s while it stays in. Verbose log: `blade of X touches <object or the ground> at x y z`.
- **Burn marks** (`Jediwind::Effects::SaberMarks`, one pool in the effect manager, at most 1024 strips, the oldest giving way), made the way Jedi Academy makes them.
  - *The path.* While a blade stays in the world, each frame burns one strip from where it met the surface the frame before to where it meets it now, whatever the two points are on; the first touch only starts the path, and leaving everything ends it. Strips shorter than their half width are saved up, so a slow blade or a high frame rate does not lay them many deep. A contact further off than a blade and a quarter is a blade that was moved, and starts anew.
  - *The surface* (`SurfaceCollector`, `RenderingManager::burnJediwindSurface`). The physics ray only says that the blade is in something. The triangles drawn round the contact are then gathered with an intersection visitor (objects, paged objects and terrain answer it; actors, effects, hidden nodes and things that only add light are left out) and the blade is traced against those, because Morrowind's collision shapes often lie well off the mesh: cloth hangs 5 to 10 units before its wall, and a Hlaalu hall's wall is drawn 20 behind its shape. `reachForSurface` looks up to 24 units to either side of the shape, so further along a blade that is aslant, from behind the blade's base (which may be through the cloth already) to beyond its tip; failing that, straight through the shape's surface at the contact. With no drawn surface there either, the physics contact stands.
  - *The strip.* Jedi Academy's 1.3 units wide (2.8 of Morrowind's), and half that past both ends. Where Jedi Academy lets the ends overlap, which shows as bright beads at high resolution, a strip that goes on from another is mitred to it (both cut to the plane halfway between their directions, square to the surface). Each gathered triangle that faces it is cut to its box and kept with a 0.08 unit lift and a polygon offset, so the mark has the surface's own shape. Round a corner (normals more than about 18° apart) both sides are burned, each seen along its own normal.
  - *The look.* Two layers on the same triangles: the burn `gfx/damage/rivetmark`, blended `GL_DST_COLOR GL_SRC_COLOR` (middle grey leaves the surface as it is, so it takes the surface's light), and the glow `gfx/effects/saberDamageGlow`, additive, a random orange a strip, blending from the last one's. Both images show their middle 23% across the strip, as in Jedi Academy, run on along the whole stroke, and are given soft edges over the outer 40% of the half width. The glow stays 1.5 s and fades over the last 1; the burn stays 10 s and fades over the last 1. A vertex colour cannot fade that blend (in Jedi Academy the burn just vanishes), so 16 copies of the image, each nearer to grey, stand in one texture and a fading mark steps through them.
  - *The order.* Burn in render bin 7, glow in 8: after the solid world, before the water and the transparent bin, so blades, their glow and their trails always come over the marks. A see-through surface (a tapestry) is itself drawn in the transparent bin, sorted by its middle: marks on it are layers of their own in that bin, sorted as if at that same middle but a hair nearer (`SortAfter`), so they come right after it.
  - *Doors and activators.* A mark on one keeps that object's frame and moves with it; if the object goes, so does the mark.
- **Wounds on bodies** (setting `saber body marks`, on by default; `Jediwind::Effects::bodysurface`, `bodymarks`, `Animation::cutJediwindBody`). A cut (not a block or parry) by a lit blade burns a slash into what it met.
  - *Where.* `BodySurfaceVisitor` gathers the body as drawn, in world space: posed skinned meshes (`RigGeometry::getPosedGeometry`), rigid parts and morph sources, each triangle with the bone that moves it; blades, shields, arrows and Jediwind's own nodes are left out. A ray from 60 units outside, in toward the body's axis, finds the surface; failing that, the nearest surface within 40 units of the contact. Nothing is drawn if neither meets any.
  - *The decal* (`wrapMark`). The triangles inside a box 17 by 8 units (5 deep) round that point are clipped to it and lifted 0.25 units, so the wound follows the surface; one patch for each bone, hung under that bone, so it moves as the skin does. Parts that touch in one pose (the belly and a thigh, a knee and its boot) come apart in the next, so each part the wound crosses gets a whole, shorter slash of its own that tapers at both ends; a part with under 0.3 of the length gets none, nor does what lies hidden under another part. On a skinned mesh, `bindMark` finds the bones that move each vertex and `bendBodyMark` puts the vertices there before they are drawn, so the wound bends with the skin; taken off its bone (a limb cut off) it keeps its last shape. (Before, a flat square hung under the nearest bone, often a forearm held in front of the chest, and stood off in the air.)
  - *The look.* An image made in code (`woundTexel`): an open cut, a raised lip, burned ground, soot and cracks. The scorch is alpha blended and lit; the glow over it is additive and cools white, yellow, orange, dull red (`heatColour`), edges sooner than the middle, over 6 s on flesh, 5 s on cloth, 9 s on armour. It stays 180 s and fades over the last 10. A body keeps 16, the oldest giving way; they are not saved, and the first-person arms get none. A limb cut off takes its wounds along.
  - *What was hit* (`getJediwindCutSurface`). A person: the worn slot the part belongs to, armour or cloth, else flesh. A creature: its blood type, 1 (skeletons) as cloth and 2 (metal) as armour, else flesh.
  - *Smoke* (`GoreSystem::addSmokingWound`, with gore on). A thread of smoke and a few embers off the wound while it is hot, at most 40 smoking at once.
- **Past weapon immunity.** A lightsaber is never a "normal weapon" (`MWMechanics::isNormalWeapon`): any weapon record whose model is a saber definition (`Jediwind::Saber::isSaberModel`, `.jwsaber`) hurts creatures that resist or are immune to normal weapons (ghosts, daedra, ash creatures), as silver, magic and enchanted weapons do, with no "resists weapons" message. It goes by the model, so sabers already in saved games, Prismsabers and NPCs' sabers all count; a Morrowind blade under `melee weapons as sabers` does not.
- **Swings.** A blade swing with a lit saber plays `saberhup1-9` in place of Morrowind's swish (`CharacterController::playSwishSound`).
- **Hits on a body** (`Npc::hit`, for blade hits, after the shield block and parry rolls; `MWMechanics::jediwindBladeImpact`). A cut flashes at the surface point the wound is laid on (`burnBody`): a burst of plasma out of the body (`saberCutPlasmaEffect`: a white core, a bloom in the blade's colour, boiling puffs and jets), sparks (`saberCutSparksEffect`: long sparks and molten drops off armour, embers off cloth and flesh), a brief light and a flare (no flare for a player hit in first person), with `saberhit1-3` and two sizzles. These are Jediwind's own; `saber_cut.efx` is no longer played, as it stays in the air while the body moves on. A thrown saber's hits do the same (`jediwindThrownSaberImpact`). Verbose log: `X is burned at x y z on armour|cloth|flesh, wounded|no surface found, N from the contact`. **No blood:** a hit by a lightsaber (a weapon whose model is a `.jwsaber`) spawns none of Morrowind's blood (`scripts/omw/combat/local.lua`); every other weapon still does. A shield block plays `effects/saber/saber_block.efx` and `saberblock1-9`; a parry plays `saber_block.efx`, its sound coming from the parry itself.
- Each `.efx` is parsed once and cached (`findJediwindEffect`); a missing one is logged once and left out. Sounds are tried as `.wav` and then `.mp3`, so a sound pack that ships mp3s replaces the retail wavs.

## Saber locks (milestone 10, part 4)

Two swings that meet head-on may lock the blades together. The two fighters then struggle, and the winner breaks through and cuts the loser.

- **Starting** (`Actors::tryStartJediwindLock`, from the blade-against-blade pass). Both actors must be NPCs or the player, on the ground (moving is fine), in the saber animation with a lockable style, and facing each other within 60°. Then a 20% roll decides (`JEDIWIND_LOCK_CHANCE` overrides it for testing). A lock replaces the bounce; the clash effect and sound still play. Swings that both started high (top or a top corner) give a top lock (`T`), any other a circle lock (`S`); fighters closer than 95 units always lock high, since the circle's blades only meet from about 110. The two turn to face each other over the first 0.25 s and are held so, against the mouse too. The attack that led to the lock ends with it, and no attack starts before the break has played.
- **Poses.** `BOTH_LK_<own>_<other>_<T|S>_L_<n>` (`Jediwind::Combat::lockSequence`): `S` is a single-blade style, `ST` the staff. Same-family pairs use n = 1 and 2 for the two sides; mixed pairs each use their own n = 1. The pose is held at speed 0 and scrubbed (`Animation::setJediAcademyProgress`). How the two sides' frames go together was measured on the retail poses (`lockPoseProgress`): two single blades, and a single blade against a staff, only touch when both run through their poses in step; two staffs run opposite ways. The poses glide after the struggle (`getShownPosition`) instead of jumping 10% at every press, and stay off the first and last tenth.
- **Struggle** (`Jediwind::Combat::SaberLock`, Jediwind design values). The position runs from -1 to +1. Each second it drifts by 0.35 × the power advantage, where power is weapon skill + Strength/5 + Luck/10, times the fatigue term (`lockPower`). Each attack press (a rising edge of the player's attack; an NPC presses 2.5 to 4.5 times a second by weapon skill, `lockPressRate`) pushes it 0.1 toward the presser. Reaching ±1 wins. After 5 s the side ahead wins; a dead heat goes to the stronger side. A saberblock sound plays every 0.45 s.
- **Keeping the blades together** (`Actors::holdJediwindLockTogether`). From 0.1 s in, `crossingShift` finds the distance (body to body, up to 150 units) at which the two blades cross nearest their middles, and follows it as the poses move; both fighters slide there. What is left the wrists close: `meetingPoint` picks one point for both blades, and the pose driver turns each in the hand (at most 0.6 radians) to pass through it, after the pose is written, so they meet in the drawn frame. Blades that stay more than 6 units apart for 0.4 s (a wall or a step in the way) end the lock. The flare and sparks burn at the crossing. The duel AI does no footwork while locked.
- **Ending.** The winner plays `..._SB_1_W` and the loser `..._SB_1_L` (`lockBreakSequence`), then both return to their stances. The winner's cut is a full-strength slash at the loser's chest that cannot be blocked or parried (`JediwindCombatState::mUnblockable`). A lock ends undecided, with no break poses, if either fighter dies, is knocked down or paralysed, or is pulled more than 250 units away, flinches or is gripped (anything that takes the lock's pose away).
- While locked, the controller only counts attack presses. No Morrowind attack runs underneath: one left over used to come out after the lock with no animation, which looked like a frozen fighter.

The legacy names `BOTH_BF1LOCK`, `BOTH_BF2LOCK`, `BOTH_CWCIRCLELOCK` and `BOTH_CCWCIRCLELOCK` share frames with `BOTH_LK_S_S_T_L_2`, `_T_L_1`, `_S_L_1` and `_S_L_2`. The plain breaks (`_B_1_W`/`_L`) are not used yet, and single-against-single pairs have none.

## Special moves (milestone 10, part 5)

Jedi Academy's saber specials, on its inputs. The attacks off the ground and the staff's kicks are further down.

| Move | Sequence | Player control | AI | Fatigue |
|---|---|---|---|---|
| Lunge (fast style) | `BOTH_LUNGE2_B__T_` | sneak + forward + attack | 25% when 100-250 units from its target | 15 |
| Twirl (two sabers, staff) | `BOTH_SPINATTACK6`, `BOTH_SPINATTACK7` | sneak + forward + attack; the legs walk on under it, and it hits the same person again every 0.35 s | 8% within 150 units, scaled by weapon skill | 15 |
| Kata | `BOTH_A1_SPECIAL`, `A2_`, `A3_`, staff `BOTH_A7_SOULCAL` | attack + alternate attack, standing; or the kata key (V) | 8% | 30 |
| Back attack | fast and staff `BOTH_A2_STABBACK1`, others `BOTH_ATTACK_BACK` (crouched `BOTH_CROUCHATTACKBACK1`) | back + attack with an enemy within 200 behind | whenever an enemy is behind | 10 |
| Both sides (two sabers) | `BOTH_A6_LR` | left or right + attack with enemies on both sides within 150 | no | 10 |
| Front and back (two sabers) | `BOTH_A6_FB` | forward or back + attack with enemies ahead and behind within 150 | no | 10 |
| Pull attack | fast `BOTH_PULL_IMPALE_STAB`, medium and strong `BOTH_PULL_IMPALE_SWING` | Force pull at level 3 with attack held | no | 10 |
| Stab down | `BOTH_STABDOWN`, staff `BOTH_STABDOWN_STAFF` | forward + attack with a knocked-down enemy within 130 in front | always then | 10 |
| Roll stab | `BOTH_ROLL_STAB` | attack during a roll, 0.1 s or more into it | no | 10 |

A move asked for by name (`requestJediwindSpecial`) either plays or does nothing, never a plain attack in its place.

**Attacks off the ground** (`airAttackSequence`), with attack pressed within 0.3 s of leaving it: forward is the flip slash (medium), the leap from above (strong), `BOTH_JUMPATTACK6` (two sabers) or the butterfly (staff); sideways is the aerial, with a staff the butterfly; back, with a staff, `BOTH_JUMPATTACK7`. Any other attack in the air is an ordinary swing over the jump, and a swing goes on through a jump.

**Kicks** belong to the staff, on the alternate attack (`chooseStaffKick`): the direction held, or with none whoever is near: `BOTH_A7_KICK_RL` with enemies left and right, `BOTH_A7_KICK_BF` with enemies ahead and behind (`kickStrikes` lands each foot in its own time), and the spin kick `BOTH_A7_KICK_S` when surrounded any other way (`NearbyEnemies` counts who is on which side). The spin kick has no set strikes: from 0.55 to 1.05 s the feet hit whoever they pass (`CharacterController::sweepJediwindFoot`), each person once. With one or two sabers the alternate attack throws the saber and there are no kicks for the player; NPCs keep theirs, and with a staff they spin-kick when surrounded.

**The staff's kata** walks in at 125 units/s for its first 1.25 s, its kick (1.4 to 1.5 s) hits whoever the foot passes, and from 0.7 to 0.25 s before its end a held direction rolls out of it (`specialRollsOut`).

**The view bends the blade** (`updateJediwindViewPitch`). While the player's swing winds up, cuts or comes back, the body above the waist leans with the view, up to 0.9 radians either way, spread over the lower back, upper back and chest (40, 40 and 20%, `SceneDriver::setViewPitch`): looking down takes the swing low, looking up high, and the mouse can steer it half-way through. Turning already carries it round, as the body turns with the view. The legs stay as they are, and what the blade hits is where it is drawn.

(`Jediwind::Combat::chooseSpecialMove`, `chooseAiSpecialMove`; Jediwind design values. Jedi Academy spends Force on specials; here they cost fatigue, and an attacker without enough fatigue makes a plain attack.)

- **Starting** (`CharacterController::startJediwindSpecial`): checked when a Morrowind attack starts winding up. "Enemy" means an actor fighting the player (for the player) or one the AI is fighting. `JEDIWIND_AI_SPECIAL_ROLL` replaces the AI's roll for testing. The move plays full-body and resets the combo. The Morrowind attack that triggered it plays out underneath without a swing of its own.
- **Hits.** While the move plays, its blade hits by contact like a swing (`Actors::updateJediwindClashes` → `jediwindSpecialHit`). It can strike several actors; a kata cannot hit in its first 0.25 s (its wind-up, so a blade that starts inside an enemy does not strike at once; `specialFirstHitDelay`) and can strike the same actor again after 0.4 s, and the other moves hit each actor once. Each hit is a full-strength thrust (a slash for katas) that can still be blocked or parried. A knocked-down victim is tested as a low ball around where it stood (radius 0.9 × its half height), whichever way it fell.
- **Movement.** The lunge carries the attacker forward at 260 units/s for its first 0.45 s. (A saber lock now also holds both fighters in place.)
- Being hit, knocked down or killed ends a move early. Special-move blades do not clash with other blades yet.

## Dodges and easy acrobatics

`scripts/jediwind/controls.lua` reads the movement keys (or stick) each frame and keeps the last taps: a direction pressed from no movement or from another direction (`scripts/jediwind/comborules.lua`, unit-tested in `testcombos.cpp`). Until 2026-12-13 taps while attacking also made moves (Jediwind's direction combos); Jedi Academy's combos are the chained swings themselves.

A dodge with a saber ready: the dodge key (mouse button 4 or H, "Jediwind: saber controls") rolls; a direction tapped twice within the double-tap time while not attacking hops that way (`BOTH_HOP_F`/`B`/`L`/`R`: 330 units/s for 0.35 s, 4 fatigue, and from 0.4 s on moving or attacking cuts the landing short; `hopSequence`, `sHop*`). Both go through `requestJediwindDodge(actor, direction, kind)` → `mDodgeRequest` (hops are the direction + `sDodgeHop`), handled with the AI's roll requests in `updateJediwindRoll`. A hop is a quick step, not a roll: blades do not pass over it and it has no roll stab. An attack pressed 0.1 s or more into any roll ends it in `BOTH_ROLL_STAB`. The sneak-press roll still works.

Easy acrobatics (`setJediwindEasyAcrobatics` → `mEasyAcrobatics`) makes flips, aerials and cartwheels count the Acrobatics skill as 100 (`CharacterController::jediwindAcrobatics`), so any jump with a direction flips and a sideways one is an aerial.

Options, Scripts, Jediwind, Combat (`SettingsJediwindCombat`): double-tap dodge on or off and its time (0.3 s), easy acrobatics (on), and how long jump is held before it becomes a Force jump (0.2 s).

Staff stance. A staff idles in Jedi Academy's own `BOTH_SABERSTAFF_STANCE`, held out by its middle in one hand (2026-12-13; from 2026-12-11 it was the medium stance, two-handed at the side). With a staff in hand (`Animation::setJediwindStaffGrip`, set with each step the character controller plays) the staff is gripped at its middle in every Jedi Academy pose, the gaits, rolls and kicks included; before, only the staff's own `*7_` sequences did, so walking held it by one end.

Smoothness. The saber's aim (the blade's turn under the hand, `SceneDriver::aimWeapon`) now cross-fades with the body when one sequence follows another; before, the body blended but the blade snapped, up to 54 units at the tip in one frame when a special move or roll started (measured with `JEDIWIND_DEBUG_BLADE`, which logs the player's blade tip each frame; now at most 18, inside a fast swing). Turning on the spot with JA movement keeps the saber stance (turning counts as standing), where the stance used to drop out and back while turning.

## Omnidirectional movement

Jedi Academy has loops for forward, back and the two strafes only, and Morrowind's own movement states are four-way too (a diagonal counts as forward or back), so a diagonal used to play the forward loop while the body slid sideways. Now `CharacterController::updateJediwindMovement` reads the real travel direction (`mJediwindTravel`) and `Jediwind::Combat::locomotionHeading` (`combat/locomotion`) answers with a loop and a legs yaw:

- **Loop.** Walking and running: the forward loop within 60° of straight ahead, the back loop within 60° of straight back, the strafe loops between. Sneaking has no strafe loops: forward within 90°, else back. An 8° hysteresis keeps the loop already playing near a boundary.
- **Legs yaw.** The rest of the angle turns the legs under the torso: `SceneDriver::setBaseLegsYaw` turns the pelvis and thighs fully, the first spine bone half, and leaves the chest, arms, head and saber facing where the actor faces (`applyLegsYaw`, after both layers are solved; eased toward its target at 14/s). At most 60° (50° sneaking; `sMaxLegsYaw`). Swimming, jumps and standing have none. So a forward-right run is the run loop with the legs 45° right, and a back-left walk the back loop with the legs turned the other way; feet point along the travel.
- **Ground speed.** As before, the loop's playback rate is the actor's real speed over the loop's own stride speed, so feet do not slide whatever the direction. A walk whose loop would have to play at more than twice its pace (`sMaxWalkLoopRate`; Morrowind walks backward as fast as forward, and Jedi Academy's walk back is a slow shuffle, which played at 3.9) takes the run loop for that direction instead (the run back at 0.7).
- **Response.** The player's legs stop 0.04 s after the movement does (NPCs 0.12 s; it was 0.2 s for all, `sPlayerMovementSettleTime`), and gaits cross in `movement blend time`.

Values and the yaw split are Jediwind's own design. `JEDIWIND_DEBUG_BLADE` logs the loop, rate, speed and legs yaw, and in first person a second line, `Jediwind view`, with the blade's tip as seen from the head.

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
- **Hilt bash** (NPCs only; `BOTH_A7_HILT`, `KickKind::HiltBash`): it lands 0.55 s in on the actor in front, for 10 fatigue. It does not step in. (Crouched, forward and attack was the player's until 2026-12-13; that is the twirl now, as in Jedi Academy.) A third of the AI's kicks with a staff are this one (`chooseAiKickKind`). Its hit time was read off the retail poses with `jediwind-inspect track`.
- **Kick hits.** 0.3 s in (the retail kicks run 0.7 to 0.75 s), the foot lands on the nearest actor within 110 units in the kick's direction (60° either side). NPCs kick only those they are fighting. The hit goes through Morrowind's `onHit`: 1 + Strength/25 health and 10 + Strength/5 fatigue, with Morrowind's own knockdown check. On top of that, a kick knocks the victim down with chance 0.25 + (kicker Strength − victim Agility)/200, +0.15 in the air, clamped to 5–75% (`kickEffect`). Kicks cannot be blocked or parried. They cost 8 fatigue (10 in the air). A knocked-down victim then draws the stab down.
- God mode protects from knockdowns (as it does from falls), so the test harness's player is never knocked down.

### Jedi Academy knockdowns

When a saber wielder is knocked down (by a kick or by Morrowind's own knockdown check), Jedi Academy's fall and get-up play instead of Morrowind's knockdown (`CharacterController::updateJediwindKnockdown`):

- **Which fall.** A blow from the front falls backward and ends face up (`BOTH_KNOCKDOWN2`, `BOTH_KNOCKDOWN4`, alternating). A blow from behind falls forward, face down (`3`, `5`). The retail poses decided this: the retail test `knockdownsEndLyingAndGetUpsStanding` checks which way each chest faces at the end. A kick records which side it came from (`JediwindCombatState::mKnockedFromBehind`); other knockdowns count as from the front.
- **The player's way up** (`choosePlayerGetUp`, as in Jedi Academy). The player lies for up to 4 s (`sPlayerKnockdownLieTime`) and then gets up slowly, unless they choose sooner. Jump held springs to the feet (`BOTH_FORCE_GETUP_B1` to `B6`, `F1`, `F2`), and the player can move or attack again at 65% of it. Forward or back held kicks up (`BOTH_GETUP_BROLL_F`/`B` and so on): the feet knock down whoever they meet. Both need the Force jump, level 1. Left or right held is a plain roll, for anyone. The better the Force jump, the sooner it can begin: 0, 0.1, 0.2 or 0.4 s before the fall ends. Morrowind drops all input while an actor is down, so `actors.cpp` passes on the keys held (`JediwindCombatState::mDownRight` and so on) and `controls.lua` whether jump is (`setJediwindHoldsJump`).
- **Timing.** An NPC falls, lies still for 0.6 s (`sKnockdownLieTime`), then plays the get-up with the same number (`BOTH_GETUPn`). The knockdown ends when the get-up does, not when Morrowind's `knockdown` animation ends; that animation is stopped then. The actor does not slide while down. A special move, swing, jump or kick in progress is dropped.
- Lying actors still draw the stab down. Their body is tested as a low ball where they stand (see Special moves).
- Knockouts (fatigue below zero) and actors without a saber stay native.

## Rolls, aerials and wall moves (milestone 11, part 3)

All of these apply to saber wielders only. The numbers are in `components/jediwind/combat/acrobatics.hpp`.

- **Rolls.** Sneak + a direction + jump rolls instead of jumping (`BOTH_ROLL_F`/`B`/`L`/`R`). From Acrobatics 75 (`sAerialSkill`), a sideways roll is a cartwheel (`BOTH_CARTWHEEL_LEFT`/`RIGHT`). A roll moves the actor 300 units/s for 0.7 s (it was 220, slower than running) and costs 8 fatigue. Once that travel is over, holding a direction ends the roll's get-up early and goes straight into the run. While rolling, the blade pass tests the body as a low ball at the actor's feet, so high swings pass over it.
- **Aerials.** A sideways jump from Acrobatics 75 becomes an aerial (`BOTH_ARIAL_LEFT`/`RIGHT`) instead of a flip.
- **Roll get-ups.** `BOTH_GETUP_BROLL_*` when face up, `BOTH_GETUP_FROLL_*` when face down, moving 150 units/s for 0.8 s: the player's by the direction held (see knockdowns), NPCs' back with a 30% chance. NPCs who use the Force kick on the way, and spring up otherwise.
- **Butterflies.** With a staff, an attack begun in the air during a sideways jump is a butterfly (`BOTH_BUTTERFLY_LEFT`/`RIGHT`) in place of the staff jump attack.
- **Wall moves.** A second jump press in the air looks for a wall within 60 units (`sWallReach`) with three rays from chest height (left, right, ahead; world and doors only), `CharacterController::startJediwindWallMove`. A wall ahead gives a flip back off it (`BOTH_WALL_FLIP_BACK1`). Otherwise, moving forward with a wall to the side gives a wall run (`BOTH_WALL_RUN_LEFT`/`RIGHT`). Each costs 10 fatigue.
- **Who can.** With a saber drawn or with nothing drawn (`jediwindHandsFree`; not with another weapon, fists or a spell up). The levels of Force jump below are `jediwindJumpLevel`: all open in Duel Mode and with easy acrobatics (the default); otherwise by Mysticism.
- **A held jump.** Holding jump 0.2 s asks for a Force jump (`controls.lua`). A press that went into a wall move or springing up is spent until it is let go (`mJediwindJumpSpent`), so no Force jump cuts in on the flip that follows; and jump pressed again while a Force jump still rises takes hold of a wall there.
- **Wall moves from the ground** (`startJediwindGroundLeap`, `startJediwindWallRun`, `chooseGroundWallMove`; the player's, on the jump press). Forward and toward a wall beside the player runs along it. Running forward at a wall with the Force jump at level 3 runs straight up it (`BOTH_FORCEWALLRUNFLIP_START`, 550 units/s for up to 1.35 s). Jump pressed again (0.25 s or more into it), letting go of forward, a ceiling or the time running out flips back off (`_END`); reaching the top goes over it (`_ALT`). At level 2 it is the flip back off the wall. Jump pressed too early still does either run if jump and the keys are held and the wall comes into reach within 0.6 s (`startJediwindLateWallRun`; Jedi Academy has no such leeway). Left or right toward a wall beside the player, at level 2, flips off it sideways (`BOTH_WALL_FLIP_LEFT`/`RIGHT`).
- **Wall grab** (Force jump level 3, 10 Force). Jump pressed again in the air, 0.25 s or more after leaving the ground, with a direction held toward a wall within 60 units takes hold of it (`BOTH_FORCEWALLREBOUND_*`, all four ways): the body turns square to the wall, hangs for 0.5 s and springs off the other way, the keys not steering for the next 0.5 s. Forward and a side together stays the run along the wall. It can be done again off the next wall, up to 480 units above where the player last stood.
- **Force long jump** (Force jump level 3, 20 Force). Forward + jump within 0.5 s of calling on Force speed: `BOTH_FORCELONGLEAP_START`, 850 units/s ahead and level for up to 2.5 s, the heading fixed. Attack strikes out of it (`_ATTACK`) and ends it, a steep wall met head on is grabbed, anything else in the way or ground coming up ends it, and it lands in a slide (`_LAND`).
- **Falls.** After any of these, or a Force jump, only a drop below where the player last stood counts for fall damage (`mJediwindSafeFall`).
- **How a wall move flies.** For its length the actor is put in flight (`JediwindCombatState::mAcrobaticFlight`, which `World::isFlying` honours), so gravity is off and the movement is set directly (`wallMoveVelocity`): a run goes 300 units/s forward, rising 90 then sinking 70 after 0.6 s, for up to 1.6 s; the flip back goes 160 back and 260 up for 0.45 s. A run ends when the wall runs out. A jump press 0.2 s or more into a run leaps off the wall (`BOTH_WALL_RUN_LEFT_FLIP`/`RIGHT_FLIP`, 220 sideways, 120 forward, 220 up, for 0.35 s). Afterwards the actor falls normally and lands with the JA landing.
- The controller drops its jump state for a frame when flight ends. The air hold keeps going until the actor is really on the ground, so a wall move doesn't play a landing in mid-air.
- NPCs don't roll, run on walls or use aerials yet.

## Skills in saber combat (roadmap milestone 11, RPG integration, part 1)

(The acrobatics sections above say "milestone 11" for historical reasons; in the roadmap table they belong to milestone 12.) The rules are in `components/jediwind/combat/skills.hpp`.

- **Swing speed.** Every non-looping saber step (start, swing, transition, return, bounce) plays at `swingSpeed(weapon speed, weapon skill, fatigue term)` (`CharacterController::getJediwindSwingSpeed`); stances loop at their own pace. A lightsaber (Morrowind speed 1.5, `sReferenceWeaponSpeed`) at skill 50 with full fatigue plays at 1, so Jedi Academy timing is kept. Skill moves it from 0.9 (skill 0) to 1.15 (100; fortified skill counts as 100). Other weapons count relative to the saber, as the square root of the speed ratio clamped to 0.8–1.15: a speed-1 longsword swings at 0.82, a dagger (2.5) at 1.15. Morrowind's fatigue term slows an exhausted fighter by up to 8% (it was 16%, which made a tired duel feel like wading). The result stays within 0.7–1.4. This applies to NPCs as to the player. Special moves, kicks, acrobatics and locks keep their own timing.
- **Training.** The player's moves train Morrowind skills through `skillUsageSucceeded`, with Morrowind's own gain for the use times a Jediwind factor (`trainingFactor`): flips (factor 1), aerials (1.5), rolls (0.5) and wall moves (2) train Acrobatics as a jump does; a kick that lands trains Hand-to-hand as a hit does (1). Blade hits and parries already trained the weapon's skill (milestone 10). NPCs don't train, as in Morrowind.
- Already in place from earlier parts: parries use the defender's weapon skill, Agility, Luck and fatigue; lock strength uses weapon skill, Strength, Luck and fatigue; special moves, kicks, rolls and wall moves cost fatigue and need enough of it; flips, aerials and cartwheels need Acrobatics 50/75.
- Not yet: saber styles learned by skill, and skill-scaled damage (Morrowind damage stays as it is). The Force pool came with milestone 13 (next section).

## The Force pool and Force powers (roadmap milestones 11 and 13)

The numbers are Jediwind's own design, in `components/jediwind/combat/force.hpp`; the Jedi Academy gesture and sound names come from the user's retail files (retail test `forcePowerSequencesExist` checks every one). Part 1 (push, pull, jump, heal, the pool and the bar) was seen in world; part 2 adds the rest.

- **The pool (milestone 11).** Every actor has Force: at most 50 + Willpower/2 + Mysticism/2 (100 for an average character), refilled at 5 + Willpower/10 a second, after a 1 s pause once a power is used (`CharacterController::updateJediwindCombatSteps`). Resting or waiting refills it at the same rate for the real time the hours stand for, so an hour always fills it (`Actors::restoreDynamicStats`, `forceRestoredByRest`). It lives in `JediwindCombatState` (`mForce`, `mForceMax`). The save doesn't hold it: the player's Lua script keeps it (`onSave`/`onLoad`), and everyone else starts full. With the skills of part 1 (swing speed, training) and the fatigue every Jediwind move already costs (rolls, wall moves, kicks, special moves, Morrowind's own swing cost), this completes milestone 11.
- **Levels.** Each power has a level from Mysticism (`forcePowerLevel`). The basic powers (push, pull, jump, heal, speed, sense, saber throw) are level 1 from the start, 2 from Mysticism 40 and 3 from 75. The others (mind trick, protect, absorb, grip, lightning, drain, rage) are unknown below Mysticism 25, then level 1, 2 from 50 and 3 from 75, unless a Force trainer taught them (see [Force training](#force-training)): then they are level 1 at least. Using an unknown power plays `noforce` for the player.
- **Using a power.** The saber throw needs a drawn saber. The other powers also work with nothing drawn (NPC bodies only): the gesture then plays over Morrowind's animation and `stopJediAcademy` hands back at its end (`mJediwindForceNoSaber`). A power waits for the actor to be free: no swing, special move, roll, wall move, lock, knockdown, hit, jump, grip or push resist, and with no saber nothing drawn at all. Speed and sense have no gesture and only need the actor to be up. Gestures made on the move use the arms only. Each use costs Force (`forcePowerCost`), trains Mysticism (`Spellcast_Success`, factor 1) and plays the power's Jedi Academy sound. Going down (knockdown, knockout, death) ends a power in progress.
- **Aimed powers** take actors within reach and 40° either side of the caster's facing, in sight (`jediwindForceVictims`), nearest first. Push, pull and lightning take only the nearest at level 1 and everyone from level 2; mind trick takes everyone at level 3; grip and drain always hold one (`forcePowerTakesAll`).
  - **Push and pull** (20 Force; reach 300 + 3 × Mysticism) play `BOTH_FORCEPUSH`/`BOTH_FORCEPULL` and act 0.25 s in. Each victim loses 10 fatigue through Morrowind's `onHit` (so it counts as an attack), slides 350 units/s for up to 0.35 s (a pull stops 90 units from the caster; `JediwindCombatState::mShove*`), and is knocked down with chance 0.5 + (caster Mysticism − victim Willpower)/100, kept to 10–90%; otherwise staggered. A victim already down slides but is not knocked down again. A push falls away from the caster and a pull towards them (`mKnockedFromBehind`). A victim with a saber drawn, up and unstaggered, who knows the same power at the caster's level or better holds against it: no fatigue, slide or knockdown, and it plays `BOTH_RESISTPUSH` (`mResistPush`, `updateJediwindForceVictim`).
  - **Mind trick** (25) plays `BOTH_MINDTRICK1` and, with chance 0.6 + (caster Mysticism − victim Willpower)/100 (20–95%), calms the victim for 5 + 5 × level s: Morrowind's Calm Humanoid (Calm Creature for creatures), magnitude 30 + 30 × level, which lowers Fight and stops combat. It never works on the player.
- **Held powers** (grip, lightning, drain) play their Jedi Academy start, then the hold loop while held, then the release (`updateJediwindChannel`). They cost Force to start and each second (grip 10 + 8/s, lightning 10 + 12/s, drain 5 + 5/s) and last at most grip 1 + level s, lightning and drain 1 + level/2 s; they end sooner when the Force runs out, the victim dies or leaves reach, or the power's key is pressed again.
  - **Grip** holds the nearest victim within half the push reach: it cannot move or attack and plays `BOTH_CHOKE1` (`mGripTime`, topped up by the gripper each frame). Level 1 only holds; levels 2 and 3 take 8 and 16 health a second.
  - **Lightning** (`BOTH_FORCELIGHTNING_*`, two-handed `BOTH_FORCE_2HANDEDLIGHTNING_*` at level 3 with a 60° cone) sweeps everyone in reach (60% of the push reach) each frame for 6 + 6 × level health a second, less the victim's Resist Shock (more with Weakness to Shock). Every 0.6 s each victim staggers and a `lightninghit` sound plays. Bolts leave the caster's left hand (both hands at level 3), taken each frame from the skeleton (`Bip01 L Hand`, `Bip01 R Hand`), for each victim every 0.05 s; with nobody in reach, two bolts a time crackle into the cone ahead and stop at walls and the ground (`spawnJediwindLightningBolts`). Each bolt is a new jagged path (`makeLightningBolt`, midpoint displacement: 32 segments, sideways jitter starting at 14% of its length and halving at each step, 1 + level thinner, dimmer forks from its middle half), drawn as crossed glowing ribbons, a white-blue core in a wide violet-blue glow, added to the scene (`LightningBolt`), that last 0.09 s. A built-in blue spark burst marks each strike (`builtinLightningEffect`), and the flash of Jedi Academy's own `lightning.efx` lights the hand (its `Electricity` primitive is not drawn; the bolts stand in for it).
  - **Drain** (`BOTH_FORCE_DRAIN_*`) moves 4 + 4 × level health a second from the nearest victim within half the push reach to the caster, with the `drained` sound and red bolts from the victim to the hand (see [Force looks](#force-looks)).
  - Grip, drain and the first lightning touch provoke the victim (a little fatigue through `onHit`). God mode protects the player.
- **Timed effects** are Morrowind active effects with the source id `jediwind_force_<power>` (shown with the other magic effects, kept in the save, renewed by using the power again; `addJediwindForceEffect`):
  - speed: Fortify Speed 30 + 30 × level for 6 + 2 × level s;
  - sense: Night Eye 20 + 20 × level and Detect Animal 100 + 100 × level for 20 + 10 × level s;
  - protect (`BOTH_FORCE_PROTECT_FAST`): Shield 10 + 10 × level and Resist Shock 20 × level for 10 + 5 × level s;
  - absorb (`BOTH_FORCE_ABSORB`): Spell Absorption 15 × level for 10 + 5 × level s; hostile Force powers (push, pull, mind trick, grip, lightning, drain) of the absorber's level or lower are taken in instead, giving the absorber half their cost in Force (`absorbhit` sound);
  - rage (`BOTH_FORCE_RAGE`): Fortify Strength 10 + 10 × level, Fortify Speed 10 × level and Fortify Attack 10 × level for 8 + 4 × level s.
  These effects' Morrowind visuals and sounds are not played: `spelleffects.cpp` leaves them out for source ids starting with `jediwind_force_`.
- **Jump** plays `BOTH_FORCEJUMP<dir>1` and flies the jumper (`mAcrobaticFlight`) for 0.35 s at 450 + 2 × Mysticism units/s up and 250 the way it jumped, then lets it fall with the `BOTH_FORCEINAIR<dir>1` hold and `BOTH_FORCELAND<dir>1` landing. A wall move can follow, as from any jump.
- **Heal** plays `BOTH_FORCEHEAL_QUICK` and restores 10 + 0.4 × Mysticism health 0.3 s in.
- **Saber throw** (20) plays `BOTH_SABERTHROW1START` (held on its last frame); 0.45 s in the saber leaves the hand: `NpcAnimation::setJediwindThrownSaber` hides the weapon in the hand and draws a copy of it (blades lit) in the world, spinning flat. It flies 1000 units/s from the hand towards an NPC's combat target (the player, and an NPC without one, at the nearest actor in the cone within range, else straight ahead) for 400 + 200 × level units or to the first wall, then back to the thrower's chest, where it is caught (`BOTH_SABERTHROW1STOP`), at the latest after 4 s. It hits each actor it passes through once a way, for the saber's best Morrowind damage × (0.5 + 0.25 × level) and 5 fatigue through `onHit`. It keeps flying back if the thrower is knocked down, and vanishes if the thrower dies.
- **NPCs: who** (`aiUsesForce`). In a fight, anyone on a side (the people of encounters) or carrying a lit saber; others by Mysticism: 5 or more with a melee weapon as a saber drawn, 25 or more with anything else (fists, a spell, a bow, a blaster: they free their hands for the gesture). Creatures never do. `[Jediwind] npc force powers` (1, from 0 to 2) scales how often, 0 being never.
- **NPCs: with what.** The levels they know, at their own side's costs. People with no side lean by Morrowind's settings (`npcForceLeaning`): Fight 80 or more to the dark, Alarm 50 or more to the light, the rest to neither; nobody uses the other side's advanced powers. NPCs do not use sense, and heal only in a fight.
- **NPCs: when** (`considerJediwindForce`, `aiForceOptions`, `chooseAiForcePower`). Once a second when free to move, and at once when their target starts a power on them. Each fitting power has a chance, scaled by Mysticism (× 0.5 to 1.5); all together never pass 0.8. Absorb against a target who uses the Force (likeliest mid-power); heal and drain when hurt; protect when hurt or shot at; rage more when hurt; speed to close in. Aimed powers need the target ahead and in sight: push close in (more against a swing or a crowd), pull further out (more against archers and casters), grip, lightning (more against a crowd), mind trick (never on the player or a saber fighter) and the saber throw from 250 units. Someone on the ground is neither pushed nor gripped, and no power is spent on a target whose absorb would take it. While a power is in progress the NPC does not start an attack.
- **NPCs: on whom.** Their powers and thrown sabers take only those they are fighting (`jediwindForceMayTake`), their own target first. The player's still take whoever is in the way.
- **Sight** for every aimed power is chest to chest or head to head, so a low rock no longer blocks it.
- **Breaking a grip.** A gripped player throws the grip off with Force push (a message says so the first time), a gripped NPC tries every 0.6 s by Mysticism (`aiGripBreakChance`). It costs the push, and works always with a push of the grip's level or more, half the time one level below, a quarter two below (`gripBreakChance`). The gripper staggers.
- **Tests.** `JEDIWIND_AI_FORCE_ROLL` replaces the roll; `JEDIWIND_AI_FORCE_POWER=<name>` makes NPCs use that power each time it is one they might choose.
- **Lua.** `types.Actor.getJediwindForce(actor)` returns current and most Force; `getJediwindForcePowerLevel(actor, name)` a power's level; `setJediwindForce(self, value)` and `useJediwindForcePower(self, name)` act on the script's own actor (queued with `addAction`; the controller takes the request on its next update; a held power's name again lets go). `scripts/jediwind/force.lua` (a built-in player script) registers a trigger for every power plus "use selected", "next" and "previous", rebindable under Controls ("Jediwind: Force powers"). Defaults: Z push, X pull, C jump, V heal, G use the selected power, N and B select the next and previous known power (bound once per version of the defaults, so a cleared binding stays cleared). It draws the Force bar above the health, magicka and fatigue bars and the selected power and its level beside it, and keeps the selection in the save.
- <a id="force-looks"></a>**Force looks** (`CharacterController::updateJediwindForceLooks`, each frame, for every actor near enough to be animated). Effects and images are the user's own Jedi Academy's, read at run time; a missing one is left out.
  - **Protect, absorb, rage**: a shell over the body, green, blue or red (`ForceShell`, `components/jediwind/effects/forceshell.*`). It is a cull callback that draws the body once more with the shader `jediwind_forceshell`: swelled along its normals, reflecting `gfx/mp/forceshell` as it drifts, brighter at the rim, added to the picture. So it follows every pose, armour and weapon; a lit blade stays out of it (`NotInForceShell`). Close to the eye, on one's own hands in first person, it is thinner and dimmer. It fades in over a quarter of a second and out over half. Rage also gives off `rage2.efx` from the hands, feet, head and chest in turn (not in first person).
  - **Speed**: a moving runner leaves a still, see-through copy of the body (`copyPosedBody`, `Afterimage`) every 0.07 s, which fades in 0.4 s. Not in first person.
  - **Sense**: living things near the player get the shell with `gfx/mp/sightshell`: red if they fight the player, green if they follow, blue otherwise; through walls from level 2. The colours' meaning is Jediwind's choice.
  - **Heal**: a soft blue mist off the healer for 1.6 s (`forceHealMistEffect`). Jediwind's own, not Jedi Academy's.
  - **Push, pull**: `pushblur.efx` from the left palm outwards for 0.35 s (brightened, and drawn with `gfx/effects/snowpuff2`, as effects packs may black out its own `force_push` image); **grip** the same at the palm for as long as it holds. **Mind trick**: `force_touch.efx` at the hand and `confusion.efx` over the victim's head every 0.4 s. **Drain**: red bolts every 0.05 s, `drainhit.efx` on the victim, `drain_hand.efx` at the hand.
- Not done: Jedi Academy's team powers (team heal, team Force), lifting a gripped victim at level 3, and blocking a thrown saber with a saber.

## Jediwind's HUD

`[Jediwind] jediwind hud` (on by default, read at start) replaces Morrowind's HUD layout with one drawn mostly by Lua, after mockups the user supplied (emblems redrawn as Jediwind's own: no Star Wars marks).

- **The engine** (`MWGui::HUD::layoutJediwind`, run after every `updatePositions` and on a change of window size) hides its health, magicka and fatigue bars and its weapon and spell boxes, moves the minimap (and the effect icons and cell name beside it) to the top right, the enemy health bar under the hotbar, the weapon or spell name and the sneak icon above the bottom right boxes. Message boxes stand 84 units up instead of 48 (`MessageBox`), above the level bar. Lua reads the setting as `core.jediwindHud`.
- **The art** is drawn by the theme code as MyGUI loads it, whether or not the interface theme is on: `textures/jediwind/hud_frame_<light|dark>.dds` (a 48 px atlas sliced 16/16/16 into nine pieces: a terminal's readout box, one thin line with cut corners round a dark, see-through screen, and a brighter bracket inside each corner that pulses; blue for the light side, red for the dark), `emblem_<light|dark>.dds` (128 px: a sun with rays and swept wings; an angular sigil of a long diamond, a hooked bar and two horns), `glyph_<power>.dds` (64 px symbols for the fourteen powers), `hud_bar.dds` (8 x 16: a meter segment six pixels wide with scan lines and a gap of two, tiled along a meter so the fill reads as segments) and `scanlines_hud.dds` (8 x 128, tiled over each panel: every third row darkened and a faint band of light that rolls down). No such files exist: the image manager's placeholder goes through `OSGTexture`'s filter, which draws the art at `hudTextureSize`.
- **The scripts.** `hudframe.lua` holds the two palettes, nine-slice frames (each with the scan lines over its screen), segmented meters, lamp rows and shared textures. `hud.lua` draws the compass (headings 90 degrees either side of the camera's yaw), the frame around the minimap (hollow, so the engine's map shows through), the stat panel (values from `types.Actor.stats.dynamic`, the Force from `getJediwindForce`, the selected power from `I.JediwindForce`; a lamp blinks twice a second by `core.getRealTime`, and the health row flashes in the warning colour under a quarter), the level bar (`I.JediwindExperience`, or Morrowind's level progress with experience off; a ruler under the meter and a light that walks along six lamps) and the three boxes (saber style from `getJediwindSaberStyle`, the right-hand weapon's icon and condition, the selected spell's large effect icon or the enchanted item's icon; the box in use carries a lit lamp). Each part is rebuilt only when what it shows changes (the stat panel and level bar also on each half-second step). `hotbar.lua` draws the emblem badge and the slots at the top centre (bottom centre with the HUD off). `force.lua` no longer draws its own bar with the HUD on. All of it hides with the HUD (`I.UI.isHudVisible`).
- **Side.** `SettingsJediwindHud.side` (Jediwind page): light or dark, switched live. Light/dark alignment, when it comes, can set it.

## Experience

`scripts/jediwind/experience.lua` gives experience points (XP) on top of Morrowind's levels, in the manner of a party RPG; the Jediwind settings page turns it off.

- **Levels.** Level L to L + 1 takes 1000 × L XP. The script writes Morrowind's level progress from the XP every frame (the share of the level done, scaled to `iLevelupTotal`, full once the next level's XP is reached), so the level-up still comes on the next rest, with Morrowind's attribute choice weighted by the skills raised. A skill increase's own level progress is cancelled (`I.SkillProgression` handler sets `levelUpProgress` to nil); its attribute and specialization counts stay.
- **Sources.** A kill: (10 + 10 × victim level) × (1 + 0.15 × (victim level − player level)), the factor kept within 0.2..2. A new journal stage: 30 + 20 × player level; a finished quest: 150 + 100 × player level (`onQuestUpdate`; each stage and finish paid once, remembered in the save). A major or minor skill increase: 50 × player level; any other: 10 × player level (none from jail).
- **Kills.** A landed hit (`Npc::onHit`, `Creature::onHit`) by the player or anyone siding with the player marks the victim (`JediwindCombatState::mHurtByPlayerSide`, `MWMechanics::noteJediwindHurt`); so does a death from a damage spell they cast (`Actors::adjustMagicEffects`). When a marked actor dies, `Actors::notifyDied` sends the player a `JediwindKill` event with the victim (`LuaManager::jediwindActorKilled`).
- **Save.** The XP and the paid quest stages are kept by the script. An older save starts from its level and progress.

## Alignment

`scripts/jediwind/alignment.lua` keeps light side and dark side points, which only grow; the alignment rating is light less dark, and the alignment is Light Side at +75 or more, Dark Side at -75 or less, Neutral between.

- **Dark side.** The engine reports every crime the player commits, seen or not (`MechanicsManager::commitCrime` calls `LuaManager::jediwindCrime`, event `JediwindCrime` with the crime's type, its value and the victim): murder 10, assault 2, pickpocketing 2, theft 1 plus 1 per 200 gold of the goods (at most 5), picking an owned lock 1. Each dark power the player uses (grip, lightning, drain, rage) gives 1 (`CharacterController` sends `JediwindForceUsed` when a power's Force is spent). Finishing a Morag Tong or Thieves Guild quest gives 5.
- **Light side.** Slaying a daedra or an undead creature gives 1 (`JediwindKill`, as for experience). A bounty that goes down (paid, or served in jail) gives 1 per 100 gold. Finishing a Temple or Imperial Cult quest gives 5. Factions are told by the quest id's prefix (`sLightQuests`, `sDarkQuests`).
- **Display.** The script sends the points to the engine (`ui._setJediwindAlignment`, `WindowManager::setJediwindAlignment`). The Stats window has two tabs, Character and Alignment (`StatsWindow::showAlignmentTab`). The Alignment page, after the user's template, is laid out like a party RPG's alignment screen (placed by `StatsWindow::layoutAlignmentPage` for the window's size): on the left the player's portrait with an upright, bowed meter at its edge, "Light" and the light emblem at the top, "Dark" and the dark emblem at the bottom, running from the light side's blue through violet to the dark side's red, with an arrowhead at the rating (range ±150) and a dim twin of the meter on the far edge; the player is rendered as the inventory shows them (an `InventoryPreview` of its own, made while the tab is open) before a glow that rises from the floor in the meter's colour at the rating, the leaned-to emblem lit. On the right, one above the other: the alignment, the points and the rating; and a description of how alignment works.
- Messages ("+10 Dark Side (murder)") can be turned off on the Jediwind settings page. The points are kept in the save; other scripts read and add them through `I.JediwindAlignment`.
- **The Force.** The engine keeps the player's rating (`JediwindCombatState::mAlignment`, set with the points). Heal, protect, absorb and mind trick are light side powers; grip, lightning, drain and rage dark side ones; the rest neutral (`components/jediwind/combat/alignment.cpp`). A side's powers cost up to a quarter less for those leaning to it and up to a quarter more for those leaning away, full at a rating of ±150 (`alignedForceCost`, start and per-second costs); level 3 of a side's power needs that side, others stop at level 2 (`alignedForcePowerLevel`). `JediwindCombatState::forceCost`, `forceChannelCost` and `forcePowerLevel` apply these for the player (others pay as listed); the Force Powers tab shows the player's costs and levels.
- **The look.** The HUD's Side setting (Jediwind settings page) defaults to Follow alignment: the windows and HUD take the dark side's look at -75 or less, the light side's otherwise (`hudframe.side`; `alignment.lua` keeps the windows in step). Light side and Dark side still fix the look.
- **The body.** The dark side marks the player's body from a rating of -50, fully at -150 (`darkSideCorruption`), and what the mark looks like follows the deeds that earned the dark side points (`Jediwind::Effects::corruptionLook`, `components/jediwind/effects/corruption`). `alignment.lua` keeps the points by kind and sends them (`ui._setJediwindDeeds`): **blood** (murder, assault, Morag Tong quests) gives a cold pallor webbed with dark veins, bruised red sockets and red eyes; **power** (the dark powers, and points without a kind, such as those of saves from before) gives bone-pale skin split by deep cracks and burning yellow eyes ringed with orange; **guile** (theft, pickpocketing, picked locks, Thieves Guild quests) gives a grey, shadowed, faintly veined face with violet eyes. The paths blend by the square of their share of the points. Every murder is an innocent killed; with more than 666 (`sFiendKills`) the body is a **fiend's** whatever the rating: crimson scales, dead white eyes and runes that glow and pulse. `NpcAnimation` gives the player's own parts (head, hair, bare body parts; not what is worn or carried) shared `jediwindCorruption` and `jediwindCorruptionPath` uniforms and a per-part `jediwindCorruptionStyle`, and sets them each frame. The object shader (`objects.frag`) draws it all from the texture coordinates: pallor from the texel's brightness, veins, cracks and scales from scattered cells' borders, spreading in patches from the eyes outward as the amount grows; runes as strokes between the points of a three by three lattice, one sign to a square of the texture. A Khajiit's fur (race id containing "khajiit") greys in uneven patches with mangy spots instead of cracking. On faces of races other than the beasts the eyes are redrawn: `NpcAnimation` finds each eye's opening from the head mesh (heads blink by a morph target that moves only the upper lids; the opening is ringed by those vertices, the lower lid vertices they close onto and the corners between: `EyeFinder`), then reads the face texture's texels around it (S3TC blocks decoded by `decodeS3tcColors`) and tells the eyeball from the lids texel by texel (`analyseEye`): the skin's colour is the median around the opening; a texel is eye if it is much darker than the skin, greyer, far more saturated or of another hue; of the patches of such texels that hang together, the one weighing most near the opening's middle is the eye. Vanilla eyes are only some 14 by 4 texels, too few to trace an edge, so the lids are a lens fitted to that patch's area, spread and tilt: two parabolas that meet at the corners, between a fifth and a half as high as wide. The two eyes of a face are averaged as mirror images, which steadies faces where one side reads badly. The shader gets the two parabolas and the iris (`jediwindEye[8]`) and draws white, iris, pupil and the upper lid's shadow only between the lids; the iris glows. The iris is kept round on the face, not on the texture: `EyeFinder` measures how much further the surface runs per unit of v than of u in the triangles about the eyes. A face whose texture gives no lens gets one in the opening's box; a head without such a blink gets no eye change. The patterns are sized on the body, not on the texture: each part's mesh area against its texture area gives its scale (`UvScaleFinder`, in `jediwindCorruptionStyle`), so cracks, scales and runes are about as large on a hand as on a face. The inventory and Alignment previews show it too.

## Interface theme

`[Jediwind] interface theme` (on by default; read at start) makes the interface a terminal's display, after reference pictures of in-universe screens the user supplied (the style only: line art on a dark screen, filled blocks, rulers and ticks, scan lines; no design, glyph or mark is copied). It comes in two sides (`[Jediwind] interface side`): the light side's blue lines and blocks with white highlights and red warning markers, or the dark side's red lines with amber markers; corners are cut at 45 degrees on both. Everything is drawn in code (`components/jediwind/ui/theme.{hpp,cpp}`); no image file is added and nothing comes from another game's or a film's art.

- **Textures.** As MyGUI loads an interface texture, `OSGTexture`'s image filter asks `classifyThemeTexture` what the path is and `drawThemeTexture` draws the theme's version **at the original's size**, so every skin that addresses the texture in pixels still lines up. Themed: thin and thick window borders and their corners (a crisp line one or two pixels wide; thick borders carry ruler ticks; corners are cut, with the accent on the cut), the title block behind window captions (a filled block with scan lines, bright ends), button frames, raised and pressed list buttons (flat blocks with scan lines), the bar texture that health, magicka, fatigue and progress bars tint (flat, with scan lines), scroll arrows (chevrons) and thumbs, the crosshair (four ticks and a dot), the main menu buttons (chamfered plates that light up and gain end caps under the mouse), the main menu background and every loading screen (a display: a faint grid, long horizontal and vertical lines in bundles, filled blocks, brackets, two crossing diagonals with a target mark, a sweep scope with rings, ticks and returns, warning chevrons, made-up readouts whose glyphs are a few seeded strokes on a 3 x 4 grid and belong to no alphabet, a strip of boxed meters, lamps and columns along the bottom, and a cut-cornered frame; each loading screen is laid out by a seed from its file name; the main menu adds the JEDIWIND wordmark in angular strokes). Left alone: the journal, books and scrolls (still paper), icons, the compass and map, the cursor.
- **Sides.** `theme.cpp` keeps a palette per side (panel, block, lit block, line, accent, selected, ice, alert); `setThemeSide` picks one. The engine sets it from `[Jediwind] interface side` before the first texture loads. `ui.setJediwindSide('light'|'dark')` (Lua) calls `WindowManager::setJediwindSide`, which stores the setting, switches the palette and has `OSGTexture::refilterAll` run the image filter again on every loaded texture that `dependsOnSide` (frames, buttons, scroll parts, crosshair, menu plates, the windows' emblems) and swap in the new image, so open windows change at once. Backdrops keep the side they were drawn in until the next start. `hud.lua` follows its "Side" setting (Jediwind settings page) by calling `ui.setJediwindSide`, with or without the Jediwind HUD.
- **Motion.** The display moves. `WindowManager::update` steps the theme's clock fifteen times a second (`setThemeTime`, real time, so it runs while the game is paused) and has `OSGTexture::refilterAll` redraw what `dependsOnTime`, all small textures: the thick borders' sides (a light runs along the line, once per tile), the title block's middle (one bright line rolls down it), the scan lines (`textures/jediwind/scanlines_window.dds` and `scanlines_hud.dds`: the band of light rolls down the 128 px tile and the whole flickers a step at a time) and the HUD frames (the corner brackets pulse). `refilterAll` puts each new image in a new `osg::Texture2D` and swaps it in, as `OSGTexture::unlock` does, because the draw thread may still be using the old one. Windows get the scan lines from a `JW_Scanlines` child (a tiled `AutoSizedResourceSkin`) between the background and the client area of `MW_Window`, `MW_Window_NoCaption` and `MW_Window_Pinnable`, so text stays crisp above them; without the theme that texture is blank. HUD panels get theirs from `hudframe.frame`.
- **Emblems.** Every window title carries the side's emblem (`textures/jediwind/emblem_window.dds`, the winged sun or the angular sigil in the side's accent) just before the text: an `Emblem` child of `MW_Caption` and `MW_Caption_Pin` (the pinnable windows) that `Gui::WindowCaption` places beside the title. The inventory shows a faint one (`emblem_watermark.dds`, the line colour at a tenth of full alpha) behind the items. Without the theme both are blank and the caption is laid out as before.
- **Character window.** Below health, magicka and fatigue a violet Force bar (`JBar`, skin `MW_Progress_Purple`) shows the player's Force and most Force, with a tooltip.
- **Magic window.** Two tabs above the list, Spells and Force Powers (`SpellWindow::showForceTab`). The Force Powers tab lists all fourteen powers (`allForcePowers`): the power's glyph in the side's colour, its name, its level from the player's Mysticism (`forcePowerLevel`) and its cost (a channelled power's per second); unknown powers are greyed. A tooltip gives the power's description (`powerDesc_*` in the Jediwind strings). Clicking a known power sends `JediwindSelectForcePower` to the player's scripts (`LuaManager::jediwindSelectForcePower`); `force.lua` makes it the power "use selected" casts. The list is rebuilt when a level or the side changes.
- **Map window.** A Legend button at the bottom left shows or hides a box that names the map's markers with their own images: the player, doors, the player's notes, the Mark spot, and detected creatures, keys and enchantments.
- **Colours and letters.** At start the theme's `FontColor_color_*` values replace the configured fallbacks (`themeFontColours`), the same for both sides (they are read once): pale blue-white text, bright blue headers, white for what is chosen, light red answers, a near-black blue window tint (`background`), new health, magicka and fatigue colours. The journal's colours are kept. The theme also sets `Fonts_Font_0` to the bundled `DejaVuLGCSansMono` (`apps/openmw/main.cpp`), so windows and the HUD use a display's plain, evenly spaced letters; books and scrolls keep their fonts.
- **Main menu.** With no game running the theme shows its artwork menu (`MainMenu::updateArtworkMenu`): the backdrop `textures/jediwind/menu_backdrop.png` (smoke, a cut-cornered frame, the JEDIWIND wordmark and five plates: New Game, Load Game, Movies, Options, Quit), fitted into the screen at 16:9 with black around it. The plates are click zones (`Gui::ImageButton`) at the artwork's measurements that show `menu_focus.png` under the mouse or with the key focus; Load Game is veiled while there is no save, and Movies offers the introduction and the credits. To the left stands the player's character with its arms crossed (`MWRender::MenuCharacterPreview`, Jedi Academy's `BOTH_STAND10` over Morrowind's idle; without a Jedi Academy installation just the idle), with `menu_fog.png` drawn over its legs. The character is the one in the newest save: its `NPC_` record and what it wears are read from the file without loading it (`readSavedCharacter`; what is held in the hands is left out, and so are items this setup has no record for). With no save it is the stock player in a common robe. The preview is drawn every frame into a texture; its nodes carry `Mask_GUI` and its update callback widens the update visitor's mask, because the main menu switches the scene off (`WindowManager::enableScene`). The artwork is drawn by `jediwind/tools/make-menu-art.ps1` (ImageMagick: shapes, gradients, noise, system fonts) on 1920x1080; its measurements are repeated at the top of `mainmenu.cpp`. The menu opened during a game keeps the plates with text captions (`#{Jediwind:MenuNewGame}` and so on, `SandText`, centred, click-through); `menu_background.bik` is not played.
- **Logo film.** Before the main menu the theme plays `video/jediwind_logo.mp4` in place of Morrowind's title movie (`Engine::go`, setting `[Jediwind] logo film`; any key skips it): a saber's emitter close in the dark, the blade igniting and filling the picture, held, then going out and leaving "JEDIWIND / A STARWIND OVERHAUL" as a white-hot burn on a panelled wall that cools while the wall's lamps come on; the last second dissolves into the menu's backdrop. The film is made by `jediwind/tools/logo-film`: `LogoFilm.cs` draws every frame (1920x1080, 60 a second) and mixes the sound, and `make-logo-film.ps1 -Ffmpeg <ffmpeg.exe> -IgniteSound <file> -OffSound <file> -HumSound <file>` encodes them (H.264 and AAC); `-Stills 1.4,4.6` writes single frames for checking. The three saber sounds are given as files and are not in the repository (the crackle and the lamps' sounds are synthesized); the menu backdrop is the only picture read.
- Turning the setting off restores Morrowind's interface and font on the next start.


## Duel AI

NPCs with a saber (Jediwind's saber animation, `[Jediwind] jedi academy duel ai` on) move and defend in
place of Morrowind's random side-step (`AiCombatStorage::startCombatMove`) whenever they can see their
target. Morrowind's combat AI still decides when to close in and when to start attacking; an attack is a
combo, held for 1 up to the style's chain limit of swings, longer with weapon skill (`comboLength`), and a
special move counts as a whole one. The pause before the next is Morrowind's × 0.8 at skill 0 down to 0.35
at 100 (`attackPauseScale`) and runs on while the NPC parries, hops or flinches, so one under pressure
strikes back (Morrowind's pause runs only while the actor could attack). The choice of move is
`Jediwind::Combat::chooseDuelMove` (`components/jediwind/combat/duel.hpp`, Jediwind design values, first
match wins); `startJediwindDuelMove` in `aicombat.cpp` gathers its input and starts the move.

| Situation | Move | Chance |
|---|---|---|
| Someone's thrown saber flies at it (within 600 units, passing within 80) | roll left or right | dodge + 15 points |
| It has just come out of a flinch | hop back or aside (the hop chance), else step back 0.45 s | dodge + 35 points |
| Its own combo is under way | under 24 units: give ground, drifting aside; over 55: press in at 0.9 of a run; between: circle | always |
| The target's swing is under way and it is within the target's reach × 1.1 | roll back (40%), left or right; else step back 0.35 s | dodge; step back 25 points more |
| Fatigue under 25% | back off at half speed for 1.5 s | always |
| Its own swing ended under 0.5 s ago | step back 0.4 s | 35% |
| Out of its reach by up to 220 units, fatigue over 50% | leap: jump forward and attack in the air | 4% + 16 points × Acrobatics / 100 |
| Within its own reach, fatigue over 50%, knows Force jump and has the Force for it | vault: Force jump over the target, aimed to come down 110 units behind it (`vaultVelocity`; the way over must be clear). Unlike an ordinary Force jump, its speed carries on when the rise ends (`mFlightMomentum`), which is what takes it over the target. It takes no steps in the air, turns to the target once the rise is over, and fights on as soon as it lands; a jump that is refused ends the vault. While either fighter is in mid-jump it is not judged whether the target can be reached: Morrowind's rules would drop the fight or flee from a target straight below, or with no path | 3% + 12 points × Acrobatics / 100 |
| Closer than 24 units | give ground | always |
| Within its own reach | circle at 0.75 of a run for 0.6-1.2 s, keeping its side unless a 30% roll switches it; or hop that way | 25% + 35 points × weapon skill / 100; the hop 5% + 15 points × Agility / 100 |
| Otherwise | hold 0.3 s | |

Dodge is 10% + 40 points × the mean of Acrobatics and weapon skill / 100 (30% at 50/50, at most 50%).

**What the player can do, NPCs do by their stats** (Jediwind design; each chance is today's at 50 and scales from half at 0 to one and a half at 100, `duel.hpp`, `specialmove.hpp`, `acrobatics.hpp`, `saberstyle.hpp`):

- **Hops.** A dodge is a hop (`BOTH_HOP_*`, the player's double tap) rather than a roll with 20% + 40 points × Agility / 100; NPCs also hop aside instead of circling (above). No dodge or leap starts during a special move, and a special move ends as soon as another animation takes its place (`mJediwindSpecialSequence`), so neither can leave a fighter stuck in it.
- **Roll stab.** A roll to a side ends in `BOTH_ROLL_STAB` when the target is within 230 units (centre to centre) and in front from 0.2 s in, planned with 10% + 30 points × weapon skill / 100 (`requestJediwindRoll(direction, hop, stab)`).
- **Leaps, flips and air attacks.** A leap (`requestJediwindLeap`) jumps forward from the ground on the next update; 0.2 s into the air the NPC attacks as the player does: an air kick (its kick chance) or the style's jump attack, a staff's butterfly. From Acrobatics 50 the jump is a flip, from 75 an aerial, as for the player.
- **Special moves.** The kata and the fast lunge scale with weapon skill (`aiSkillFactor`); from skill 50 the medium and strong styles lunge too, up to 8% at 100.
- **Kicks.** 15% at Hand-to-hand 50, 7.5% at 0, 22.5% at 100 (`aiKickChance`); with a staff the hilt bash stays a third of them.
- **Saber style.** An NPC with a single blade picks its style once, as the player does with the style key (`aiSaberStyle`): strong when Strength leads Agility by 15 or more, fast when Agility leads Strength by 15, else the weapon's own.
- Not yet: wall runs and wall flips (NPCs do not look for walls), and changing style mid-fight.
A swing or a throw is answered once, at once, even mid-move; other moves run to their end before the next
choice. Stepping and backing away hold off the pursuit until they end. Before a move starts, rays check
that its way (at an assumed 300 units/s run) is free of walls at knee and chest height, and has ground
under it half way and at the end, not water; a blocked circle tries the other side, anything else blocked
holds. Rolls go through `CharacterController::requestJediwindRoll`, with the same checks and fatigue cost
as the player's crouch roll; a request that cannot start within 0.25 s lapses. An NPC that is mid-swing
or still bringing its saber back steps back instead of rolling, and no attack starts in the decision
that asked for a roll.

A Force gesture that something else cuts short before it takes effect (a flinch, a knockdown, a grip, a
roll: updates that run before `updateJediwindForce` and skip it) now ends unreleased when the actor next
gets there, logged as "gesture was cut off". Before, the gesture waited for an animation that was no
longer playing, and the actor never swung again. `JEDIWIND_AI_DUEL_ROLL`, `JEDIWIND_AI_DUEL_ROLL2`, `_ROLL3` (hops and leaps) and `_ROLL4` (roll stabs) (0..1) replace the
rolls for testing; each move is logged at verbose level ("Jediwind: <id> circles for ...").

### With a lightsaber: Jedi Academy's fighter

An NPC holding a lit lightsaber chooses with `chooseJediMove` (`components/jediwind/combat/jediai.hpp`) in
place of the table above. It is the behaviour of Jedi Academy's Reborn and Jedi at the middle difficulty,
written anew from a description of how they act; none of that game's code is used (provenance.md).
NPCs swinging Morrowind's blades as sabers keep the table above.

- **Rank** (`jediRank`), 0 to 7, one for each 12.5 points of the weapon's skill, says what it can do at
  all: 0 the grunt (fast style, nothing else), 1 the acrobat (medium style; rolls, hops, leaps, vaults),
  2 the Force user (medium style; push against attackers, pull, grip, lightning, drain), 3 the fencer
  (fast style; dodges, throws its saber), 4 and up everything with the weapon's own style, 5 and up the
  push against attackers again. `aiForceOptions` takes the rank (`AiForceInput::mRank`) and
  `jediwindStyle` the style (`jediStyle`).
- **Aggression**, 3 to 10 (`AiCombatStorage::mJediwindAggression`), says what it wants now. It starts at
  the mean of 3, the enemy's weapon (saber 7, gun within 550 units 8, further 2, else 6) and its own
  health (10 when whole); grows every 2 to 5 s (by 1 against a saber; against others by 1 while they do
  not attack and 1 more within 550 units); half the time falls by 1 when its own swing ends or a saber
  hurts it; rises by 1 when anything else hurts it. Logged at verbose level; `JEDIWIND_AI_AGGRESSION`
  fixes it.
- **Distance**, measured past its blade's reach: on top of the enemy (34 units inside) it gives ground;
  within reach it steps back under aggression 4, else stands and strikes; up to 108 units it steps back
  under 4, presses in over 5, else stays; up to 550 it comes on over 5 (not at an enemy in the air), else
  stands off (`DuelStep::StandOff`: the pursuit waits); further off it comes on. Staying or standing off
  it strafes at a walk for 1 to 3 s one time in five that it may, then not for up to 4 s more.
- **A swing coming** within 172 units of reaching it is answered nine times in ten. In mid-swing itself
  it carries on with aggression in 11, else strafes. Otherwise a draw up to 16 (from its aggression less
  12 if the swing is within 120 units, from 2 further off, from 5 if it is turned away): 3 or less a Force
  push (ranks that push; the rest give ground), 4 to 12 it stands and meets the blade, 13 or more it
  strafes 0.3 to 1 s, an acrobat hopping one time in six.
- **Not carried over:** kicks as an answer (ground is given instead), ducking under a high swing, taunts
  and gloating, bosses' special cases, and everything that needs Jedi Academy's map data (waypoints,
  jump points, script flags).

## Road encounters

Travellers in the wilderness meet two orders: the dark side's Sith (Sith Acolyte, Sith
Reaver, Sith Lord; red sabers) and the light side's Wind (Wind Initiate, Wind Warden, Wind Master; blue,
green, yellow or purple sabers). All of it is Lua; the rules are a pure module that components-tests runs
(`JediwindEncounters.*`).

| Script | Kind | Does |
|---|---|---|
| `scripts/jediwind/encounterrules.lua` | module | when, which kind, who, their numbers and sabers, hostility |
| `scripts/jediwind/encounters.lua` | PLAYER | checks every 30 s, finds the place, the setting, light side points for slaying the Sith, `I.JediwindEncounters.start(kind)` |
| `scripts/jediwind/encounterworld.lua` | GLOBAL | makes the records and the people, gives sabers and robes, removes people left 9000 units behind |
| `scripts/jediwind/encounteractor.lua` | CUSTOM, on each person | numbers, equipment, side, picking whom to fight once a second |

- **When.** Every 30 s of play, if the player is in an exterior cell without a name (no settlement), has
  travelled at least 400 units since the last check (a jump of over 6000 is a teleport and does not count)
  and no encounter began in the last 90 s, a roll against the frequency setting (Jediwind page, Road
  encounters: off 0, rare 8%, normal 15%, dangerous 25%, the default) starts one.
- **Which.** Ambush 45 (the Sith, who charge the player), patrol 25 (the Wind), battle 20 (both, already
  fighting each other), lone Sith duellist 10 (from level 6). A group has 1-2 people below level 5, 2-3 below
  12, 2-4 from 12, led by rank 1, 2 or 3 at those levels; from level 12 half the others are rank 2. A battle
  has one fewer a side. A duellist is rank 2, or 3 from level 12.
- **Numbers.** By rank: weapon skills 35/55/75, Acrobatics 30/55/75 (the duel AI's dodge), Mysticism
  20/45/80 (the Force powers' levels), Willpower 40/55/70 (the Force pool); half a point per player level
  on each, up to 30 levels, never past 100. Level is the player's -2/0/+3, health 40 + 10 a level + 15 a
  rank. Records are autocalculated from a class of the side (Nightblade, Battlemage, Spellsword; Knight,
  Crusader, Monk), then the script sets the numbers and removes the class's spells: they fight with the
  saber and the Force.
- **Sides.** Each person's alignment rating is set (`types.Actor.setJediwindAlignment`, local scripts,
  not the player's): +/-80, 115 and 150 by rank. It shapes their Force as it does the player's, marks the
  Sith's bodies (the dark side's corruption from -50, full at -150), and `mSideOnly` keeps the other side's
  powers from them (`Jediwind::Combat::sideOnlyForcePowerLevel`): the Wind never grip or throw lightning,
  the Sith never heal or protect.
- **Where.** 2200 units along the player's way (the travel since the last check, or the facing), then 30°
  and 50° to either side, a random navigation mesh point within 600 that the player has a path to; one the
  player cannot see (a ray from the eyes is blocked) is taken first. Each person stands within 180 of the
  centre; in a battle the Wind stand 350 off to the side.
- **Fighting.** Once a second each person not already fighting a live target takes the nearest live foe
  of the other side within 3000; else the player, if their side fights the player and the encounter is an
  ambush or a duel or the player is within 1500; else wanders. The Sith always fight the player; the Wind
  only a player at -75 or below. Slaying one of the Sith gives 3 light side points; slaying a peaceful
  Wind is murder (10 dark side points).
- **Records and saves.** One record per side, rank, race and sex, made when first needed (and again when
  the rank's name has changed: the Sith were called the Ash before) with the head
  and hair of one of that race's own people (not vampires), kept in the save. People more than 9000 units
  away, or in another world space, are removed with their gear (checked every 5 s).

### Lairs

26 of Morrowind's side dungeons are lairs: 18 of the Sith (ten ancestral tombs and eight bandit caves) and
8 of the Wind (Aleft, Bthanchend, Massama Cave and five quiet ancestral tombs). The list is
`encounterrules.lairs`, hand-picked from the dungeons of Morrowind.esm that no dialogue, script or book
names and whose objects carry only common scripts (sounds, beds, lava, shrines); Tribunal and Bloodmoon
dungeons are left alone. A dungeon's parts ("Name, Part") count as the dungeon.

- **When.** The first time the player is in one, 2 s after going in (the navigation mesh is built in the
  background), `encounters.lua` fills it; it tries five times, 2 s apart, else leaves it for the next
  visit. A filled lair is kept in the player's save and never filled again. The frequency setting does
  not apply: lairs are always filled.
- **Who.** 5 to 8 people below level 10, 6 to 9 below 20, 7 to 10 from 20. The leader is rank 2 below
  level 8, else rank 3, and carries a Prismsaber of a random full colour one time in four; the others are
  rank 2 at a chance of level/30 (at most half), else rank 1. Numbers, sabers and sides as on the roads.
- **Where.** Up to three places: the people and containers of the cell furthest from the player (at least
  800 units away) that the player has a path to, else random navigation mesh points within 4000. The
  leader stands at the furthest; the others are dealt round the places, each within 250 of one.
- **Behaviour.** The Sith fight the player, the Wind only a player at -75 or below, as on the roads; they
  wander within 250 of where they stand. Lair people are never removed when the player leaves.

## Prismsaber

A saber whose blade can be any colour. The engine reads a saber model's colour either as a Jedi Academy
colour name or as six hex digits, `jediwind/sabers/<saber>.<rrggbb>.jwsaber`
(`Jediwind::Saber::bladeColor`); the trail and glow take the blade's colour as before. A Prismsaber is a
one-handed saber record named Prismsaber with the `single_4` hilt and such a model, one record per colour
(`I.Jediwind.prismRecord(hex)`, `givePrism(actor, hex)`, kept in the save).

- **Colours** (`scripts/jediwind/prismrules.lua`, unit-tested as `JediwindPrism.*`): HSV to RGB, hex both
  ways, the model path and back. A blade adds light, so a colour whose brightest channel is under 0.25 is
  brightened to it (black becomes a dim grey).
- **Tuning** (`scripts/jediwind/prism.lua`, player): the trigger JediwindPrism (K by default; bound once
  for existing profiles too) opens a window for the Prismsaber in hand, or else the first one carried: a
  36 by 7 spectrum (hues across; pale, full, deep down), red, green and blue bars to click or drag, a swatch
  and the hex value. Tune sends JediwindRetunePrism to `sabers.lua`, which swaps the item for one of the
  new colour and answers JediwindPrismTuned; the script puts it back in hand if it was.
- **Colour setting** (same script; Jediwind page, Prismsaber, group `SettingsJediwindPrism`, kept across
  saves): a colour box (OpenMW's `color` renderer: a swatch and its hex) and red, green and blue sliders
  (0 to 255), kept in step on the frame after a change (a storage handler may not change the section it watches). Each change sets a retune 0.6 s of real time later (sliders
  change at every step), which sends JediwindRetunePrism for the Prismsaber in hand or else the first
  carried, if its colour differs and the window is shut; tuning in the window writes the setting. Loading
  a game does not retune: the setting changes the saber only when it is changed.
- **Getting one.** The starter kit gives one (colour 40e0d0), and a lair's leader carries one one time in
  four.

- **Void blades.** The colour name `void` (`Jediwind::Saber::sVoidBladeColor`) draws a black core in a white
  glow: `bladeColor` gives the glow (and so the trail) near-white, and `buildBlade` gives the core a black
  emission and render bin 11, after the additive glow (which writes no depth), so the glow cannot wash it
  grey. Jediwind's own geometry; no mod's files are used. The window's Void button picks it
  (`single_4.void.jwsaber`); any colour picked afterwards makes the blade coloured again.
- **Unstable Prismsaber.** A Prismsaber whose blade crackles like the [unstable saber](#unstable-saber)'s,
  with lightning of a second colour: `single_4.<rrggbb|void>.unstable-<rrggbb>.jwsaber`
  (`SaberModelName::mArcColor`; `crackleColours` glows that colour round a core 65% whiter). Its record
  (`I.Jediwind.prismRecord(blade, arc)`, `givePrism(actor, blade, arc)`) has the unstable saber's damage and
  its Fortify Long Blade 20 enchantment (one enchantment record shared by both). Its window has Blade and
  Lightning buttons, which switch what the spectrum and bars choose; JediwindRetunePrism carries `arc` and
  otherwise keeps the lightning the saber had. `sabers.lua` gives the player one, once per game, on
  `onPlayerAdded` (new games and older saves alike): blade 40e0d0, lightning f22910.

## Force training

A Force trainer in the Balmora Guild of Mages teaches, for gold, the powers not known from the start
(mind trick, protect, absorb, grip, lightning, drain, rage), which otherwise come with Mysticism 25.

- **Engine.** `JediwindCombatState::mTaughtPowers` holds the taught powers (`Jediwind::Combat::forcePowerBit`
  each); `forcePowerLevel(power, mysticism, taught)` makes a taught power level 1 at least, Mysticism still
  raising it to 2 (50) and 3 (75), and the alignment rules still apply (only a side masters its own powers).
  Lua sets it with `types.Actor.setJediwindForcePowerTaught(self, power, taught)`; it is not in the engine's
  save.
- **Rules** (`scripts/jediwind/forcetrainrules.lua`, no game API; `JediwindForceTraining.*` tests): the seven
  powers and their sides, the price (250 gold plus 25 per player level), each row's state (taught, known
  from Mysticism, too little gold, or to learn), and the cleaning of the saved set.
- **Window** (`scripts/jediwind/forcetraining.lua`, player): a row per power with its side, what it does,
  its price and a Learn button; Learn asks the global script to take the gold, which answers
  JediwindForceTrainingPaid; the script then marks the power taught. It keeps the taught set in the save and
  gives it to the engine on load. `I.JediwindForceTraining.open()` opens the window.
- **Trainer** (`scripts/jediwind/forcetrainer.lua`, global): Ilvas Tharen, a Dunmer mage in a robe. The first
  time the player is in the guild, the player script finds its steward (Ranis Athrys) and sends the first
  navmesh point about 90 units around her that stays clear of her and on her floor; the global script makes
  the NPC record and the trainer there, once (the record id and that it was placed are in the save). His
  robe and shoes go into his inventory and his own script (`forcetrainerdress.lua`, CUSTOM) puts them on,
  since only an actor's own script may set its equipment. Talking to the trainer opens the window in place
  of dialogue (an activation handler for NPCs); the window closes when the player leaves the menu mode
  (it waits for that mode to begin first, as `I.UI.setMode` takes effect a frame later).

## Unstable saber

A red single-bladed saber whose blade crackles with lightning. A saber model name may end in `.unstable`
(`jediwind/sabers/<saber>[.<colour>].unstable.jwsaber`, `SaberModelName::mUnstable`); `buildBlade` then adds
a `Switch` of 23 prebuilt frames, each four branching arcs (`Jediwind::Effects::makeLightningBolt`, drawn by
`LightningBolt` in red and orange `BoltColours`) leaping 2.4 to 5.2 units off the blade at points along it.
An update callback (`CrackleClock`, copied with each weapon instance) shows a new frame 20 times a second
by simulation time. The frames are built once per saber model and shared by its instances. The arcs sit
under the blade's extent node, so they ignite and retract with the blade.

The item (`scripts/jediwind/sabers.lua`, `I.Jediwind.giveUnstableSaber(actor)`) is a one-handed long blade
named Unstable Lightsaber, harder hitting than a plain saber (chop and slash 18-46, thrust 14-38), with a
constant Fortify Long Blade 20 enchantment; one record, kept in the save. A dark lair's leader without a

Prismsaber may carry it: the Prismsaber roll, from 0.25 to 0.40 (`encounterrules.lua`, `unstableChance`).

## Daedric Hatesaber

Jediwind's own saber for Morrowind: a flat, blood-red gladius blade with a black heart, crackling with
crimson lightning, on the handle of the Daedric longsword. Nothing of it is shipped: the handle is the
user's own Morrowind mesh and the blade is geometry made in code.

- **Sword hilt sabers** (`components/jediwind/saber/saberloader`, `findSwordHiltSaber`). A saber model path
  may name one of Jediwind's own sabers in place of a Jedi Academy definition:
  `jediwind/sabers/hatesaber.<rrggbb>.unstable-<rrggbb>.jwsaber` (30 units long, 1.75 to each side at its
  widest) and `hateblade...` (Bathax's: 34 and 2.05). `loadSaberModel` then asks the scene manager for the
  sword's mesh (`MeshLoader`; `meshes/w/w_longsword_daedric.nif`, loaded apart from the cache), and
  `buildSwordHiltSaberModel` takes off its steel, the drawable reaching furthest along +Y, and sets one
  hidden blade where the steel began (inside the guard's collar), along +Y and flat across X as the steel
  was. `findSaberDefinition` gives these names `single_1`'s definition for the sounds.
- **The gladius blade** (`BladeShape::Gladius`, `buildBlade`). The edges: a diamond section 28 stations
  long with a gladius profile (shoulders, a waist, a leaf belly, a long straight point), emissive in the
  blade's colour at full strength, a little whitened. The heart: a six-sided slab 0.6 of the width, black,
  slightly thicker so it stands proud of the diamond's faces, in render bin 11 like a void core. The glow's
  quad in the blade's plane is wider (the half-width plus 2.4). Arcs as an [unstable saber](#unstable-saber)'s.
- **Creatures.** `CreatureWeaponAnimation` now has a `JediwindSaber` like `NpcAnimation`: a saber in a
  weapon-carrying creature's hand ignites, hums, leaves trails and marks, and goes out when put away.
  Creatures still fight with Morrowind's own animations and hit rolls.
- **Items** (`scripts/jediwind/sabers.lua`). `I.Jediwind.hatesaberRecord(unique)` and
  `giveHatesaber(actor, unique)`: the Daedric Hatesaber (one-handed long blade, 20-50 chop and slash, 16-42
  thrust, weight 12, the Daedric longsword's icon) and Bathax's Hateblade (28-62 and 22-52, reach 1.2;
  constant Fortify Long Blade 25, Fortify Strength 20, Drain Personality 30). One record each, kept in the
  save and made again when the model name has changed.
- **Who carries it** (`scripts/jediwind/hatesaber.lua`, global). When a Dremora first comes into play
  (`onActorActive`) it is decided once, by actor id, kept in the save: every Dremora Lord, Divayth Fyr's
  Dremora and Gothren's two guards, and 35% of plain Dremora, give up their forged melee weapons for a
  hatesaber; their own script (`hatesaberwielder.lua`, CUSTOM) takes it in hand. Summoned Dremora and the
  dead are left alone.
- **Tel Fyr.** On `onPlayerAdded`, once per game (older saves too) and only if Morrowind's cell and records
  are there, the script puts a Scorched Chest in the Tower of Tel Fyr, Hall of Fyr, before the bookshelf
  across from the chest that holds Divayth Fyr's Scourge: lock 100, the key `key_divayth_fyr` (the last of
  his chain), a shock trap, and inside Bathax's Hateblade and three Daedra's Hearts. On its lid lies the
  hunter's log, a scroll record: where Starwind's data is loaded (`meshes/ig/activators/datapad.nif` in the
  VFS) it is the Bounty Hunter's Scorched Datapad with Starwind's datapad mesh and icon, else a paper
  Bounty Hunter's Scorched Note. It tells of a hunter of the Sith stranded on a red world of horned warriors,
  the blade he took from their warlord Bathax, and a postscript in Divayth Fyr's hand.

## House sabers, the Moonsaber and the Phaseblade

Seven more sabers of Jediwind's own on Morrowind swords' handles, made as the
[Daedric Hatesaber](#daedric-hatesaber) is: the handle is the user's own mesh, the blade geometry made in code.

| Saber | Model name | Handle | Blade |
|---|---|---|---|
| Ayleid Moonsaber | `moonsaber` | silver longsword | `BladeShape::Crescent`, 34 long, pale blue-white |
| Dwarven Phaseblade | `phaseblade` | Dwemer shortsword | `BladeShape::Phase`, 30 long, amber with cyan arcs |
| Hlaalu Lightsaber | `hlaalusaber` | steel saber | a beam, the rapier form, gold |
| Redoran Lightsaber | `redoransaber` | chitin shortsword | a beam, the broad form, ember red |
| Telvanni Lightsaber | `telvannisaber` | ebony shortsword | a beam, violet with pale arcs |
| Indoril Lightsaber | `indorilsaber` | ebony longsword | a beam, blue |
| Dres Lightsaber | `dressaber` | iron saber | a beam, the shoto form, green |

- **Shapes** (`sabermodel`, `makeFlatBlade`). A crescent is a diamond section like the gladius's edges with
  its own profile (slender at the emitter, fullest past the middle, long-pointed), no black heart, half
  whitened, and its centre line curved aside by 0.07 of its length at the point (`sCrescentBend`; the
  glow's quad is that much wider). A phase blade is a six-sided bar with square shoulders and a chisel end,
  drawn as light added over what is behind it (alpha 0.5, no depth written) round a thin white filament.
- **Sword hilt sabers** (`SwordHiltSaber`) now name a shape and, for a beam, a form (the path's form wins if
  it names one). `buildSwordHiltSaberModel` takes off steel that is in several pieces: after the drawable
  reaching furthest along +Y, any piece that ends within 0.6 of where the last one taken began, is no more
  than 1.3 times as broad and lies wholly beyond the grip (its `yMin` above 0). The emitter is the foot of
  the last piece taken. The chitin and ebony shortswords' steel is a point, a blade and a root.
- **Items** (`sabers.lua`). `I.Jediwind.swordSaberRecord(name)` and `giveSwordSaber(actor, name)`; nil where
  the sword's record is not in the game. The Moonsaber (22-52 chop, 26-58 slash, speed 1.6; constant Light
  15, Fortify Agility 20, Fortify Willpower 10) and the Phaseblade (24-54; constant Sanctuary 20, Resist
  Shock 30) are enchanted; the House sabers are not (Hlaalu quick and long, Redoran slow and heavy, Dres
  short and quickest). All seven are `'sealed'` to the saber bench (`crystalrules.lua`).
- **Who and where** (`scripts/jediwind/relicsabers.lua`, global). A quarter of the guards of Hlaalu,
  Redoran and Telvanni (`hlaalu guard`, `hlaalu guard_outside`, `redoran guard male`, `redoran guard
  female`, `telvanni guard`, `telvanni guard_stand`) and of the Ordinators (`ordinator wander`,
  `ordinator stationary`, `ordinator_high fane`, `ordinator wander_hp`, `ordinator_wander_hvault`,
  `ordinator_wander_tvault`; Indoril's saber) give up their melee weapons for their House's saber,
  decided once by actor id when they first come into play. Nobody carries the others: on
  `onPlayerAdded`, once each per game, the Ayleid Reliquary (lock 60) is set on the dais before the statue in
  the Shrine of Azura with the Moonsaber, and the Dwemer Phase Coffer (lock 75, a shock trap) by the
  bookshelf of Nchardahrk's upper study with the Phaseblade. House Dres has no people on Vvardenfell:
  the Dres Factor's Strongbox (lock 50) stands by the drawers in the bedroom over the Suran Slave Market
  with the Dres Lightsaber.

## Sabers for Morrowind's weapons

With the Plasma saber pack mounted (`jedi-academy-archive=...saber_plasma.pk3`), every melee weapon of Morrowind,
Tribunal and Bloodmoon is a lightsaber. Without it nothing changes: the switch is the file
`jediacademy/ext_data/sabers/saber_plasma.sab` in the VFS.

- **The list** (`scripts/jediwind/vanillasabers.lua`, no game API, tests `JediwindVanillaSabers.*`): 383 weapon ids
  with the saber's name, hilt (177 of the pack's), blade and class; 92 quest weapons, artifacts and tools that
  are left alone (`kept`); and 25 sabers for the people who carry one of those (`standIns`). The retail test reads
  the three content files and checks that each melee weapon is in exactly one of the first two.
- **The exchange** (`scripts/jediwind/saberforge.lua`, a LOAD script): replaces each record under its own id. Type,
  enchantment, script, value, condition and reach stay; name, model, icon, damage, speed and weight are the
  saber's. So NPCs, creatures, shops, levelled lists, the world and old saves all have the sabers, and quests that
  ask for a `silver staff of peace` still find one. This needs `content.weapons`, which Jediwind adds to
  `openmw.content` (`mwlua/types/weapon.cpp`, `contentbindings.cpp`) in the pattern of the other record types.
- **Blade classes** (`BladeForm::Heavy`, `Light`, `Mixed`; `.heavy`, `.light`, `.mixed` in a model path). Heavy: a
  thick white-hot core in a dense glow; damage x1.15, speed x0.92. Light: a thin core in the blade's colour;
  x0.92, x1.12. Mixed: a white filament in a sheath of coloured light; x1, x1.05. An unstable blade also gets the
  ragged burning edge of the Unstable Red Blade mod when that is mounted (`unstable_line1..8`, 18 frames a second).
- **Quest weapons** (`scripts/jediwind/questarms.lua`, global): the first time an NPC with a kept weapon comes into
  play it is given the stand-in saber (`jw_saber_<id>`) and takes it in hand; the quest weapon stays in its pack.
  `MWMechanics::isLeftForJediwindSaber` keeps it there: auto-equip skips it, and the combat AI rates it at 2%, so it
  is only used against an enemy the saber cannot hurt. Creatures (Almalexia, Dagoth Vemyn) are unchanged.
- **Force**: carrying a true lightsaber makes an NPC a Force user. A saber of these classes
  (`isEverydaySaberModel`) does not, or every bandit would push and choke. They are `'sealed'` to the saber bench.

## Blasters

With `[Jediwind] ranged weapons as blasters = true` (off by default: Morrowind's bows and crossbows look wrong held this way), a drawn bow or crossbow is animated as a Jedi Academy blaster, for games where ranged weapons are blasters, such as Starwind (`CharacterController::updateJediwindBlaster`, rules in `components/jediwind/combat/blaster`).

- **Grip.** Bows are pistols (`TORSO_WEAPONIDLE2` lowered, `TORSO_WEAPONREADY2` aimed, `BOTH_ATTACK2` shot) and crossbows rifles (`TORSO_WEAPONIDLE3`, `TORSO_WEAPONREADY3`, `BOTH_ATTACK3`); thrown weapons stay native.
- **Upper body only.** The legs keep Morrowind's (or Jedi Academy's) movement, so a blaster can be carried at a run.
- **Aimed and lowered.** The pose is aimed while an attack winds up or is held, and for 1.5 s after each shot (`blasterAimHold`), then lowered, as Jedi Academy lowers a weapon not fired lately.
- **Shots.** Each Morrowind attack release plays the shot once. Mods that fire blasters themselves, without Morrowind's attack, call `types.Actor.playJediwindBlasterShot(self)`; while such a mod animates the blaster itself (a reload) it calls `types.Actor.setJediwindBlasterPaused(self, true)` and the pose lets go until it is unpaused.
- **Barrel.** The weapon sits in the aim node that points a saber along the Jedi Academy blade, which in a blaster pose runs up the pistol grip. During blaster sequences the grip node turns the weapon a quarter turn about its own X axis (`blasterGripPitch`), blended over `blend time`, so the barrel points forward. A gun (anything with a `.jwblaster` model) goes further: the aim node takes the hand's whole turn (`weaponAimFrame`: grip line and barrel, the barrel being the Jedi Academy hand bone's -Y), and in the aimed poses the barrel is laid straight ahead of the body, since Jedi Academy's ready pose alone holds it some 19 degrees to the right and that game turns the torso to make up for it. An NPC in a fight keeps the aimed pose between shots.
- **Place in the hand.** `Weapons::gunHold` gives each of the eleven guns its own offset (and, if ever needed, yaw, pitch and roll) in the gun's axes, set by eye in game so the palm closes on the grip; `JEDIWIND_DEBUG_GUNHOLD="x y z yaw pitch roll"` overrides it for trying values without a rebuild.
- **Model.** A gun's world model is turned so the line it is longest along (`blasterBarrelLine`, for the models that lie askew in their files) is the barrel; its texture coordinates are used as stored (`buildRigidGlm(..., flipV = false)`; the saber hilts are flipped); the muzzle node sits beside the body and is marked dynamic, because the scene optimiser drops an empty node below the body's transform and shots then left the hand.
- **Not in first person.** The player in first person keeps Morrowind's (or a mod's) first-person animation, so sights and first-person mods are left alone.

**Starwind - FPS Overhaul** fires and reloads by itself for the player and for NPCs. A small player script can call the two functions when that mod's fire and reload animations start and stop. Jediwind fires Starwind's blasters itself without that mod (see *Jedi Academy's guns and shooting*).

## True Balance

One key (`JediwindTrueBalance`, G at first) spends the player's whole Force pool, which must be full; for 10 seconds
the world runs at 5% while the player moves and strikes as ever, then picks up speed again over 1.2 s.

- **The rules** (`components/jediwind/combat/truebalance.*`, `JediwindTrueBalance.*` tests): how fast the world runs at
  each moment (slowing over 0.25 s, held, resuming). `MWMechanics::startJediwindBalance` takes the Force and starts it;
  none of the pool comes back until it is over. Not in the save: a game loaded runs at full speed.
- **Two clocks** (`MWWorld::DateTimeManager`). Simulation time, and every duration the engine hands out, is the
  world's, so whatever knows nothing of this runs slow by itself: AI, other actors, spells, projectiles, particles,
  weather, the hour, scripts. The player's share is multiplied back by `getJediwindPlayerRate()` (fixed for a frame,
  1 without True Balance): their controller, magic effects, fatigue and drowning (`Actors::update`), input, camera, HUD,
  sound fades, the player's Lua scripts (`onFrame`, `onUpdate`; their simulation timers stay the world's), saber
  trails, flashes and afterimages. `getJediwindPlayerTime()` is simulation time as the player lives it: the blades'
  paths and all that is timed by them (`jediwindsaberfx`, `jediwindbodies`) go by it.
- **Physics** steps at the player's pace; `mTimeScale` in the frame data makes everyone else's and every projectile's
  steps shorter.
- **Sounds** of anyone but the player play deeper, down to 0.4 of their pitch.
- **The player's swings** go through everyone they meet, each once a swing (`mJediwindSwingHits`), instead of ending at
  the first; nobody blocks or parries them, blades do not meet and locks with the player break. Damage is as always.
- **The cut.** A kill cuts apart whatever the dismemberment chance (with saber gore on), and a blade that got a fifth of the
  way through a limb goes all the way (`SliceRules::mCoverShare`, otherwise 65%).
  A hit is on the collision shape, wider than the body: a swing that killed without reaching the body itself is carried
  on through it as it was going (`carriedThrough`). Pieces are not thrown: `GoreSlide` slides them along the cut
  (`slideDirection`: downhill, or the way the blade went on a level cut) for 0.75 to 1.1 world seconds, so a little
  while time is held and the rest as it resumes, and then they fall. What is left of the body hardly falls meanwhile
  (`mBalanceHold`).
- **A cut-off saber hand** hides the weapon on the body (its copy goes with the hand) while that blade still goes out, in
  world time. `JediwindSaber::getLitBlades` leaves out a blade under a hidden node, or it would draw a motion trail with
  no blade to it, for as long as time is held.
- **Smoke waits** (`GoreSystem::setHeld`): no gore smokes, sizzles or spits embers until time picks up; then all of it
  starts at once.
- **Lua.** `types.Actor.startJediwindTrueBalance(self, duration, worldSpeed)`, `getJediwindTrueBalance()`;
  `scripts/jediwind/truebalance.lua` has the settings (Jediwind page, True Balance), the bar, the light over the view and
  the sounds (`I.JediwindTrueBalance`: `use()`, `isActive()`). No kill cam plays meanwhile, and no guard stops the player to talk.

## Kill cams

When the player's own blow kills the last one fighting them, `scripts/jediwind/killcam.lua` (player)
takes the camera off the player, moves it in on the two and sweeps it round them while the world runs
slow, then puts it back as it was.

- **The blow** (engine). `noteJediwindHurt` keeps `mLastHurtByPlayer` on the victim's Jediwind combat
  state: whether the last actor to hurt it was the player (not a follower; a damaging spell the player cast
  counts). When its death animation starts (`Actors::killDeadActors`, `Result_DeathAnimStarted`), the
  engine sends the player's scripts JediwindKillingBlow `{ victim, last }`, `last` being that
  `Actors::getActorsFighting(player)` is empty (no living actor is in combat with the player). This comes
  at the killing blow; JediwindKill (experience) comes when the death animation ends.
- **The shot** (`scripts/jediwind/killcamrules.lua`, no game API; `JediwindKillCam.*` tests). The point
  watched is between the two's feet, 80 up. The camera moves (eased) from where it is to a ring round that
  point, keeping its bearing (the move-in), then sweeps (eased) round the ring by the sweep angle, left,
  right or either at random, always looking at the point. All in real time (`core.getRealTime`; the engine's frame duration runs slow with the world),
  while the world runs at the slow-motion speed (the global event SetSimulationTimeScale) and comes back to
  normal over the last 0.35 s.
- **Room for it** (`M.fit`). Before it starts, the path is tried at 33 steps with a ball of radius 14 cast from
  the point watched against scenery, terrain and doors (not actors). The first way with 0.7 of the distance
  free all round is taken: the whole sweep, the other way round if the direction is random, then 0.75, 0.5
  and 0.25 of it; failing that, the one with the most room. Where something still stands in the way the
  camera is drawn in, smoothly and before it gets there (`M.smooth`).
- **While it plays** the camera is static (`camera.MODE.Static`), the Controls switch and the HUD (and
  with it Jediwind's) are off. It ends, putting the camera mode, yaw, pitch, controls, HUD and speed back,
  at its end, on any menu opening, if the player dies, or when the game is saved.
- **Settings** (Jediwind page, Kill cam, `SettingsJediwindKillCam`): on (default), only the last enemy
  (default; off: every kill by the player's own blow), how often (100%), slow motion (25%), length (3 s),
  move-in time (0.5 s), distance (160), height (30), sweep (120 degrees) and direction (random).
- **Interface** `I.JediwindKillCam`: `isPlaying()`, `stop()`.

## Conversations

Talking with someone no longer stops the world, and the dialogue window is a letterboxed screen after a
party RPG's conversations: two black bars across the top and bottom of the view, the scene live between.

- **The world goes on** (`scripts/jediwind/dialogue.lua`, player). `I.UI.setPauseOnMode('Dialogue', false)`:
  the Dialogue mode does not pause the game (setting `live`, on by default). Barter, training, travel and
  the other service windows are modes of their own and pause as before. While the talk lasts the script
  hides the HUD and tells the one spoken to "stay" every 0.4 s (event `JediwindDialogueHold`).
- **The one spoken to** (`scripts/jediwind/dialogueactor.lua`, every NPC and creature). While told to stay
  their AI is off (`self:enableAI(false)`), they stand and turn to the player; 1.5 simulated seconds after
  the last "stay" (the talk ended, however it ended) the AI is on again.
- **The camera** (setting `camera`, on by default). A static camera eases in 0.7 s from where it was to a
  place over the player's shoulder (90 back, 46 to the side with more room, found by a ray against the
  world), looking at the speaker's face; when the talk ends the camera's mode and angles are put back.
- **The screen** (`MWGui::DialogueWindow`, `openmw_dialogue_window.layout`, placed by `layoutBars`). The
  top bar (24% of the height) holds the speaker's name, the disposition bar and what has been said, in a
  column in the middle of the screen: the same book page and history as before, with its topic links,
  opened at the start of the last answer; the wheel scrolls back. The bottom bar (27%) holds the replies,
  numbered, in columns down then across, scrolling when there are more than fit: the choices when the
  speaker asks something, else the services, the topics (coloured as the topic colour settings say) and
  Goodbye. Keys 1 to 9 pick a reply; a pick is acted on in the next frame (`mPendingReply`), outside the
  button's own event. The hidden topics list still keeps the order of the services and topics.
- **The player** is locked in place while the talk lasts: the script turns the Controls switch off and zeroes
  its own controls, and the engine (`updateLuaControls` in `actors.cpp`) zeroes the player's movement, turning
  and attack whenever the Dialogue mode is open, whatever a script or a held key asks.
- **Blows.** With the world live, `DialogueWindow::onFrame` watches the health of both: a loss of more
  than a point at once ends the talk, except in the middle of a choice, which must be answered.
- **Keys.** The hotbar, Force and saber triggers do nothing while a talk is on
  (`I.JediwindDialogue.getActor()`); OpenMW's own controls are off in any UI mode.
- Test harness: `JEDIWIND_DEBUG_UI=dialogue=N` picks reply N a second after a talk opens.

## Saber gore

A lit blade burns what it cuts. Every cut sizzles; a killing cut throws burned chunks, smoke and embers,
and cuts the body apart along the path the blade took through it: what the blade went clean through comes
off, flies, lands and keeps smoking, with a burned face on both sides of the cut. Jediwind's own (`Jediwind::Effects::gore`): drawn in code, no
game's art or code, and not Ghoul 2's gore system, whose source is kept out as the engine sources are.

- **The cut** (`MWMechanics::jediwindBladeImpact`, a cut by a lit blade). The blade's hit is found on the
  actor's collision cylinder, wider than the body, so the point is brought in toward the body's middle at
  the same height, to 9 units out for a person (`onBody`). It is kept on the victim's Jediwind combat state
  (`mLastCutAt`, `mLastCutOut`, `mLastCutSwing` = blade axis × out, `mLastCutTime` in simulation time).
  With gore on, a sizzle (smoke and embers) comes off it, half the time one small chunk, and Jedi Academy's
  `sound/player/fry.wav` at 0.6.
- **The kill** (`MWMechanics::jediwindSaberKill`, from `Npc::onHit` and `Creature::onHit` when the hit
  kills; damage comes from Lua after the hit, so the kill is matched to the cut within 0.75 s of simulation
  time). 6-10 chunks (times the chunks setting), a stronger sizzle and the sound at full volume. Then, for
  anyone but the player (people and creatures), by the dismemberment chance: the body is sliced
  (`jediwindRequestSlice`). A blade that cuts a body already dead (`jediwindCutBody`) asks for the same, up
  to 6 cuts a body.
- **The blade's path** (`JediwindSaberContact::sliceBodies`, `Jediwind::Effects::sweptStretches`,
  `fitSweptCut`, `components/jediwind/effects/slice`). Every lit blade's base and tip (world) go into a
  path kept for 1 s, a sample every 8 ms at most. The blade's hit is found on the collision cylinder, often
  while the blade is still coming round out of its wind-up, so the path is followed from 0.3 s before the
  hit to 0.5 s after it (simulation time) and divided into stretches in which the blade kept to one plane
  and one way round (its sweep turning less than 30° from the stretch's own; a jump ends one). A stretch
  is tried once it is over (the next has begun, the blade is no longer within 14 units of any of the
  body's bones as they were when struck, or the time is up) if it ended after the hit and came that near
  the body. Its plane is fitted to the surface it swept (the summed area normals of its strips, those
  nearest the body counting most); `SweptCut::covers` tells whether the blade passed over a point of the
  plane (the strips laid flat in it), so a blade that stopped half-way, or that only clipped the cylinder
  in front of the body, cuts nothing off. The first stretch that cuts something through is the cut. A
  thrust sweeps no surface and takes nothing off.
- **What comes off** (`bodySegments`, `planSlice`). The skeleton is divided by bone names into the trunk
  (root, pelvis, spine, neck, clavicles and whatever is not known), the head, and three lengths of each
  limb. The body is put back in the pose it was struck in (the bones' matrices are kept at the cut; each
  vertex goes back through its heaviest bone). A segment is cut where the plane crosses its surface and
  the blade passed within 6 units of at least 65% of that crossing (crossings shorter than 5 units and
  slivers do not count). The halves of cut segments and the whole segments are then joined through their joints, each
  joint on the side of the plane it lies on: what is still joined to the trunk's larger half is the body,
  every other group a piece. So a level swing through the waist takes the upper body off with its arms,
  one through an arm and the chest takes both, a chop through the crown takes the top of the head, and a
  cut that goes through an arm but ends in the chest takes only the arm.
- **Cutting the meshes** (`sliceMesh`, `fillCut`, `MWRender::JediwindBodyCutter` in
  `mwrender/jediwindbodycut`). Every mesh of the actor (skin, clothes, armour; not blades, marks or
  effects) has each triangle given to its segment by its heaviest bone, and the triangles of cut segments
  split along the plane, new vertices shared along edges and every vertex array blended. The body keeps its
  half: a skinned mesh stays skinned (`RigGeometry::setJediwindCutGeometry`, weights blended too), a
  morphed head becomes a still one, and a shared `osg::Geometry` is replaced in the actor's own group, never
  changed. The open rims in the plane are joined into outlines, outlines inside others dropped (the arm
  inside its sleeve), and the rest filled (ear clipping) as the burned face (`makeGoreCutFace`: char at the
  rim, meat inside, an additive glow that cools over 6 s), hung under the bone nearest the face. Each piece
  is built from its half as posed at the cut, with its own burned face, and takes what its hand holds.
- **Kept** (`JediwindCombatState::mBodyCuts`, saved as `JWCN`/`JWCB`/`JWCR`/`JWCP`). A cut is kept per
  segment as a plane in a bone's own frame and which sides stay, so `Animation::restoreJediwindBodyCuts`
  makes it again, cold, on a rebuilt or loaded body in whatever pose (`NpcAnimation::updateParts` rebuilds
  all parts of a cut body together). The player is never cut. The older whole-limb removal
  (`severJediwindLimb`, `mSeveredLimbs`, `JWSV`, `makeGoreCap`) remains only so that saves made with it
  load as they were.
- **Flying** (`GoreSystem`, one in the effect manager under the scene root; `stepGoreBody`, Jediwind design
  values). Pieces and chunks fall (627 units/s²) with a little drag, swept against the world (world,
  terrain, doors: `PhysicsSystem::castRay`) and a short probe down so they never sink; they bounce (0.3) with
  friction (0.45) and come to rest on ground flatter than about 53° when slower than 30 units/s, a piece then
  turning to lie along the ground. A piece leaves the way the blade was going, away from the cut and a
  little up, heavier pieces slower (`GoreSystem::addPiece`); chunks scatter
  (out 60-170, along the swing 0-130, up 90-230) spinning. While hot they smoke and drop embers.
- **Limp pieces** (`LimpBody` in `effects/limp.*`, `GoreSystem::addLimpPiece`; Jediwind design values). A
  piece is not one stiff thing: the cutter builds it from parts, one per body segment in it (trunk, head, upper
  arm, forearm, hand, thigh, calf, foot), each under its own node, and gives it points: the joints its parts
  hang from and those of what hangs from them, as far as they lie on the piece's side of the cut, and the
  middle of each part. Each point is a ball (1.5-6 units, by the part's size) that falls, is swept against the
  world as above and probed down; the points of one part keep their distances (the part is stiff), and parts
  that share a joint turn freely about it, so an arm folds at the elbow and an upper body's arms trail. No
  joint limits and no part-to-part contact. Steps of 1/120 s; bounce 0.1, 12% of the speed along a surface
  lost per step touched. A point in a surface is pushed straight out of it, what that or the parts' pull moves
  it is not taken for speed, and the piece as a whole grips what it lies on (`mGrip` 1.2: it stays on slopes
  up to 50 degrees), so a landed piece neither creeps nor quivers. It lies still once no point has gone
  further than 1 unit in 0.5 s on something, or after 12 s. A part is
  drawn by the rigid motion of its points since the piece was made (`getPartMatrix`: by three points when one
  is off its axis, else along its axis with the least roll).
- **Cutting pieces** (`JediwindSaberContact::slicePieces`, `MWRender::sliceJediwindPiece`). A piece that has
  lain 0.35 s and is at least 4 units in radius can be cut again by any lit blade: each stretch of the blade's
  last 0.35 s that came within 60% of the piece's radius of its middle and has left it is fitted a plane, and
  if the blade passed over 65% of where that plane meets the piece's meshes (within 6 units) the piece is
  replaced by two, each part split along the plane and keeping the points on its side, the new faces burned
  shut. Burned faces and held gear go whole to the side their middle is on.
- **Bounds of skinned meshes** (`SceneUtil::RigGeometry`). The bones' bounding spheres do not always hold a
  mesh posed from Jedi Academy's skeleton (a hand was found 38 units outside its box), so a mesh could be
  culled while in view. The box now also takes in where the vertices were when last skinned.
- **Chunks** (`makeGoreChunkMesh`). A lumpy 80-face stone, 2.4-5.6 units across, charred with orange cracks
  that glow and cool (an additive copy of about 30% of its faces), 45% of them showing raw meat.
- **Smoke and embers** (`GoreParticles`). Sprites facing the scene's camera with a lumpy smoke image made in code, lit and
  alpha blended, rising and spreading; a flying piece's trail is filled in between puffs. Embers are additive, falling. At most 900 smoke and 400 embers.
- **Limits.** 80 chunks (40 s each, ±20%) and 16 limbs (240 s); the oldest give way, and each sinks out over
  its last 3 s. Pieces are not saved: a loaded game has the body's ends but not the pieces.
- **Settings** (Jediwind page, Combat, sent with `types.Actor.setJediwindGore(self, enabled, chance,
  chunks)`): gore on (default), dismemberment chance (100%), chunks (1×, 0-3).
- **Verbose log**: `X dies of a saber cut at x y z, n chunks`, `X is cut through ... into n`, `X is not cut
  apart: <why>`, `X dies, not of a saber cut`, `a severed piece is cut in two, plane x y z`. With
  `JEDIWIND_DEBUG_SLICE=1` each mesh a cut left is checked (`... mesh "name" left sound`, or what is wrong
  with its bounds or arrays).

## Third-person camera offset

`scripts/jediwind/camera.lua` (player) moves the third-person camera to one side of the player, so a
target in front is not hidden behind the player's back. Morrowind's camera, and OpenMW's own
(`scripts/omw/camera/third_person.lua`), centre the camera whenever a weapon is drawn; OpenMW's over the
shoulder view works only with none drawn, and a saber fighter always has one drawn.

- **Settings** (Jediwind page, Camera; `SettingsJediwindCamera`): side (centre, left, right), distance to
  the side (0 to 150, default 45) and height (-60 to 60, default 0).
- **Key.** The trigger JediwindCameraSide ("Swap camera side", Controls page, unbound at first) swaps left
  and right; from centre it goes right.
- **How.** With an offset wanted, the script takes the offset from OpenMW's camera
  (`I.Camera.disableThirdPersonOffsetControl('jediwind')`) and sets `camera.setFocalPreferredOffset`
  every frame in third person and preview (OpenMW's camera centres it again on its own events), with
  transition speed 5, and at once on switching to third person. At centre and height 0 it hands the
  offset back (`enableThirdPersonOffsetControl`), so the Camera page's own settings apply as before.

## Holocrons

A holocron holds a teaching; studying one spends it. Two kinds, miscellaneous item records made by
`scripts/jediwind/sabers.lua` (`I.Jediwind.holocronRecord(kind)`, `giveHolocron(actor, kind)`): the **Jedi
Holocron**, a cube of blue light in a bronze lattice, and the **Sith Holocron**, a red pyramid banded with
black iron. The rules and numbers are `scripts/jediwind/holocronrules.lua` (no game API; tests
`JediwindHolocrons.*`).

- **Studying.** Using a holocron from the inventory (dragging it onto the character) is taken by a use
  handler for miscellaneous items (`scripts/jediwind/loot.lua`, global: `I.ItemUsage`), which sends the
  player `JediwindUseHolocron`. `scripts/jediwind/holocron.lua` (player) opens a window in the holocron's
  side's look with three teachings, one to be taken:
  - **its side**: 15 Light Side points (Jedi) or 15 Dark Side points (Sith), through `I.JediwindAlignment`;
  - **the Force**: the most Force the player can hold grows for good, by 10 (Jedi) or 15 (Sith);
  - **an attribute**: a second page lists the eight; the chosen one's base rises for good by 2 (Jedi) or 3
    (Sith), never past 100 (one already there cannot be chosen).
  The Sith holocron's Force and attribute also give 3 Dark Side points: its teachers ask a price. The
  script then asks the global script to remove the holocron (`JediwindHolocronSpent`).
- **The Force bonus** is `JediwindCombatState::mForceBonus`, added to `maxForce` each frame
  (`CharacterController::updateJediwindCombatSteps`); Lua sets it with
  `types.Actor.setJediwindForceBonus(self, bonus)`. It is not in the engine's save: `holocron.lua` keeps
  it (and the count of holocrons studied) and sends it again on load. `I.JediwindHolocron` reads and adds it.
- **The models** are made in code, like the other [props](#props).

## Saber crystals and focusing lenses

A lightsaber is a hilt, a crystal and a focusing lens. The crystal gives the blade its colour and the
wielder its gift, a constant enchantment on the saber; the lens gives the blade its form. The rules are
`scripts/jediwind/crystalrules.lua` (no game API; tests `JediwindCrystals.*`).

| Crystal | Blade | Gift |
|---|---|---|
| Kyber Crystal (unattuned) | pale grey | none; damage -15% |
| Kyber Crystal (Blue) | blue | Fortify Attack 10, Fortify Endurance 10 |
| Kyber Crystal (Green) | green | Fortify Willpower 10, Fortify Mysticism 10 |
| Kyber Crystal (Yellow) | yellow | Fortify Agility 10, Fortify Speed 10 |
| Kyber Crystal (Purple) | purple | Fortify Strength 10, Fortify Willpower 10; damage +5% |
| Kyber Crystal (Orange) | orange | Fortify Fatigue 30, Resist Fire 25 |
| Bled Kyber Crystal | red | Fortify Strength 15, Drain Personality 10; damage +20% |
| Purified Kyber Crystal | white | Fortify Willpower 10, Fortify Personality 10, Resist Magicka 15 |
| Void Crystal (not kyber) | black core, white glow | Chameleon 15; damage +10% |

| Lens | Blade | Damage | Speed | Reach | Also |
|---|---|---|---|---|---|
| Standard Emitter | as built | | | | |
| Cracked Focusing Lens | unstable: crackles with lightning | +35% | | | |
| Needle Lens | long and thin | -15% | +12% | +20% | |
| Wide-Aperture Lens | thick and heavy | +30% | -15% | +5% | |
| Shoto Lens | short | -20% | +25% | -30% | Sanctuary 10 |

- **The saber tells what is in it.** Everything is in the model path the engine already reads,
  `meshes/jediwind/sabers/<hilt>.<colour>[.<form>][.unstable[-<rrggbb>]].jwsaber`: the colour names the
  crystal (`crystalrules.parseModel`), the form and `unstable` the lens. So sabers from before crystals
  (a road encounter's `single_3.red`, the plain Unstable Lightsaber) have crystals too, and no other
  record of a saber's parts is kept. A blade of a colour no crystal gives is a Prismsaber's (`'prism'`);
  the Daedric Hatesaber is `'sealed'`. Prismsabers are told by their name as well, since a white, void or
  unattuned crystal on the Prismsaber's hilt has a model path a Prismsaber could have (`prism.lua` checks
  the name too).
- **Blade forms** (the engine). `SaberModelName::mForm` is a `Jediwind::Saber::BladeForm`: `rapier`,
  `broad` or `shoto` after the colour in the path. `buildBlade` scales a beam's length (`bladeFormLength`:
  1.25, 1.1, 0.62) and its core's thickness (`bladeFormWidth`: 0.55, 1.6, 0.9; the glow follows half way).
  The blade's line in the world is measured from the core (`findBladeLength`), so clashes, blade hits,
  trails and marks follow the form without further change. A gladius (the Hatesaber) has its own shape.
- **Items.** `sabers.lua`: `customRecord({ hilt, crystal, lens })` makes the weapon record of a
  combination on first use (name such as "Needle Saberstaff (Green)", damage, speed, reach and value from
  `crystalrules.saber`, the effects as one constant enchantment record per list of effects);
  `saberRecord(saber, colour)` now gives that record for the colours crystals give, so the Sith's red
  sabers and the Wind's blue, green, yellow and purple ones carry their crystals' gifts. Crystals and
  lenses are miscellaneous items (`partRecord(kind, id)`, `givePart`), told apart by their models
  (`crystalrules.partOfModel`), so a player script knows them without asking the global script.
- **Bonding.** A kyber crystal is found colourless. **Attune** (40 Force, all spent) bonds the one in the
  saber with its wielder: blue for the fighter, green for the adept, yellow for the quick and watchful
  (`crystalrules.callings`: Strength + Endurance + the best weapon skill; Willpower + Intelligence + the
  best school of the Force; Agility + Speed + the best of Sneak, Acrobatics, Security, Short Blade and
  Marksman; ties go to blue, then green); purple for one with 40 points of each side; and for one who
  walks the dark side (-75 or lower) it will not bond: it bleeds red, with 5 Dark Side points.
- **Bleeding and healing.** At an alignment of -25 or lower any kyber crystal but a bled one can be
  **bled** red (5 Dark Side points, counted as power); at +25 or higher a bled crystal can be **healed**,
  and comes back white (5 Light Side points). `crystalrules.rites` says which are offered and why not.
- **The Saber tab.** The inventory has a sixth category button, Saber. With it chosen the item view gives
  way to a panel (`SaberBox`, `SaberView`) that `MWGui::InventoryWindow::rebuildSaberBench` fills from
  rows: titles, wrapped text, and item rows (an icon, a name in the part's colour, a line of detail and
  a button). The rows come from Lua (`ui._setJediwindSaberBench(rows)`,
  `WindowManager::setJediwindSaberBench`); a button sends its action back
  (`LuaManager::jediwindSaberBench`, the event `JediwindSaberBench`; `open` when the tab is chosen).
  `scripts/jediwind/saberbench.lua` (player) builds the rows twice a second while a menu is up: the saber
  in hand, else the first carried (Next goes through the others), its crystal with what it does and the
  rites offered, its lens (Remove), and the crystals and lenses carried, each with Install. A change is
  asked of the global script (`JediwindModifySaber`): it takes the part from the inventory, gives back
  the one replaced (a saber always keeps a crystal; the standard emitter is no item), swaps the saber for
  the new combination's record with the hilt's wear, and answers `JediwindSaberModified`; the script puts
  the saber back in hand if it was. A Prismsaber shows Tune (its own window); the Hatesaber cannot be
  opened. `JEDIWIND_DEBUG_UI` containing `saber` opens the inventory on this tab (tests).

## Starwind's lightsabers

With Starwind loaded, its lightsabers (and any other mod's on the same meshes) are Jediwind's on their own hilts.
`starwindsaberforge.lua` (LOAD) changes the records in place by the rules in `starwindsabers.lua`: ids, names, icons,
speed, reach, weight and value stay, so whoever carries, sells or seeks one has the same item.

- **Model path.** A saber name with a directory in it is a mesh: `jediwind/sabers/lg/weapon/l_bl_cl.blue.jwsaber` is
  `meshes/lg/weapon/l_bl_cl.nif` with Jediwind's blade (`isHiltMesh`, `buildMeshHiltSaberModel`). Everything that
  reaches more than 40 units from the grip is blade and is taken off, as are the flat sprites of its glow. The new blade
  is as long as the old one. One drawn equally far both ways makes two blades, from the hilt's two ends; a pike's haft stays.
- **Weapon type.** Two-handed single sabers become one-handed ones of the same skill, so that styles and a second saber
  in the off hand work. Double-bladed sabers and pikes use the staff style.
- **Crystals.** The blade's colour says which crystal is in it, and the record gets its gift and its damage factor (red
  +20 %) in place of Starwind's Turn Undead. Silver is a purified crystal, the dark ones a void crystal. The Saber tab
  changes crystal and lens as in any saber: `crystalrules.hiltOfRecord` gives the hilt's own numbers, the name gets
  the new colour word, the icon is Starwind's for the colour where it has one. `recordIds['source.<id>']` remembers the
  record a modified saber came as, and with its first crystal and no lens it is that record again. Starwind Enhanced's
  crystals can be installed (cyan as blue, violet as purple).
- **Scripts.** Starwind's saber scripts only play sounds in place of Morrowind's draw sounds; they are taken off.
- **The joke saber** (`dildosaber.nif`, also what Bound Longsword conjures) has a blade of no crystal's colour and
  cannot be opened. The electroblades are not lightsabers and are left alone.
- **Skills and names.** Starwind calls Blunt Weapon "Lightsabers"; where that skill's name has "saber" in it, Jediwind's
  own sabers are blunt weapons too. Ids are the same under any name, so nothing else depends on this. The Saber tab, the
  Force powers' descriptions and the Force trainer use the names of the game loaded (Will, Constitution, Psionic Force Powers).

## Starwind's interface and its one pool of Force

The Starwind total conversion is told by its masters (`Jediwind::Rpg::isStarwind`: a `StarwindRemastered*.esm` among the
content files), so it does not matter how the game is started, and Morrowind with Starwind encounters stays Morrowind.
Scripts see it as `core.jediwindStarwind`.

- **Texts.** The engine puts `starwind` before the player's languages, so a key in `l10n/Jediwind/starwind.yaml` wins over
  `en.yaml`'s, in the HUD, the windows and the settings alike. A test (`JediwindStarwind.itsTexts...`) fails when a text
  of `en.yaml` uses a Morrowind name that has no Starwind version. Attribute, skill and effect names in running
  text come from the game's own records where the text has a place for them.
- **HUD and character window.** Hit Points, Force and Stamina; no Magicka. The look is the same (`hud.lua`, `StatsWindow`).
- **One pool.** Starwind's Magicka is called the Force: its abilities, potions and drains use it. The player's
  Magicka and Jediwind's Force are therefore one pool, whose most is the sum of both (Intelligence, Will, Psionic Force
  Powers, holocrons, Fortify effects). Magicka stays the stat that is saved and that Morrowind's rules see;
  `mForceShare` is what the Force adds to its base. `CreatureStats::uniteJediwindForce` makes the two equal again, every
  frame, around a cast and after a rest, by adding up what was spent from or added to either since the last time.
  It refills at the Force's rate, with its pause after a power or a cast, and not while Magicka is stunted.
  Everyone else keeps two pools.

## Props

Holocrons, crystals and lenses have no mesh files: an item record names a prop,
`meshes/jediwind/props/<kind>[.<rrggbb>].jwprop` with kind `holocron_cube`, `holocron_pyramid`, `crystal`
or `lens`, and the scene manager builds it (`components/jediwind/props/propmodel`,
`Jediwind::Props::loadPropModel`, beside the `.jwsaber` case in `components/resource/scenemanager.cpp`):
a body that glows in the colour (an unlit share of its material; a crystal keeps more of the scene's
light so its facets show) and, for all but the crystal, lit metal parts: the cube's twelve edges and a
diamond on each face, the pyramid's edges and two bands, the lens's ring. Each rests on the ground at its
origin and is a few units across. Their inventory icons (and the sabers' for the new crystal colours)
are drawn by `jediwind/tools/make-item-icons.ps1` (System.Drawing shapes; no picture is read).

## Finds

`scripts/jediwind/loot.lua` (global) puts holocrons, crystals and lenses in the containers of dungeons;
the rules are in `holocronrules.lua`.

- **Where.** A dungeon cell is an interior (not a courtyard under the sky) where resting is legal, with a
  name. The first container of such a cell to come into play (`onObjectActive`) rolls the whole cell,
  once; the save keeps which cells were rolled. A container takes part if it is nobody's (no owner, no
  faction), not a plant and has room.
- **How often.** By what the container is called: chests 10%, urns, remains and furniture 4%, crates,
  barrels and sacks 1.5%, anything else 2%; doubled in a [lair](#lairs).
- **What.** A holocron 30, a crystal 40, a lens 30. A lair's holocrons are its side's 85 times in 100,
  elsewhere one side as often as the other. Crystals are mostly colourless kyber (52 in 100; the Sith's
  lairs hold a third bled ones and never a healed one); lenses about evenly.
- **Leaders.** A lair's leader carries a holocron of their side 35 times in 100
  (`encounterworld.lua`, `holocronrules.leaderHolocron`), and every saber of the two orders holds its
  crystal, to be taken out of it at the Saber tab by putting another in.
- **Console.** `I.JediwindLoot.fill(cell, always)` rolls a cell again (with `always`, every container
  gets a find); `I.Jediwind.giveHolocron`, `givePart` and `giveCustom` give the things themselves.

## Two sabers

A fighter with a single-bladed lightsaber in the weapon hand, a second one in the pack and nothing in the
shield hand may light the second in the off hand. Their style is then `SaberStyle::Dual`
(`withOffhandSaber`), which has Jedi Academy's own stance (`BOTH_SABERDUAL_STANCE`), swings and
transitions (`BOTH_A6_*`, `BOTH_T6_*`), parries (`BOTH_P6_*`), run and specials.

- **State.** `JediwindCombatState::mOffhandSaber` is the record chosen for the off hand; Lua sets it with
  `types.Actor.setJediwindOffhandSaber(actor, recordId or nil)` and reads it with
  `getJediwindOffhandSaber`. `jediwindOffhandSaber(actor)` (`mwmechanics/jediwindsaberfx`) returns the item
  while the conditions above hold; if the chosen saber has gone to the weapon hand, the other one takes
  its place, so swapping hands keeps the style.
- **Drawing it.** `NpcAnimation` attaches the second saber to the left hand; the scene driver aims it along
  Jedi Academy's left-hand blade. Its blade has its own trail, light, wall marks, clashes and hits
  (`actors.cpp` runs the blade pass for both).
- **Player.** The style key cycles fast, medium, strong and, with a second single-bladed saber in the
  pack, two sabers (`controls.lua`); the choice is saved.
- **NPCs.** `dualwielder.lua` lights a second saber for any NPC who carries one. Road encounters give one to
  some of the higher ranks (`encounterrules.offhandSaber`: rank 2 fifteen in a hundred, rank 3 a third;
  never beside a staff).

## Blaster bolts and deflection

Jediwind has its own blasters, for games without any (Morrowind): `meshes/jediwind/blasters/pistol.jwblaster`
and `rifle.jwblaster`, crossbow-type weapon records made at run time, loaded with power cells (bolt-type
ammunition, the `cell` prop). The guns are Jedi Academy's (the Bryar pistol and the E-11 rifle), read from
the user's own installation (`components/jediwind/saber/blastermodel`), like saber hilts.

- **Hold.** A held Jediwind blaster always gets the pistol or rifle poses of [Blasters](#blasters), whatever
  `ranged weapons as blasters` says. In first person, where Morrowind's crossbow animation plays, the grip
  node lays the gun along the crossbow's stock instead (`nativeGunGrip` in `npcanimation.cpp`).
- **Bolts.** A shot leaves the muzzle tag as a short bolt of light at 4200 units a second, with no gravity,
  a light, Jedi Academy's fire sound and muzzle flash, and its impact effect where it lands
  (`weaponanimation.cpp`, `ProjectileManager`, `mwmechanics/jediwindblaster`). Blaster hits do not bleed and
  leave no ammunition in the body.
- **Deflection** (`components/jediwind/combat/deflect`). Anyone, player or NPC, with a lit lightsaber drawn
  who is on their feet may meet a projectile that would have hit them, if it comes from the front (two
  sabers and a staff reach a little past the side). The chance is 75 + 0.25 x weapon skill (40 + 0.6 x until 2026-12-13, when a novice turned too few), +10 with two
  sabers or a staff, halved in the middle of an attack, x0.6 below a quarter fatigue, between 5 and 100.
  Meeting one costs half a block's fatigue and plays the parry on the side the shot came in.
    - A **blaster bolt** is turned back toward whoever fired it, within a spread that shrinks with skill
      (0.6 to 0.03 radians). It is then the defender's shot: it always hits what it reaches and does the
      blaster's damage. A turned bolt can be turned again.
    - An **arrow, bolt or thrown weapon** is cut out of the air.
    - What counts as a blaster bolt: a shot from one of Jediwind's blasters, and, while
      `ranged weapons as blasters` is on (Starwind), a shot from any bow or crossbow record.
- **Not kept in a save:** that a bolt in flight was turned. One saved in that tenth of a second flies on as
  an ordinary shot of its new owner.

## Blasters for archers

With `[Jediwind] blasters for archers = true` (the default) and `ranged weapons as blasters` off,
`scripts/jediwind/blasters.lua` exchanges the bows and crossbows of NPCs for blasters as they come into
play; rules in `blasterrules.lua`.

- **What.** Short bows become pistols, other bows and crossbows rifles, named after the material ("Steel
  Blaster Rifle"), with the weapon's weight, value, condition and damage (a bow's damage is that of a good
  draw, as a blaster cannot be drawn). Arrows and bolts become power cells of the same damage, and an
  archer short of ammunition is given cells up to twenty.
- **Who is left alone.** The player, the dead, creatures, anyone who sells weapons, and anyone carrying a
  bow, crossbow, arrow or bolt that is enchanted, scripted or looked for by a quest. Such a person keeps
  everything, plain bows too. Thrown weapons are never exchanged. Bows lying in the world or in
  containers stay bows.
- **Quest items.** Two guards, both applied:
    1. A list of the bows and arrows that the scripts and dialogue of Morrowind, Tribunal and Bloodmoon
       test, count or take (`blasterrules.protected`): Auriel's Bow, the Bow of Shadows, the Bonebiter Bow,
       Carnius's steel longbow, the Daedric long bow (Golena Sadri's script takes hers), and the arrows
       `ebony arrow_sadri`, `bm_arrow_riekling_uni`, `steel arrow_carnius`, `silver arrow_thirsk_*`.
    2. At run time `core.jediwindScriptsUseItem(id)` reads every script, dialogue result and dialogue
       condition of the loaded game files (mods included) for the item
       (`components/jediwind/combat/questitems`): any mention counts except a line that only adds the item.
- **Checked against the data.** All 103 bow, crossbow, arrow and bolt records of the three games were
  searched for in every script and dialogue record. Left exchangeable on purpose: `steel crossbow`,
  `steel longbow`, `steel arrow`, `steel bolt` (only the developers' `testPlayerStats` adds them) and
  `bonemold long bow`, `dire viperarrow` (only given to an assassin, never checked).

## What a shot does where it lands

Code: `EffectDetail::World` in `components/jediwind/effects/effectinstance`, `effectshader`, `scorchmarks`;
`RenderingManager::spawnJediwindShotEffect`; `jediwindShotImpact` in `jediwindblaster.cpp`.

- **The effect** is the installed `.efx` of the gun's hit (a mod's copy wins), drawn in world detail
  ([formats.md](formats.md), "Effects"): flash, streaks, glow on the wall, smoke, sparks, explosions that
  play their images. Until 2026-12-13 only its sprites and tails were drawn, at half size, smoke as white
  glows (its image was not found), and the sparks' gravity pulled them back into the wall.
- **On the world** the drawn surface is looked for 24 units before and behind where the bolt met the
  collision shape, as for saber burns, and the effect faces out of it. Sparks with `usePhysics` bounce off
  that surface and off the floor below (one ray down when the shot lands; not off anything else).
- **Scorch marks** (`ScorchMarks`, the effect's `Decal`) are cut out of the triangles drawn there. They are
  lit like the wall, go with a door or activator, stay 45 s, the last 6 fading, at most 192 at once, and
  are not saved. On a see-through surface a mark is drawn right after that surface.
- **On a body** the effect's axis is the way the bolt came, and no mark is left.
- **Near the camera** what flies fades out, so a hit at arm's length does not fill the view. Muzzle flashes
  are played the same way at half size.
- **Not drawn:** `Light` (a flash in the bolt's colour stands in), `CameraShake`, `Flash`, `ForceFeedback`.

## Jedi Academy's guns and shooting

The eleven projectile guns of Jedi Academy are items of Jediwind's, and the player fires them the way
Jedi Academy does, not the way Morrowind fires a crossbow. Code: `components/jediwind/weapons/`
(`gun`: the rules; `weapondata`: `ext_data/weapons.dat`; `md3file`, `viewweapon`: the first-person
models), `apps/openmw/mwmechanics/jediwindblaster.cpp` (firing, impacts, splash),
`CharacterController::updateJediwindGun` (the trigger), `NpcAnimation::updateJediwindViewWeapon` (the gun
in view), `ProjectileManager` (the bolt in flight), `scripts/jediwind/gun.lua` (second trigger, loading).

- **The guns.** `pistol` (Bryar), `dl44`, `rifle` (E-11), `disruptor`, `bowcaster`, `repeater`, `demp2`,
  `flechette`, `rocket`, `concussion`, `tusken`. Each is a crossbow-type weapon record whose model is
  `meshes/jediwind/blasters/<gun>.jwblaster`; `I.JediwindBlasters.giveBlaster(actor, '<gun>')` makes one
  with power cells (`blasterrules.kinds`). Left out: the thermal detonator, trip mine and detonation pack,
  the stun baton, and the picture of the disruptor's scope (the view narrows, with nothing drawn over it).
- **From the install.** At run time, never shipped: each gun's block in `ext_data/weapons.dat` gives its
  first-person model, barrel count, the time between shots for both triggers, muzzle effects and the sound
  of taking it up (`Weapons::installedGun`). The file holds no speeds, damage or spread: those are
  written in `gun.cpp` from how the guns behave in play (speeds are Jedi Academy's units times 2.15).
- **Starwind's blasters** keep their own meshes, icons, names and records, and fire as these guns. A model path
  `meshes/jediwind/blasters/<gun>.<hold>/<mesh>.jwblaster` is the game mesh `<mesh>.nif` that fires as `<gun>`
  (`saber/blastermodel.hpp`; `.view` after the hold for first person). `gunMeshFrame` turns the mesh into a
  gun's axes: the hold (`crossbow`, `bow`, `flipped`) says roughly how it lies in its file, and the barrel is
  levelled along the direction most of its long edges share, as Starwind's rifles point 15 to 30 degrees down.
  `gunforge.lua` (LOAD) gives the records these paths by the list in `starwindguns.lua`, which covers Starwind,
  Starwind Enhanced and Guns and Gear. Pistols become crossbows to Morrowind and pistol cells bolts, so any
  cell fits any gun; `gun.lua` loads Starwind's cells too, never grenades or fuel. Repeaters and flechette guns
  do less with each bolt (`M.damage`). Grenade launchers, the flying droids' guns and test weapons stay as they
  are. With Starwind - FPS Overhaul loaded nothing is changed: that mod fires the guns itself.
- **The trigger** (`Weapons::Trigger`, player only). A drawn gun fires in the frame attack is pressed and
  again every fire time while it is held. The block key (mouse 5 or Y unless rebound) is the second
  trigger: the gun's other way of firing. Modes that charge (Bryar and DL-44 second trigger, bowcaster,
  disruptor and DEMP 2 second trigger) fire when let go, with more damage, bolts or cells the longer they
  were held. An empty gun clicks once a pull. Morrowind's wind-up and release never start for such a gun.
- **The shot.** `MWMechanics::jediwindFireGun` takes the cells, sends each bolt along the line of sight
  (`Weapons::shotDirection`: the mode's spread plus up to 2.5 degrees for low Marksman, or a fan of bolts),
  from beside the eye in first person and from the muzzle otherwise (`World::launchJediwindShot`, which
  also lands a shot fired with the muzzle against something). A bolt carries its `Weapons::Shot`: speed,
  fall, colour and size (`bolt.<rrggbb>-<length>-<width>.jwblaster`), damage in the item's own, splash
  radius, sounds and effects. The player's bolts hit what they touch with no roll to hit; damage is the
  weapon's and the cell's as Morrowind counts it (armour, skill use and crime as for any arrow). Shots
  that burst (repeater orb, DEMP 2 charge, flechette charges, rocket, concussion) hurt everyone in the
  radius, falling to a quarter at the edge, the shooter at half; they cannot be turned back by a saber.
- **In first person** the gun is Jedi Academy's own first-person model (MD3, with the 1024-pixel textures
  where the outside model has 512), placed by its `_hand` model's `tag_weapon` in Jedi Academy's view
  space and drawn fixed to the eye with a 62 degree field of view. Morrowind's first-person arms are not
  drawn while it is up. It bobs with the walk, kicks with each shot and comes up when drawn
  (`Weapons::viewOffset`). `JEDIWIND_VIEW_GUN="fov scale forward left up"` overrides the placement (tests).
  Drawing a gun puts the view in first person and putting it away gives back the view it was drawn in
  (`gun.lua`, at those two moments only, so the view key still works; Jediwind settings, Guns, "First
  person with a gun drawn", on by default).
- **The crosshair** (`Weapons::crosshairMark`, `MWMechanics::jediwindGunCrosshair`,
  `WindowManager::showCrosshair`, `HUD::setJediwindGunCrosshair`). While the player has a gun drawn,
  Morrowind's crosshair gives way to the gun's (`textures/jediwind/gun_crosshair.png`, Jediwind's own,
  white, tinted in code), wherever Morrowind would show its own. Every frame the camera's line of sight is
  followed for 12000 units against the scenery, doors and bodies (`jediwindPlayerSight`): the crosshair is
  opaque white over the scenery and the dead, **red** over someone in a fight with the player or who would
  attack on sight (`MechanicsManager::isAggressive`), **green** over anyone else alive. `gun.lua` writes
  the power cells loaded beside it (red when too few for the trigger held) and a bar under it while a shot
  charges (Guns, "Power cells by the crosshair").
- **Aim.** In first person the bolt leaves from beside the eye but is sent to the point the crosshair rests
  on (`Weapons::convergedAim`), so what the crosshair is on is what is hit; nearer than 120 units, or with
  that point well off the line, it flies straight ahead.
- **The scope.** While the disruptor's second trigger is held to charge (`FireMode::mScope`, 22 degrees),
  the view narrows to it (`gun.lua`, eased), the gun is not drawn, and the mouse turns the view as much
  slower as the view is narrower (`MouseManager`). Letting go fires and gives the view back. Jedi Academy
  switches its scope on and off with the second trigger and fires with the first; here it is one hold.
- **Glancing bolts.** A bolt of the bowcaster's second trigger glances off the scenery up to three times
  (`FireMode::mBounces`, `Weapons::bounceVelocity`, `ProjectileManager::processHits`), with sparks where
  it does, and bursts on the next thing or on anyone it meets.
- **Seeking rockets.** The launcher's second trigger sends a rocket after whoever the crosshair was on as
  it left (`FireMode::mHoming`, 2.4 radians a second; `Weapons::homeToward`, `jediwindPlayerMark`,
  `ProjectileManager::moveProjectiles`). With nobody under the crosshair, or once its mark is dead, it
  flies straight. Not saved: a loaded rocket has no mark.
- **The guard before the bolt lands.** As in Jedi Academy, a fighter whose blade is free does not wait for
  a shot to arrive. Every frame each projectile in flight looks for lit lightsabers within 550 units that
  it is coming at from inside the deflection arc, passing within 90 units (`jediwindShotIncoming`,
  `deflectPoseWanted`); their blade goes to the guard for where it will land (`mDeflectPoseFrom`) in
  0.05 s (`sDeflectPoseBlend`, against a parry's 0.18) and is free for the next after `deflectPoseHold`:
  0.3 s at skill 0, 0.15 at 60, 0.05 from 100 (Jedi Academy's three defence levels; Duel Mode uses 75).
  The guard on impact snaps and frees the same way (`mShotGuardHold`). Not while attack is held or a
  swing is under way. Whether the bolt is turned is still decided when it lands.
- **NPCs: Jedi Academy's gunner** (`components/jediwind/combat/gunner.hpp`, wired in `AiCombat::attack`;
  setting `jedi academy duel ai`). The behaviour of that game's troopers at the middle difficulty, written
  anew from a description of how they act; none of its code is used. Morrowind's bow attack still plays
  the shot, so the quickest pace is that animation's (about 2 s between rifle shots in game, against
  Jedi Academy's 0.75).
  - *Aim.* They aim at where the enemy is, never ahead of it, and their bolts fly at half speed
    (`sGunnerBoltSpeed`), so a moving target is missed. A bolt that touches hits: there is no roll
    against Marksman (`Shot::mCertain`).
  - *Spread.* A running aim starts 6 to 24 under the aim stat (1 to 5 by Marksman; 10 to 30 under for
    Marksman below 25) when the enemy is first seen, and every 0.7 to 1.7 s gains 2 in sight, loses 1 out
    of it, floor -30. A rifle's shot leaves the line by up to 0.5 + (6 - aim) × 0.25 degrees each way
    (7.25 at -21, 1.25 at 3); pistols and the repeater have their own (`gunnerSpread`,
    `JediwindCombatState::mGunnerSpread`, applied in `WeaponAnimation::releaseArrow`).
  - *Pace.* First shot 0.5 to 2.5 s after sighting. Then one shot each 0.75 s ± 0.15 (rifle, pistols,
    bowcaster, DEMP2), 1 s (flechette, disruptor), 1.8 s (concussion), 2 s (rockets); the repeater fires
    bursts of 3 to 10 with a 1 s pause.
  - *Ground.* They stand and shoot: no side steps, no charge. One in four kneels (Morrowind's sneak
    stance) for 5 to 10 s where it stops, and stands for 2 s when hit. With the enemy within 275 units it
    backs away for 0.5 to 1 s, facing it, thinking again every 1 to 6 s. With a gun
    whose shot bursts (rockets, the concussion rifle) it holds its fire while its own blast would reach it
    (`gunnerBlastReach`) and keeps backing away; after 3 s of that (`sGunnerBlastPatience`) it shoots all the
    same. Out of sight of the enemy it
    stays put for 3 to 7 s, then goes after it.
  - *Hit*, its flinch drops the gun arm; it is over after 0.6 s (`sGunnerFlinchTime`) and the gun is up again.
  - *Not carried over:* squads, cover points, alert spreading, fleeing from grenades, surrender when
    disarmed, alt-fire.
- **Not saved:** a bolt in flight is loaded as its gun's plain shot.
- **Lua:** `types.Actor.setJediwindAltFire(self, held)`, `types.Actor.getJediwindGun(actor)`.

## Jediwind's classes and birthsign

Three records of Jediwind's own are added to any game as it loads (`MWWorld::ESMStore::setUp`, from
`components/jediwind/rpg/chargen`), unless the game already has records of those ids. They are not in any
content file, so a save needs nothing extra.

- **Force User** (`jediwind_force_user`): the Force first. Magic; Willpower and Agility. Major: Mysticism,
  Long Blade, Acrobatics, Unarmored, Restoration. Minor: Athletics, Spear, Marksman, Alteration,
  Hand-to-hand. Mysticism sets the Force powers' levels and, with Willpower, the Force pool.
- **Duelist** (`jediwind_duelist`): the blade first. Combat; Agility and Strength. Major: Long Blade, Spear
  (a saber staff), Acrobatics, Athletics, Hand-to-hand (kicks). Minor: Mysticism, Short Blade, Block, Light
  Armor, Marksman. Weapon skill, Agility and Strength set swing speed, parries and saber locks.
- **The Balance** (`jediwind_balance`), a birthsign: the ability Poise of the Balance (Fortify Willpower 15,
  Agility 10, Mysticism 10), and every deed counts half as much again for the light or the dark side
  (`scripts/jediwind/alignment.lua`: `add` multiplies by `boost()`, 1.5 under this sign, and rounds; so
  1 point becomes 2, 2 become 3, 10 become 15). The birthsign window says so in a line under the ability
  (`MWGui::BirthDialog`), since it shows nothing else of a sign.
- Pictures (drawn with ImageMagick from shapes, nothing taken from a game):
  `textures/jediwind/birthsign_balance.png`, `textures/levelup/jediwind_force_user.dds`,
  `textures/levelup/jediwind_duelist.dds`.
