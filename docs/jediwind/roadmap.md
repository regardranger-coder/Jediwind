# Roadmap

| # | Milestone | State |
|---|---|---|
| 1 | Clean OpenMW 0.51.0 base, reproducible build | done |
| 2 | Native PK3 provider, `jediacademy/` namespace, install detection | done (in-world mount verified) |
| 3 | GLA decoder, verified on retail | done |
| 4 | `animation.cfg` + playback | done |
| 5 | Retargeting library + race profiles | done (retail-tested) |
| 6 | **In-world retargeting**: retargeter driving a live NPC skeleton | done (Dunmer and Argonian verified in-world) |
| 6b | Combat selection from `CharacterController` for all melee weapons, level feet | done for NPCs (one-handed long blade in-world); other styles, player third/first person not yet seen in-world |
| 7 | GLM mesh import, saber hilts first (rigid, `*default`) | header only |
| 8 | Lightsaber as a weapon type (blade, hum, glow, attach to Weapon Bone) | — |
| 9 | Directional saber combat (stance + swing direction → JA attack sequences) | — |
| 10 | Blade collision and parry/deflect | — |
| 11 | RPG integration (skills, fatigue cost, Force as a magicka-like resource) | — |
| 12 | Acrobatics and movement (flips, rolls, Force jump) through native movement control | — |
| 13 | Force powers | — |

## Next objective

1. Check in-world that the 0.25 s grace period removes the brief drop-outs seen in the 6b combat run, and look at the medium, strong and staff styles.
2. Verify the player in third person; decide first person (the `xbase_anim.1st.nif` skeleton already binds with 0 unresolved bones).
3. Milestone 8 (lightsaber weapon type) and 9 (directional combat: movement picks the swing direction, as in Jedi Academy).

Done in milestone 6b: `CharacterController` selection for every melee weapon (four saber styles by weapon type; stance, wind-up hold, chop/thrust/alternating slashes), the `[Jediwind]` settings (`melee weapons as sabers`, on by default, and `blend time`), a second twist reference for the arms, and level feet through the new `level` mapping. Head tracking and spine yaw run before the driver writes, so they cannot fight the stance and needed no change.
