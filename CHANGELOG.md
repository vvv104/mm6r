# Changelog

All notable changes of mm6r. Versions follow `docs/en/release.md`: before 1.0,
`0.<milestone>.<patch>`.

## 0.9.0-beta.5 — 2027-01-02

The fifth beta inside milestone M9: mostly fixes, many of them from players'
reports and contributors, the fire spells in fire of our own, and the
first packages for macOS and Linux built by hand. Windows zip as before.

### New

- Fire Bolt flies as a boiling lump of flame shooting tongues and bursts as a
  bush of flame with sparks flung every way; a shot with no target flies
  into the view's cross.
- Meteor Shower's rocks burn as they fall: a dark rock glowing through its
  cracks, a tongue of fire behind it turning to smoke, each bursting where
  it lands with a white flash.
- The fire spells light what is around them as they fly and burst.
- Each fire follows its original more closely: the brazier's free flame,
  the rock's and the piles' frames, the speed of the original's flames.
- The settings window: Skip the intro on its Video page and Outline the
  target on Enhanced ([berilevi](https://github.com/berilevi)), and Use the system's pointer: off, the
  arrow of the player's MM6.exe ([berilevi](https://github.com/berilevi)).
- macOS and Linux: packages made by hand with `scripts/build.sh` (not
  attached to this release), the game's folder asked for at the first
  start ([Waschnick](https://github.com/Waschnick)); the right Option key is the right Ctrl on a Mac, the
  target cursor on a Retina display as large as elsewhere, Wayland on
  Linux ([Waschnick](https://github.com/Waschnick)); the simulation the same on ARM ([berilevi](https://github.com/berilevi)).

### Fixes

- The trigger (Space) acts on what the pointer (the cross in free look)
  names, its hint shown: a chest or a barrel beside a bed no longer opens
  while the bed is searched. Items on the ground and the dead are still
  taken in the strip down the middle of the view, the key held too, and a
  hidden switch, which names nothing, the nearest.
- A monster indoors notices the party through the doorways between the
  rooms, as the original: a table or a low wall in a room no longer hides
  the party (a Soldier behind a table in Silver Helm Stronghold).
- Monsters no longer get stuck in doorways or on each other: they give
  down to the party's size through doorways, and pass each other when two
  hold each other up.
- The character window's damage adds the weapon in the other hand.
- The volcano's slope slides the party down, pits hold it, and falls hurt
  as in the original.
- After the turn-based mode the frame and the character window follow the
  one who acts, not the one clicked before it.
- The spellbook's button has no hint for a character with no school.
- Kriegspire's well is named in white, not as a dungeon's door.
- One of the street talked to turns to face the party.
- Indoors a face is drawn only from its front.
- Indoors the party steps over no gap between floors.
- A lever in the Hall of the Fire Lord and two house doors of Kriegspire
  can be clicked ([Waschnick](https://github.com/Waschnick)).
- A house's picture on wide screens ([finalpatch](https://github.com/finalpatch)), in the middle of the room
  left of its panel.
- A wand is charged as it is made, in shops and on bodies too ([Waschnick](https://github.com/Waschnick)).
- Only the first record of an event's step runs; a MoveToMap takes the
  values it gives as 0 from the map's Party Start; a chest's trap going off
  ends its event; quest bits 81 and 181 are set as a new game begins
  ([Waschnick](https://github.com/Waschnick)).
- The party no longer falls out of the map over no floor ([Waschnick](https://github.com/Waschnick)).
- The turn-based mode ends as the party dies; Divine Intervention's full
  points are worked out after the conditions are gone ([Waschnick](https://github.com/Waschnick)).
- A save whose map does not read keeps the running game; saves are found
  whatever the case of their file names; a name with an umlaut no longer
  breaks saving; damaged saves (a monster too large, a bag cell out of the
  bag, a party.bin of another size) no longer crash ([Waschnick](https://github.com/Waschnick)).
- A map whose checksum alone is wrong is read, as two of the GOG copy's
  ([Waschnick](https://github.com/Waschnick)).
- The title opens with its music after the party creation too; a message
  scroll closes as the button that opened it is let go ([Waschnick](https://github.com/Waschnick)).
- The log of the actions records hiring, dismissing, throwing, the chest,
  the pilgrimage, the vote and a beacon ([Waschnick](https://github.com/Waschnick)).
- Errors of the video library where char is unsigned, on ARM Linux 
  ([berilevi](https://github.com/berilevi)).

## 0.9.0-beta.4 — 2026-12-29

The fourth beta inside milestone M9: our own fire with its light and
shadows, the still water of the dungeons, the page of modifiers, and what a
crash leaves behind for us to read. Windows only.

### Our own

- The dungeons' pools lie still: no waves, only a slow sway, and now and
  then a drop falls in and rings spread from it; their bottom is of the
  pool's own stone, and the walls and the lamps are mirrored in them.
- The fireball leaves smoke behind it, and stirs the dungeons' water as it
  flies low over it or by it.
- Torches burn with a fire of their own instead of the drawn flame: a rag
  wound round the top of the shaft, charred, its embers glowing, and the
  flame round it and rising from it in tongues that never repeat; out of
  the iron torch's cup and off a campfire's logs the flame alone. For a
  start these, as in the dungeons by New Sorpigal. They light what is about
  them, warm and flickering with the flame, the walls by how they turn to the
  fire and the monsters and things beside it; campfires light too. The cook
  pot burns as a campfire, its flame up to the pot's bottom. The wall
  lamps, the lamps on stands and the burning rocks (the Temple of Baa has
  all of them) burn with our flame on their steady bowls and rocks and light
  as the torches. A fireball lights its way and flares as it bursts; it flies as a ball of
  plasma of ours, churning hard inside, and bursts on the party or a monster
  as its edge touches them, not once it has filled the view; its burst is
  the same fire swelling to twice its size, white hot, then cooling and
  breaking up, instead of the original's picture. A
  trap's missile strikes all along its way, as the Temple of Baa's
  fireballs do down their corridor and on through open doors. A
  far light fades in and out, never switched on as the party comes near.
  Every fire
  that lights what is seen casts shadows of the walls and of the monsters,
  flickering, lengthening and shortening with the flame.
- The right button held on a value of the stats page shows what makes it:
  the base value, the age, the condition, each worn item, the skills, the
  spells, the hirelings; hit and spell points by the class's start, each
  level, the statistic's effect and the skill; a damage the weapon's
  element too. What items, spells, cures and hirelings add is green, what
  they take red; the rest white. A statistic's effect is shown with its
  range, and what temporary changes and the condition add to it on lines
  of their own.
- A page of modifiers, a tab of its own by a sixth button, second among the
  window's buttons, the stats' button with the reference's scroll pressed into it, and the
  key O (in the settings): what
  items, spells, conditions and hirelings change, and where from, and what the
  worn items do past the values (regeneration, recovery, element damage,
  slaying, swiftness...); a power another item already gives is grey,
  under the one that counts. The wheel scrolls it, and the awards.
- The pages of the character window but the inventory reach up to the
  paper doll: their boxes are wider, the text as it was. The window's
  buttons show only their ovals, spread under the whole frame; the
  inventory's column of buttons stands level with the bag.
- The right button shows an item on the paper doll on every page of the
  character window, not only the inventory.
- The view of the rings shades only the paper doll's picture: the marble
  edges of its picture are gone.

### As the original

- A guild teaches a skill only to a class that may have it.

### Fixes

- The game no longer crashes where it draws with OpenGL (an older card, or
  Direct3D not starting): the world's shader did not build there.
- The graphics APIs are tried in turn, Direct3D 12, Direct3D 11, Vulkan,
  OpenGL, until one starts.
- Started from a folder that cannot be written (Program Files), the game asks
  for no rights of an administrator: its own files go into the user's
  folder (`%LOCALAPPDATA%\mm6r`), the saves and `mm6.ini` where Windows puts
  the original's, so that both games still read each other's saves.
- No console window beside the game.
- The game no longer crashes with Vulkan on a busy map (found by berilevi).
- With Vulkan, the edges of trees and of the interface no longer show the
  window under the game.
- With Vulkan the game no longer blinks to the desktop as it starts.
- The message of a crash comes over the game, not behind its frozen
  picture.

### For checking

- The window's title gives the build's version, as `mm6r 0.9.0 (16ae9a6c,
  2026-12-28)`: say it with a problem.
- `mm6r.log` beside the program (or in `%LOCALAPPDATA%\mm6r`) tells the
  system, the graphics cards, the graphics API and how the game ended; the
  run before it is kept as `mm6r.old.log`.
- A crash writes `mm6r-crash-<date>_<time>.txt` there and says where: what
  failed, where in the program, where the party was, the last lines of the
  log. Sending it with an issue helps.
- The frame rate (F12) gives the draw calls of a frame too, and the graphics
  card's time of it by its passes (but under Direct3D 12, only the whole).
- Started with `--renderer=d3d12`, `d3d11`, `vulkan` or `opengl`, the game
  draws with that graphics API alone, to see whether a problem is of one.

## 0.9.0-beta.3 — 2026-12-24

The third beta inside milestone M9: turn mode as phases, aiming, the
settings window with the original's keys, fixes from playing on. Windows only.

### As the original

- Turn mode goes in rounds: the party's phase, then the monsters' phase
  played out in real time; recovery counts as it goes. In turns the
  monsters dodge nothing and play their phase twice as fast.
- A party's shot throws its dice as it leaves; the slain falls as the shot
  reaches it, and the next aim skips it.
- Witnesses: hurting or killing a peaceful creature near the people of a
  map costs reputation, as in the original.
- Air elementals and other creatures with no body leave no corpse; what they
  drop lies on the ground.
- GrayFace's patch archives are read over the stock ones when the player
  has them.
- The menu's Controls opens the settings window, built of the original's
  Controls screen: the three volume sliders (sounds, music, the characters'
  voices, each on its own, heard as it is set, as in the original),
  Walksound and Show Damage.
- The mouse wheel across, where a mouse has one, chooses the character
  to the right or to the left the way it turns, wherever Tab works, and
  stops at the end of the row, one each 0.2 seconds at most; at an open chest, as in a house,
  Tab and a click choose anyone, the one out of action too, and leaving it
  the choice goes back to one who is ready; out in the world a click on the face or the number of one
  recovering no longer chooses them, as in the original.
- The outline leaves a monster or a person another has come to stand
  before, and does not go to one covered.
- The paper doll takes off and shows the item drawn on top under the
  pointer, by its pixels, as the original; an item in the hand clicked on
  another in the bag takes its place, that one coming to the hand; with
  the bag full, a click on a face opens that character's bag.
- The game menu's New Game and Quit sound as the original's: the question
  with its sound, Quit done with its own.
- A right click on an item on the ground identifies it, as in a chest;
  there and in a chest the selected character says how an identification
  or a repair went; a broken item is repaired first, then identified, two
  skills that may be two characters', a shop's too, and it shows red.
- An item not identified is green in the hand, as in the original, and
  in a chest while a right click is held there, so that what is identified
  already is seen.
- The Classic keys, as the original has them: the arrows walk and turn,
  Ctrl held steps aside, Shift held runs, X jumps, A attacks, S casts the
  quick spell, C opens the spellbook, Q, N, M and T the books, and the rest.
- The music of the GOG copy, kept in its Sounds folder, is played too
  (2.mp3 or 02.mp3).

### Our own

- Aiming: the attack key aims at the monster nearest the cross in free look,
  or the pointer otherwise, with a little help: of those about as near, the
  most wounded. The aim follows the cross or the pointer: it stays on its
  monster until another comes clearly nearer, the monster moves away or is
  covered. The monster aimed at is outlined by its reach (red within a
  blow, yellow farther, white a peaceful one) and named in the hint.
- The attack key held repeats every 0.1 s.
- Arrows, spells and blasters are aimed ahead of a moving monster as they
  leave; fans of shots spread about the monster aimed at.
- A save loaded from the Load window or by the quick load loads behind the
  loading screen.
- The party's sight for its aim and spells is 16:10 about the middle of the
  view on any screen.
- The settings window has four pages: Video (full screen, the frame rate),
  Audio, Controls (the keys of every command, two each, changed by a click
  and a key; the Modern and Classic presets; always run; the mouse's speed
  on the original's slider, from 25 to 400 percent, and its inversion) and
  Enhanced (to come). Every change is at work at once; Save keeps them,
  Return undoes them. Its labels on the stone are in the original's gold small
  capitals, cut out of its Controls screen.
- Any key may be bound: the right Shift, Ctrl and Alt, F1 to F10, the
  digits, the signs and the keypad. The mouse buttons, the wheel and Escape
  keep their places and are bound by no setting: a left click acts where
  it points, so the command Action is gone, from the window and mm6.ini.
- Walk (Ctrl in the Modern keys) now switches between walking and running
  at each press; it is no longer held. Walking or running while a key is
  held is the new RunHold, and stepping aside with the turning keys held
  the new StrafeHold; the Modern keys leave both unbound.
- The jump acts once a press, as the original's; held, it no longer jumps
  again at each landing. Held in the air with Fly on, it flies up while it
  is held, only with the new "Jump in air to fly up" (on in the Modern keys,
  off in the Classic, where the jump does nothing in the air, as the
  original's).
- Space looks over the whole view, under the faces too: it talks first to
  the person outlined, then takes what lies there (an item, a body), the
  nearest first, then a chest, a door or a fountain, the nearest to the
  middle first; held, it picks up and searches
  only, never opening a chest. It no longer misses a fountain looked down at.
- The selected character greets one of the street, or an NPC an event
  speaks with, as the talk opens, as the original's.
- A click on a monster with the new CastAtClick held casts the quick spell
  at it, as the original's Ctrl with a click: both Ctrl keys in the Classic
  keys, the right Ctrl in the Modern.
- The settings of an earlier beta are read as they are: what they lack
  (always run, the jump to fly up, the volumes of the sounds and the voices, the mouse) is
  taken as shipped, and Save adds it to the file.

### Fixes

- No thin lines along the edges of faces in the distance or at a slant
  (texture seams), on every map.
- A decoration taken away (a bag of gold, a barrel emptied) no longer stands
  in the party's way.
- The quick save writes into the save the game was loaded from or last saved
  into.
- Meteor Shower's stones, rained over a far target, are not lost.
- A light on a face's plane lights it without stripes.
- A trap's missile no longer holds a turn's phase.

### Known limits

- Windows only; Linux and macOS packages come with 1.0 (M14).

## 0.9.0-beta.2 — 2026-12-21

The second beta inside milestone M9: water of our own, fixes from playing
the game from its start. Windows only.

### Our own

- The sea's surface is waves of every length, worked out on the GPU (FFT);
  the sun glitters on the water, mirrored by its ripples, nothing drawn.
- A river's ripples run across its current; less foam on a calm sea.
- Rocks in the sea are sunk into it, their painted surf taken out; ships and
  buoys sit in the water by their rounded bottom.
- A fountain's falling water is drawn as water, with ripples and foam where
  it meets its pool.
- The book of the map rings the buildings the party has been in.
- No dark lines along the folds of the terrain in the sun's shadow.

### Fixes

- Indoors, the walls and the ceiling are those of the sector the party is
  over, where sectors lie through one another; a monster no longer pushes the
  party through a wall.
- Monsters slide down steep terrain as the party does instead of walking up
  it.
- Dungeons shown on the map, houses by map, the general store, seams of the
  terrain.

### For checking

- The save keeps a log of the party's actions (inside the `.mm6`), so that a
  problem found while playing can be traced back from the save.

### Known limits

- Windows only; Linux and macOS packages come with 1.0 (M14).
- No main menu settings window or key binding window yet (M9, M10).
- The whole game has not been played through yet: differences from the
  original are expected and welcome as issues.

### Install

Unpack the zip into the folder of an installed copy of the original game
(next to `MM6.exe`) and run `mm6r.exe`. Nothing of the original is in the zip:
mm6r reads the player's copy.

## 0.9.0-beta.1 — 2026-12-19

The first public build: a beta inside milestone M9. The whole game is played
in the original's rules from the player's own copy; graphics are the
original's for now, with our own sky, water, light and weather around them.
Windows only.

### Playing

- A new game from the party creation screen, or the original's saves played
  on; saves written in the original's format, loaded by both games.
- Every outdoor and indoor map of the game: walking, flying, water walking,
  boats and coaches, map exits, Town Portal and Lloyd's Beacon.
- Events, NPCs, houses, shops, guilds, temples, trainers, taverns, quests and
  the story to its end, read from the player's data.
- Characters, skills, items, the character window, books, the inventory, the
  quest log and autonotes as in the original.
- Combat in real time and turn by turn, monsters and their AI, all spells,
  traps, conditions and resting.
- Sounds of the game, its music from the Music folder.

### Our own

- Sky with the sun, the moon in its phase, the stars and clouds; the light of
  the sun and the moon, shadows outdoors.
- Natural weather: clouds, rain, fog in the mornings and evenings, the quest
  snow kept as the game's script has it.
- Water of our own: waves with the wind, mirroring the shores and the sky,
  rivers flowing to the sea, foam by the shore.
- Smoothed world textures; faster turn-based rounds.
- Settings in `mm6.ini` beside the game.

### Known limits

- Windows only; Linux and macOS packages come with 1.0 (M14).
- No main menu settings window or key binding window yet (M9, M10).
- The whole game has not been played through yet: differences from the
  original are expected and welcome as issues.

### Install

Unpack the zip into the folder of an installed copy of the original game
(next to `MM6.exe`) and run `mm6r.exe`. Nothing of the original is in the zip:
mm6r reads the player's copy.
