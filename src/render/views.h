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
// The world, into the scene's picture (sceneTexture).
constexpr bgfx::ViewId kWorldView = 5;
// The scene's picture copied to the window's game rect.
constexpr bgfx::ViewId kSceneCopyView = 6;
// The interface (Canvas) over it.
constexpr bgfx::ViewId kCanvasView = 7;
// The debug UI (ImGui).
constexpr bgfx::ViewId kImGuiView = 8;
// The two views that clear the black bars round the game.
constexpr bgfx::ViewId kFirstBarView = 9;

// The picture the world of this frame is drawn into, the game rect's size;
// invalid before the first Renderer::beginFrame.
[[nodiscard]] bgfx::TextureHandle sceneTexture();
// Whether its rows run from the bottom up (OpenGL): read upside down.
[[nodiscard]] bool sceneFromBottom();

} // namespace mm6r::render
