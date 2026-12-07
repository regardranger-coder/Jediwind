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

**Composition:** with `C` the decoded 3×4 transform, the bone's model-space transform is `C · BasePose`. Verification: over all 21376 frames, the distance between joints that the hierarchy says are rigidly connected (spine segments, for example) varies by a median of 0.0096 units (p99 0.068). Every other convention tried gave 6–30.

### Continuity finding (important)

In `_humanoid.gla` the **rotation** of a bone does not carry its child joint. If you place the child at `parentModel · (childBind relative to parentBind)`, it lands a median 5.9 units away from where the file puts it, under every composition convention tried. The **positions** of the joints, however, are exact and consistent.

So retargeting takes limb directions from source *joint positions*. The regression test is `JediwindRetarget.aimFollowsSourceJointPositionsNotBoneRotation`.

### Rotation finding

The decoded bone rotations do not describe the motion of the joints either. The diagnostic `JediwindRetailRotation.boneRotationConventionAgainstJointPositions` rotates each bone's bind direction to its child joint by the bone's rotation change, under four conventions. It then compares the result with the real joint direction over `BOTH_SABERFAST_STANCE`, `BOTH_A1_T__B_` and `BOTH_RUN1`:

| Bone (joint line) | Median error, best convention |
|---|---|
| `rhumerus` (→ `rradius`) | 22° |
| `rradius` (→ `rhand`) | 71° |
| `rtibia` (→ `rtalus`) | 55° |
| `rfemurYZ` (→ `rtibia`) | 20° |
| `cranium` (→ `ceyebrow`) | 5° |
| `face` (eye line) | 0° (eyes are rigid children of `face`) |

So the built-in profiles use joint positions only: aim directions plus joint lines for twist (`side`) and whole frames (`orient`). See [retargeting.md](retargeting.md).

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
| 148 | (offset field, not read yet; presumed LOD table offset, unverified) |
| 152 | numSurfaces |
| 156 | (offset field, not read yet; presumed surface hierarchy offset, unverified) |
| 160 | ofsEnd |

The header is 164 bytes.

**GLA resolution.** `animName` is an engine-relative path without an extension, for example `models/players/_humanoid/_humanoid`. It often points into a *different* directory from the GLM, so it must not be resolved relative to the GLM. `resolveGlaReference` prefixes `jediacademy/`, appends `.gla` and normalises the result. A name that starts with `*` (retail saber hilts use `*default`) or is empty means "no skeleton": rigid model.

## animation.cfg

Each line is `NAME firstFrame numFrames loopFrame fps`. `//` starts a comment. `loopFrame` is `-1` (no loop) or a frame relative to the start of the sequence (retail uses only `0`). A negative `fps` means the sequence plays in reverse. If a name appears twice, the later line wins and an issue is recorded.

Retail `_humanoid/animation.cfg`: 1417 sequences, 141 of them reversed. The largest `first + count` is exactly 21376, which equals the GLA frame count.
