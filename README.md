# mm6r

A new engine for the 1998 role-playing game *Might and Magic VI: The Mandate of Heaven*.
It plays the original game, its story, maps, quests, texts and rules, from your own copy,
in a modern renderer, with an interface of its own.

mm6r holds nothing of the original. To play you need the game itself (from a disc or
a digital store): mm6r reads its data from the game's folder.

**Status: beta** (`v0.9.0-beta.5`, Windows; macOS and Linux built by hand, below). The whole game can be played from a new game to
its endings, but it has not been played through end to end yet. Reports of anything that
differs from the original are welcome as issues.

## The game is the original's

The rules are not re-imagined. Everything the original keeps in its data (monsters, items,
spells, skills, classes, NPCs, shops, map scripts, texts) is read from your copy at run time.
What the original only has in its program (combat formulas, monster AI, spell effects,
the turn-based queue, prices, training, the physics of the party) was studied in the
original's executable and written anew to behave the same way.

- **Saves are shared with the original.** mm6r reads and writes the original's save format:
  a game saved in mm6r loads in `MM6.exe` and the other way round, in the same list.
- **Settings are shared too.** mm6r adds its own `[mm6r]` section to the game's `mm6.ini`.
- **Where the original has an obvious bug, it is fixed**, and every such case is written
  down with the original's behaviour and the decision taken:
  [`docs/en/deviations.md`](docs/en/deviations.md). The main kinds:
  - **The frame rate no longer changes the game.** In the original, how steep a slope the party
    climbs, how much a fall hurts, how fast time runs while resting and how far a monster slides
    depend on how fast the computer draws. In mm6r they are the same at any frame rate.
  - **Spells do what their descriptions say** where the program contradicts them, for example
    the durations of Bless, Heroism and Haste, Acid Burst's damage and Death Blossom's radius
    by mastery.
  - **Slips in the code are fixed**, for example the Fire and Inferno weapon damage, Vampiric weapons
    on the killing blow, the essences of Personality and Luck, Pellinore's recovery, chest
    rolls, Expert/Master Meteor Shower, the Staff and Mace stun and the hirelings' promises.
  - Where the description and the program disagree but the program's way is part of the game
    as people know it, the program's way is kept.

## The interface is our own

The world fills the whole screen at any window size and proportion (from 4:3 to the widest).
The original's marble frame is gone. Each element of the main screen is drawn over the world
on its own. The windows (character, inventory, spellbook, books, houses and shops)
keep the original's layout and contents and are drawn over the world.

- **Party:** the portraits in oval frames with glass tubes of hit and spell points, tinted water
  glowing in them; the readiness gem is a cut stone drawn by a shader. Spells on a character
  show beside the face, and the face's card lists them with the time left.
- **Spells on the party** stand as icons at the left of the faces, by the clock and by the map.
- **A glass-domed clock**, a round minimap with a compass. The mouse wheel zooms the minimap,
  or the map book when it is open.
- **Hints** stand by the pointer in windows and over the faces in the world, broken into
  lines when long. Holding the right button shows a card for monsters, items, spells and portraits.
- **Character window:** the right button held on a value shows what makes it (the base, the
  age, the condition, each item, skill, spell and hireling), and a page of modifiers lists what
  items, spells, conditions and hirelings change, and what the worn items do past the values.
- **The trigger (Space)** acts on what the pointer names, its hint shown; items on the ground
  and the dead it takes in the middle of the view, the key held too.
- **Settings window:** pages of Video, Audio, Controls and Enhanced, among them skipping the
  intro, the outline of the target, and the system's pointer or the original's arrow.
- **Hirelings** on the right edge, with a scroll bar when there are more than four.
- **Shops:** *Services* show the character's bag and doll at once. A click sells or repairs,
  a right click identifies, and Sell All, Identify All and Repair All show the whole price.
- **Guilds:** a spell book's card tells whether the selected character already knows the
  spell or can learn it.
- **Training halls** train the whole party a level at a time and tell who trained, the days
  taken and the next level's price.
