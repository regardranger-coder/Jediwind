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
| 148 | (offset field, not read yet; presumed LOD table offset, unverified) |
| 152 | numSurfaces |
| 156 | (offset field, not read yet; presumed surface hierarchy offset, unverified) |
| 160 | ofsEnd |

The header is 164 bytes.

**GLA resolution.** `animName` is an engine-relative path without an extension, for example `models/players/_humanoid/_humanoid`. It often points into a *different* directory from the GLM, so it must not be resolved relative to the GLM. `resolveGlaReference` prefixes `jediacademy/`, appends `.gla` and normalises the result. A name that starts with `*` (retail saber hilts use `*default`) or is empty means "no skeleton": rigid model.

## animation.cfg

Each line is `NAME firstFrame numFrames loopFrame fps`. `//` starts a comment. `loopFrame` is `-1` (no loop) or a frame relative to the start of the sequence (retail uses only `0`). A negative `fps` means the sequence plays in reverse. If a name appears twice, the later line wins and an issue is recorded.

Retail `_humanoid/animation.cfg`: 1417 sequences, 141 of them reversed. The largest `first + count` is exactly 21376, which equals the GLA frame count.
