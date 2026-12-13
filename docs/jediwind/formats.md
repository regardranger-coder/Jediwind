# File formats

Everything here was implemented independently, from observation of the user's own retail files and from general public knowledge of the ZIP format. See [provenance.md](provenance.md). Each claim lists the measurement that verifies it. All integers are little-endian.

## PK3

PK3 is a standard ZIP archive. Supported: stored (0) and deflate (8) entries, read as raw deflate via zlib. Rejected with `FormatError`: multi-disk archives, ZIP64, encryption, unknown methods, inconsistent local headers, CRC mismatch, entries larger than 512 MiB, and an EOCD whose comment does not end exactly at EOF. Backslashes in names become `/`.

Retail: `GameData/base/assets0.pk3` … `assets3.pk3` all open, and every entry the tests touch matches its CRC.

## GLA (`2LGA`, version 6)

| Offset | Field |
|---|---|
| 0 | ident `2LGA` (u32 `0x41474C32`) |
| 4 | version (6) |
| 8 | name[64] |
| 72 | scale (f32; retail 0.64) |
| 76 | numFrames |
| 80 | ofsFrames |
| 84 | numBones |
| 88 | ofsCompBonePool |
| 92 | ofsSkel |
| 96 | ofsEnd |
| 100 | bone offset table: `numBones` × i32, **relative to byte 100** |

**Bone record:** name[64], flags u32, parent i32, BasePose 3×4 f32, BasePoseInv 3×4 f32, numChildren i32, children i32[numChildren]. Parents are not guaranteed to have a lower index than their children: retail bone 52 (`face`) is a parent of lower-indexed bones. The decoder therefore validates the hierarchy for cycles and child/parent consistency, and walks it in topological order.

**Frame table:** `numFrames × numBones` 24-bit indices into the pool.

**Compressed bone pool:** 14 bytes per entry, as 7 × u16:

- quaternion `w, x, y, z = u16 / 16383 − 2`;
- translation `t = u16 / 64 − 512`.

16383 is the divisor that minimises the mean quaternion-norm error over the whole retail pool. The decoder renormalises after decoding.

**Composition:** the stored transforms are **parent-relative**. With `T_b` the decoded 3×4 transform of bone `b` and `C` its accumulated transform, the decoder walks the hierarchy parents first:

```
C_root = T_root
C_b    = C_parent(b) · T_b
model_b = C_b · BasePose_b
```

`BasePose_b` is the bone's bind pose from the bone table. `GlaFile::toModelSpace` does this; the unit test `JediwindGla.childInheritsParentTransform` checks that a turn on the root carries its children.

Bind pose height (measured with the retail file): the bind pose stands with its feet (`ltalus`, `rtalus`) at z = 7.47 and the pelvis at 35.59. In `BOTH_STAND1` frame 0 the feet are 27.29 units lower and the pelvis 26.78 lower. Every animation shares that lower floor, so heights in the animations must be measured from it rather than from the bind pose (see the ground line in retargeting.md).

### Earlier misreading (corrected)

Until 2026-12-07 the decoder used `model_b = T_b · BasePose_b`, i.e. it treated each stored transform as absolute. Under that reading joint *positions* still lined up with the hierarchy, but the skeleton barely moved: the `BOTH_RUN1` thigh swung 0.3° instead of 85°, which showed in game as a near-static A-pose with only the hands flicking. It also made bone rotations look unrelated to joint motion, which this page used to report as the "continuity" and "rotation" findings, and the retargeting profiles were built to avoid bone rotations because of it.

With parent-relative composition both findings disappear: a bone's decoded rotation change matches the turn of the line to its child joint (in `BOTH_A7_BR_TL`, rotation 121.2° against an aim change of 121.1°), and a stick-figure render of the decoded motion (`JediwindRetailRetarget.writesStickFigures`, see [testing.md](testing.md)) shows a real run cycle and real saber swings.

