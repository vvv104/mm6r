# 06. Overlay UI

## Decision

The world is rendered full-screen. The windows of MM6 — character, inventory, spellbook, map, quests, house — **keep the original's layout and contents**, but are drawn as semi-transparent panels over the world (ADR-0004). The main screen keeps the original's contents without its marble frame: each of its elements is drawn on its own over the world, and the player can move and set up each of them (ADR-0012, "Main screen" below).

## Principles

- **The same windows, the same contents, the same navigation logic** as in the original. New windows may be added only for enhanced (e.g. a mastery cap indicator) and for settings.
- **Resolution independence.** Layout in logical units against a reference height of 1080; UI scale is configurable (75–200%). Anchors: the default places of the main screen's elements are below; the player's own places are kept relative to the nearest corner or edge.
- **Our own graphics.** Frames, buttons, icons come from the art pack (9-slice for frames). Until the art is ready — original elements from `icons.lod`, scaled.
- **Texts come from the player's data.** Until our own font (TTF/MSDF, Latin and Cyrillic) is made with the art pack, texts are drawn with the original bitmap fonts of the player's `icons.lod` (`data::Font`, 03), scaled like the other original elements; the font is the player's data, as the texts are.
- **Multilingual.** The reference is the English version of the original (ADR-0009). Game texts are taken from the data of the player's copy; our own interface strings (menus, settings, enhanced windows) are only by keys from `lang/<language>.json`, the base file is `lang/en.json`. No interface strings in code from the very first window; translations to other languages — milestone M13.
- **Full-screen views** (house/shop/guild, dialog, spellbook, map) are modal and dim the world, but the world keeps rendering.

## Main screen

The world fills the screen; the original's marble frame is not drawn. Every element below has a default place and can be moved and set up by the player (place, size, shown or hidden; an element that has nothing to show, such as hirelings before anyone is hired, takes no room). The player's layout is kept with the settings, and the defaults can be restored.

| Element | In the original | Default in mm6r |
| --- | --- | --- |
| Party | 4 portraits in a marble panel at the bottom, with HP and SP bars and the readiness gem | Bottom centre: the portraits with their animation, the bars and the gem, without the panel |
| Spells on a character | Around the portraits, on the marble | Icons next to that character's portrait |
| Spells on the party | Icons under the hirelings' windows on the right | A row of icons at the top centre; spells the view itself shows (Fly, Feather Fall) are also seen in the world, as now |
| Message line | One line between the view and the portraits | Above the portraits: one line by default, expands into the log of events |
| Hirelings | Two windows on the right, arrows when there are more | On the right edge, one under another, only those hired |
| Minimap | An arch at the top right, with − and + for the scale | A circle at the top right, the − and + buttons attached to it |
| Compass | A plate with the direction above the minimap | On the minimap's circle; clicking it switches the minimap between north up and turning with the party |
| Time of day | The sky behind the minimap's arch | Not shown: the world shows it |
| Food and gold | Under the buttons on the right | The top row: food at the left, gold at the right |
| Buttons | Two rows on the right: the world and information (books); spells, rest, history, menu | One list of buttons, each opening its window; how to arrange them is decided later |

### Hints

In the original, pointing at an element puts a short hint into the message line, and holding the right button over it opens a small window with details while the button is held. Checked on the main screen of the original (save in New Sorpigal, 2026-11-22). The texts come from the player's data (`global.txt` and the map's names), never from our code.

| Element | Pointing, in the original | Right button held, in the original | mm6r |
| --- | --- | --- | --- |
| Portrait | Name, class and condition | The character's window: portrait, name and class, HP, SP, condition, quick spell, active spells; the same over the bars, the gem and the whole column of that character | Kept, on the portrait, its bars and its spell icons |
| HP and SP bars | Current and full HP and SP | As the portrait | Kept |
| Readiness gem | Nothing | As the portrait | Kept |
| Sky and compass | Time and date | The map's name | Both on the compass and the minimap, since the sky indicator is gone |
| − and + of the minimap | Zoom Out, Zoom In | The map's name | Kept |
| Minimap | Nothing | The map's name | Kept; the name may also show on pointing |
| Hirelings | Nothing while the windows are empty | Nothing while empty | The hireling's name and profession; to check with a hired NPC |
| Spells on the party | Nothing | A window listing the active party spells | Kept; each icon also names its spell and the time left on pointing |
| Books and buttons | The window each opens (quests, notes, maps, calendar, cast spell, rest, quick reference, game options) | Nothing | Kept on the list of buttons |
| Food and gold | How much food; how much gold and how much in the bank (on the apple and the coins, not on the numbers) | Nothing | Kept, on the whole element |
| The world | What the cursor is on: here the house behind a door; monsters, NPCs and items to check with M6 and M8 | Nothing on a door; monsters and items to check | Kept |

