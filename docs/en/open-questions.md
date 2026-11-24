# Open questions

Format: question · what it affects · how to find out · status. A closed question is moved to the corresponding document; a line with a link remains here.

## Product

| Question | Affects | How to find out | Status |
| --- | --- | --- | --- |
| Final project name (no trademarks) | Repository, icon, packages | Owner's decision | closed: **mm6r** |
| Importing saves from the original MM6 | M7–M9 | — | closed: import is a goal (ADR-0010) |
| Exporting our saves back to the original `.mm6` (mm6 profile only) | M9 | Assess how closely the state model follows the original structures; round-trip tests | open (ADR-0010) |
| Our own replacements for sound and music | Art pack | Owner's decision | open |
| Music of the disc version (CD audio) — how to hook it up | M9 | Check an installation from disc | closed: files `Music/<N>`, selection in `08-gameplay-systems.md` |
| When `mm6.exe` starts track 10 outside map music | M9 | Trace in the reference run | closed: new game introduction, before party creation; see `08-gameplay-systems.md` |
| Where to find artists and 3D modelers, budget | M10–M11 | Owner's decision | open |
| Latest official patch for the original, trusted source of its installer; how to run the original on Windows 11 (DirectDraw, 8-bit colour) | M1 | Try running from the extracted directory; owner's approval before installing anything | closed: GrayFace MM6 Patch 2.5.7 (includes 1.1 and 1.2), see `reference-run.md` |
| Reference data: disc 1.0, official 1.2, or 1.2 with GrayFace fixes; whether the engine loads patch LOD archives (`00 patch.*.lod`) over the stock ones | M1–M7 | Owner's decision; ADR when data loading is designed | open |
| Support for localized copies of the original (encodings, string lengths) | M13 | Check on available copies | open |
| Which packages need our own Conan recipes (`bgfx`, `libsmacker`) | M0 | Check ConanCenter | closed: none, all are in ConanCenter (ADR-0007) |
| The house screen at any aspect ratio: the house's video (460x344) beside the panel is cut or hidden in part when the window is resized, and covering the whole frame cuts it too; the party's portraits, centred at the bottom of the main view, stay in a house and would have to move to the middle of the picture, or the panel go. Removing the panel looks the most right, but where the house's name, the people, the choices and what is said then go is not decided | 06, M7 (UI framework) | Owner's decision, with the layout of the party's portraits | open |

## Formats (closed during M1–M6)

