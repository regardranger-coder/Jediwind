# Retargeting

The Jedi Academy `_humanoid` skeleton (53 bones, faces −Y, pelvis height ≈ 35.6) drives native Morrowind Biped skeletons (faces +Y, pelvis height ≈ 76.4). Morrowind meshes, races and proportions are kept. Only orientations are transferred, so every race keeps its own limb lengths.

## Model

Directions come from source **joint positions**; twist about each bone and whole-bone turns come from source **bone rotations**, which the decoder reads correctly since the parent-relative fix (see [formats.md](formats.md), "Composition"):

- **Basis change.** Source coordinates are rotated about +Z (`basis-rotation-z 180`), so JA "forward" becomes Morrowind "forward".
- **Aim mapping.** The target bone is turned so that the direction to its child joint matches the source direction (source joint → source aim joint). Without `side`, twist around the bone follows the source bone's own rotation change: arms, hands, fingers, the upper spine (`upper_lumbar`, `thoracic`) and the legs. With `side A B`, twist comes from a source joint line instead: the hip line for the pelvis and `lower_lumbar`. A rest-pose offset is computed once from the two bind poses, so differing rest poses (A-pose vs T-pose, different finger rests) cancel out.
- **Orient mapping.** A frame is built from two source joint lines (forward `FA → FB`, side `SA → SB`). Its rotation change since bind is applied to the target's own bind orientation. Used where target shapes differ too much to aim: the head (cranium → eyebrow, eye line), and beast thighs.
- **Delta mapping.** Applies the source bone's rotation change to the target's bind orientation. The humanoid feet use it: Jedi Academy has no toe joint to aim at, so the foot copies the source talus (rising onto the toes, tumbling in rolls). Retail test `JediwindRetailRetarget.humanoidFeetFollowSourceFoot` (under 0.5° on each axis).
- **Limb-length compensation.** Target bones keep their native local translations, so arm and leg lengths stay racial.
- **Root motion.** `none`, `vertical` (default: crouches, jump arcs and rolls scaled by target/source pelvis height; horizontal motion is dropped so it can't fight OpenMW's movement and collision) or `full`. The built-in profiles put it on `Bip01 Pelvis`, leaving `Bip01` to OpenMW (movement accumulation, root yaw).
- **Ground.** `ground SEQUENCE SOURCE_LFOOT SOURCE_RFOOT TARGET_LFOOT TARGET_RFOOT` makes root heights count from the floor. On the source side that floor is where the feet stand in the first frame of SEQUENCE; on the target side it is the feet in the bind pose. The pelvis-height scale is then measured above those floors (2.47 for the Morrowind biped). The retail `_humanoid.gla` bind pose stands 27.3 units above the floor its animations use (`BOTH_STAND1` feet, `Retargeter::getSourceGroundShift`). Without the line, that gap reads as a crouch, and actors sank about half their height whenever a saber pose played. Both built-in profiles use `ground BOTH_STAND1 ltalus rtalus "Bip01 L Foot" "Bip01 R Foot"`. The runtime samples the sequence when it binds a profile and logs the shift (`bound profile ... ground -27.29`).
- **Missing bones.** Profile entries whose bones are missing on either side are reported by `getUnresolved()` and skipped. Unmapped target bones keep their native transform.
- **Blending / masks.** `apply(source, pose, weight)` blends between the native pose (0) and the retargeted pose (1). `drivenBones()` lists the bones a profile touches, for building upper-/lower-body masks.
- **Attachments.** Weapon Bone, Shield Bone and body-part nodes are never driven. They stay parented to the animated hand, chest or head, so equipment follows (retail test `attachmentNodesStayParentedToAnimatedHands`).

## Races

| Skeleton | Profile | Behaviour |
|---|---|---|
| `xbase_anim.nif`, `xbase_anim_female.nif` (all humanoid races) | `humanoid` | spine, arms, fingers and legs aimed; head oriented; feet copy the source foot |
| `xbase_animkna.nif` (Argonian, Khajiit) | `beast` | The thighs, calves and feet follow source rotation changes around their own bind angles. In locomotion the toes and tail follow their parents. |