- **Spellbook:** a *quick spell* and an *attack spell* (cast in place of the weapon) are
  set from the book. Every spell aims as an arrow does: at the monster pointed at, else
  the nearest hostile one, else straight ahead.
- **Telekinesis** shows its reach in the world while it waits for a click.
- Spell descriptions corrected for misspellings, and changed where a spell works otherwise
  in mm6r.

## What is new around the game

- **Sky:** the air coloured by the sun's height, the sun on its arc, the moon in its phase,
  stars that turn with the sky, clouds that follow the weather.
- **Light and shadows:** the sun and the moon light the outdoor world. Houses, hills, trees
  and people cast shadows, and clouds and fog dim the light.
- **Fire:** torches, braziers, lamps, campfires and burning rocks burn with a flame of our own
  that lights what is about it, flickering, and casts shadows of the walls and the monsters.
  The fire spells (Fireball, Fire Bolt, Meteor Shower, Inferno) fly and burst in it and light
  their way.
- **Weather:** clouds, rain over the view with wet ground, morning and evening fog, and fog by
  day under cloud. The quest's snow falls as the game's script has it until the quest is done.
- **Water:** waves moved by the wind that mirror the sky, the shores, houses, ships and trees.
  Rivers flow down to the sea, and foam washes onto the shore. The dungeons' pools lie still,
  mirroring the walls and the lamps, and rings spread where a drop falls in.
- **Smooth textures** up close instead of square pixels.
- **Sound:** sounds come from where they are, and those behind the party are quieter and duller.
  The game's music plays from the `Music` folder (as with GrayFace's patch), changes with the night
  and crossfades between tracks. Files named `2` through `16` (or `02` through `09`)
  can be WAV, MP3, FLAC or Ogg Vorbis (`.ogg`); Ogg Opus is not supported.
- **Turn-based mode runs faster:** the four characters shoot one after another without
  waiting for each arrow, and monsters in close combat strike together.
- **Keys:** quick save and load on F5 and F9, free look that follows Caps Lock, full screen on
  F11, every command's keys set in `mm6.ini`.
- **Art pack:** HD pictures and 3D models for sprites can be put beside the program; the game
  picks them up in place of the original's (the art itself is not in this repository).

## Playing

1. Download the zip from [Releases](../../releases).
2. Unpack it into the folder of the installed game, next to `MM6.exe`.
3. Start `mm6r.exe`. Windows may say it protected your PC: the program is not signed yet.
   Click *More info*, then *Run anyway*; it asks once.

Nothing of the original is changed or removed. `MM6.exe` still runs as before. Back up your
saves before playing a beta. The zip's `mm6r-readme.txt` lists the keys and how to report a bug.

## Building

### macOS and Linux

One script does everything: it fetches the build tools and the libraries, builds, tests and packs.

```bash
git clone https://github.com/vvv104/mm6r.git && cd mm6r
scripts/build.sh                        # Linux, the first time: scripts/build.sh --install-packages
```

| | Needed before | Result in `dist/` |
| --- | --- | --- |
| macOS 13.3 or newer | `xcode-select --install` | `mm6r-<version>-macos-<arch>.zip` with `mm6r.app` |
| Ubuntu 24.04, Debian 13 | `sudo apt install build-essential git pkg-config python3-venv` | `mm6r-<version>-linux-<arch>.tar.gz` |
| Fedora | `sudo dnf install gcc-c++ libstdc++-static git perl pkgconf python3` | the same |
| any system with Docker | nothing else: `scripts/build_docker.sh` | the same, for Ubuntu 24.04 and newer |

- The first build compiles the libraries as well (SDL3, bgfx and others) and takes a while; the next
  ones only what changed. The tools and libraries stay in `~/.cache/mm6r-build`; delete it to start over.
- `--install-packages` lets Conan install the development packages of X11 and OpenGL with `sudo`.
- `--game /path/to/mm6` also runs the tests that need the original's data.
- A Linux package runs on systems as new as the one it was built on, or newer.

