# Retargeting

The Jedi Academy `_humanoid` skeleton (53 bones, faces −Y, pelvis height ≈ 35.6) drives native Morrowind Biped skeletons (faces +Y, pelvis height ≈ 76.4). Morrowind meshes, races and proportions are kept. Only orientations are transferred, so every race keeps its own limb lengths.

## Model

Retail GLA bone *rotations* do not follow the joints they carry (see [formats.md](formats.md), "Rotation finding"). The built-in profiles therefore use only source **joint positions**:

- **Basis change.** Source coordinates are rotated about +Z (`basis-rotation-z 180`), so JA "forward" becomes Morrowind "forward".
- **Aim mapping.** The target bone is turned so that the direction to its child joint matches the source direction (source joint → source aim joint). Twist around the bone comes from a source **joint line** (`side A B`): the hip line for the pelvis and legs, the shoulder line for the chest, the eye line for the neck, the knuckle line (`d4_j1 → d2_j1`) for arms, hands and fingers. A rest-pose offset is computed once from the two bind poses, so differing rest poses (A-pose vs T-pose, different finger rests) cancel out.
- **Orient mapping.** A frame is built from two source joint lines (forward `FA → FB`, side `SA → SB`). Its rotation change since bind is applied to the target's own bind orientation. Used where target shapes differ too much to aim: the head (cranium → eyebrow, eye line), and beast thighs.
- **Delta mapping.** Applies the source bone *rotation* change. Kept for custom sources whose rotations are reliable; not used by the built-in profiles.
- **Limb-length compensation.** Target bones keep their native local translations, so arm and leg lengths stay racial.
- **Root motion.** `none`, `vertical` (default: crouches, jump arcs and rolls scaled by target/source pelvis height; horizontal motion is dropped so it can't fight OpenMW's movement and collision) or `full`. The built-in profiles put it on `Bip01 Pelvis`, leaving `Bip01` to OpenMW (movement accumulation, root yaw).
- **Missing bones.** Profile entries whose bones are missing on either side are reported by `getUnresolved()` and skipped. Unmapped target bones keep their native transform.
- **Blending / masks.** `apply(source, pose, weight)` blends between the native pose (0) and the retargeted pose (1). `drivenBones()` lists the bones a profile touches, for building upper-/lower-body masks.
- **Attachments.** Weapon Bone, Shield Bone and body-part nodes are never driven. They stay parented to the animated hand, chest or head, so equipment follows (retail test `attachmentNodesStayParentedToAnimatedHands`).

## Races

| Skeleton | Profile | Behaviour |
|---|---|---|
| `xbase_anim.nif`, `xbase_anim_female.nif` (all humanoid races) | `humanoid` | spine, arms, fingers and legs aimed; head and feet oriented |
| `xbase_animkna.nif` (Argonian, Khajiit) | `beast` | upper body as humanoid; thighs oriented only; digitigrade calves, feet, toes and tail stay native |

The profile is chosen by the skeleton: one with a `Bip01 Tail` bone gets `beast`. Beast races are **not** forced into human proportions. The retail test asserts that Calf, Foot, Toe0 and Tail..Tail3 are bit-identical to the native pose under `BOTH_RUN1`.

## Profile format (`*.jwprofile`)

```
# comment
profile NAME
basis-rotation-z DEGREES
root SOURCE_ROOT "Target Root" "Target Height Reference" none|vertical|full
aim SOURCE "Target" SOURCE_AIM_CHILD "Target Aim Child" [side SA SB [SC SD]]
orient SOURCE "Target" FA FB SA SB
level SOURCE "Target" SA SB
delta SOURCE "Target"
```

With a second side line `SC → SD`, an `aim` blends the two twist results, each weighted by sin² of its angle to the bone. A line that turns parallel to the bone (an ill-conditioned twist) then hands over to the other one instead of spinning the bone. The arms use the hand's knuckle line plus the shoulder line: Jedi Academy rolls the free hand fast while the nearly straight arm stays still, and in `BOTH_A2__L__R` the knuckle line comes within 17° of parallel to the upper arm, which spun it 84° in one frame (unit test `secondSideReferenceTakesOverWhenFirstIsParallel`).

`level` is `orient` with world up as the forward line: only the heading of the side line `SA → SB` is transferred, so the bone keeps its bind tilt. The humanoid feet use it with the hip line (Jedi Academy has no toe joint), which keeps them flat on the ground; retail test `JediwindRetailRetarget.humanoidFeetStayLevel` measures the worst tilt over the stance and attacks (under 0.1°).