The diagnostic `JediwindRetailRotation.boneRotationConventionAgainstJointPositions` still prints the per-bone comparison. The regression test `JediwindRetarget.aimFollowsSourceJointPositionsNotBoneRotation` remains valid for what it checks (aim direction comes from joint positions); see [retargeting.md](retargeting.md) for how twist is now taken.

The hierarchy is also not anatomical: the hand and fingers are children of `rradius`; eyes, eyebrows and lips are children of `face`, itself a child of `cranium`; there are twist bones (`rhumerusX`, `rradiusX`, `lfemurX`); and `ltail`/`rtail` hang off the femurs.

Retail `_humanoid.gla`: 53 bones, 21376 frames, 599570 pool entries.

## GLM header (`2LGM`, version 6)

| Offset | Field |
|---|---|
| 0 | ident `2LGM` (u32 `0x4D474C32`) |
| 4 | version (6) |
| 8 | name[64] |
| 72 | animName[64] |
| 136 | animIndex |
| 140 | numBones |
| 144 | numLODs |
| 148 | ofsLODs: absolute offset of the first LOD (see GLM geometry) |
| 152 | numSurfaces |
| 156 | absolute offset of the first surface hierarchy entry |
| 160 | ofsEnd |

The header is 164 bytes.

**GLA resolution.** `animName` is an engine-relative path without an extension, for example `models/players/_humanoid/_humanoid`. It often points into a *different* directory from the GLM, so it must not be resolved relative to the GLM. `resolveGlaReference` prefixes `jediacademy/`, appends `.gla` and normalises the result. A name that starts with `*` (retail saber hilts use `*default`) or is empty means "no skeleton": rigid model.


## GLM geometry (version 6)

Established against the user's retail files with `jediwind-inspect dump` and `glm` (console output only), on the saber hilts (`models/weapons2/saber*/*.glm`) and character models (`models/players/*/model.glm`). Every value below is confirmed by structural checks over all of those files (`JediwindRetail.glmGeometryDecodesForAllHiltsAndCharacters`): every offset lands inside the file and in order, every triangle index is in range, the normals of drawable surfaces are unit length (apart from the exact zeros noted below), and texture coordinates stay inside a small range.

Header fields that were unread before: **148** is the absolute offset of the first LOD, and **156** is the absolute offset of the first hierarchy entry.

**Surface hierarchy.** At 164 is a table of `numSurfaces` i32 offsets, relative to the start of that table. Each entry:

| Offset | Field |
|---|---|
| 0 | name[64] |
| 64 | flags (bit 0 = tag; character models also use bit 1 on some surfaces) |
| 68 | shader[64], a texture path or `[NoMaterial]` |
| 132 | shader index (runtime slot, ignored) |
| 136 | parent surface, -1 for the root |
| 140 | numChildren |
| 144 | children, i32 each |

**LODs.** Each LOD starts with an i32 end offset relative to the LOD start, so the next LOD starts at `lod + end`. A table of `numSurfaces` i32 surface offsets follows, relative to the start of that table (`lod + 4`). Surfaces are stored in hierarchy order.

**Surface** (40-byte header; offsets relative to the surface start):

| Offset | Field |
|---|---|
| 0 | ident |
| 4 | index of this surface |
| 8 | offset back to the file header (negative) |
| 12 | numVerts |
| 16 | ofsVerts |
| 20 | numTriangles |
| 24 | ofsTriangles (40 in every retail file: triangles follow the header) |
| 28 | numBoneReferences |
| 32 | ofsBoneReferences (i32 each) |
| 36 | ofsEnd |

Triangles are three i32 indices. A vertex is 32 bytes: normal (3 f32), position (3 f32), a packed u32 of bone influences, and four u8 weights. After all vertices come `numVerts` texture coordinates (2 f32). The rigid builder uses `1 - v` for hilts; character meshes show their textures upright with v as stored (Kyle, compared in game both ways).

