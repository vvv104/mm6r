# 06. Overlay UI

## Decision

The world is rendered full-screen. The MM6 interface — the party panel with portraits, the right panel (minimap, compass, buttons, indicators), the message line, the character/inventory/spellbook/map/quests/house windows — **keeps the original's layout and contents**, but is drawn as semi-transparent panels over the world (ADR-0004).

## Principles

- **The same windows, the same contents, the same navigation logic** as in the original. New windows may be added only for enhanced (e.g. a mastery cap indicator) and for settings.
- **Resolution independence.** Layout in logical units against a reference height of 1080; UI scale is configurable (75–200%). Anchors: party panel — bottom center, right panel — right edge, messages — bottom.
- **Our own graphics.** Frames, buttons, icons come from the art pack (9-slice for frames). Until the art is ready — original elements from `icons.lod`, scaled.
- **Texts come from the player's data.** Our own font (TTF/MSDF) supporting Latin and Cyrillic; the original bitmap fonts are not used.
- **Multilingual.** The reference is the English version of the original (ADR-0009). Game texts are taken from the data of the player's copy; our own interface strings (menus, settings, enhanced windows) are only by keys from `lang/<language>.json`, the base file is `lang/en.json`. No interface strings in code from the very first window; translations to other languages — milestone M13.
- **Full-screen views** (house/shop/guild, dialog, spellbook, map) are modal and dim the world, but the world keeps rendering.

## Implementation

- Our own retained-mode UI on bgfx (not ImGui — that is for debugging only).
- Layout — `ui/layouts/*.json`: a widget tree (`panel`, `image`, `label`, `button`, `portrait`, `bar`, `grid`, `list`, `scroll`), anchors, margins, data bindings (`bind: "party.member[0].hp"`).
- Bindings read a snapshot of `game` state (`UiModel`), actions send commands to `game` (`GameCommand`); the UI does not change the world directly.
- Input: mouse and keyboard as in the original, key bindings are configurable; gamepad is not a 1.0 goal.

## Window list (cross-check with the original in M7)

| Window | Contents |
| --- | --- |
| Party panel | 4 portraits, HP/SP, conditions, selected character, readiness indicator |
| Right panel | Minimap, compass, time of day, buttons (rest, map, quests, notes, menu), combat mode |
| Message line | Hints, damage, events |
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