The profile is chosen by the skeleton: one with a `Bip01 Tail` bone gets `beast`. Beast races are **not** forced into human proportions. The retail test asserts that under `BOTH_RUN1` the beast calves and feet turn while keeping their bind lengths, and that Toe0 and Tail..Tail3 keep the native pose.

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

With a second side line `SC → SD`, an `aim` blends the two twist results, each weighted by sin² of its angle to the bone, so a line that turns parallel to the bone hands over to the other one instead of spinning it (unit test `secondSideReferenceTakesOverWhenFirstIsParallel`). The built-in profiles no longer need it: under the corrected decoder the bones that used joint-line twist (arms, hands, fingers) take twist from their own rotation instead.

`level` is `orient` with world up as the forward line: only the heading of the side line `SA → SB` is transferred, so the bone keeps its bind tilt. It is kept for custom profiles; the built-in ones don't use it.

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

The angle between source and target limb directions is measured on every frame of `BOTH_STAND1, WALK1, RUN1, SABERFAST_STANCE, A1_T__B_, A2_T__B_, ROLL_F, FORCEJUMP1` for the male, female and beast skeletons. The test fails above 1°.

Smoothness is measured against the source: for every driven bone and every consecutive frame pair, the test compares how far the target bone turns with how far its source bone turns, over those sequences plus the medium, strong and staff stances and swings. Real fast motion (in a staff spin a source bone turns about 121° in one frame) is allowed; the test fails if a target bone turns more than 20° beyond its source, which catches twist flips. Worst excess as of 2026-12-07: 4.2° on the humanoid (right clavicle, `BOTH_ROLL_F`), 11.4° on the beast (left thigh, `BOTH_A7_BR_TL`).

Set `JEDIWIND_DEBUG_RETARGET=1` to print every chain above 1°.


## Combat selection

`CharacterController::updateJediwindCombat` chooses the Jedi Academy sequence from Morrowind's own combat state. With `[Jediwind] melee weapons as sabers = true` (the default), every melee weapon is animated as a lightsaber, in place of Morrowind's attack animation. The saber style comes from the weapon type (`components/jediwind/combat/saberstyle`):

