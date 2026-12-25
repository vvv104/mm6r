# Deviations: intent, exe and mm6r

State as of 2026-12-12 (branch `feat/m8`).

## 1. Purpose

This document records every game mechanic where one of two things holds:

- the original's **intent** says one thing and the **exe** does another;
- **mm6r** does not do what the exe does.

For each point it gives what the intent says, what the exe does, what mm6r does, and the decision.
Only game mechanics are here. The user interface, key bindings and drawing are not; they are
in `06-ui-overlay.md` and `08-gameplay-systems.md`. Features that mm6r does not have yet are not
deviations either: they are in `coverage.md`, unless mm6r does something else in their place.

The intent is read from what the game shows or ships: the spell descriptions of `Spells.txt`
(the description and the Normal, Expert and Master lines), the skill descriptions of
`SKILLDES.TXT`, the designers' notes in `ITEMS.TXT`, `USEITEMS.TXT` and `2DEvents.txt`, the
words of a hireling's profession in `npcprof.txt`, and the column names of `MONSTERS.TXT`.
Community guides are not intent; they are named only where a decision depends on them. The exe
is MM6.exe 1.2, read as ADR-0013 describes.

## 2. Standing rules

These are the project's policy. Each entry below says which rule decided it.

1. **Exe rule.** The mechanics of the original mode (`rules/mm6.json`) follow the exe.
2. **Fix rule.** Obvious exe bugs and frame-rate artifacts are fixed in the original mode too, and
   recorded here.
3. **Spell rule.** Where a spell's mechanics are disputed, the in-game description (`Spells.txt`)
   wins over the exe. This is the user's rule; the user may decide for the exe all the same (S6, S8).
4. **Ask rule.** Any other disputed point is taken to the user. Until the user decides, mm6r
   follows the exe.
5. **Enhanced mode.** Its features (ADR-0016) are a separate design, not a deviation. They are named
   here only where it matters.

Statuses:

| Status | Meaning |
| --- | --- |
| **Decided: exe** | the choice is made in favour of the exe, against the intent |
| **Decided: intent** | the choice is made in favour of the intent (a description, or the evident aim behind an exe bug) |
| **Decided: own** | mm6r's own way, neither the exe's nor a description's (frame-rate fixes, the user's choices) |
| **Pending** | the user's decision is needed; until then mm6r follows the exe (rule 4) |
| **To fix** | mm6r departs from both the exe and the intent by an error; no decision is needed |

## 3. Spells