**Playing:** start `mm6r.app`, or `bin/mm6r` of the unpacked `.tar.gz`. The first time it asks for the
folder of the installed game (the one with `data`). GOG's Windows installer is unpacked without
Windows by [innoextract](https://constexpr.org/innoextract/): `innoextract setup_mm6_*.exe`; the game
is the folder `app`. The settings are in `~/Library/Application Support/mm6r` or `~/.local/share/mm6r`.
An app built elsewhere is not notarized: macOS wants it allowed once under System Settings, Privacy & Security.

**Mouse and keys:** the mouse turns the view only while Caps Lock is on; without it there is a pointer to
click with. All keys, and what differs on a MacBook: [`packaging/mm6r-readme-macos.txt`](packaging/mm6r-readme-macos.txt),
in the package as `README.txt`.

### Windows, or by hand

C++20, CMake presets, Conan 2, bgfx and SDL3; on Windows in a Visual Studio developer shell.

```bash
conan install . -pr:a conan/profiles/release --output-folder=build/release --build=missing
cmake --preset release && cmake --build --preset release
```

Running and testing: [`CLAUDE.md`](CLAUDE.md) and [`docs/en/10-testing.md`](docs/en/10-testing.md).

Plan: [`docs/en/09-roadmap.md`](docs/en/09-roadmap.md). The next milestones are HD textures and a
new interface art set (M10), 3D models in place of sprites (M11), and an *enhanced* rules
mode with Grandmaster and per-class mastery caps (M12). Documentation in Russian:
[`docs/ru/`](docs/ru/).

### Simplified Chinese game data

mm6r detects the Simplified Chinese (GBK) edition from the bitmap fonts in
`MM6.exe`, then checks `GLOBAL.TXT` in `Data/icons.lod` if the fonts are
missing or incomplete. Otherwise it defaults to English. In local builds,
`--chinese` forces Chinese regardless of the installed data.

Choose the Chinese font in the `[mm6r]` section of `mm6.ini` and restart
after changing it. For a build directory, use `mm6r.ini` beside the executable.

- With no setting, a blank value, `n/a` or `auto`, the game tries the original
  bitmaps first. If unavailable, Windows tries a Chinese TrueType font.
  If neither is usable, startup stops with an error.
  An explicit font choice requires that font.
- `ChineseFont=original` reads the embedded bitmap fonts from the Simplified
  Chinese `MM6.exe` in the game directory. Characters outside the original
  GB2312 repertoire may appear as question marks.
- On Windows, specify an installed Chinese font family, for example
  `ChineseFont=FangSong` or `ChineseFont=Microsoft YaHei`. Use UTF-8 for names
  written in Chinese.

The remake's own UI uses `lang/zh-CN.json`. Keep that file with the other language
files when copying a build. Game data and save names retain their original
GBK bytes. Traditional Chinese (Big5) data is not supported by this setting.
English-only spelling patches are not applied to Chinese spell descriptions;
the original Chinese descriptions remain except for the remake's own overrides.

## Use of AI

AI is a tool here; the decisions and the checking are the author's.

- **Code and documentation** are written with Claude Code (Anthropic), from this
  repository's own documents and rules ([`CLAUDE.md`](CLAUDE.md)). The author decides what is
  built and how, reviews it and plays it. Every change goes through tests and CI, and how the
  original behaves is checked against its data and executable, not taken from the AI.
- **Pictures:** the interface's own icons ([`ui/images`](ui/images)) are the author's
  generations, cut and fitted to the original's sizes. HD sprites of the art pack (not in this
  repository) are generated from the original's pictures, as close to them as possible.
- **Not changed by AI:** the game's textures, maps, texts, quests and rules come from your copy
  as they are. The sky, water, fire and glass are shaders written as code, not generated images.

## License

GPL-3.0-or-later. mm6r is a fan project, not affiliated with the rights holders. *Might and
Magic* is a trademark of Ubisoft. The game's data is theirs and is never part of this
repository or its releases.