**Bone weights.** Established against retail characters (every multi-bone vertex's weights add up to exactly 1023). In the packed u32:

| Bits | Meaning |
|---|---|
| 0-19 | four 5-bit slots, slot i at bits 5i..5i+4: indices into the surface's bone references |
| 20-27 | the two high bits of each 10-bit weight, weight i at bits 20+2i, 21+2i |
| 30-31 | number of influences − 1 |

Weight i is `(high_i << 8 | byte_i) / 1023`. The last influence's weight is what the others leave. Hilts store `0x00300000`: one influence, slot 0, high bits 3, byte 255 (weight 1023). Example from Kyle: `0x403000a6` with bytes 50, 205 is slots 6 and 5 with weights 818 and 205 (/1023). Bone references index the GLA's bones directly (the header's bone count is the GLA's, 53 for `_humanoid`). The vertex positions are in the GLA's bind model space, so the skinning transform of bone b is (posed model frame of b) × BasePoseInverse(b). Over the 51 humanoid characters, 45% of the vertices have one influence, 46% two, 7% three and 1% four.

**Skins.** A character's textures come from a `.skin` file beside the mesh (`model_default.skin`), not from the GLM, whose surface shaders are empty: one `surface,texture` pair a line, `*off` to hide a surface. The `_cap_` surfaces close the cut where a dismembered limb would come off and are switched off.

**Tags.** A tag surface (flag bit 0, shader `[NoMaterial]`) is one triangle that marks a point and frame. On hilts `*blade1` (and `*blade2` on double-bladed hilts) sits at the emitter end: from the first vertex, the third is 1 unit along the blade and the second is 2 units sideways and 1 along. `GlmFile::getTag` returns the first vertex as the origin and first → third as the blade direction. Hilts lie along Z: `saber_1` spans z −5.97 to 5.55, and `saber_dual_1` spans ±14.6 with `*blade1` pointing +Z from z 10.57 and `*blade2` pointing −Z.

**Textures.** Hilt shader names end in `.tga` while the files ship as `.jpg` or `.png`, so `textureCandidates` tries the name as given, then each of `.tga`, `.jpg`, `.png`. Winding is decided against the stored normals (`trianglesAreClockwise`, majority vote), and the builder emits counter-clockwise triangles either way.

Retail Kyle (`models/players/kyle/model.glm`): 53 bones, 4 LODs, 82 surfaces. Across all 18 hilts and 78 character models (448396 vertices), 127 vertices in 22 character models store an exact zero normal at an ordinary position; these are authoring leftovers, not a misreading, since every other normal is unit length.


## Hand tags (`*r_hand`, `*l_hand`)

Character models carry a tag surface per hand. In every model checked (Kyle, `jedi_hf`, Reborn, Stormtrooper) the `*r_hand` tag is weighted to one GLA bone, `rhang_tag_bone` (`*l_hand`: `lhang_tag_bone`), 0.64 units from its bind position, and has the same frame. In that bone's own axes the tag triangle's edges are a = (−0.65, 1.42, 0), b = (−1.42, −0.65, 0) and normal n = (0, 0, 1.56) (lengths include the GLA's 0.64 scale).

Which axis is the blade was decided by `jediwind-inspect handaxes` (console only) against named swings, whose names say where the blade is. Only n fits all of them: `BOTH_A2_T__B_` starts with the blade back over the head and ends forward and down, `BL_TR` runs from low left to high right, `TL_BR` from high left to low right, `_L__R` and `_R__L` cross sides as named, the medium stance points forward and up, the strong stance straight up (up 1.00), and the staff stance across the body (left 0.96). So **the blade is +Z of `rhang_tag_bone`**, and the animation alone (no character model) gives it.
## Saber definitions (`ext_data/sabers/*.sab`)

Plain text, read from the user's install. `//` line and `/* */` block comments; top-level blocks `name { ... }`; inside a block each line is a key followed by its value, which may be quoted. Keys are case-insensitive. Jediwind reads:

| Key | Use |
|---|---|
| `saberType` | `SABER_SINGLE`, `SABER_STAFF`, ... (the item script uses the `dual_*` name prefix for staffs) |
| `saberModel` | hilt GLM, engine-relative |
| `soundOn`, `soundLoop`, `soundOff` | ignition, hum, extinguish; named `.wav` but some ship as `.mp3`, so both are tried |
| `numBlades` | blades, default 1, at most 8; each is drawn from the hilt's `*blade<n>` tag |
| `saberLength`, `saberLength<n>` | blade length in Jedi Academy units (default 40) |
| `saberColor`, `saberColor<n>` | colour name; `random` gives blue for now |

Retail examples: `single_1` uses `models/weapons2/saber_1/saber_1.glm`, `saberhum4`, length 40; `dual_1` is a `SABER_STAFF` with `numBlades 2`, length 32, hilt `saber_dual_1.glm`. Other keys are kept but unused.

**Weapon axes.** Morrowind weapon meshes point along +Y with the grip at the origin (`w_longsword_silver.nif`: blade y 10 to 60, grip and pommel y −16 to 10; `w_spear_iron.nif`: y −62 to 44). Jedi Academy hilts point along +Z with the origin at the grip, so a hilt is turned −90° about X.
## Effects (`.efx`)

Plain text, as in the user's retail `effects/**/*.efx` and the TFU effects pack. Each non-empty line is one key and its values; `//` starts a comment. A top-level word on a line of its own followed by `{` opens a primitive block (Jediwind draws `Particle` and `Tail` and plays `Sound`; in world detail also `OrientedParticle`, `Line`, `Electricity`, `Cylinder`, `Decal` and `FxRunner`; other kinds are skipped); `repeatDelay <ms>` may appear at the top level. Inside a block, a word followed by `{` opens a curve and a word followed by `[` opens a list with one entry per line. Keys are case-insensitive. A single number gives both ends of a range; two numbers give its minimum and maximum. Vectors take three numbers, or six for a minimum and a maximum corner.

| Key | Jediwind's reading |
|---|---|
| `count` | particles spawned, picked in the range (default 1) |
| `life`, `delay` | milliseconds |
| `spawnFlags` | `orgOnSphere`: start on a sphere of `radius`; `axisFromSphere`: velocity x points out of that sphere; `rgbComponentInterpolation`: pick each colour component on its own |
| `origin` | where a particle starts, from the effect's position along its axes; full detail only |
| `rotation`, `rotationDelta` | degrees, and degrees per second, a sprite is turned; full detail only |
| `acceleration` | units per second squared, along the effect's axes; full detail only |
| `flags useAlpha` | on the primitive: drawn over what is behind instead of added to it; full detail only |
| `velocity`, `gravity` | units per second (squared); x is the effect's axis, and gravity pulls along it |
| `origin2` | world detail: where a `Line` or `Electricity` ends, from the effect's position |
| `flags usePhysics`, `bounce` | world detail: the particle bounces off the surface hit and the floor below, keeping that part of its speed |
| `size2` | world detail: a `Cylinder`'s half width at its far end |
| `playfx` | world detail: the effects an `FxRunner` picks from, under `effects/` |
| `spawnFlags evenDistribution` | world detail: delays spread evenly over the range |
| `intensity` | brightness multiplier |
| `alpha`, `size`, `length`, `rgb` | curves: `start`, `end`, `flags linear` / `nonlinear`, `parm` |
| `shaders` (or `shader`), `sounds` | lists of texture and sound names; one is picked |
| `name` | free text |

Curves: without `end` the start value holds. With `end` and no `flags` the value runs linearly over the life. `nonlinear` holds the start value until `parm` percent of the life, then runs linearly to the end. This is Jediwind's interpretation and has not been compared with the original game. `wave` (full detail only) makes the value go from start to end and back, `parm` times (at least once) over the life. Other flags are drawn as linear. `size` is a sprite's full width; a Tail's `length` is how far it stretches behind its head. Shader names are resolved as image files, and the shader scripts are not read. Every one of them seen so far blends additively, apart from primitives with `useAlpha`. A few Force effects name shaders whose image has another name; `resolveForceShaders` holds those.

"Full detail" is `EffectDetail::Full`, used for the Force powers' effects: sprites always face the camera and the keys marked so apply. The saber effects keep `EffectDetail::Plain`, as they were tuned without them.

"World detail" is `EffectDetail::World`, used for guns' impacts and explosions (a muzzle flash, close to the eye, at half its size). It is full detail with the primitives and keys marked so, and these differences: `size` is half a sprite's, streak's or mark's width; `gravity` pulls along the world's z axis; `width` is another name for `size`; `linear clamp` reaches the end value at `parm` percent of the life and holds it; each particle picks its own image; and every effect is drawn at least once as it begins, however short it is. What flies fades out within 130 units of the camera, so that a hit at arm's length does not fill the view. Shader names go through the installed `shaders/*.shader` scripts (`effectshader.cpp`): the first stage gives the image (or the images and rate of an `animMap`, faded into one another) and whether it covers or adds light. `gfx/misc/black_smoke`, for one, has no image of that name, and neither has `gfx/damage/burnmark4`.

The retail and TFU `saber_clash.efx` both have two Tails, sparks flying outwards from a sphere and slower embers that fall under gravity, plus one Particle flare and a Sound primitive. The TFU copy adds more sparks, red embers (`gfx/effects/spark_red`) and a larger flare texture (`gfx/effects/saber_clash`), and its sound list names `saberhitwall1-3`.

Other effects Jediwind plays (all optional; missing ones are left out): `effects/saber/saber_block.efx` (a parried or shield-blocked blade) and `effects/sparks/spark_nosnd.efx` (a blade in a wall). `saber_cut.efx` is not used: a cut has Jediwind's own flash and `saberhit1-3`. Images used outside effects: `gfx/effects/sabers/blurglow` and `blurcore` (trails; a bright sweep along U fading out by about U = 0.25, the rounded tip end at the top of the image), `gfx/damage/saberburnmark2` (a black streak along U with alpha, 64x64) and `gfx/damage/saberglowmark` (the same streak, orange, for `GL_ONE GL_ONE`). The retail `shaders/marks.shader` draws `gfx/damage/saberglowmark` as those two layers.

## animation.cfg

Each line is `NAME firstFrame numFrames loopFrame fps`. `//` starts a comment. `loopFrame` is `-1` (no loop) or a frame relative to the start of the sequence (retail uses only `0`). A negative `fps` means the sequence plays in reverse. If a name appears twice, the later line wins and an issue is recorded.

Retail `_humanoid/animation.cfg`: 1417 sequences, 141 of them reversed. The largest `first + count` is exactly 21376, which equals the GLA frame count.

### Saber reaction sequences (parries, bounces, knock-aways)

What these families do was read from the poses themselves, with `jediwind-inspect blade <glm> <filter>`. That command prints the hand, the blade tip and the blade direction at the first, middle and last frame of each matching sequence. Quadrant tokens are in the swinging character's own frame: `BOTH_A2__L__R` starts with the hand on the character's left (+X) and ends on its right.

| Family | Name | What the poses show |
| --- | --- | --- |
| P | `BOTH_P<r>_S<r>_<Q>`, r = 1 (single blade) or 7 (staff); Q = `T_`, `TL`, `TR`, `BL`, `BR` | a two-frame static guard covering Q (`P1_S1_T_` holds the blade level above the head) |
| H | `BOTH_H<r>_S<r>_<Q>` | starts in the matching guard pose, recoils behind the body and ends in a ready pose |
| K | `BOTH_K<r>_S<r>_<Q>` | from the ready pose, a sweep that ends with the blade flung wide |
| V | `BOTH_V<r>_<Q>_S<r>` | starts with the blade at Q and ends in exactly the flung pose of the K sequence for the same side |
| B | `BOTH_B<n>_<Q>___`, n = attack set 1-7, reversed in the file | a blade stopped mid-swing springs back to the start pose of a swing from Q: the last frame of `B2_T____` equals the first frame of `A2_T__B_`, and `B2__L___` ends where `A2__L__R` begins |
| D | `BOTH_D<n>_<Q>___` | a swing's last few frames, ending where swings that end at Q end (`D2_B____` ends where `A2_T__B_` ends) |

Jediwind uses P (the defender's guard) and B (the attacker's bounce). H, K, V and D are recorded here for later use.

### Saber lock sequences

Read off the names and checked with `jediwind-inspect blade`: `BOTH_LK_<own>_<other>_<kind>_<part>`. `own` and `other` are the two weapon families (`S` single blade, `DL` dual blades, `ST` staff), and `kind` is `T` (blades crossed high) or `S` (bound low, circling). `part` is one of:

| Part | Meaning (Jediwind's reading) | Use |
| --- | --- | --- |
| `L_1`, `L_2` | the struggle pose of each side. The blades only touch at matching frames: in step for `S_S` and `S_ST`, opposite ways for `ST_ST`. `LK_S_S_T_L_1` goes from pushing forward to pushed back, its `L_2` the other way round | held and scrubbed by the lock's position |
| `SB_1_W`, `SB_1_L` | the winner breaks through, the loser is thrown back | lock end |
| `B_1_W`, `B_1_L` | a plainer break (not present for `S_S`) | not used yet |

Same-family pairs have `L_1` and `L_2`; mixed pairs have only `L_1` from each side. Several names share frames (for example `LK_S_S_S_SB_1_W` with `LK_S_DL_S_SB_1_W`). The older names `BOTH_BF1LOCK`, `BOTH_BF2LOCK`, `BOTH_CWCIRCLELOCK` and `BOTH_CCWCIRCLELOCK` alias the `S_S` struggle poses, and `BOTH_BF1BREAK`, `BOTH_BF2BREAK`, `BOTH_CWCIRCLEBREAK` and `BOTH_CCWCIRCLEBREAK` have frames of their own. Lock poses run at 20 or 30 fps, 1.03 to 1.55 s, and none loops.

## weapons.dat (`ext_data/weapons.dat`)

Text. `//` starts a comment. Blocks in braces, one `key value` pair a line, keys in any case; a repeated
key's last value counts. A block with `weapontype WP_...` describes a weapon (blocks with `ammoType` are
skipped). Read: `weaponmodel` (first-person MD3), `barrelcount`, `firetime` and `altfiretime`
(milliseconds), `muzzleEffect` and `altmuzzleEffect` (under `effects/`, without `.efx`), `selectSound`.
The file has no damage, speed or spread. Parser: `components/jediwind/weapons/weapondata`.

## MD3 (`IDP3`, version 15)

Little endian. Header (108 bytes): ident, version, name[64], flags, frame count, tag count, surface count,
skin count, then offsets to frames, tags, surfaces and the end. Tags: one set a frame, each 112 bytes
(name[64], origin, three axis vectors). Surface header (108 bytes): ident, name[64], flags, frame, shader,
vertex and triangle counts, offsets to triangles, shaders, texture coordinates, vertices and the end,
relative to the surface. Shader: name[64] and an index. Vertex: three int16 in sixty-fourths of a unit and
a normal as two angles in bytes (low byte from +Z, high byte around it). Texture coordinates are used as
stored. A first-person gun is `<name>.md3` (one frame; `tag_flash`), `<name>_hand.md3` (no surfaces;
`tag_weapon` places the gun in view space: +X forward, +Y left, +Z up, the eye at the origin) and
`<name>_barrel.md3` for each barrel. Parser: `components/jediwind/weapons/md3file`.