| Morrowind weapon type | Saber style | Stance | Attack set |
|---|---|---|---|
| short blade | fast | `BOTH_SABERFAST_STANCE` | `BOTH_A1_*` |
| long blade, blunt or axe, one-handed | medium | `BOTH_STAND2` | `BOTH_A2_*` |
| long blade, blunt (close) or axe, two-handed | strong | `BOTH_SABERSLOW_STANCE` | `BOTH_A3_*` |
| staff (blunt two-handed wide), spear | staff | `BOTH_STAND2`, two-handed at the side with the staff gripped at its middle (Jedi Academy's `BOTH_SABERSTAFF_STANCE` holds it out on one arm) | `BOTH_A7_*` |
| hand-to-hand, thrown, spells | — | native | native |
| bows, crossbows | — | native, or blaster poses with `ranged weapons as blasters` ([architecture.md](architecture.md#blasters)) | native |

| Morrowind state | Jedi Academy sequence |
|---|---|
| weapon ready (`WeaponEquipped`) | the style's stance, looped |
| wind-up from the stance | start `S<r>_S<r>_<q>`: ready pose to where the swing begins, last frame held |
| wind-up while a swing is finishing or returning | chain transition `T<n>_<end>_<q>` (none if the blade is already there), last frame held |
| release | swing `A<n>_<from>_<to>`, last frame held |
| swing finished, no new wind-up | return `R<n>_<end>_S<r>`, then the stance |

`<n>` is the style's set (1 fast, 2 medium, 3 strong, 7 staff); `<r>` is the ready pose (1, or 7 for the staff); `<q>` is one of Jedi Academy's eight blade positions (`T_`, `TR`, `_R`, `BR`, `B_`, `BL`, `_L`, `TL`). Every sequence is held at its last frame until the next step starts, so the saber never drops to native animation between steps.

**Swing direction.** The swing comes from the movement input at the start of the wind-up, as in Jedi Academy: moving toward a side swings toward that side.

| Movement | Swing |
|---|---|
| forward | `T__B_` overhead chop |
| forward-right / forward-left | `TL_BR` / `TR_BL` downward diagonal |
| right / left | `_L__R` / `_R__L` horizontal slash |
| back-right / back-left | `BL_TR` / `BR_TL` rising diagonal |
| back | the two rising diagonals, alternating |
| none | from Morrowind's attack type: chop `T__B_`, thrust `BR_TL`, slash `_L__R` / `_R__L` alternating |

**Combos.** A wind-up that starts while the previous swing is still playing or returning chains into the next swing through a transition, without passing the ready pose. Nothing leaves the bottom position, so after an overhead chop the neighbouring bottom-left or bottom-right transition is used. Chains are limited by style (Jediwind design values, `chainLimit`): fast and staff 5, medium 3, strong 1 (every strong swing starts from the ready pose). The logic is the pure state machine `Jediwind::Combat::SaberChain` (`components/jediwind/combat/saberchain`). Retail test `JediwindRetail.saberChainSequencesExist` checks that every start, swing and return exists for all four styles, and that every swing-to-swing chain finds a transition.

**Third-person movement.** With the default `[Jediwind] jedi academy movement = true`, player and NPC locomotion reads the mounted Jedi Academy animation library. The selected clip follows the gait, direction and drawn saber style; diagonals use the nearest of the four loops with the legs turned under the torso (architecture.md, "Omnidirectional movement"). Landed jumps can finish in place or transition straight into a stride. Moving saber attacks animate the upper body over the movement clip. Native weapon actions can still use the arms, and OpenMW still handles travel, collision and footstep events. The setting requires a mounted Jedi Academy installation.

**Hit reactions.** With `[Jediwind] jedi academy reactions = true` (the default), people flinch, are knocked down and die with Jedi Academy's animation (`CharacterController::updateJediwindReaction`, `components/jediwind/combat/reaction`). `Npc::onHit` records the side the attacker stands on (`hitSide`); a blow with no attacker counts as from the front. The flinches (`BOTH_PAINn`) and deaths (`BOTH_DEATHn`, held on their last frame) are sorted by measuring the retail animations, not from Jedi Academy's code: Jedi Academy's models face -Y, so a head moving +Y falls back and +X falls to the character's left. From the front: `PAIN12`, `PAIN13` (the head recoils), `PAIN1`, `PAIN5`, `PAIN15` (doubling over); deaths `DEATH1`, `2`, `8`, `13`, `14`, `22`, `23` (falling back, mostly face up). From behind: `PAIN3`, `PAIN6`; `DEATH3`, `7`, `10`, `11`, `18`-`21` (falling forward). From the right: `PAIN2`, `PAIN7` (head knocked left); `DEATH25`, `DEATH17` (falling left). From the left: `PAIN11`, `PAIN14` (small; no flinch knocks the head clearly right); `DEATH24`, `DEATH4` (falling right). A flinch holds until Morrowind's hit recovery ends; a body that was already dead when its controller started lies at the end of its death. Jedi Academy knockdowns now also play for actors without a saber. While a fall or death plays, the skeleton root is held at rest (`SceneDriver::setRootAtRest`), so Morrowind's own fall under it does not tip the body twice. Retail test `reactionsMoveAwayFromTheBlow`.

**Bodies on slopes.** Jedi Academy's falls and deaths are made for flat ground, so on a slope a body would lie level and float over the low side. While a fall or death holds the root at rest, `SceneDriver` lays the pose on the ground under it (`components/jediwind/retarget/groundfit`, our own method): it casts rays down against terrain and statics (not actors or water) on a 9 x 9 grid 25 units apart around the body, once, and again only when the body moves or turns; tilts the whole body (`Bip01`) to the slope under the trunk, at most 35 degrees, about the middle of the trunk, and sets it on the ground there; then bends each leg at the hip and each arm at the shoulder, at most 45 degrees, so a foot or hand that rests on the floor in the animation (under 25 units up) keeps its height above the ground. It takes effect as the body goes down, by how far the pelvis has dropped below its standing height, so a standing flinch is untouched. Legs over a drop hang down over the edge. Tests `JediwindGroundFit.*`, `JediwindGroundGrid.*`.

**Ragdoll deaths** (`ragdoll deaths` in `[Jediwind]`, on by default; Jedi Academy has the idea behind its `broadsword` cheat). A body that dies with a Jedi Academy death also falls by itself, mixed with that animation (`components/jediwind/retarget/ragdoll`, our own method, no physics library). The body is fifteen points at the joints of the Morrowind skeleton (pelvis, hips, knees, ankles, base of the neck, head, shoulders, elbows, wrists) in the actor's model space, held together by the distances between them in the animated pose. 120 times a second each point falls under Morrowind's gravity, is held to where the animation has it by a damped spring, keeps its distances and limits (elbows and knees do not fold shut, knees bend one way, the head stays over the shoulders, no point passes through another), and stays out of the world: above the ground heights the slope fit sampled (a rise of more than 18 units in one step is an obstacle, not ground), and off walls, found with one ray per point per frame along its travel and kept as a plane while the wall is still beside the point. Resting points drag and stick, and the body goes to sleep once nothing has moved faster than 14 units a second for half a second. The pose is then turned to follow the points: the pelvis and all it carries with the trunk (the root over it, `Bip01`, is reset by the game every frame), each limb bone along its two points by the shortest turn from where the animation had it, so twist, fingers, feet and the weapon stay the animation's.

The mix is the spring's stiffness (`Ragdoll::fall`). The death sequence leads fully (a point sags a third of a unit) until it has the body toppling: the hips below 85% of their standing height, or the trunk leaning more than about 35° over. It leads for at least 0.1 s, so the blow is seen to land, and at most 1 s, so a drawn-out stagger is cut short. Then it lets go over 0.3 s and the body falls the rest of the way by itself, with the motion the animation gave it. Letting go by the sequence's length instead (as first tried) does not work: most deaths have the body on the ground well before their end, so it fell with the animation and lay 1 to 15 units from it, which looks the same. The killing blow is fed in as the spring lets go (below); a blow of 300 units a second or more ends the lead at once. A body found already dead comes to rest before it is first drawn. `CharacterController::updateJediwindReaction` turns it on with the death and off when the actor is raised. Unit tests `JediwindRagdoll*`; the retail test `ragdollDeathsLeaveTheAnimation` runs every death and checks how far the body ends from the animation's.

**Limbs that hold their shape.** The bones are thick: limbs lie against the trunk, the head and each other, not in them (`keepApart`). Hips and shoulders turn only so far (`keepSockets`), and elbows and knees keep 55 and 60% of the limb's length. A freshly dead body is a little stiff toward its pose and goes slack over 1.5 s, after which the stiffness never exceeds 30% of a limb's weight, so it holds nothing up. All of these keep the body's momentum and spin, and joints and contacts may only take motion away (`addNoSpeed`): without that, a limb pressed into scenery throws the whole body. Sampled heights beside a wall are blended into a ramp; ground steeper than 1.5 to 1 carries nothing and pushes out sideways, and ground met from beneath is not a ceiling.

**Blows and bodies** (`apps/openmw/mwmechanics/jediwindbodies`). A living victim remembers its last blow for half a second: where, which way and how hard. The death starts with it, strongest at the part that was struck (`Ragdoll::strike`), or on the whole body for a blast or a Force shove (`Ragdoll::toss`). With no such blow (poison, scripts) the old shove from the side it was hit on is used. A dead body keeps reacting: Force push and pull throw it, the player's Force grip picks it up and hangs it where they look, and blades, shots, kicks, a thrown saber, gun blasts and damaging area spells move it. None of that hurts, angers anyone or counts as an attack. Once on its own the body stays where it is in the world and its actor follows the pelvis, so looting and targeting find it where it lies. Unit tests `JediwindRagdoll*` cover each rule.

**Bodies stay as they fell.** Morrowind's own death runs unseen underneath, and the engine forgets an actor's animation when its cell is unloaded, the game is loaded or its model is made anew. So the actor's stats keep the death sequence and, once the body is at rest, where its fifteen points lie in the world (`JediwindCombatState::mDeathSequence`, `mBodyAtRest`; in the save as the optional subrecords `JWDS` and `JWBP` of the creature stats). Seen again, the body is put back on those points, already at rest and without a fade (`Ragdoll::lie`). With only the sequence known (it was left still falling) it settles at that sequence's end; with neither (a save from before this, or an actor that starts out dead) it gets a death at random, which is then kept. If a script stops the animation of a dead actor, the body is laid down again in the next frame.

In staff sequences (`BOTH_SABERSTAFF_*` and the staff sets `BOTH_S7_*`, `BOTH_A7_*`, `BOTH_R7_*`, `BOTH_T7_*`) the weapon slides along its longest axis so the right hand holds its middle, as a Jedi Academy saber staff is held; Morrowind holds spears and staves near one end. `NpcAnimation` puts a `Jediwind Grip` transform between the weapon bone and every rigid weapon mesh, measures the mesh once when it is attached, and blends the shift in and out over the blend time. Other styles leave the grip at identity.

**Weapon aim.** The weapon follows the Jedi Academy blade instead of the Morrowind hand's own weapon axis. Above the grip sits a `Jediwind Aim` transform (`Weapon Bone` → `Jediwind Aim` → `Jediwind Grip` → mesh). Every frame, after writing the bones, the scene driver takes +Z of the Jedi Academy bone `rhang_tag_bone` (the blade, see formats.md "Hand tags"), converts it to Morrowind axes, and rotates the aim node by the shortest arc that turns the weapon's +Y onto it, in the frame of the retargeted `Weapon Bone`. The rotation is blended with the driver weight and goes back to identity when the driver has faded out. This replaces a per-style hilt angle: every style, and every weapon held in Jedi Academy style (lightsabers and Morrowind blades alike), points where Jedi Academy points it. The roll about the blade axis is left to the shortest arc; round hilts do not show it.

Native animation stays in charge when the actor walks or runs with no swing in progress, jumps, is hit or knocked down, dies, or sheathes the weapon. Short drops out of the saber state (AI actors flick through movement states for a frame or two) are bridged for 0.25 s, so the pose doesn't fade in and out. A sequence started by a Lua script is left alone. Without a Jedi Academy installation the first play fails and the actor stays native. Hit detection, damage and skills are still Morrowind's: only the animation changes. Swings play at Jedi Academy speed, independent of Morrowind's attack timing.

The player uses the same controller in third person and in first person.

**First person.** The first-person skeleton (`xbase_anim.1st.nif`) hangs the camera from the head and the arms from the neck, which the view's pitch turns. Driving the whole body made the camera sway and crouch with every stance, and put the hands below the view. So in first person (`SceneDriver::setFirstPerson`, set when `NpcAnimation` is in first-person view) the driver writes only the arms: `Bip01 L/R Clavicle` and everything below them, the weapon bone included. Every other bone keeps its native pose. The arms keep the place the Jedi Academy pose gives them relative to its head, put against the native head, so they follow the view up and down. Two adjustments bring them into view:

- a tilt about the head's side axis that brings the weapon hand to 25° below the line of sight, and
- a push forward when the hand would be less than 22 units in front of the eyes (the strong stance holds it up beside the head).

Both come from the fighting style's stance (`setStance`, given by the character controller with every step), computed once from the stance's first frame, eased over 0.25 s when the style changes, and held through every swing, so swings keep their shape. A fixed offset (−2, −10, 0) keeps the shoulders and upper arms out of the view. The weapon aim turns with the arms. `JEDIWIND_FP_ARMS="x y z elevation"` overrides the offset and the hand's height for tuning. Retail test `firstPersonDrivesOnlyTheArmsAndKeepsTheHandInView`.

**Reference model.** To check a retarget against the source, `JEDIWIND_REFERENCE_MODEL=1` (Kyle) or a Jedi Academy model path draws that character, skinned on the CPU by the very pose the actor's driver samples, 90 units to the actor's right (`MWRender::JediwindReference`, `Ghoul2::SkinnedGlm`). The pose is placed by `Retargeter::sourceToTargetPlacement`: the floor of the animations onto the actor's origin, the axis change, and the hip-height scale. The face bones take the neutral `FACE_ALERT` pose. It is a debug view only; it never replaces a Morrowind character.

**Checked against the reference (2026-12-08).** In the medium swing `BOTH_A2_T__B_` Kyle's hands seemed to rise above his head while a Morrowind character's stopped at the face. Measured over every `BOTH_` sequence (retail test `handsReachWhereJediAcademyHandsAre`, hands placed from between the shoulders, in arm lengths so the two sizes compare):

- every bone line matches: neck and head within 1 degree (the clavicles keep their own slope, see below);
- the proportions match: shoulder width 0.60 against 0.62 arm lengths, neck above the pelvis 1.08 against 1.09;
- the hands land within 0.06 arm lengths of Kyle's in the medium swings, 0.16 at worst (the staff style's transitions and the vehicle moves, whose two hands hold the staff wider apart).

The heads match too: the top of the head stands 0.64 arm lengths above the shoulders on Kyle and on Morrowind's male heads (Argonian 0.63, Breton and Dark Elf 0.64), the head joint 0.26 on both. In game, at the top of the swing, Fargoth's hands rise 18 units above his head joint against Kyle's 20, which clears the top of his head (about 12 above the joint), and in the raise into the top attack (`BOTH_S2_S1_T_`) his forearms pass over his head as Kyle's do. Raised hands clear the head, so no lift or arm IK is needed. What looked like the difference was one frame: the test harness loops a one-shot swing, and where it wraps from the last frame back to the first, the reference model interpolates the bones' own rotations (its shoulders shoot up and its elbows spread) while the retarget interpolates directions. Swings in play do not loop; they chain with a cross-fade.

**Collarbones keep their own slope.** The two skeletons hang the collarbone differently: Jedi Academy's from the upper back (`thoracic`), 0.11 arm lengths below the neck, lying level; Morrowind's from `Bip01 Neck` itself, sloping 26° down to the shoulder. Aimed like the other bones, the Morrowind collarbone turned level too, which lifted the shoulders by about 0.1 arm lengths in every pose: the characters looked hunched, and raised hands rode 0.08 arm lengths higher against the head than Kyle's. The collarbones are now `orient` mappings (source frame: collarbone line, spine line `lower_lumbar → thoracic` for its twist), so the Jedi Academy collarbone's turn from its rest pose is applied to the Morrowind collarbone's own rest slope. Over every `BOTH_` frame the head's height above the shoulders now differs from Kyle's by 0.02 arm lengths on average (0.09 before), and the hands, measured from the neck, by 0.08 (0.14 before); from the shoulders they are unchanged (0.05). The worst single frames are acrobatics (`BOTH_BACK_FLIP_UP`, `BOTH_JUMPATTACK6`: 0.16 and 0.26), where the whole body turns fast. In game, at the top of the raise into the top attack, Fargoth's hands rise 15 units above his head joint and Kyle's 16 at Fargoth's size: raised hands sit where Jedi Academy puts them, just over the top of the head. The test asserts the averages. The staff style (style 7) matches as well as the other styles; its worst frames (0.16 from the shoulders) are where both hands reach behind the back.

`JEDIWIND_DEBUG_RETARGET=1` prints the 25 sequences furthest apart, `=frames` every frame.
