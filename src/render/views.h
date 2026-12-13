#pragma once

// Internal to the render module: the bgfx views of a frame, in the order
// they are drawn, and the picture of the world the interface's glass sees
// through.

#include <bgfx/bgfx.h>

namespace mm6r::render {

// Nothing drawn: what is copied before the scene's picture is drawn anew.
constexpr bgfx::ViewId kLastSceneView = 0;
// The world, into the scene's picture (sceneTexture).
constexpr bgfx::ViewId kWorldView = 1;
// The scene's picture copied to the window's game rect.
constexpr bgfx::ViewId kSceneCopyView = 2;
// The interface (Canvas) over it.
constexpr bgfx::ViewId kCanvasView = 3;
// The debug UI (ImGui).
constexpr bgfx::ViewId kImGuiView = 4;
// The two views that clear the black bars round the game.
constexpr bgfx::ViewId kFirstBarView = 5;

// The picture the world of this frame is drawn into, the game rect's size;
// invalid before the first Renderer::beginFrame.
[[nodiscard]] bgfx::TextureHandle sceneTexture();
// Whether its rows run from the bottom up (OpenGL): read upside down.
[[nodiscard]] bool sceneFromBottom();

} // namespace mm6r::render
