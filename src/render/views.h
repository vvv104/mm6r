#pragma once

// Internal to the render module: the bgfx views of a frame, in the order
// they are drawn, and the picture of the world the interface's glass sees
// through.

#include <bgfx/bgfx.h>

namespace mm6r::render {

// The world, into the scene's picture (sceneTexture).
constexpr bgfx::ViewId kWorldView = 0;
// The scene's picture copied to the window's game rect.
constexpr bgfx::ViewId kSceneCopyView = 1;
// The interface (Canvas) over it.
constexpr bgfx::ViewId kCanvasView = 2;
// The debug UI (ImGui).
constexpr bgfx::ViewId kImGuiView = 3;
// The two views that clear the black bars round the game.
constexpr bgfx::ViewId kFirstBarView = 4;

// The picture the world of this frame is drawn into, the game rect's size;
// invalid before the first Renderer::beginFrame.
[[nodiscard]] bgfx::TextureHandle sceneTexture();
// Whether its rows run from the bottom up (OpenGL): read upside down.
[[nodiscard]] bool sceneFromBottom();

} // namespace mm6r::render
