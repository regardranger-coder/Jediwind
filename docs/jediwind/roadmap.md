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
| 9 | Directional saber combat (stance + swing direction → JA attack sequences), combos | done for the player in world (medium style); NPC AI attacks and the other styles not yet watched with combos; Jedi Academy controls (press to swing, hold to chain in the direction held, guard reading, sequence crossfades) in world for the player (by log and screenshots) |
| 10 | Blade collision and parry/deflect | parry by stats with JA guard and bounce, in world both ways (by log); geometric blade clash in world (by log); clash effect from `.efx` files (TFU pack mounted), in world by screenshots; blade-contact hits in world (by log); saber locks in world; special moves implemented |
| 11 | RPG integration (skills, fatigue cost, Force as a magicka-like resource) | part 1: swing speed from weapon skill, weapon speed and fatigue (in world); acrobatics and kicks train Acrobatics and Hand-to-hand; Jediwind moves cost fatigue. Force pool from Willpower and Mysticism with regeneration, kept in the save by Lua, with a HUD bar (in world); Force powers train Mysticism and have levels from it; resting and waiting refill the Force (implemented, unit-tested). Complete; resting refill not yet seen in world |
| 12 | Acrobatics and movement (flips, rolls, Force jump) through native movement control | flips, aerials, jump attacks, kicks, JA knockdowns, rolls and wall moves in world (documented as "milestone 11" parts 1-3); Force jump in world with milestone 13 |
| 13 | Force powers | part 1: push, pull, jump and heal, player keys, NPC use in fights (in world). Part 2: speed, sense, mind trick, protect, absorb, grip, lightning, drain, rage and saber throw, levels 1-3, push resist, powers with nothing drawn, power selection on the HUD (all in world for the player, by log and screenshots: grip, lightning, drain, saber throw, the five timed powers, mind trick, push resist, HUD selection); NPC use of the new powers seen only by log (the guard's push resisted); level 1-2 and "no saber" gestures not watched. Jedi Academy's team powers and light/dark alignment are left out. Lightning draws its own bolts from the hand (in world, screenshots) |
| 14 | Interface theme: Jediwind's own look in place of Morrowind's | frames, colours, main menu and windows in world (screenshots); loading screens not yet captured |
| 15 | Jedi Academy's default controls (saber, acrobatics, Force) and a hotbar in the manner of an MMO (1 through =) | implemented, compiled, unit-tested; not yet seen in world |
| 16 | Jediwind's HUD (light and dark side looks) and experience from kills, quests and skills | implemented, compiled, unit-tested (HUD art); in-world tested (both HUDs, kill and journal XP) |
| 17 | The windows in the same light and dark looks, switched live; the side's emblem on every title and behind the inventory; a Force bar in the character window | implemented, compiled, unit-tested; in-world tested (screenshots: both sides' windows, title emblems, watermark, Force bar). Live switching mid-game not yet watched |
| 18 | A Force Powers tab in the magic window (levels, costs, descriptions, click to select) and a legend in the map window | implemented, compiled, unit-tested (every power's strings); in-world tested (screenshots, both sides: the tab's powers, glyphs, levels, costs and greyed unknown powers; the legend). Selecting by click not yet tried |
| 19 | Light and dark side alignment: points from deeds, the rating, an Alignment tab in the Stats window | implemented, compiled, unit-tested; in-world tested (the tab at three ratings, crimes giving dark side points). Alignment shaping the Force (costs, level 3 needs the side), the windows' look following it, and the dark side greying the player's body (yellow eyes, a Khajiit's patchy fur): implemented, compiled, unit-tested; in-world tested by screenshots |

## Next objective

1. In-world checks still open. Milestone 13: NPCs using the part 2 powers on the player (`JEDIWIND_AI_FORCE_POWER`), levels 1 and 2, powers used without a saber, and resting refilling the Force. Milestone 12: butterflies, roll get-ups and wall leap-offs; NPC rolls and wall moves; knockdowns from heavy saber hits. Milestone 10 part 5: the lunge, the back attack and the kata's new 0.25 s wind-up before its first hit.
2. Open decisions. Saber locks (one lock seen): tune the push and drift, and decide whether walking fighters may lock. Blade hits: decide whether weapon skill should also scale damage.
3. Look at the player in first person (`xbase_anim.1st.nif` binds and plays) and decide whether first person keeps Jedi Academy animation or stays native.

Done in milestone 6b: `CharacterController` selection for every melee weapon (four saber styles by weapon type; stance, wind-up hold, chop/thrust/alternating slashes), the `[Jediwind]` settings (`melee weapons as sabers`, on by default, and `blend time`), a second twist reference for the arms, and level feet through the new `level` mapping (since replaced: feet now copy the source foot). Head tracking and spine yaw run before the driver writes, so they cannot fight the stance and needed no change.