| # | Mechanic | Intent (source) | Exe | mm6r | Status |
| --- | --- | --- | --- | --- | --- |
| S1 | Static Charge cost at Expert | 1 spell point (`Spells.txt`) | 2 (its own cost table, otherwise equal to `Spells.txt`) | 1, as GrayFace's patch does | **Decided: intent**: description (rule 3) |
| S2 | Time windows of the cures: Awaken, Stone to Flesh, Remove Curse, Raise Dead, Resurrection, Remove Fear, Cure Paralysis, Cure Insanity, Cure Weakness, Cure Poison, Cure Disease | the condition began less than 3 minutes, 1 hour, 1 day a level ago, for all (`Spells.txt`) | 3 minutes, 3 hours, 3 days a level; but Stone to Flesh, Remove Curse and Raise Dead 3 minutes, 1 hour, 1 day | 3 minutes, 3 hours, 3 days a level for all | **Decided: own** (the user's decision: one rule for all, the exe's longer one) |
| S3 | Hit points after Raise Dead and Resurrection | raised to life, weak (`Spells.txt`) | the code as read leaves the hit points, so the raised could die again at once | alive with at least 1 hit point and awake, as seen in the original | **Decided: exe**: the original as observed |
| S4 | Duration of Bless, Heroism, Stone Skin, Shield | 1 hour + 5 minutes a level, + 15 at Master (`Spells.txt`) | 1 hour 4 minutes + 5 (Master 15) minutes a level | the description's | **Decided: intent**: description (rule 3) |
| S5 | Haste: duration and what it speeds up | 1 hour + 1 minute a level (Master 3); shortens the recovery after a spell and after a blow (`Spells.txt`) | 1 hour 4 minutes + 1 (Master 3) minutes a level; eases blows only | the description's duration; eases blows and spells | **Decided: intent**: description (rule 3) |
| S6 | Water Walk spell point drain | 1 spell point every 20 minutes on water (`Spells.txt`) | every 5 minutes | every 5 minutes on water | **Decided: exe** (the user's decision) |
| S7 | Slow on a monster | halves its walking speed and doubles its recovery (`Spells.txt`) | both: the speed halved at 0x4608f9 and 0x4616db, the recovery doubled at 0x403f09 (an earlier reading of the recovery alone was wrong) | both | No deviation |
| S8 | Reanimate strength | 10, 20, 30 hit points a level, up to the creature's maximum (`Spells.txt`) | raises the corpse only if its full hit points are within that power, whole; else nothing | as the exe: whole, or not at all | **Decided: exe** (the user's decision) |
| S9 | Day of the Gods, Hour of Power, Day of Protection | each casts its spells at two, three, four times the skill by mastery; Day of the Gods includes Guardian Angel (`Spells.txt`) | fixed powers of its own: Day of the Gods 2, 3, 4 × level + 10 to seven statistics, no Guardian Angel; Hour of Power × 2, 3 and **12** at Master; Day of Protection 2, 3, 4 × level | each spell at the caster's mastery: 2, 3, 4 in place of a power a level that grows with the spell's mastery (one that does not stays), each lasting as at 2, 3, 4 × the level — the exe's powers, its durations but Day of Protection's (2, 3, 4 hours a level, Feather Fall its own) and Hour of Power's 4 minutes; Guardian Angel included in Day of the Gods (worth it with S17) | **Decided: the pattern** (the user's decision: the exe's powers follow the rule — "N times" stands for the spell's rate a level that grows with mastery: 2, 3, 3 of Power and the like → 2, 3, 4, 1, 2, 3 of the protections → 2, 3, 4, Heroism's flat + 1 untouched — and its durations are the spells' at N × the level, Hour of Power's 12 = 4 × 3; the 4 extra minutes and Day of Protection's level + 4 hours taken as slips; the "days of" last alike) |
| S10 | Turn Undead duration | 3 minutes + 3 minutes a level (`Spells.txt`) | 3 minutes a level + 3 seconds (game time; the base written in seconds, 3, where the levels' part is 180 a level: likely a missing × 60); at level 5, 15 min 3 s against 18 min; 3 game seconds are a tenth of a real second | the description's | **Decided: intent**: the exe's 3 a slip of units (the user's decision) |
| S11 | Acid Burst damage | 9 + 1–9 a level (`Spells.txt`) | 9 + 0–8 a level | 9 + 1–9 a level | **Decided: intent** (the user's decision) |
| S12 | Death Blossom radius | larger at Expert, largest at Master (`Spells.txt`) | 512 at every mastery | 256, 512, 768 by mastery | **Decided: intent** (the user's decision: the description gives no number, so the exe's 512 is taken for Expert, half less at Normal, half more at Master) |
| S13 | Wizard Eye indoors | shows the monsters outdoors (`Spells.txt`) | marks the minimap outdoors and indoors | outdoors and indoors | **Decided: exe**: the user's decision; the description's "while outdoors" is taken as its slip, the spell working the same everywhere in the series |
| S14 | Jump distance | lands the party 60 feet from where it started (`Spells.txt`) | throws the party up at 1000 units a second; any distance comes from the party's own motion | the exe's | **Decided: the exe's** (the user's decision: the party is thrown up and steered with the movement keys, as in all the games; a direction fixed at the take-off would be truer, but then its speed should not change in the air either, and the jump would be hard to steer) |
| S15 | Telekinesis strength | a strength of 1, 2, 3 a level (`Spells.txt`) | no strength (computed, never used); acts on the thing clicked at any distance | the strength is its reach: 512 (the hand) + 144 × the strength, a Master anywhere; a chest trap's hurt fades by the square of the distance beyond the hand and stops at Expert 4's reach (see C9) | **Decided: own**: the user's design, the levels of mastery changing what the spell is for |
| S17 | Guardian Angel at the party's death | back to life at the last temple visited, for half the gold carried (`Spells.txt`) | the same fixed place (New Sorpigal) as without it; half the gold carried kept at any mastery (without it none); hit points by mastery (Normal 1, as without it; Expert half; Master full) | the exe's place and hit points; a quarter, half or all of the gold carried kept by mastery; the 7 days pass as in the exe | **Decided: own** (the user's design) |
| S18 | Town Portal below Master: which town | the last town visited (`Spells.txt`) | a town byte of the party, set as the party enters any house on the map of one of the portal's towns (only walking through a town does not count); at the cast, with no portal town in it, the default (MapStats row 15) | the same: the town of the last house entered (`Party::lastTown`, `defaultTown`) | **Decided: the exe's** (the user's decision) |
| S20 | Dark Containment | random effects on the victim (`Spells.txt`) | lays up to 8 random monster spells, each resisted, for 30 seconds to 15 minutes, and bursts in 512 | our own (the user's design): only at night (21 to 5) and outdoors; the world goes black over 1 second, stays black ½ second, lifts over 1 second; at the black every monster seen no deeper than 4096 takes 50 + 1–50 a level of Magic damage (its kind in `Spells.txt`), and then, on those left alive, one of Curse, Shrink, Fear, Stone, Paralyze, Slow, Feeblemind, Charm (for 30 seconds to 15 minutes and a power as the exe's) and Stun (the spell's own formula) at random takes hold by its resistance; its sound `41rockblast02` of audio.snd, which the exe never plays (no number in dsounds.bin) | **Decided: own** (the user's design) |
| S21 | Sparks and other missiles far from where they set out | — | any missile but Death Blossom's (object 4090; also any object of a flag whose setter is not found) that meets anything, a wall, a floor, a ceiling or a monster, 5020 or farther from where it set out is gone, striking nothing and without a burst; they bounce off outdoor buildings as off any other ground or wall (seen in the original; an earlier reading of no such bounce was wrong) | the same bound (`missiles.lostBeyond`, `neverLost`); bounce off every floor, wall and ceiling, buildings included | **Decided: the exe's** (the user's decision; in play the sparks never roll so far) |
| S22 | Fly motion | flies outdoors, 1 spell point every 5 minutes (`Spells.txt`) | up and down 30 units a frame (frame-rate dependent); sideways at half the walk; asks before crossing a map's edge; the party sways 4 up and down every 2048 ms while not going up or down | every way as fast, the ways together no faster than one (a sphere), up and down by the time passed; no crossing at the edge, no question; the exe's sway, on the view only | **Decided: own**: the user's rules (frame-rate fix, rule 2) |
| S23 | Stun pushing a monster back | knocks it back a little (`Spells.txt`) | sets its speed to 500 away from the party, which a factor a frame takes away (so the way depends on the frame rate); but one walking sets its own speed anew in the same frame, so a monster going at the party is not moved | any monster it takes hold of goes back some 90 units, walking or not, at any frame rate; a wall, the shore, the party or another monster stops it; over a drop it falls, as in the exe | **Decided: intent**: the description (rule 3), frame-rate fix (rule 2) |
| S24 | What acts on a monster turned to stone | invulnerable to any sort of attack (Turn to Stone, `Spells.txt`) | takes 0 damage from weapons and spells; no such check was found for what is not damage: spells laid on it, Finger of Death, Stun | no damage (a weapon's elements included: I10) and no push by harm; laid spells, Finger of Death and Stun act if it fails its resistance; Dispel Magic frees it | **Decided: exe** (the user's decision) |

Spells where mm6r follows the description and the exe agrees with it (the other done spells) are
not listed.

## 4. Monsters and combat

| # | Mechanic | Intent (source) | Exe | mm6r | Status |
| --- | --- | --- | --- | --- | --- |
| M3 | A monster that stops walking | — | slows by a factor a frame, so how far it slides depends on the frame rate | stops at once | **Decided: own**: frame-rate fix (rule 2) |
| M4 | Monsters among each other | — | a monster on the move stops at the active ones within 40 of it and picks a new action (found in the exe: 0x461d24 to 0x461d40 call 0x45ee00 with 0x28 over the active list 0x4c6340, the dead, stoned and paralysed skipped; 0x462158); the large ones (wider than 40) and the inactive far ones can stand in each other (an earlier reading of no collision at all was wrong) | live monsters are solid to each other; hostile ones going the same way let the one ahead go first; else they go round each other where there is room, and shove where there is none | **Decided: own**: for now; the user keeps them solid; to revisit for cramped dungeons |
| M5 | Missiles far from the party | — | in real time a missile flies its whole lifetime; only the turn-based mode removes far ones | any missile farther than 5120 from the party is gone, in both modes | **Decided: own**: the user's choice |
| M6 | Stun's delay in the turn-based mode | — | writes the delay in the queue's units where that mode does not read it | the delay counts in the queue | **Decided: own**: the user's choice (rule 2) |
| M7 | Outdoor spawn points under the ground | — | puts the monster on or beside a building depending on how the party came | on the highest surface over the point | **Decided: intent**: exe bug (rule 2) |
| M8 | Reach of a monster's blow (5152) and of a burst on the party (544) | a distance in three dimensions | an operator-precedence slip makes the height part almost always zero, so the test is flat in practice | full 3D distance, from the party's eye (blow) or middle (burst) | **Decided: intent**: exe bug (rule 2) |
| M9 | Damage of a monster's spell on the party | the spell's own damage and kind (the spell names of `MONSTERS.TXT`) | 1 d2 for one-die spells, else skill d2, + the first attack's bonus; always Fire (the same in 1.0; GrayFace's patch changes only the kind), so no protection but Fire's helps against monster spells | the spell's own formula as the party's at the monster's skill as the level, no attack's bonus, of the spell's kind in `Spells.txt` (a spell of no damage, Paralyze, Finger of Death, hurts nothing) | **Decided: intent** (the user's decision: all by the descriptions) |
| M10 | Bonus of a monster's second attack | its own bonus (the second damage column of `MONSTERS.TXT`) | adds the first attack's bonus; its own is never read | its own bonus, as the table (a warrior's strong blow keeps its bonus, an elemental attack has none) | **Decided: intent** (the user's decision) |
| M11 | Target preference (`MONSTERS.TXT` preference column) | prefers a class line or a sex | of the letters in a fixed order (K, P, A, D, C, S, male, female) the first that has an able character among the party wins, one of them at random, every time; but it compares the class byte alone, so a promoted character never matches, and male and female are compared with the class too (Knight, Cavalier); the digits 2, 3, 4 of the column are read into a field nothing reads | the exe's order and rule, the letter for the whole class line (any tier) and the sex for the sex (`monsterBlows.preferences`); the digits do nothing, as the exe | **Decided: intent** (the user's decision) |
| M12 | Number of meteors of a monster's Meteor Shower | 8, 12, 16 by mastery (the party's spell) | 8, 16, 12 (Expert more than Master): the mastery bits tested in the wrong order; its Meteor Shower of the map's events counts 8, 12, 16 | as decided | **Decided: intent** (the user's decision: 8, 12, 16) |
| M13 | Chance of a monster's Finger of Death on the party | none for monsters; the party's spell 3, 4, 5 % a level (`Spells.txt`) | the missile's hit kills when a roll of 0–99 is below the missile's power, as a percent: the party's cast puts the level × 3, 4, 5 there (and the monster struck rolls its resistance), the monsters' one launch for all their missiles puts the raw skill byte (the level, Expert + 64, Master + 128); one character struck dies, no resistance roll | as decided | **Decided: intent** (the user's decision: the level × 3, 4, 5 % as the party's, then the character's roll against Magic as for a hurt, its whole Magic resistance, Protection from Magic and items included, and Luck; passed, it lives) |
| M14 | Push of a monster by a blow, a shot or a spell that flies | — | by the share of its hit points taken, at most 500 units a second, faded by a factor a frame (so the way depends on the frame rate) | the same speed, the same way at any frame rate (the exe's at 30 frames a second, at most some 90 units) | **Decided: own**: frame-rate fix (rule 2); the user's decision to have the push |
| M15 | A monster in fear in the turn-based mode | it flees until the spell runs out (`Spells.txt`, Turn Undead) | nothing in the turn-based mode reads the fear: it goes at the party and strikes it | it flees while the monsters move and does not attack in its turn, as in real time | **Decided: intent** (the rule for spells: the description, not the exe) |
| M16 | A hostile monster that does not see the party, or is far from it | — | looks for no way: within 5120 it walks round the party till it sees it; farther it wanders about its place, and too far from the party stands where it is | within 5120 it goes round walls to the party, and round what holds it in the party's sight (a hanging lamp); farther it has lost it and walks calmly back to its place | **Decided: own** |
| M17 | Peasants who see one of them hurt or slain | every peasant near turns hostile | the families 40, 41 and 44 (PeasantF1, F2, M1) count as one, the families 42, 43, 45 and 46 (F3, F4, M2, M3) only for their own (read from the exe: 0x432588 to 0x4325a1, 0x4325ff to 0x43260e) | as the exe | **Decided: exe** (the user's decision) |
| M18 | The party's shots at a monster on the move in real time | — | aimed at where it is as the shot leaves, so a monster that keeps moving is rarely struck | led as the shot leaves to meet it going on as it goes, not steered in flight; in turns unled; a fan spreads about the monster aimed at, not the way faced | **Decided: own** (the user's design) |

## 5. Items and potions

| # | Mechanic | Intent (source) | Exe | mm6r | Status |
| --- | --- | --- | --- | --- | --- |
| I3 | Hera (artifact 429) | −50 Intellect (`ITEMS.TXT` note, the same words as Zeus) | −50 Personality | −50 Personality | **Decided: exe** (the user's decision): the amulet's legend tells of a lost personality |
| I4 | Protection from monster poison (item 410) and stone (item 423) | only the intended item, whole, protects | any broken item in the cloak's place (poison) or a hand (stone) protects too | only the intended item, not broken | **Decided: intent** (the user's decision) |
| I7 | Breaking a monster's special picks the shield or weapon held | a whole item breaks | the hands are picked broken or not, so the special can "break" a broken item (sound and reaction, nothing changes) | only whole items are picked | **Decided: intent**: exe slip (rule 2) |
| I5 | Artifacts in a chest | items 400–429 | takes 400–430, the last a Leather Pouch | 400–429 | **Decided: intent**: exe bug (rule 2) |
| I6 | Random rolls of a chest slot | a roll for each | the rolls after the first reuse the last roll made | a fresh roll each | **Decided: intent**: exe bug (rule 2) |
| I8 | Fire damage of the weapons of Fire and of Infernos | 1–6 and 3–18 (`SPCITEMS.TXT`, shown on the item's card) | 1–5 and 16–18 (for the latter two numbers look swapped in the code); all the other elements agree with the table | 1–6 and 3–18 | **Decided: intent** (the user's decision) |
| I9 | Vampiric weapon on the blow that kills | heals a fifth of the damage done (`SPCITEMS.TXT`, no exception named) | heals nothing when the monster dies of the blow | heals on that blow too | **Decided: intent** (the user's decision) |
| I10 | A weapon's elemental damage against resistance, immunity and stone | a monster has a resistance to each element (`MONSTERS.TXT`); stone is invulnerable to any attack (Turn to Stone, `Spells.txt`) | no resistance takes it off, so it hurts the immune and the stone too | the resistance to its element takes it off as any damage; the immune and the stone take none, and no flash of it is shown | **Decided: intent** (the user's decision) |
| I11 | A monster hurt by the elemental extra alone | — | it loses the hit points, but does not flinch and the striker reacts as to a miss | flinches and is answered as any harm | **Decided: intent**: exe slip (rule 2) |
| I12 | Force on a bow and on Thor (artifact 401) | stronger knockback (`SPCITEMS.TXT` gives Force to bows; Thor's power in `ITEMS.TXT`) | only blows hand to hand use it, for a Force on any item worn, the bow included; arrows do not, and Thor has none | each weapon's own: a blow that of the weapons in hand, an arrow the bow's; Thor has it | **Decided: intent**: exe slip (rule 2) |
| I13 | When a spell scroll is spent | — | as soon as it is used, though the target pick is let go or the spell may not be cast there | when the spell is cast, a curse failing it included; a pick let go or a refused cast leaves it in the hand | **Decided: own** (the user's decision) |
| I14 | The spells of the Arcane Wands of Paralyzing and of Clouds (153, 154) | Paralyze and Toxic Cloud by their names; Mod1 of `ITEMS.TXT` says spells 81 and 9 | Paralyze (86) and Toxic Cloud (90), from its own table; the other wands agree with `ITEMS.TXT` | as the exe | **Decided: exe**: the names say the same |
| I15 | Demon Slaying against the Demon Queen (kind 172) | twice the damage against demons (`SPCITEMS.TXT`) | kinds 25–30 alone, the devils; not her | as the exe | **Decided: exe** |
| I16 | What the Essences of Personality and of Luck lower | Speed and Accuracy (their descriptions in `ITEMS.TXT`, the notes of `USEITEMS.TXT`) | Accuracy and Speed, the two changed over | as their descriptions | **Decided: the intent** (the user's decision) |
| I17 | Pellinore (artifact 407): recovery from a hit | Hit Recovery, as the bonus of Recovery (its powers in `ITEMS.TXT`) | looks for the bonus alone, so Pellinore gives none | speeds it as the bonus does | **Decided: intent** (the user's decision) |

## 6. Characters, skills, conditions

| # | Mechanic | Intent (source) | Exe | mm6r | Status |
| --- | --- | --- | --- | --- | --- |
| C1 | Eradication of an unconscious character | eradicates (the special attack) | the "not yet eradicated" test reads Unconscious, so an unconscious character is not eradicated (hit and spell points still zeroed) | eradicated, also when the same blow has just knocked it out | **Decided: intent** (the user's decision) |
| C8 | A monster's stone special on a stoned character | — | sets the stone's start time anew (no reaction) | keeps the first time, as every other condition | **Decided: intent**: exe slip (rule 2) |
| C3 | Perception against traps | the skill's level and mastery | the raw skill byte, mastery bits included: almost certain at Expert | the description's level × 1, 2, 3 by mastery | **Decided: intent** (the user's decision) |
| C9 | A chest trap's reach | — | the whole hurt to all within 1024 of the burst, 256 short of the chest toward the party; measured as it bursts | the whole hurt within 512 (the hand) of the eyes to what was clicked, then × (512 / distance)², none from 1664 (Telekinesis Expert 4); measured as it is clicked, so running off does not lessen it | **Decided: own**: the user's design, with S15 |
| C10 | Disarm Traps by mastery | Expert doubles, Master triples (`SKILLDES.TXT`) | the level × 2, 3, 4 | the level × 1, 2, 3 | **Decided: intent** (the user's decision) |
| C4 | Dagger Master triple damage | a chance equal to the skill (`SKILLDES.TXT`) | a fixed 10 % | the skill's level in a hundred | **Decided: intent** (the user's decision) |
| C5 | Blaster attack bonus | double at Expert (`SKILLDES.TXT`) | × 1 at Expert, × 3 at Master | × 2 at Expert, × 3 at Master | **Decided: intent** (the user's decision) |
| C6 | Staff and Mace Master stun | a chance to stun equal to the skill (`SKILLDES.TXT`) | no such code found | the skill's level in a hundred, with the effect of the spell Stun of that level | **Decided: intent** (the user's decision) |
| C7 | Hirelings' promises | Scout and Psychic help Perception, Scholar gives experience (`npcprof.txt`) | no such checks | Scout +6 and Psychic +5 to Perception, Scholar 5 % experience | **Decided: intent** (the user's decision) |
| C11 | The Gate Master's Town Portal | once a day (`npcprof.txt`) | once a day: the hireling is marked done (+0x34) as a town is picked (found in the exe: 0x42e756 to 0x42e762, ebx 1 from 0x42e639; the button only while it is 0, 0x43c006); an earlier reading of no mark was wrong | once a day, done as a town is picked | No deviation |
| C12 | The Wind Master asked for Fly under a roof | Fly once a day (`npcprof.txt`) | says it cannot be cast, and counts the day's spell as cast | says so, the day's spell kept | **Decided: intent**: an exe bug (rule 2) |
| C13 | A temple's price of healing (08 Temples) | — (perhaps the days since the worst condition began, a guess) | the day of the week it began, 1 to 7, times its weight and the temple's multiplier: poison of a Monday costs 10 in New Sorpigal, of a Sunday 70 | as the exe | **Decided: exe** (the user's decision) |

## 7. World, scripts, time, movement

| # | Mechanic | Intent (source) | Exe | mm6r | Status |
| --- | --- | --- | --- | --- | --- |
| W1 | The obelisk treasure rock (Dragonsand) | 250,000 gold once (the script marks the treasure taken by a quest bit) | the script, read literally, gives the 250,000 gold again at every later click until the map refills | gives it once; a later click opens the chest alone, after a refill the other, without the gold | **Decided: intent** (the user's decision): a slip of the script, passed over by `objects.skippedSteps` |
| W2 | Journeys of stables and boats | the designers' notes of `2DEvents.txt` (for example the Free Haven boat to Silver Cove on Tuesday and Friday) | its own table (Tuesday and Thursday); the game does not read the notes | the exe's table | **Decided: exe**: exe (rule 1); two walkthroughs agree with it |
| W3 | An event's Set of a skill | changes the level or the mastery it names | its masks stand the wrong way round | keeps the level or mastery it does not name | **Decided: intent**: exe bug (rule 2) |
| W4 | Steepest slope the party climbs | — | the pull down a slope depends on the frame length, so a faster machine climbs steeper | 50 degrees at any frame rate (a ridge of New Sorpigal climbed, the road's embankments not) | **Decided: own**: frame-rate fix (rule 2) |
| W5 | Sliding along a steep slope | — | a sinking party is refused a way or not by the frame length; climbs by jerks from rounding | only the party's rise counts; no jerks | **Decided: own**: frame-rate fix (rule 2) |
| W6 | The sill at the top of the Abandoned Temple's ramp | — | passed only when a frame's step jumps a narrow band, so on a fast machine the room behind cannot be entered | a low wall on a floor is a step at any frame rate | **Decided: own**: frame-rate fix, the user's choice |
| W7 | Indoor fall damage | — | the top of a fall is taken anew whenever a frame begins less than 33 above the floor, so at 64 frames a second a fall must be about 3300 high to hurt | a fall from higher than 512 hurts at any frame rate | **Decided: own**: frame-rate fix (rule 2) |
| W8 | Turning in the stepped mode | — | a fixed angle a frame | by the time passed | **Decided: own**: frame-rate fix (rule 2) |
| W9 | Friction of an object on the ground | — | a factor once a frame, so a thrown item rolls farther on a slow machine | once each 1/30 second | **Decided: own**: frame-rate fix (rule 2) |
| W10 | Time passing in the rest window | — | 6 game minutes each drawn frame, faster on a faster machine | 6 game minutes a frame at 30 frames a second | **Decided: own**: frame-rate fix (rule 2) |
| W11 | Arrows of a map's trap (Shadow Guild) | the script casts Flame Arrow and Magic Arrow | sends Cold Beam in place of Flame, Magic and Spirit Arrow: its missile and its cold harm | as the exe | **Decided: exe** (the user's decision) |
| W12 | Wizard Eye cast by a script (Goblinwatch, at most once an hour) | Wizard Eye of level 15 on the party | a script's Wizard Eye does nothing | as the exe | **Decided: exe** (the user's decision) |
| W13 | Whose item a script asks for and takes (a key to a door) | — | only that of the character the script names: the selected one (or one at random with none selected) in the 33 checks of the map scripts that name nobody; the item in the hand counts | an item of anyone, or in the hand | **Decided: own** (the user's decision) |
| W14 | The faces a script changed (SetFaceBit, SetFaceBitOutdoors: hidden, walked through, animated) when the party comes back to the map | — | not kept: the map's state written as the party leaves and in a save has no face bits (found in the exe: 0x44fa1c to 0x44fb65 indoors, 0x44fb83 to 0x44fc97 outdoors), so the faces are as the map's file again | kept while the party is away, till the map is made anew (`World` by map file); not in a save | **Decided: own** (the user's decision, 2026-12-16) |
| W15 | The music when a track ends | — | a track is played once (found in the exe at 0x48ea30: `AIL_redbook_play` of its start to its end); then silence till the next map is loaded or the title is come to again | the title's and the story's over and over; on a map, as a track ends, the next chosen anew by the exe's rules, and anew as the night's hour comes or goes (rest, waiting); each change a 3-second crossfade | **Decided: own** (the user's decision; at first every track over and over, till the night's track was heard on after rest) |
| W16 | The music's volume | — | 0 to 9 (`musicflag`, 9 by default), passed to the CD as the step × 0.11 × 32 in play (0x45392c, 0x48ff99) but × 64 on the title, after a save is loaded and from the Options slider (0x453734, 0x44f2b5, 0x42b5a4): the music is half as loud till the player touches the slider; × 16 while the party is made (0x451d12) | one volume, `MusicVolume` of the `[mm6r]` section in percent, 50 by default, the same everywhere | **Decided: own** (the user's decision: half by default; the exe's two scales taken as a slip) |
| W17 | The fog's roll of the day | — | rolled as the hour reaches 3 with the party outdoors if the last frame was before 3, or if the day of the month grew (found in the exe: 0x4881c4 to 0x4881de, an unsigned compare): a jump of time past 3 into the next month (rest, a journey, waiting) brings no new fog | rolled each time the clock passes 3:00 outdoors, over a month's end too | **Decided: own**: an obvious bug (rule 2); superseded by W21, the fog no more rolled |
| W18 | The party's missiles in the turn-based mode | the four shoot one after another, their arrows flying together; the monsters wait for them (the original as the user played it) | read as: no character acts while one of the party's missiles flies (0x42c4ee tests the flag 0x4c7e04 & 2, set at 0x406416 while the count 0x4c7e08 is not 0) | the characters act while the arrows fly; no monster begins its action until they have struck; the round's end waits as before | **Decided: intent** (the user's decision; the exe's reading unsettled) |
| W19 | Who opens a round of the turn-based mode, and the gems | at a battle's start all four gems green, the four arrows one after another before the monsters (the original as the user played it) | read as: the characters wait 2, 3, 4, 5 units, each monster 1, 3 or 5 by a roll (the table at 0x4c7df0), so the monsters' turns come between the characters' | the party's phase comes first in each round (W22): at a battle's start all four act before any monster, later as their recovery lets them; a character's gem is green while it is to act again in the phase | **Decided: intent** (the user's decision; the exe's reading unsettled) |
| W20 | Monsters' actions in the turn-based mode | in close combat the monsters strike together when no character's turn comes between them (the original as the user played it) | read as: the queue stands while any monster plays an attack, a spell or its fall (0x4064b1 to 0x4064d2), so they strike one after another | the monsters act all together in their own phase (W22) | **Decided: intent** (the user's decision; the exe's reading unsettled) |
| W21 | The fog | — | rolled once a day at 3:00 by the map's chances, the same all day, none seen from 21:00 to 5:00 (0x47c270, 0x4881c4, 0x47a2d9); with our rain on top it lay with the rain by chance | our own weather's: by night and morning after a calm, clear, damp night, by day only under the rainy sky, thinned by wind and downpour, seen by night too; the map's chances weigh how often and how thick; the fog lying as the game is saved written into the map's state | **Decided: own** (the user's design: the weather as natural as can be) |
| W22 | Phases and recovery in the turn-based mode | the recovery is what an action costs: a long spell passes turns, a quick blow comes more often; monsters as fast as in real time; the party's turns and the monsters' apart, quick to play (the user's word) | one queue of characters and monsters, a round 100 units of their recovery and Rec taken as they are; a monster acts once a round, due again in it it waits its Rec once more doing nothing (FUN_00406840, FUN_00406940); between rounds the monsters move 64 ticks at 5/3 of their pace (FUN_00405d60, FUN_00407460) | each round the party's phase, then the monsters' (`game::PartyTurns`, `World::stepTurns`): the characters act within the round as often as their recovery lets them, the rest carried; the monsters live the round's 100 units (213.3 ticks) in real time all together, walking, striking and casting as their speed and Rec let them, what they began played out and taken off the next phase; with nothing to dodge, one fighting hand to hand comes straight on and one that shoots stands facing the party while it recovers (`fight`'s `inTurns`); the phase plays twice as fast as real time (`monsterPace` of `turns`), as the original's quick moves in turns are seen; the dice of the party's arrows and spells are thrown as they leave, as a blow's are: the monsters standing, the shot flies out at once (`World::flyShotsOut`), so one it slays is fallen for whoever aims next (`World::doomed`) and falls as the shot is shown reaching it, a master's second arrow flying on past the one the first slew | **Decided: intent** (the user's decision, 2026-12-22) |
| W23 | The jump in the air | — | the jump (the exe's X, action 12) acts only on the ground: outdoors not with the party more than 1 above it (0x465092, 0x465ab2), indoors not more than 6 above the floor nor rising (0x4643b0); once a press (0x42ae5a); flying up is PageUp's alone (0x4651ed) | with Fly on the party the jump pressed again in the air flies up, as FlyUp (`JumpFlies`, `MotionInput::jumpFlies`; on in the Modern keys, off in the Classic, a box of the settings window); once a press, as the exe's | **Decided: own** (the user's design: the jump a second way up for one hand, the original's in the Classic keys) |
| W24 | An item both broken and not identified, looked at | — | the identification first, its message and word said ("Identify Failed", reaction 9), then the repair, whose word the one said already silences: one without the identification but with the repair hears it fail though the item comes out whole and known (0x41c59b..0x41c764) | a broken item is not identified at all, by a look, by Identify All, of no difficulty or for gold in a shop (the error sound, no gold taken, Identify All passing it over): first repaired, its message and word said, and a repair only makes it whole, the exe's 0x41c71c writing the identified flag over all of them; whole, it is identified at the next look, by the skill of whoever has it (`InGame::stepInspect`, `InGame::appraiseAll`; a shop's repair takes only the broken flag off already); in the hand and, while a right click is held, in a chest a broken one is red, whatever else | **Decided: own** (the user's rule: broken outweighs not identified, no identifying while broken, 2026-12-25) |

## 8. Checked and not deviations

These were looked at because they looked like deviations; they are not.

- **Spell aim.** Every cast without a picked target (the quick spell, the attack spell, a book
  cast in real time) aims as a bow shot: the monster pointed at, else the nearest hostile seen,
  else straight ahead. This is the user's rule and also what the exe's cast routine does for a
  shot; the pointer never steers a missile. Book casts in the turn-based mode wait for a monster
  to be picked, as in the exe.
- **Golden Touch.** The chance, the share of the value, the broken item on a failure and the
  items 400 and above left as they are agree in the description, the exe and mm6r.
- **Fireball and Dragon Breath.** They burst on the monster they meet in the exe too.
- **Rest takes every spell off.** Rest & Heal ends every spell on the party and the characters in
  the exe; mm6r does the same.

## 9. Pending decisions

The points the user is to decide. Those marked § are also in `coverage.md` §5.

None at the moment.


## 10. Keeping this document

A new exe reading that contradicts a description, or a change that departs from the exe, adds an
entry here in the same commit as the code. A pending entry also stays in `coverage.md` §5 until
it is decided.
