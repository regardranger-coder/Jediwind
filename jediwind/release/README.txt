Jediwind-Alpha v0.4.0
=====================

Jediwind brings Jedi Academy's saber combat, Force powers and light and dark
side alignment to Morrowind. It is built on OpenMW 0.51.0.

This is an alpha: expect rough edges, and keep backups of saves you care about.


What you need
-------------
- Windows 10 or 11, 64-bit, with a graphics card that supports OpenGL 3.
- Your own installed copy of The Elder Scrolls III: Morrowind (Steam, GOG or
  disc). Tribunal and Bloodmoon are used when present.
- Your own installed copy of Jedi Knight: Jedi Academy (Steam, GOG or disc).

Jediwind does not include any files from either game. It reads them from
where you installed them and never changes them.


Installing
----------
1. Extract the whole zip to a folder (right-click it, Extract All). Setup does
   not work from inside the zip.
2. Double-click "Jediwind Setup.exe".
3. Check the folders it found, press any of them to change it, and press
   Install. No administrator rights are needed.

Windows may say "Windows protected your PC", because Jediwind is not signed by
a company it knows. Check that you have the download from Jediwind's own page
(https://github.com/regardranger-coder/Jediwind), then choose More info, Run
anyway. If you would rather not, the source is in the folder "source".

By default the game goes to %LOCALAPPDATA%\Programs\Jediwind and your settings
and saves to Documents\My Games\Jediwind. A normal OpenMW installation and its
saves (Documents\My Games\OpenMW) are left alone. Once it is installed you can
delete the extracted folder.

Setup looks for both games in Steam, GOG and Windows' list of programs, and in
the usual folders. It imports your Morrowind.ini (with OpenMW's
openmw-iniimporter): Tribunal and Bloodmoon, their archives and the game's
settings.

Installing without the window (for example in a script):
  "Jediwind Setup.exe" --silent [--install-dir <folder>] [--profile-dir <folder>]
  [--morrowind <folder>] [--jedi-academy <folder>] [--no-start-menu]
  [--no-desktop] [--no-register]


Playing
-------
Start Jediwind from the Start menu or the desktop shortcut. Its launcher has
two buttons:
  Jediwind      Morrowind with Jediwind: New Game goes through Morrowind's
                character creation as usual.
  Saber Duels   a fight at once in Vivec's arena: trained, saber in hand, and a
                test menu to pick opponents (Shift+F10). A save made there
                belongs to Saber Duels: load it from there.

A new game puts a starter kit in your inventory: three sabers (green, blue
and red), a red double-bladed staff and a Prismsaber, whose blade can be any
colour. Every game also gives you one Unstable Prismsaber, whose blade
crackles with lightning: K tunes both the blade's colour and the
lightning's. Either Prismsaber's blade can also be Void: a black core in a
white glow. Equip one and ready it with F.

Controls are Morrowind's own:
  F            ready or put away your weapon
  R            ready magic
  E            jump; hold it for a Force jump
               (jump again in the air by a wall to run along it or flip off
               it). With a saber or nothing drawn: forward + jump at
               a wall runs up it; in the air, jump with a direction held
               toward a wall grabs it; Force speed, then at once forward +
               jump is a long jump.
               Knocked down: hold jump to spring up, forward or back to kick
               up, left or right to roll.
  Space        activate
  Alt          alternate attack
  Mouse button 4 or H   dodge: roll the way you are moving (back if
               standing); tapping a direction twice also dodges. Attack
               during the roll for a roll stab.
  Combos       hold attack and change direction as each swing ends; or let the
               swing finish and press attack and a direction as the blade
               comes back (a delayed attack)
  Moves        jump + forward or side + attack; crouch + forward + attack
               (fast style: a lunge; two sabers or a staff: a twirl);
               back + attack with an enemy behind; attack +
               alternate attack standing still (kata); alternate attack with
               a staff (kick; surrounded, a spin kick). Look up or down while
               you swing to bend the blade.
  L or middle mouse button   change saber style (fast, medium, strong)
  K            tune the Prismsaber: pick its blade colour from a spectrum or
               set red, green and blue (or Options, Scripts, Jediwind,
               Prismsaber: type a hex colour or move the sliders)
  1 to =       the Jediwind hotbar: put Force powers on it, press to use them
  F1           Morrowind's quick-keys menu
  Tab or right mouse button   inventory and the other menus
  P            switch first and third person

What Jediwind changes:
- Sabers fight with Jedi Academy's swings, chains, blocks, parries and saber
  locks, in three styles, in first and third person.
- Force powers (push, pull, jump, speed, heal, grip, lightning, saber throw
  and more, in three levels) with their own Force points. Ilvas Tharen in the
  Balmora Guild of Mages, by its steward, teaches for gold the powers you do
  not know yet; talk to him.
- Light and dark side alignment: your choices (theft and murder count) move
  you, and the dark side changes how you look and how the windows look.
- Movement, flinches, knockdowns and deaths use Jedi Academy's animation for
  you and the people of Morrowind. Bodies lie along slopes.
- Sabers are drawn and put away with Jedi Academy's animation: the hilt comes
  off the belt and the blade ignites on the way up, with a flare at the
  emitter; putting it away, the blade snaps back into the hilt.
- Saber trails, wall sparks and scorch marks, and Jedi Academy's sounds.
- Saber gore: cuts sizzle, and a killing cut throws burned, smoking chunks
  and can take off an arm, leg or head, burned at both ends. Turn it off or
  set the dismemberment chance in Options, Scripts, Jediwind, Combat.
- Easy acrobatics (on by default): jump sideways for a cartwheel or aerial,
  forwards or backwards for a flip, without waiting for the Acrobatics skill.
  The dodges, Force jump hold time and easy acrobatics are all in
  Options, Scripts, Jediwind, Combat.
- Kill cams: when your blow kills the last enemy fighting you, the camera
  moves in and sweeps round the two of you in slow motion. Tune or turn them
  off in Options, Scripts, Jediwind, Kill cam.
- Lightsabers hurt ghosts, daedra and other creatures immune to normal
  weapons, as silver and enchanted weapons do.
- NPCs with sabers duel: they circle you, step back out of combos and roll
  clear of your swings.
- Dangerous roads: travelling the wilderness you meet the dark side's Sith
  lying in wait, patrols of the light side's Wind (hostile only if you walk
  the Dark Side), the two orders at war, and lone Sith duellists. Set how often
  on the Jediwind page of the Options menu (off, rare, normal, dangerous).
