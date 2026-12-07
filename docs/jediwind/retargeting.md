# Retargeting

The Jedi Academy `_humanoid` skeleton (53 bones, faces −Y, pelvis height ≈ 35.6) drives native Morrowind Biped skeletons (faces +Y, pelvis height ≈ 76.4). Morrowind meshes, races and proportions are kept. Only joint *rotations* are transferred, so every race keeps its own limb lengths.

## Model

- **Basis change.** Source coordinates are rotated about +Z (`basis-rotation-z 180`), so JA "forward" becomes Morrowind "forward".
- **Aim mapping.** The target bone is turned so that the direction to its child joint matches the source direction (source joint → source aim joint), measured from source *joint positions* (see the continuity finding in [formats.md](formats.md)). Twist around the limb comes from the source bone rotation's change since bind. A rest-pose offset is computed once, from the two bind poses, so differing rest poses (A-pose vs T-pose, different finger rests) cancel out.
- **Delta mapping.** The source bone's rotation *change* since its bind pose is applied to the target's own bind orientation. Used where shapes differ too much to aim (head, feet, beast thighs).
- **Limb-length compensation.** Target bones keep their native local translations, so arm and leg lengths stay racial.
- **Root motion.** `none`, `vertical` (default: crouches, jump arcs and rolls scaled by target/source pelvis height; horizontal motion is dropped so it can't fight OpenMW's movement and collision) or `full`.
- **Missing bones.** Profile entries whose bones are missing on either side are reported by `getUnresolved()` and skipped. Unmapped target bones keep their native transform.
- **Blending / masks.** `apply(source, pose, weight)` blends between the native pose (0) and the retargeted pose (1). `drivenBones()` lists the bones a profile touches, for building upper-/lower-body masks.
- **Attachments.** Weapon Bone, Shield Bone and body-part nodes are never driven. They stay parented to the animated hand, chest or head, so equipment follows (retail test `attachmentNodesStayParentedToAnimatedHands`).

## Races

| Skeleton | Profile | Behaviour |
|---|---|---|
| `base_anim.nif`, `base_anim_female.nif` (all humanoid races) | `humanoid` | spine, arms, fingers and legs aimed; head and feet delta |
| `base_animkna.nif` (Argonian, Khajiit) | `beast` | upper body as humanoid; thighs delta only; digitigrade calves, feet, toes and tail stay native |

Beast races are **not** forced into human proportions. The retail test asserts that Calf, Foot, Toe0 and Tail..Tail3 are bit-identical to the native pose under `BOTH_RUN1`.

## Profile format (`*.jwprofile`)

```
# comment
profile NAME
basis-rotation-z DEGREES
root SOURCE_ROOT "Target Root" "Target Height Reference" none|vertical|full
aim SOURCE "Target" SOURCE_AIM_CHILD "Target Aim Child"
delta SOURCE "Target"
```

Names containing spaces are double-quoted. A malformed line, an unknown directive or a missing `profile` line throws `FormatError` with the line number. Two mappings onto the same target bone are rejected when the profile is bound. The built-in profiles live in `files/data/jediwind/retarget/` and are installed to `resources/vfs/jediwind/retarget/`. Mods can add profiles for custom skeletons.

## Accuracy (retail)

The angle between source and target limb directions is measured on every frame of `BOTH_STAND1, WALK1, RUN1, SABERFAST_STANCE, A1_T__B_, A2_T__B_, ROLL_F, FORCEJUMP1`:

| Target | Worst angle |
|---|---|
| male humanoid (spine, arms, legs) | 0.034° |
| female humanoid | 0.040° |
| beast upper body | 0.034° |

Set `JEDIWIND_DEBUG_RETARGET=1` to print every chain above 1°.
