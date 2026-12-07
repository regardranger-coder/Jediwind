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
  retarget/retargeter       Skeleton, Profile (text format), Retargeter (immutable binding), Pose
  retarget/ghoul2source     GLA -> Skeleton, GlaSampler (per-actor scratch buffers)
  retarget/nifskeleton      NIF NiNode tree -> Skeleton
  retarget/scenedriver      AnimationLibrary, findSceneBones, SceneDriver (per-actor OSG update callback)
components/vfs/pk3archive   VFS::Archive implementation over ZipFile
apps/openmw/mwrender/jediwindanimation   shared library/retargeter cache, createDriver()
apps/jediwind_inspect       CLI diagnostics: GLA, GLM, cfg, NIF skeletons, VFS listing and hex dumps (console only)
files/data/jediwind/retarget/*.jwprofile   built-in retarget profiles (installed to resources/vfs)
```

## Integration points in upstream code

| File | Change |
|---|---|
| `components/CMakeLists.txt` | new component dirs, `pk3archive` in vfs |
| `apps/openmw/options.cpp` | `jedi-academy`, `jedi-academy-autodetect` |
| `apps/openmw/main.cpp` | forwards the options to the engine |
| `apps/openmw/engine.{hpp,cpp}` | `setJediAcademy`; mounts PK3s in `prepareEngine` before the regular archives |
| `files/data/CMakeLists.txt` | installs the `.jwprofile` files |
| root `CMakeLists.txt` | `BUILD_JEDIWIND_INSPECT` |
| `apps/components_tests/CMakeLists.txt` | Jediwind tests |
| `apps/openmw/mwrender/animation.{hpp,cpp}` | per-actor driver, `playJediAcademy`/`stopJediAcademy`, update at the start of `runAnimation` |
| `apps/openmw/mwrender/npcanimation.cpp` | records the actor's skeleton model for binding |
| `apps/openmw/mwlua/animationbindings.cpp`, `files/lua_api/openmw/animation.lua` | Lua API |
| `apps/openmw/engine.cpp` | `JEDIWIND_AUTOSCREENSHOT` / `JEDIWIND_AUTOQUIT` diagnostics |
| `components/sceneutil/skeleton.hpp` | `markBoneMatricesDirty()` so skinning sees poses written after the update traversal |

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
