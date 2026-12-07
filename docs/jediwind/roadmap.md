# Roadmap

| # | Milestone | State |
|---|---|---|
| 1 | Clean OpenMW 0.51.0 base, reproducible build | done |
| 2 | Native PK3 provider, `jediacademy/` namespace, install detection | done (in-world mount verified) |
| 3 | GLA decoder, verified on retail | done |
| 4 | `animation.cfg` + playback | done |
| 5 | Retargeting library + race profiles | done (retail-tested) |
| 6 | **In-world retargeting**: retargeter driving a live NPC skeleton | done for NPCs via Lua (Dunmer and Argonian verified in-world); `CharacterController` selection, player and first-person are next |
| 7 | GLM mesh import, saber hilts first (rigid, `*default`) | header only |
| 8 | Lightsaber as a weapon type (blade, hum, glow, attach to Weapon Bone) | — |
| 9 | Directional saber combat (stance + swing direction → JA attack sequences) | — |
| 10 | Blade collision and parry/deflect | — |
| 11 | RPG integration (skills, fatigue cost, Force as a magicka-like resource) | — |
| 12 | Acrobatics and movement (flips, rolls, Force jump) through native movement control | — |
| 13 | Force powers | — |

## Next objective: milestone 6b

1. Have `CharacterController` choose JA sequences: an idle stance while a (placeholder) saber is drawn, and one attack per swing, with native animation elsewhere.
2. Drive the player in third person, then decide on first person (the `xbase_anim.1st.nif` skeleton already binds with 0 unresolved bones).
3. Keep feet level: orient them from the hip line and world up instead of the pelvis frame.
4. Disable head tracking and spine yaw for driven actors, so they can't fight the stance.
5. Acceptance: an NPC in combat switches between the stance and an attack, then returns to native animation when the weapon is sheathed.

Done in milestone 6: the per-actor `SceneDriver` and the Lua API (`playJediAcademy`, `stopJediAcademy`, `getJediAcademySequence`), plus the skinning refresh, which keeps bodies and clothes in step with heads and armour. The isolated screenshot harness is in `testing.md`.
