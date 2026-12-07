# Roadmap

| # | Milestone | State |
|---|---|---|
| 1 | Clean OpenMW 0.51.0 base, reproducible build | done |
| 2 | Native PK3 provider, `jediacademy/` namespace, install detection | done (in-world mount verified) |
| 3 | GLA decoder, verified on retail | done |
| 4 | `animation.cfg` + playback | done |
| 5 | Retargeting library + race profiles | done (retail-tested) |
| 6 | **In-world retargeting**: retargeter driving a live NPC/player skeleton from `CharacterController` | **next** |
| 7 | GLM mesh import, saber hilts first (rigid, `*default`) | header only |
| 8 | Lightsaber as a weapon type (blade, hum, glow, attach to Weapon Bone) | — |
| 9 | Directional saber combat (stance + swing direction → JA attack sequences) | — |
| 10 | Blade collision and parry/deflect | — |
| 11 | RPG integration (skills, fatigue cost, Force as a magicka-like resource) | — |
| 12 | Acrobatics and movement (flips, rolls, Force jump) through native movement control | — |
| 13 | Force powers | — |

## Next objective: milestone 6

1. When `NpcAnimation` builds an actor, read the live `SceneUtil::Skeleton`/OSG bone hierarchy into a `Retarget::Skeleton`, and cache one `Retargeter` per (profile, skeleton model) pair. Choose the profile from the race's skeleton (`base_animkna` → beast).
2. Give each actor a `SequencePlayer` and a `GlaSampler`.
3. After the native keyframe controllers update, read the native local transforms into a `Pose`, run `apply` with a weight and mask, and write the result back to the bone nodes.
4. Have `CharacterController` pick the sequence: start with an idle stance (`BOTH_SABERFAST_STANCE`) and one attack, triggered by a debug console command or Lua.
5. Acceptance: an armoured Dunmer in Seyda Neen holds the JA stance and plays one attack, with armour and weapon following. Then the same for an Argonian, whose tail and legs stay native.