| Question | Document |
| --- | --- |
| Exact LOD signature/version in MM6 | 03 — closed: `LOD\0`, `MMVI` / `GameMMVI` |
| Does MM6 have `new.lod` and what is in it | 03 — closed: created by the game, holds the current state |
| Transparency rules for icons and sprites | 03 — closed for icons (flag 0x200, index 0) and sprites (outside spans, index 0); world textures in M3 |
| Meaning of the 883-byte DLV header (zero in every initial state; map exploration and face state expected in saves) | 03 — check with saves in M9 |
| DLV door states 0 and 2 (closed and open, as in MM7?) and the open position (offset + direction × move length?) | 03 — check visually in M3 |
| Unit of `dsft.bin` and `dtft.bin` frame times (`assets::kFrameTimeUnitsPerSecond` assumes 1/16 s; usual sprite frame time is 2) | 03 — compare animation speed with the original in M8 |
| Which side `dsft.bin` views 1–3 face (left or right of the viewer) | 03 — check against the original in M8 |
| 65 sprite names referenced by `dsft.bin` frames are absent from `sprites.lod` (arrow views 1–3, `3gem7`, `NULL`…): unused frames or a special rule for these objects | 03 — check in M8 with objects and monsters |
| Decorations placed under names absent from `ddeclist.bin` (`Flour Sack`, `Flambeaux`, `cndlabr0`, `Cactus14`; 15 of 5776): not drawn by the original, or matched by another rule | 03 — compare with the original in the M3 acceptance |
| Meaning of `ddeclist.bin` flags other than 0x20 (marker), e.g. 0x8 on torches | 03 |
| The dead pose of two sea serpent kinds names a group absent from `dsft.bin` | 03 — check in M8 |
| Order of sprite views 1–3: `assets::spriteView` counts them counter-clockwise from the front, seen from above | 05 — compare a monster seen from its sides with the original |
| Sprite size in the world: taken as image pixels × frame scale map units | 05 — compare sizes with the original in the M3 acceptance |
| Meaning of BLV spawn points: kind 3 (1767 points, index 1–12) taken for monsters and kind 2 (414, index 1–6) for items; how the index picks the monster kind and level, or the treasure level, is not in the map | 08 — with monster generation in M8 |
| Indoor lighting formula: fitted to two screenshots (`assets::kFullDarknessDepth` = 550, linear in depth); which lights the original uses (BLV lights of radius 64, decoration lights of radius 256, or both); meaning of the light field that is 8 in four maps and of brightness -31 in `d10` | 05 — refine with more comparison screenshots |
| Height of the original's cloud plane (`render/outdoor_background.cpp` assumes 2500 units above the camera, 8000 units per sky texture); how fast clouds and water move (`assets::kCloudSpeed`, `kWaterSpeed` assumed) and how the original animates water (it shimmers; we move the texture across its wave crests, the direction found from the texture, `assets::acrossStreaks`) | 05 — compare with outdoor screenshots and a recording of the original |
| Which sky an outdoor map shows: only `oute3.odm` names one (`plansky2`); in the original the sky seems to change at random or with the weather (overcast, clear…) and with day and night (`SKY_NIT1/2`, `sky01…19` exist); mm6viewer shows `plansky2` on the maps that name none | 05, 08 — with the game clock and weather (M9) |
| Tile attribute 0x100 taken for "shore over water, index 0 transparent" (seen on the `wtrdr*` tiles, 0x300) | 03 |
| Face attribute 0x2000 taken for "invisible" (stepped-on triggers, invisible walls; 108 indoor and 335 outdoor faces) and 0x4000000 for "event when stepped on" (always with an event id); how the Perception skill shows them (the original draws them when Perception is high) | 03, 08 — with events (M6) and skills (M7) |
| Most outdoor spawn points lie at height 0 (663 of 848; under the ground almost everywhere), the others have an explicit height (e.g. goblins on the second storey of a building): for the former the original puts the monsters on the surface itself, and where the surface is a building (the goblins under Goblinwatch on its hill) they appear on top of it or around it at random, depending on how the party arrives — a bug of the original; mm6viewer keeps explicit heights and lifts the rest onto the terrain | 08 — decide in M8 whether to repeat it (mm6) and how to place them (enhanced) |
| Travelling across the edge of an outdoor map: the edge (±22 528) and the arrival (12 units inside) are measured (08); whether the 5 days are the same between every pair of maps; across a corner: published walkthroughs say the diagonal map is reached, while the user recalls that leaving where there is no way leads to a neighbour by a longer road (World::crossEdge goes to the diagonal map) | 08 — check a corner and the days in the original (M6) |
| Joining the outdoor maps into one world, so that the neighbours show on the horizon (an idea for later; the crossing between maps stays): the terrain heights along a shared edge (x ±22 528) differ on land by 200–1 200 units on average, up to 3 000, and the band beyond the edge does not repeat the neighbour; a fan-made world map shows roads, desert and the like roughly meeting at the seams | 05, 08 — compare the tiles (not only the heights) along the seams; decide how to blend the seams |
| Party movement: the speed (776 units/s) and turn rate (180°/s) come from key holds timed by a script (±10 %); whether that is walking or running, the gravity, the jump speed and height, the slope the party can climb, and the fall that starts to hurt are not measured (`rules/mm6.json`, `movement`) | 08 — time moves in the original from saves: a long walk, a jump, a fall from a known height |
| New game: it starts on New Sorpigal (`oute3.odm`) at its "Party Start" decoration, as remembered; the hour, 9:00 (`rules/mm6.json`), is measured: a save made at once after a new game started shows 9am, its clock 540.2 minutes after midnight of 1 January | 08 — closed for the hour |
| The party's body: its radius, height, the step it walks up and the steepest slope it climbs (`rules/mm6.json`: 40, 192, 32, 45° are placeholders); whether decorations without a radius (flowers) block, and whether every decoration with one does | 08 — measure in the original: walk into a wall and a tree and read the positions from saves; climb a known slope and step |
| Doors: whether the open and close speeds are units per second (Goblinwatch's 50–150 over 8–500 units feel right), how far the party reaches to act on a face (`rules/mm6.json`, `reach`, a placeholder), and what states other than 0 (closed) and 2 (open) mean | 08 — time a door in the original; find the farthest a door still opens from |
| Goblinwatch's coded corridor: in its *.dlv every gate is several doors (leaves that slide apart, such as 21, 49-51 against 27, 52-54); mm6viewer opens the one leaf it hits. Seen in the original: the six gates of the corridor open one at a time, each by its letter of the code panel; five part to the right and left, the second splits, its upper leaves going up and aside on a 2:1 slant and its lower leaf down; the far gate opens both ways at once. The leaves keep their pictures while moving, and the lower rows of the far lattice gate show their diamonds cut at the bottom as mm6viewer draws them. To check with the event interpreter that the map's events open every gate whole | 08 — check in M6 |
| Controls of the game: mm6viewer follows the original for now (Space acts, X jumps) with WASD and the mouse to turn; the game's own key layout and its rebinding are to be decided with the in-game state of the app (M5) and the interface (M7) | 06, 08 — decide with the user |
| Outdoor lighting by the hour: the darkness of the ground follows the sun by day and holds at night, fitted to one view (`assets::outdoorDarkness`); faces facing the sun are lit up to 20% more or less than the ground depending on the hour (the sun's direction is not modelled); the sky at dawn grows brighter than by day (up to 1.26 around 5:50), perhaps another texture; the radius and shape of the party's night light are guessed | 05 — directional sunlight on walls; sky at dawn; party light from screenshots at night |
| The original's outdoor camera: at the same position and yaw (read from saves), its horizon is 16 of 344 view pixels above ours and far objects are 10–13 % larger, near ones 4–6 % (five views; the M3 indoor field of view, 66°, was measured assuming a centred horizon) | 05 — fit the field of view and the eye position, indoors too, if the original look ever needs it |
| Clouds: in the original they look about twice as large as ours and differ between visits; which sky texture is picked and how (weather, chance) is not known; a grey sky (fog?) was seen at dawn in New Sorpigal | 05, 08 — sky and weather |
| Castle Ironfist at 9:31 is 16–20 % darker in the original than by the lighting fitted in New Sorpigal (where 9:13 matched); the day of the calendar or the weather may darken it | 05 — more outdoor screenshots on other days |
| Sprite frame flag 0x2 taken for "luminous" (always together with a glow radius) | 03 |
| Location of `global.evt` / `global.str` | 03 — closed: `GLOBAL.EVT` is in `icons.lod`; there is no `global.str`: its messages are lines of `npctext.txt` (M6) |
| Stables and boats: the price of a journey (25 gold for the coach of New Sorpigal) and whether journeys eat food (that one did not); whether the quest bit of a journey (178 "Visited C2", 179 "Visited D1", 168 "exposed the traitor") is what it waits for, as taken; what the 35 numbers before the table of journeys in the exe are (64–80, in pairs) | 08 — take the coach of Castle Ironfist before visiting Free Haven; read the gold and food from saves before and after a journey |
| MoveToMap: what the kinds of dialog 1, 2 and 8 are (5 and 6 are taken to be entering and leaving); where a move to (0, 0, 0) of another map puts the party (the Party Start?); whether an event run as a map loads can move the party | 03, 08 — go through such places in the original |
| Portraits of proprietors | 06, 08 — closed: a table of the exe numbered by the house's picture (column 4 of `2DEvents.txt`) names each picture's video, panel background and proprietor's portrait (`housePictures` of `rules/mm6.json`); matched in four houses of New Sorpigal |
| SetDoorState: 0 close, 1 open, 2 toggle, as the scripts suggest (plain doors use 1, levers 2, the coded gate of Goblinwatch opens some leaves with 1 and closes others with 0) | 08 — click a door twice in the original |
| The timers of events: the fields are taken as OpenEnroth describes MM7's (03: year, month and week flags, the time of day, an interval in half-minutes) and the corpus agrees, but not checked against the original: how often the traps of the Sewer or D02 fire (every 10 half-minutes: 10 s), whether a well gives its bonus again after a week or a month; where weeks start (taken: every 7 days from the first day of the clock, which keeps them in step with the 28-day months); the SetTimer of `t4.evt` with hours of 21 to 244 and no interval (left out: never goes off); whether OnLongTimer differs from SetTimer, such as counting the time the party spent on other maps (both run only while their map is loaded) | 08 — in the original: time the traps of D02; drink from the well of New Sorpigal that gives +2 Luck (eight times, then "Refreshing!") and wait a week and a month |
| What Space picks up of the items on the ground: taken as the item whose column (its radius, from it up past the eyes) the ray from the eyes meets first within reach; the original may take the nearest item in front, or the one under the middle of the view, and a click of the mouse picks the one under the pointer | 08 — in the original: stand by an item at the feet and beside it, press Space |
| The variables of events kept for the party: 16 quest bits, 17 items, 21 gold, 205 auto notes, taken from what the scripts do with them; whether an item an event gives (Add 17) goes into the character's inventory, the hand or the first free place, and whether the original says anything; whether Compare 17 looks through every character with ForPlayer 5 | 03, 08 — in the original: take the quest of the Town Hall of New Sorpigal and look where the key goes |
| News (`NPCNews.txt`): its column of the map (26–40 and 1) is not the number of `MapStats.txt` (the news of Goblinwatch has 40, the Temple of the Moon there); who tells it (the people of the streets, M8, and those of `NPCdata.txt` with "News" Y?) and how one item is chosen | 08 — in the original: talk to the people of the streets of New Sorpigal and of other towns |
| The character window, what is not measured yet: Axe at Expert and Spear at Basic and Expert for damage, Spear at Basic for armor class, Blaster at Basic, Plate at Basic and Expert, Leather at Expert (taken from SKILLDES.TXT, whose Blaster at Expert proved wrong); whether helms, belts, cloaks, gauntlets and boots add Mod1 + Mod2 to armor class like armor; clubs (no skill) and wands; a weapon in the off hand; what weak and cursed do (no statistic changes); the names of conditions 0, 2 and 8–16 (from MMExtension; 1 and 3–7 are seen); the elementary resistances other than fire; what an item's SP bonus gives a class without spell points; the special bonuses of items that do not show in the window (elemental damage, Vampiric, regeneration, immunities, the schools of magic, weapon speed, knockback, slayers, Shielding, Thievery, Antique) are taken from the notes of SPCITEMS.TXT | 08 — saves given those items and skills; a hit with a weak character |
| Prices: how the multiplier of a shop enters what it pays (one multiplier of each kind measured: a weapon shop of 1.5 and a general store of 2) and what a magic or armor shop pays; what Merchant does at the price of identifying and repairing; the value of an item with a special bonus; the Expert price of the other skills, and what Master asks (level, price); whether training takes time | 08 — sell in a shop of another multiplier (Castle Ironfist); visit the other teachers |
| The bag and equipment: whether a picked-up item goes where a bought one does (the first place column by column); whether an item can be worn without its skill; what a two-handed weapon (Weapon2) does to the other hand | 08 — pick up items into a full bag; try to equip without the skill |
| Random items: whether the exe makes them as the notes of the tables say — a standard and a special bonus excluding each other, a strength uniform in the range, which group a Weapon1or2 or a wand is in, the charges of wands ("Rnd Mod2"), whether a made item is identified; what each standard and special bonus does (only the descriptions of SPCITEMS.TXT say) | 08 — open many chests of one level and count; saves given bonuses (save028 `Bonuses1` is ready) |
| The character window: below what share of its base a value turns red (between 24% and 45%: 4/17 red, 5/11 yellow); the colours of conditions other than the minor ones (all seen so far green) | 06 — saves given statistics between those shares; severe conditions |
| Party creation: whether another class brings the statistics back to its start (taken so); which face picture sets the faces 0–11 are (taken: MALEA…MALEH, GIRLA…GIRLD, which fits the default party: 0 a man, 9 and 11 women) | 08 — change the class on the creation screen; the faces of the arrows |
| The party on the main screen: at what shares of full HP the original's bar turns yellow and red (taken: half and a quarter); what the gem's colours say | 06 — saves given HP at several shares |
| The paper doll: where the armor of each kind and the arms go for each of the 12 bodies (chain mail at 523, 92 and its arm at 577, 96 on the body of face 0; a bare arm at 584, 101 on that of face 11 — likely a table of the exe); where the frame of the bag lies on the inventory page | 06 — screenshots of the original's character window for each body and armor, matched with the pictures |
| MM6 EVT opcode table and differences from MM7 | 03 — the 43 opcodes and their argument sizes verified on every script (M6); meanings to check one by one; not identified yet: 20 (u32, u8; 7 times, only in the NWC room), 27 (u8, u8; once, before a door opens in D09), 28 (u8; once, on bookshelves in D09), 33 (u8; follows a message, 77 times) |
| List and columns of the text tables | 03 — list closed (30 tables); columns checked per table |
| Ticks per game minute | 02 |
| Party height and unit scale | 05 |

## Mechanics (closed during M7–M9)

| Question | Document |
| --- | --- |
| Skill availability by class — in the exe or in a table | 04 |
| Actual prices and thresholds for mastery training in MM6 | 04 |
| Inventory grid size | 08 |
| Is character race used in MM6 | 08 |
| Shop restock and respawn periods | 08 |

## Enhanced mode (resolved in M12, recorded as ADRs)

| Question | Document |
| --- | --- |
| Grandmaster effects: from MM7 or our own calibration | 04 |
| GM parameters for each spell | 04 |
| GM teachers: new NPCs or existing ones with a condition | 04 |
| Strengthening late-game monsters | 04 |