The original's message line keeps the last hint after the cursor leaves the element, so it often shows something stale. In mm6r a pointing hint is shown next to the cursor and disappears when the cursor leaves; it does not go into the log, which keeps only events. The right-button window stays as in the original.

### Clicks

What the left button does on the main screen of the original (checked on the same save). A window opens in place of the view, the right panel and the party stay, and Escape closes it; Escape on the main screen itself opens the game menu.

| Element | Left button, in the original | mm6r |
| --- | --- | --- |
| Portrait, its bars and gem | Selects the character; on the selected one, opens the character's screen (stats, with buttons for skills, inventory, awards and exit) | Kept |
| Message line | Nothing | Expands the log |
| Compass and sky | Nothing | The compass switches how the minimap turns |
| − and + | Change the minimap's scale | Kept |
| Minimap | Nothing | Kept; the map window from the minimap is to decide |
| Hirelings (empty), spells on the party, food and gold | Nothing | Kept |
| Books | Quests; notes (with tabs by kind); the map of the area (with its own scale); the calendar (time, day, month, year, moon, location) | Kept, in the list of buttons |
| Cast spell | The selected character's spellbook | Kept |
| Rest | The rest window: rest and heal 8 hours (for food), wait without healing, until dawn, 1 hour, 5 minutes | Kept |
| Quick reference | A table of the party: level, class, HP, SP, AC, attack, damage, shooting, skills, points, condition, quick spell; reputation and fame | Kept |
| Game options | The game menu: resume, controls, new, load, save, quit | Kept |
| A door in the world | Enters the house: its screen replaces the view and the right panel (the house's name, its NPC, topics) | The house screen as in "Decision" |

## The house screen (M6)

Entering a house, its screen replaces the view of the world, which comes back as it was on leaving (`app::HouseScreen`). Where the original shows the house's video in the frame of the view beside its panel, mm6r shows it over the whole screen, as it shows the world, and hangs the rest over it (our design): the video named by the house's picture (`rules::HousePictures`, 08) from `anims/*.vid`, played on and looped, covering the screen with its proportions kept; the house's name at the top in the middle; the portraits of its people in a column at the top right, against the right edge, each with its name over it (the proprietor: GLOBAL.TXT "%s the %s"); below them, against the same edge, a notice, the journeys of the day and the topics (the picked one yellow); "Exit Building" at the bottom right; what was said over the bottom of the picture in its middle; all of it text over the picture with a dark shadow, scaled to the screen's height against the original's 480 rows, in whole multiples of the font's pixels and unsmoothed, which keeps the one-pixel strokes of the original fonts whole. A chest an event opens is such a box too, over the view of the world: its kind's picture (`dchest.bin`: CHEST0<n>) with its items in its grid of 14 x 10; a click takes the item under the pointer into a bag, Escape closes it (`World::openedChest`). What a house opens (a shop's shelf, a bag) is a box in the middle of the screen; while it is open the notice, the choices and the way out are not shown, and closing it (Escape or the original's exit button, `buttexi1`, at its bottom right as in the character window) brings them back; a box is as big as the original's view (460 x 344 of its 480 rows) and has a raised rectangular frame round it, as the map's rim but thicker (`ui::rectFrame`). The party stays at the bottom in houses too, as in the original: a click on a portrait picks who buys, sells or takes from a chest, and the bag a shop shows is that character's; boxes and what is said stand above it, the people of the house below the food and the gold. Texts are the player's data in the player's fonts (`ARRUS.FNT`). The people in the house are its proprietor (2DEvents.txt), who offers what the house does (the journeys of a stable; a training hall's offer to the selected character, GLOBAL.TXT "Train to level %d for %d gold", or the experience missing, or that it trains no more, picked to train; a shop's Buy and Sell (GLOBAL.TXT): Buy shows its goods on its shelf (`WEPNTABL`, `ARMORY`, `MAGSHELF`, `GENSHELF` by its kind) over the interior, Sell the character window's inventory page of the selected character (the bag with its cells and the doll with what is worn): items are picked up, put on and taken off there as in the window, so that what is worn can be sold without leaving the shop (not in the original, where only the bag sells), and the right button sells the item in the hand or under the pointer; there it has neither the window's stone background nor the buttons of its other pages, only its way out, and its doll everywhere is without the marble columns of `backdoll` (a layout image's `crop`: x, y, width, height of its icon); the pointer on an item has the merchant say its price (Merchant.txt, by the Merchant skill, or that the shop does not deal in it) on the band of the interior, a click buys or sells it, Escape goes back; `app::ShopView`), and the people of NPCdata.txt who live there: two or three in some houses, three in the first tavern. With one, what they offer or talk about shows at once; with several, their portraits stand side by side (smaller where they do not fit) and their names are the choices, and what one offers or talks about shows only once their portrait or name is picked; Escape goes back from them to all, then out of the house. The proprietor's portrait is the one the house's picture names (`NPC<n>`, 08); where a picture names none, an empty frame stands for it. The choices, portraits and "Exit Building" are picked with the mouse (the choice under the pointer lights up) or the keyboard (Up, Down, Enter, Escape). Until the UI framework (M7) the screen is laid out in code.

## Implementation

- Our own retained-mode UI on bgfx (not ImGui — that is for debugging only).
- Layout — `ui/layouts/*.json` (the main screen's defaults among them; the player's changes are kept with the settings): a widget tree (`panel`, `image`, `label`, `button`, `portrait`, `bar`, `grid`, `list`, `scroll`), anchors, margins, data bindings (`bind: "party.member[0].hp"`).
- State in M7 (`src/ui`): `ui::parseLayout` reads a layout — a tree of nodes `panel`, `image`, `label`, `button`, each placed against its parent by an anchor (a point of the parent), a pivot (its own point put there), an offset and a size in the units of the layout (the original's 640x480 for the windows that keep its layout; a size of 0 takes the parent's), with an icon of icons.lod, a text, alignment, colour, a command and a condition to show it; errors name the path of the field. `ui::arrange` places it on the screen at a scale, parents before children, and `ui::buttonAt` finds the button under a point; the command of a button is the app's to carry out. A label's text is `@key`, a string of `lang/<language>.json` (`ui::Strings`, keys nested by dots), or text with `{path}` bindings that a model reads (`ui::Bindings`), so that no text of the original and no string of ours is in code.
- The character window (M7, `app::CharacterWindow`, `ui/layouts/character_stats.json`): C opens it over the world, Tab turns to the next character, Escape, C or its exit button closes it. Its stats page is laid out as the original's — the background `leather` and the frame `fr_stats` of icons.lod, the labels of GLOBAL.TXT, the class of Class.txt, the five buttons — in the original's 640x480 scaled to the screen's height and centred, and drawn by `ui::Painter` (icons of icons.lod, the player's font at a whole multiple of its pixels). The numbers are `rules::collectEffects` (08) through `ui::characterBindings`: each value as now and at base, the one as now white when equal, green when higher, yellow when lower, red when below a quarter of the base (the original's threshold lies between 24% and 45%, open-questions.md); the main condition green. A label may follow the text of another (`after`), as "Condition: Drunk" does. Checked against the original's window for the parties of its saves (the same numbers and colours). The skills page (`character_skills.json`, the frame `fr_skill`) lists the skills known by category, weapons and magic on the left, armor and the rest on the right, each group right under the one before (a `stack` of the layout), "None" for an empty one, the names of the window as GLOBAL.TXT gives them (`nameText` of each skill in `rules/mm6.json`), Expert or Master in yellow after the name, the skill of the weapon in hand red; its buttons turn the pages (Right does too, ours). The inventory page (`character_inventory.json`): the bag over the frame `fr_inven`, its 14 × 9 cells of 32 pixels, each item at its size in the middle of its cells (a `grid` of the layout); a click takes the item under it into the hand, which follows the pointer, and puts the one held where it fits, a click on the paper doll wears it (what was worn there comes to the hand), a click on a worn item takes it off. The paper doll stands on the right of every page: the background `BACKDOLL` at (467, 0), the body of the face, and the worn items ITEMS.TXT places (its Equip X and Equip Y: a longsword at 499, 8, a wooden shield at 559, 149 — found on a screenshot of the original by matching the pictures, where the bodies stand at about 495, 51). Not yet: the armor on the body and the arms (their places are not in the data; open-questions.md), the place of `fr_inven` (taken, not measured), the awards page.
- The party creation screen (M7, `app::CreationScreen`, `ui/layouts/party_creation.json`): a new game starts with it (`--party` skips it). It is the original's — the sky `MAKESKY` under `MAKETOP`, the background `Makeme.pcx`, the faces (`<set>01` of the face sets), the class icons, the texts of GLOBAL.TXT and Class.txt in the screen's own font `create.fnt` — over the whole screen: a click picks a statistic (the arrows show which), − and + change it, a class or an offered skill below goes to the character whose statistic is picked, a click on a pick lets it go, the arrows above a portrait turn its face, OK makes the party once the points are spent and the skills picked (`rules::PartyCreation`, 08). Icons whose palette index 0 is a colour key without the flag (the class icons) are drawn with `colorKey`. A click on a name box types the name (up to 15 letters, as saves keep them; Backspace, Enter or Escape). Not yet: the title of the original (a string of its exe in a large font), the message when OK is pressed too early (GLOBAL.TXT 412), the choice of the rules profile.
- The party on the main screen (M7, `ui/layouts/party.json`, `ui::partyBindings`): the four portraits in the middle of the bottom of the screen without the panel, each face (its first picture) an oval without corners, its HP along the left edge of the oval and its SP along the right, each a glass tube like a thermometer's that follows the oval with its rounded ends level with the top and bottom of the face (above and below them the spells on the character will go): its walls and a highlight show, lit from the top left like every tube (once the sun and the moon light the world (M10), the highlight can follow where they are against the way the party faces), its inside is dark, and the liquid, darker towards the walls, fills it from the bottom by current over full — HP green over half, yellow over a quarter, red below (the original's thresholds are to measure, open-questions.md), SP blue —; the selected one has a raised white ring right round its face (a layout `ring`: a rim all round the oval, lit from the top left like the tubes), as the original frames it. Under the row a narrow straight glass tube along the whole party (a layout `tube`) shows what the original's gem of each character did for them all: green with no monsters about, yellow when they see the party, red within a blow (`party.alarm`; green until monsters come, M8). A character's recovery after acting, the gem's empty state in the original, is to be shown on that character (M8), who cannot be made active meanwhile. Our design, not the original's straight bars beside the portraits. A click on a portrait selects its character, on the selected one opens the character window, as in the original. A layout's `bar` fills itself from the bottom by the share a binding gives; an `arc` does so as a glass tube along the edge of the oval inscribed in its size (`align` the side, `thickness`, `span` in degrees; the liquid tinted by its colour), and an image with `oval` shows only that oval (`ui/shapes.h`: both made as images once, edges smoothed). The same layout spans the whole screen: in a centred frame of the original's 640 x 480 the party, the map's name and the time at the top, the message line over the portraits (what an event said, for a while) and the hint of what the middle of the view is on; the debug text of M5 is gone; the food by the original's apple at the bottom left corner of the screen, the gold by its coins at the bottom right. They stand in the original's frame centred, not yet at the screen's edges. Not yet: the faces' expressions and conditions, the readiness gem's colours, the spells on each, the hirelings, the buttons, the log. The map (`app::Minimap`) is a circle at the top right corner, the gold left of it: outdoors, the map's picture of icons.lod named as the map (512 x 512 for its 65536 units: 128 units a pixel, north up) around the party, 128 of its pixels across at first, zoomed by the wheel over it from 64 to all 512 (at the widest the map's edge is not inside the circle while the party stands in its middle; off the map it is dark until the maps around are joined to it), with a raised rim and the party's arrow in the middle (MAPDIR1-8 by the way it faces); none in houses, and none indoors yet (the original draws the lines of the map there).
- Bindings read a snapshot of `game` state (`UiModel`), actions send commands to `game` (`GameCommand`); the UI does not change the world directly.
- Input: mouse and keyboard as in the original, key bindings are configurable; gamepad is not a 1.0 goal.

## Window list (cross-check with the original in M7)

| Window | Contents |
| --- | --- |
| Main screen: party | 4 portraits, HP/SP, conditions, spells on each, selected character, readiness indicator |
| Main screen: the rest | Minimap with compass, hirelings, spells on the party, food and gold, buttons (spellbook, rest, map, quests, notes, menu), combat mode ("Main screen") |
| Message line and log | Hints, damage, events; one line, expands into the log |
| Character: stats | Attributes, age, level, experience, resistances |
| Character: skills | Skills by category, level, mastery |
| Character: inventory | Inventory grid, paper doll with equipment |
| Character: awards | Awards and titles |
| Spellbook | Magic schools, pages, selection and quick spells |
| Map / automap | Explored map, markers |
| Quests / notes / calendar | Entries from the data |
| House / shop / guild / temple / tavern / trainer | 2D screen with NPC, conversation topic, trading, training |
| NPC dialog | Portrait, topics, replies |
| Main menu, load, save, settings | Our own |
| Party creation | Classes, attributes, skills, portraits, rules profile selection |

## Transparency and readability

Panels: background with a blur of the world beneath (blur pass over the UI mask) + 40–60% darkening; text contrast ≥ 4.5:1. The user can disable transparency.
