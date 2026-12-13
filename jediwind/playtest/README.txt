Jediwind playtest

Start "Jediwind Playtest.exe" and pick a plate:

  1  Saber Duels           a fight at once in Vivec's arena: trained, saber in
                           hand, and the test menu open to choose an opponent.
                           "Back outdoors" in the test menu goes to Balmora.
  2  Jediwind              Morrowind with every Jediwind feature and the test
                           menu: the main menu, for a new character (character
                           creation from the start) or a save. In it:
                           lightsabers (Jedi Academy styles, parries, locks,
                           two sabers, the Great Houses' own); saber
                           modification (crystals, lenses, colours: the
                           inventory's Saber tab); blasters (eleven
                           Jedi Academy guns, archers carry them, sabers turn
                           bolts back); Sith and the light side's Wind knights
                           (the Jedi of this world) on the roads (ambushes,
                           patrols, battles) and in lairs; Force powers, the
                           light and dark side, holocrons, Force training;
                           acrobatics, kicks, ragdoll deaths, dismemberment,
                           kill cams, RPG or Duel Mode
  3  Starwind              the Starwind total conversion: its main menu

THE TEST MENU: Shift+F10, any time in the game. Click to bring in opponents,
go to the dark or light side, set your skills, refill, or travel.

During character creation the game keeps weapons and powers locked until you
have your papers. "Unlock fighting now" in the test menu (under YOU) lifts that
at once; character creation goes on as usual.

Older keys still work (hold Shift): F1 Sith ambush, F2 light side patrol,
F3 battle, F4 lone Sith, F5 Sith lair, F6 light side lair, F7 back outdoors,
F8 full dark side, F9 five levels up, F12 help.

RPG MODE OR DUEL MODE: Options > Scripts > Jediwind, "Combat mode", or the
button in the test menu. In Duel Mode one or two clean lightsaber hits kill
anyone, you too; everyone with a lit saber is quick whatever their stats,
fatigue comes back four times as fast, and Intelligence and Willpower give you
ten times the Force. Set your auto-block there (chance, arc, wear), or turn it off
and hold Block yourself: mouse button 5 or Y, changed under "Block key" there.

TRUE BALANCE: press G with your Force full. It spends all of it, and for 10
seconds everyone and everything else all but stops while you move and strike at
full speed. Your swings go through everyone they meet; the pieces slide apart
and start to smoke when time picks up again. Length and world speed are under
Options > Scripts > Jediwind, "True Balance".

BLADE PHYSICS: Options > Scripts > Jediwind, "Blade Physics", while playing. In
third person no two swings look quite alike (swing variation) and the blade lags
and runs on a little (blade weight). Blades, guards, shields and walls knock it
aside, and a swing slows as it cuts through a body, so no two cuts are the same
(blade contact). 0 is off, 1 normal, 2 the most.

FULL DARK SIDE BY HAND. Open the console (~), and type:
    player->setmysticism 100
    luap
    I.JediwindAlignment.add('dark', 400)
    exit()

GONE since an earlier playtest: the spin slash (back then forward while
attacking). It is a plain swing now.

WHAT TO TRY (not yet judged by a person playing)
  - A new character: the classes Force User and Duelist, and the birthsign
    The Balance (stronger will, surer hands, and every deed counts half as
    much again for the light or the dark side).
  - NEW: guns in first person, as in Jedi Academy. Draw one from the pack (a new
    game has all eleven) and the view goes to first person; put it away and you
    get your view back (Options > Scripts > Jediwind, Guns). The crosshair is
    red over enemies and green over everyone else, with your power cells beside
    it. Attack fires; Block (mouse button 5 or Y) is the second trigger: hold it
    with the disruptor for the scope, the bowcaster's bolts bounce, and the
    rocket launcher's rocket follows whoever is under the crosshair.
  - NEW: opponents with guns. Test menu, FIGHT: "Trooper, blaster rifle" and
    "Three troopers, mixed guns". They stand and shoot, wide at first and truer
    the longer they see you; some kneel, and they back off when you come close.
    Fight them with a gun, then with a saber: your blade now moves to meet each
    bolt before it lands. Do they hold each gun properly?
  - NEW: opponents with sabers think like Jedi Academy's. The better their
    skill, the more they can do (a novice only swings; experts dodge, throw the
    saber and push you away), and they grow bolder or more careful as the fight
    goes. Try an Acolyte, then a Sith Lord.
  - NEW: Morrowind's own melee weapons are lightsabers (heavy, light and mixed
    blades): look at guards, bandits, shops and what you find. Weapons that
    quests need stay as they were.
  - NEW: combos work as in Jedi Academy. Hold attack and change direction as
    each swing ends: opposite ways (left, right, left) fan with no gap, others
    swing round. DELAYED attacks: let a swing finish, then press attack and a
    direction as the blade comes back: it goes on from there. The strong style
    gives three at most, each a step round from the last. Attack alone is one
    overhead swing.
  - NEW: Jedi Academy's move keys. Jump + forward + attack, jump + side +
    attack; crouch + forward + attack (fast: lunge; two sabers and staff: a
    twirl, and you can walk on while it spins); back + attack with an
    enemy behind; forward + attack at someone on the ground; attack + alternate
    attack standing still (kata); alternate attack with a staff (kicks, and a
    spin kick when you are surrounded); Force pull level 3 with attack held;
    two sabers with enemies on both sides. Near the end of the staff's kata,
    hold a direction to roll out of it.
  - NEW: look up or down while you swing: the blade follows the mouse.
  - NEW: moves off walls. They now work with a saber out OR nothing drawn (not
    with fists, a spell or another weapon up), at any Mysticism as long as
    "Easy acrobatics" is on (Options > Scripts; it is, unless you turned it off):
      long jump    Force speed, then at once forward + jump; attack in the air
                   strikes; a wall you fly into is grabbed
      wall run-up  run at a wall and hold forward + jump; jump again flips
                   back off, and a low wall you go over
      along a wall forward + toward the wall beside you + jump
      wall grab    in the air, hold a direction toward a wall and press jump:
                   you hang a moment and spring off the other way, and can do
                   it again at the next wall
      side flip    left or right + jump with a wall on that side
  - NEW: knocked down, you lie there until you choose. Hold jump to spring up,
    forward or back to kick your way up (it knocks people down), left or right
    to roll. Opponents who use the Force do it too.
  - NEW: Duel Mode swings are exactly as fast as Jedi Academy's (they were a
    quarter faster).
  - The staff is held out by its middle in one hand again when you stand.
  - New: smoother combat animations. Each swing should carry its motion into
    the next one, with no stall or snap where they meet, in every saber style.
    Also turn about while walking or running (no jump in the feet or the
    blade), and see the blades ease together as a saber lock starts.
  - The kata: V (Options > Controls, "Kata"), standing or running.
  - Repeat one direction: it should get parried, and then knocked aside.
  - Parry while you walk, run, strafe or jump: the guard shows over the stride
    (a flip plays through instead).
  - Dismemberment: kill with a lightsaber and the body is cut where the blade
    went through it: a level swing at the waist takes the upper body off, an
    overhead chop splits it, a swing at an arm or the neck takes that. The cut
    faces glow and smoke. What comes off falls limp, and can be cut again, as
    can the body. Easiest to see in Duel Mode (one or two hits kill). A kill
    that only clips the edge of someone cuts nothing off. How often:
    Options > Scripts > Jediwind, "Dismemberment chance".
  - Deaths: a body falls by itself, over steps and against walls. Not for you?
    "ragdoll deaths = false" in settings.cfg under [Jediwind].
  - The sabers of the Great Houses, the curved Ayleid Moonsaber and the Dwarven
    Phaseblade: a new game carries all seven. Some House guards and Ordinators
    carry theirs. In an older save: console, luag, then
        I.Jediwind.giveSwordSaber(world.players[1], 'moonsaber')
    (or phaseblade, hlaalusaber, redoransaber, telvannisaber, indorilsaber,
    dressaber)
  - Win a saber lock (blades that meet sometimes lock): tap attack as fast as
    you can.
  - Two or three opponents at once; a staff opponent.
  - Indoors, and at midnight (test menu): flare, saber light and trails.
  - The Saber tab of the inventory: a new game carries every crystal and lens.
    Attune a colourless kyber crystal, fit a lens, bleed or heal a crystal.
  - Two sabers: with a saber drawn, press the saber style key until the
    style reads "Two sabers" (a new game carries three single sabers).
  - Blaster deflection: face an archer (they carry blasters now) with a saber
    drawn; bolts you meet fly back at them. Or shoot a saber fighter with the
    blaster rifle from a new game's pack and watch the bolt come back.
    In an older save: console, luag, then
        I.JediwindBlasters.giveBlaster(world.players[1], 'rifle', 60)
  - Force powers against you: fight Sith or Jedi (test menu) or strong mages.
    Held in a grip? Use Force push to break free. Too many or too few powers:
    "npc force powers" in settings.cfg under [Jediwind] (0 = none, 1, 2).
  - Use a holocron from the inventory (two Jedi, two Sith in a new game).
  - The cinematic shaders: press F2 in the game (post-processing must be on:
    Options > Video > Post Processing) and move these to the active list, in
    this order:
        anamorphicdof     the duel sharp, the background in tall oval bokeh
        anamorphicflare   blades, clashes and locks throw a long streak
        cinematicgrade    film contrast, teal shadows, warm highlights
        cinemalens        vignette, colour fringes, film grain
        letterbox         cinema bars (the interface is drawn over them)
    Each has sliders in the same window. Best at night and indoors; try a
    saber lock. In daylight a blade against the bright sky flares little.
Too bright? Turn down "clash flare strength" in settings.cfg under [Jediwind]
(0 = off).

This is a frozen copy: later builds do not change it. Its settings, saves and
logs are in the profile folders here; your other profiles are not used.