- Lairs: 26 side dungeons (tombs, caves, Dwemer ruins; none that a quest
  uses) hold 5 to 10 of the Sith or the Wind, led by one who may carry a
  Prismsaber, or among the Sith an unstable saber, a red blade crackling
  with lightning that sharpens its wielder's long blade skill.
- Daedric Hatesabers (Morrowind): Dremora Lords, and some lesser Dremora,
  carry a flat blood-red blade with a black heart and crimson lightning on
  a Daedric longsword's handle. The first of them, Bathax's Hateblade, is
  locked in a chest in the Hall of Fyr in Tel Fyr; a datapad on its lid (a
  Starwind datapad when Starwind is loaded, else a paper note) tells
  how it got there.
- House sabers (Morrowind): about one guard in four of Hlaalu, Redoran and
  Telvanni carries the House's own lightsaber: a quick gold needle, a heavy
  ember-red blade, a violet one that crackles. One Ordinator in four
  carries Indoril's blue blade. House Dres has nobody on Vvardenfell; its
  short green saber is in a strongbox upstairs in the Suran Slave Market.
- Two blades nobody carries: the Ayleid Moonsaber, a curved blade of
  moonlight, lies in a reliquary before the statue in the Shrine of Azura;
  the Dwarven Phaseblade, a half-there amber bar, in a trapped coffer in the
  Dwemer ruin of Nchardahrk.

Third-person camera: Options > Jediwind > Camera moves the camera to your
left or right shoulder (and up or down), so enemies in front are not hidden
behind you. A "Swap camera side" key can be bound in the Controls settings.

Settings: the in-game Options menu, or the [Jediwind] section of
Documents\My Games\Jediwind\settings.cfg (for example
"jedi academy reactions = false" brings back Morrowind's hit reactions).

Ragdolls: a body that dies falls by itself, mixed with Jedi Academy's death
animation, and comes to rest on the ground, steps and walls around it (what
Jedi Academy's "broadsword" cheat turns on). "ragdoll deaths = false" in the
[Jediwind] section keeps the animation alone.

Blasters: with Starwind or another mod whose ranged weapons are blasters,
set "ranged weapons as blasters = true" in that [Jediwind] section. Bows are
then held as Jedi Academy pistols and crossbows as rifles, aimed and fired
with Jedi Academy's animation (not in first person).

Jedi Academy mods: PK3 mods (saber hilts, trails, sounds, effects) can be
added by putting lines like this at the end of
Documents\My Games\Jediwind\openmw.cfg, later ones winning:
  jedi-academy-archive="C:\path\to\the-mod.pk3"

Morrowind mods are added the OpenMW way: data= and content= lines in the same
openmw.cfg.

Updating: run the new version's setup. It installs over the old one and keeps
your saves and settings. It writes openmw.cfg anew, carries over the mods you
added to it, and keeps the file as it was beside it
(openmw.cfg.before-setup-<date>).


If something goes wrong
-----------------------
If setup stops, its log is Jediwind-setup.log in your %TEMP% folder.

The log is Documents\My Games\Jediwind\openmw.log. Please include it in a
bug report, with what you did and what happened. Lines saying that
textures/jediwind/... files were not found are expected: the game draws those
itself.

- "Jedi Academy assets not found" in the log: Jedi Academy's folder is wrong.
  Run setup again and pick the folder that holds GameData.
- Black screen or no window: update your graphics driver.


Uninstalling
------------
Settings > Apps > Installed apps > Jediwind > Uninstall, or run
"Uninstall Jediwind.exe" in the install folder. Your settings and saves in
Documents\My Games\Jediwind are kept; delete that folder too to remove them.
Morrowind and Jedi Academy are not touched.


Known issues in this alpha
--------------------------
- Saber combat is the focus; Morrowind's other weapons keep their own
  animation in first person.
- Knockouts from running out of fatigue still use Morrowind's animation.
- Bodies lying over water are fitted to the bed below, not to the surface.
- Only Windows is packaged.


Licence and source
------------------
Jediwind and OpenMW are free software under the GNU General Public License,
version 3 (LICENSE.txt). The source code is the file
Jediwind-0.4.0-source.zip in the folder "source" of this download, and at
https://github.com/regardranger-coder/Jediwind. The libraries
the game uses keep their own licences; see the folder licenses
in the game's folder.

Jediwind is a fan project. It is not made, endorsed or supported by
Bethesda Softworks, ZeniMax, Raven Software, Activision or Lucasfilm, and it
contains none of their files. Morrowind and Jedi Academy must be bought from
their publishers.
