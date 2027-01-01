#pragma once

// Internal to the render module: the bgfx views of a frame, in the order
// they are drawn, and the picture of the world the interface's glass sees
// through.

#include <bgfx/bgfx.h>

namespace mm6r::render {

// Nothing drawn: what is copied before the scene's picture is drawn anew.
constexpr bgfx::ViewId kLastSceneView = 0;
// The depth of what casts shadows, seen from the sun or the moon, one view
// a square (ShadowMap; kShadowCascades of them from here).
constexpr bgfx::ViewId kFirstShadowView = 1;
// The depth round our fires, seen from each, one view a side (FireShadows;
// kShadowedFires times kFireShadowSides of them from here).
constexpr bgfx::ViewId kFirstFireShadowView = 5;
// The world mirrored under the water's level, for the water to mirror
// (MapView, outdoors).
constexpr bgfx::ViewId kReflectionView = 101;
// The world, into the scene's picture (sceneTexture): the sky and the faces.
constexpr bgfx::ViewId kWorldView = 102;
// Into the same picture after them, with their depth and their camera: the
// sprites and the monsters, then the flames (torches), the smoke, the fire
// balls and their bursts (and the outline of the monster pointed at, drawn
// last); views of their own only for the graphics card's time of each
// (GpuTimes).
constexpr bgfx::ViewId kWorldSpriteView = 103;
constexpr bgfx::ViewId kWorldFlameView = 104;
constexpr bgfx::ViewId kWorldSmokeView = 105;
constexpr bgfx::ViewId kWorldBallView = 106;
// The scene's picture copied to the window's game rect.
constexpr bgfx::ViewId kSceneCopyView = 107;
// The interface (Canvas) over it.
constexpr bgfx::ViewId kCanvasView = 108;
// The debug UI (ImGui).
constexpr bgfx::ViewId kImGuiView = 109;
// The two views that clear the black bars round the game.
constexpr bgfx::ViewId kFirstBarView = 110;

// The picture the world of this frame is drawn into, the game rect's size;
// invalid before the first Renderer::beginFrame.
[[nodiscard]] bgfx::TextureHandle sceneTexture();
// Whether its rows run from the bottom up (OpenGL): read upside down.
[[nodiscard]] bool sceneFromBottom();

} // namespace mm6r::render
