# ADR-0011. 3D models faithful to the original sprites

- **Status:** accepted
- **Date:** 2026-11-20
- **Refines:** goal 3 of `00-vision.md` ("3D instead of sprites") and the art production order in `07-asset-pipeline.md`

## Context

The vision replaces sprites with 3D models but leaves open what the models look like. The owner wants the monsters, NPCs and their movements to look like the original sprites — the same creatures, poses and animations — only in 3D and in high quality.

The sprites are a good source for that. Every frame of a monster has five views (front, three intermediate, back; the other three directions are mirrored) and every state is a sequence of frames (standing, walking, attacking, hit, dying, dead), all decoded by `data` and browsable in `mm6viewer` since M2. Generative image-to-3D models (Hunyuan3D, TRELLIS class) turn such multi-view references into meshes with textures; they run on the owner's local GPU (16 GB of video memory). The sprites are small (about 100–200 pixels high), so the generator invents fine detail: the target is the same look, poses and timing, not a pixel match.

## Decision

- **Monsters, NPCs and, where they come from sprites, decorations are modelled after their sprites:** silhouette, proportions, colours, equipment and the poses of every state follow the original frames. Our own style is not a goal for these models.
- **Production is a pipeline driven by our tools,** with an artist's touch-up where the generator falls short:
  1. `mm6tool` exports reference sheets per monster: the five views of a representative frame and the frame sequences of every state, with palettes applied (locally, never into a repository — hard rule 1);
  2. a generative image-to-3D model builds the mesh and textures from the views; the results are cleaned up and rigged;
  3. animations are posed after the sprite frames: the same pose at the same moment of the state's timing (`dsft.bin` frame times);
  4. `mm6viewer` shows the model next to the sprite with the same camera, direction and frame; this comparison is the acceptance check of a model.
- The models go into the art pack under the existing keys (`monster/<id>`, `07-asset-pipeline.md`); the engine does not change.
- **Time is not a constraint:** the owner accepts that modelling may take a long time (up to a year). Quality over speed.
- **Legal risk is accepted by the owner:** the models are derivative of the original art (`01-scope-and-legal.md`). The project is non-commercial, uses no trademarks, needs the player's original files, and the art pack stays separate so it can be taken down without touching the engine.

## Consequences

- The reference export and the sprite-to-model comparison can be built before M11, once maps exist (M3–M4) and a monster has somewhere to stand.
- M11 tasks and acceptance include the comparison in `mm6viewer`.
- Art packs made this way inherit the derivative status; their licence (`07-asset-pipeline.md`) states that they are a fan remake of the original art.
- The generative tools and their weights are not project dependencies: they run outside the build, and only their output (glTF in the art pack) is used.
