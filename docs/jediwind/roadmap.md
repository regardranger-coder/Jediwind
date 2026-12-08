# Roadmap

| # | Milestone | State |
|---|---|---|
| 1 | Clean OpenMW 0.51.0 base, reproducible build | done |
| 2 | Native PK3 provider, `jediacademy/` namespace, install detection | done (in-world mount verified) |
| 3 | GLA decoder, verified on retail | done |
| 4 | `animation.cfg` + playback | done |
| 5 | Retargeting library + race profiles | done (retail-tested) |
| 6 | **In-world retargeting**: retargeter driving a live NPC skeleton | done (Dunmer and Argonian verified in-world) |
| 6b | Combat selection from `CharacterController` for all melee weapons | done for NPCs (one-handed long blade in-world); other styles, player third/first person not yet seen in-world |
| 7 | GLM mesh import, saber hilts first (rigid, `*default`) | decoder and OSG builder done (unit- and retail-tested: 18 hilts, 78 character models); skinned character meshes not started |
| 8 | Lightsaber as a weapon type (blade, hum, glow, attach to Weapon Bone) | lightsaber items, hilts and blades in world (single saber and staff); weapon aim from the Jedi Academy hand tag in world (staff stance fixed); ignition, sounds (by log) and soft glow in world; an ordinary spear in the staff stance in world |
| 9 | Directional saber combat (stance + swing direction → JA attack sequences), combos | done for the player in world (medium style); NPC AI attacks and the other styles not yet watched with combos |
| 10 | Blade collision and parry/deflect | parry by stats with JA guard and bounce, in world both ways (by log); geometric blade clash in world (by log); clash effect from `.efx` files (TFU pack mounted), in world by screenshots; blade-contact hits in world (by log); saber locks in world; special moves implemented |
| 11 | RPG integration (skills, fatigue cost, Force as a magicka-like resource) | part 1: swing speed from weapon skill, weapon speed and fatigue (in world); acrobatics and kicks train Acrobatics and Hand-to-hand; Jediwind moves cost fatigue. Force pool from Willpower and Mysticism with regeneration, kept in the save by Lua, with a HUD bar (in world); Force powers train Mysticism and have levels from it; resting and waiting refill the Force (implemented, unit-tested). Complete; resting refill not yet seen in world |
| 12 | Acrobatics and movement (flips, rolls, Force jump) through native movement control | flips, aerials, jump attacks, kicks, JA knockdowns, rolls and wall moves in world (documented as "milestone 11" parts 1-3); Force jump in world with milestone 13 |
| 13 | Force powers | part 1: push, pull, jump and heal, player keys, NPC use in fights (in world). Part 2: speed, sense, mind trick, protect, absorb, grip, lightning, drain, rage and saber throw, levels 1-3, push resist, powers with nothing drawn, power selection on the HUD (all in world for the player, by log and screenshots: grip, lightning, drain, saber throw, the five timed powers, mind trick, push resist, HUD selection); NPC use of the new powers seen only by log (the guard's push resisted); level 1-2 and "no saber" gestures not watched. Jedi Academy's team powers and light/dark alignment are left out |

## Next objective

1. Milestone 11, acrobatics (parts 1 to 3 in world: jumps, flips, jump attacks, kicks with step-in, JA knockdowns, rolls, cartwheels, aerials, wall flips and wall runs): see butterflies, roll get-ups and wall leap-offs in world; NPC rolls and wall moves; knockdowns from heavy saber hits. Milestone 10 part 5, special moves (NPC kata and player stab down seen in world): see the lunge and back attack; a short delay before a kata's first hit. Milestone 10 part 4, saber locks (in world, one lock seen): tune the push and drift, and decide whether walking fighters may lock. Milestone 10 part 3, blade hits (in world by log): decide whether weapon skill should also scale damage or swing speed. Then Jedi Academy combat continues with saber locks, special moves and knockdowns, or milestone 11 (RPG integration).
2. Look at the player in first person (`xbase_anim.1st.nif` binds and plays) and decide whether first person keeps Jedi Academy animation or stays native.

Done in milestone 6b: `CharacterController` selection for every melee weapon (four saber styles by weapon type; stance, wind-up hold, chop/thrust/alternating slashes), the `[Jediwind]` settings (`melee weapons as sabers`, on by default, and `blend time`), a second twist reference for the arms, and level feet through the new `level` mapping (since replaced: feet now copy the source foot). Head tracking and spine yaw run before the driver writes, so they cannot fight the stance and needed no change.