Names containing spaces are double-quoted. A malformed line, an unknown directive or a missing `profile` line throws `FormatError` with the line number. Two mappings onto the same target bone are rejected when the profile is bound. The built-in profiles live in `files/data/jediwind/retarget/` and are installed to `resources/vfs/jediwind/retarget/`. Mods can add or override profiles through the VFS.

## In-world playback

`Animation` owns one `SceneDriver` per actor (`components/jediwind/retarget/scenedriver`). It is an update callback on the actor's `SceneUtil::Skeleton`:

1. `traverse()` first, so Morrowind's keyframe, blend and head/spine rotate controllers run;
2. the driver samples the current Jedi Academy frame, retargets it onto the native local pose and writes the driven bones (a node still holding the driver's last write is read as bind, so poses never feed back);
3. it marks the skeleton's bone matrices dirty. Skinned meshes (bodies, shirts, pants) compute the frame's bone matrices *during* that traversal, before the write. Without this, skinned parts draw the native pose while rigid parts (heads, hands, armour) draw the new one, and heads appear to sink into the collar. Regression test: `JediwindRetailRetarget.sceneDriverRefreshesSkinningMatricesAfterWriting`.

The driver fades in and out over `[Jediwind] blend time` seconds (default 0.2). A one-shot sequence fades back to native animation when it ends. The animation library and the bound retargeters are loaded once per VFS and shared.

Lua (`openmw.animation`, self scripts):

```lua
anim.playJediAcademy(self, 'BOTH_SABERFAST_STANCE', { loop = true, speed = 1 })  -- -> bool
anim.stopJediAcademy(self)
anim.getJediAcademySequence(actor)  -- -> name or nil
```

## Accuracy (retail)

The angle between source and target limb directions is measured on every frame of `BOTH_STAND1, WALK1, RUN1, SABERFAST_STANCE, A1_T__B_, A2_T__B_, ROLL_F, FORCEJUMP1`:

| Target | Worst angle |
|---|---|
| male humanoid (spine, arms, legs) | 0.040° |
| female humanoid | 0.040° |
| beast upper body | 0.034° |

The largest rotation any driven bone makes between consecutive frames over those sequences is 51.9° (a finger in `BOTH_A2_T__B_`). The test fails above 60°, which catches twist flips. Strong-style swings (`BOTH_A3_*`) get 95°: in `BOTH_A3__R__L` the source left hand itself turns 89° between frames 4 and 5 as it takes the hilt, and the retargeted fingers follow it (90.9°).

Set `JEDIWIND_DEBUG_RETARGET=1` to print every chain above 1°.


## Combat selection

`CharacterController::updateJediwindCombat` chooses the Jedi Academy sequence from Morrowind's own combat state. With `[Jediwind] melee weapons as sabers = true` (the default), every melee weapon is animated as a lightsaber, in place of Morrowind's attack animation. The saber style comes from the weapon type (`components/jediwind/combat/saberstyle`):

| Morrowind weapon type | Saber style | Stance | Attack set |
|---|---|---|---|
| short blade | fast | `BOTH_SABERFAST_STANCE` | `BOTH_A1_*` |
| long blade, blunt or axe, one-handed | medium | `BOTH_STAND2` | `BOTH_A2_*` |
| long blade, blunt (close) or axe, two-handed | strong | `BOTH_SABERSLOW_STANCE` | `BOTH_A3_*` |
| staff (blunt two-handed wide), spear | staff | `BOTH_SABERSTAFF_STANCE` | `BOTH_A7_*` |
| hand-to-hand, bows, crossbows, thrown, spells | — | native | native |

| Morrowind state | Jedi Academy sequence |
|---|---|
| weapon ready (`WeaponEquipped`) | the style's stance, looped |
| wind-up | first frame of the coming swing, held |
| release: chop | `_T__B_` (overhead) |
| release: thrust | `_BR_TL` |
| release: slash | `__L__R` and `__R__L`, alternating |
| swing finished | back to the stance |

Native animation stays in charge whenever the actor walks or runs, jumps, is hit or knocked down, dies, or sheathes the weapon. Short drops out of the saber state (AI actors flick through movement states for a frame or two) are bridged for 0.25 s, so the pose doesn't fade in and out. A sequence started by a Lua script is left alone. Without a Jedi Academy installation the first play fails and the actor stays native. Hit detection, damage and skills are still Morrowind's: only the animation changes. Swings play at Jedi Academy speed, independent of Morrowind's attack timing.

The player uses the same controller in third person. First person is not yet verified.
