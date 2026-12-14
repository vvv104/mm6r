# 00. Vision

## Idea

Play MM6 the way it would look if it were made today: the same world, story, maps and mechanics, but modern graphics — HD textures, 3D monsters and characters instead of sprites, dynamic lighting, high resolution, widescreen. The UI keeps the familiar window layout and contents, but becomes an overlay on top of a full-screen world.

Separately — the **enhanced** mode: mechanics improvements MM6 was missing (Grandmaster, per-class mastery caps, a party of fewer than four), each picked from a list at the start of a game; with at least one the game is enhanced (ADR-0016).

## Goals

1. **Full MM6 playthrough** from party creation to the ending on our own engine; the `mm6` rules profile is mechanically indistinguishable from the original.
2. **New graphics without a single original pixel** in the final image (given a complete art pack). Until the art is ready — fallback to the original graphics from the player's data.
3. **3D instead of sprites** for monsters, NPCs, trees and decorations, faithful to the original sprites: the same creatures, poses and animations in high quality (ADR-0011).
4. **Overlay UI** with the original's window layout and contents.
5. **Enhanced mode**: features to pick from, among them Grandmaster and per-class caps (ADR-0016).
6. **Windows, Linux, macOS** from a single codebase.
7. **Modding through data**: rules, art and replacements are plugged in as files, without rebuilding.
8. **Compatible saves**: the original game and mm6r load each other's, in the classic mode (ADR-0015).

## Non-goals

- MM7 and MM8 support (possible later, but the architecture is not made more complex for them in advance).
- Multiplayer.
- New story, new maps, new quests (except Grandmaster teachers in enhanced).
- Distributing original data in any form.
- Console and mobile platform support.

## Success criteria for version 1.0

- The game can be fully completed in `mm6` mode on all three platforms.
- 60 FPS at 2560×1440 on a GTX 1660 / Radeon RX 5600 class GPU.
- All world textures and all monster types replaced with our own art.
- The game can be fully completed with any choice of `enhanced` features, with no "dead" skills (every available level can be obtained from a teacher).
- Not a single commit with original data found (CI check).

## Who works on it

- Project owner — C++ developer (architecture, review, decisions).
- Claude Code — the main code implementer, working from the documentation.
- Models — generative image-to-3D tools on the owner's GPU, driven by our reference and comparison tools, with artists touching up where needed (ADR-0011); milestones M10–M11.
